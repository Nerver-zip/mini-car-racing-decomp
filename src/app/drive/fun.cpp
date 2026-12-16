#include "fun.hpp"

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/simulation/fun_flag_world.hpp"
#include "mcr/simulation/fun_mode_limit.hpp"
#include "mcr/simulation/fun_mode_score.hpp"
#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/fun_participant_combat.hpp"
#include "mcr/simulation/fun_refill_world.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace mcr::app::drive {

namespace {

// QA/TEST-ONLY, NOT ORIGINAL: MCR_QA_FUN_CONTROLLED_PARTICIPANT=<0..7> adds
// that many stationary extra participants to a Fun session. Unset or 0 keeps
// the normal solo session. See fun_qa_stationary_participants.hpp.
[[nodiscard]] std::size_t qa_stationary_participant_count() {
    return simulation::parse_qa_stationary_count(std::getenv("MCR_QA_FUN_CONTROLLED_PARTICIPANT"));
}

// QA/TEST-ONLY, NOT ORIGINAL: MCR_QA_FUN_CONTROLLED_ROUNDS=<0..99> sets the
// owner's first front slot to that many rounds at each Fun setup, only when
// controlled participants are present. One Laser pull deals 40 damage, so a
// kill needs two pulls and the purchased single round is not enough.
[[nodiscard]] std::uint32_t qa_controlled_rounds(std::size_t qa_stationary_count) {
    return simulation::parse_qa_controlled_rounds(std::getenv("MCR_QA_FUN_CONTROLLED_ROUNDS"),
                                                  qa_stationary_count);
}

// QA only: teleport tick of the objective fixture (default 369, after green).
[[nodiscard]] std::uint64_t qa_objective_tick() {
    const char *text = std::getenv("MCR_QA_FUN_OBJECTIVE_TICK");
    if (text == nullptr || *text == '\0') return 369U;
    char *end = nullptr;
    const auto value = std::strtoull(text, &end, 10);
    if (end == text || *end != '\0') {
        throw std::invalid_argument("MCR_QA_FUN_OBJECTIVE_TICK must be an unsigned integer");
    }
    return value;
}

} // namespace

FunRace::FunRace(Runtime &race)
    : race(race),
      qa_stationary_count(race.options.fun_session ? qa_stationary_participant_count() : 0U),
      qa_rounds(qa_controlled_rounds(qa_stationary_count)),
      qa_objective_teleport_tick(race.options.fun_session ? qa_objective_tick() : 369U),
      gameplay_rng(race.options.fun_rng ? *race.options.fun_rng : local_fun_rng) {
    if (race.options.network_race)
        return; // live arenas own every driver in FunDrivers
    simulation::FunModeSessionConfig fun_config{};
    if (!race.options.fun_session && !race.options.extra_front_participants.empty())
        throw std::invalid_argument("extra front participants require a Fun session");
    if (race.options.fun_vehicle_collisions) {
        if (!race.options.fun_session || !race.options.fun_equipment)
            throw std::invalid_argument("vehicle collisions require a Fun session with equipment");
        if (!race.options.fun_local_collision || !race.options.fun_local_collision->valid())
            throw std::invalid_argument(
                "vehicle collisions need valid collision inputs for the owner");
        for (const auto &spec : race.options.extra_front_participants) {
            if (!spec.collision || !spec.collision->valid())
                throw std::invalid_argument(
                    "vehicle collisions need valid collision inputs for every hosted car");
        }
    }
    if (race.options.fun_session) {
        fun_config = *race.options.fun_session;
        fun_config.participants +=
            qa_stationary_count + race.options.extra_front_participants.size();
        simulation::validate_extra_front_layout(race.options.extra_front_participants,
                                                qa_stationary_count, fun_config.participants);
        session.emplace(fun_config);
        race.smoke_pool.reserve_participant_emitters(fun_config.participants);
        std::cout << "fun_session=mode=" << static_cast<unsigned>(fun_config.mode) << " limit_kind="
                  << (fun_config.limit_kind == simulation::FunLimitKind::minutes ? "minutes"
                                                                                 : "score")
                  << " limit=" << fun_config.limit << " participants=" << fun_config.participants
                  << std::endl;
    }
    if (session) lifecycle.emplace(race.context.initial_state, race.context.collision_world);
    if (session) combat.emplace(fun_config.participants);
    flag_object_clock_lease.world = race.options.fun_world ? &*race.options.fun_world : nullptr;
    if (flag_object_clock_lease.world)
        flag_object_clock_lease.world->use_shared_object_clock(&object_clock);
    if (session && !gameplay_rng.seeded()) {
        // The original seeds from GetTickCount/timeGetTime; steady_clock is a
        // stand-in (see DEVIATIONS). A QA-only override replays a recorded seed.
        const auto now = std::chrono::steady_clock::now().time_since_epoch();
        auto seed = static_cast<std::uint32_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
        if (const char *override_seed = std::getenv("MCR_QA_FUN_RNG_SEED"))
            seed = static_cast<std::uint32_t>(std::strtoul(override_seed, nullptr, 0));
        gameplay_rng.seed_once(seed);
    }
    // Attached regardless of fun_equipment so flag placement always draws from the shared stream.
    if (race.options.fun_world) race.options.fun_world->use_shared_rng(gameplay_rng.state());
    if (session && race.options.fun_equipment) {
        front.emplace(race.context.collision_world);
        front->reset(race.options.fun_front_weapon_ids, kLocalParticipant);
    }
    prepare_hosted_players();
    prepare_stationary_players();
    if (session && race.options.fun_equipment)
        rear_mines.emplace(race.context.collision_world.world_half_extent(),
                           &race.cosmetic_rng.state(), &object_clock);
    // QA-only counterpart of the prepared original Nitro loadout: the first
    // car normally cannot mount Nitro, but is needed for a like-for-like trace.
    qa_prepared_nitro = session && std::getenv("MCR_QA_FUN_NITRO_PREPARED");
    if (session && race.options.fun_equipment) {
        refill.emplace(race.context.collision_world, &object_clock);
        reset_fun_refill();
    }
    if (session && std::getenv("MCR_QA_FUN_TELEMETRY"))
        std::cout << "fun_qa_vehicle_setup motor=" << race.context.parameters.engine_upgrade_level
                  << " tires=" << race.context.parameters.tire_upgrade_level
                  << " armor=" << race.context.parameters.armor_upgrade_level
                  << " base=" << race.context.parameters.base_accel
                  << " power=" << race.context.parameters.top_speed
                  << " max_health=" << race.context.parameters.max_health << std::endl;
}

void FunRace::prepare_hosted_players() {
    if (!race.options.extra_front_participants.empty() && !front)
        throw std::invalid_argument("extra front participants require Fun equipment");
    if (front && !race.options.extra_front_participants.empty())
        extra_front.emplace(race.context.collision_world, race.options.extra_front_participants);
    if (race.options.local_fire_participant) {
        if (!extra_front)
            throw std::invalid_argument("local fire participant requires a hosted live-fire spec");
        for (std::size_t i = 0; i < race.options.extra_front_participants.size(); ++i) {
            if (race.options.extra_front_participants[i].id ==
                race.options.local_fire_participant->participant_id)
                local_fire_index = i;
        }
        if (!local_fire_index || !extra_front->is_live_fire(*local_fire_index))
            throw std::invalid_argument("local fire participant must name a live-fire hosted spec");
        for (const auto code : race.options.local_fire_participant->fire_scancodes) {
            if (code == 0U) continue;
            const bool taken = code == race.options.fun_rear_scancode ||
                               code == race.options.fun_extra_scancode ||
                               std::find(race.options.fun_front_scancodes.begin(),
                                         race.options.fun_front_scancodes.end(),
                                         code) != race.options.fun_front_scancodes.end();
            if (taken)
                throw std::invalid_argument(
                    "local fire participant keys must not repeat the owner's keys");
        }
    }
}

// QA/TEST-ONLY controlled extra participants. They are fixed by default;
// an explicit QA option runs their production vehicle physics. They share
// combat attribution, destruction, respawn, score and limit handling.
void FunRace::prepare_stationary_players() {
    if (qa_stationary_count > 0U) {
        if (!front) {
            throw std::invalid_argument("MCR_QA_FUN_CONTROLLED_PARTICIPANT requires Fun equipment");
        }
        double qa_distance = 2.0;
        if (const char *text = std::getenv("MCR_QA_FUN_TARGET_DISTANCE"); text && *text) {
            char *end = nullptr;
            qa_distance = std::strtod(text, &end);
            if (end == text || *end != '\0' || !std::isfinite(qa_distance) || qa_distance < 0.5 ||
                qa_distance > 10.0)
                throw std::invalid_argument("MCR_QA_FUN_TARGET_DISTANCE must be 0.5..10");
        }
        if (std::getenv("MCR_QA_FUN_TARGET_DROP") && !std::getenv("MCR_QA_FUN_TARGET_PHYSICS"))
            throw std::invalid_argument(
                "MCR_QA_FUN_TARGET_DROP requires MCR_QA_FUN_TARGET_PHYSICS");
        qa_participants.emplace(race.context.collision_world, race.context.initial_state,
                                race.context.parameters, qa_stationary_count, qa_distance,
                                std::getenv("MCR_QA_FUN_TARGET_PHYSICS") != nullptr);
        std::cout << "fun_qa_fixture=controlled_participants count=" << qa_stationary_count
                  << " original=0" << std::endl;
    }
}

// FUN_00422e00 checks the placement against every participant, including
// inactive ones; keep the same participant set for initial and later items.
std::vector<formats::AsphaltDuellCoursePoint> FunRace::refill_car_positions() const {
    std::vector<formats::AsphaltDuellCoursePoint> positions;
    const auto add = [&](const simulation::OriginalVehicleState &car) {
        positions.push_back({static_cast<float>(car.pos_x), static_cast<float>(car.pos_y),
                             static_cast<float>(car.pos_z)});
    };
    add(race.state);
    if (qa_participants)
        for (std::size_t i = 0; i < qa_participants->size(); ++i) add(qa_participants->car(i));
    if (extra_front)
        for (std::size_t i = 0; i < extra_front->size(); ++i) add(extra_front->car(i));
    return positions;
}

void FunRace::reset_fun_refill() {
    if (!refill || !race.options.fun_equipment) return;
    // No reseed here: per-race setup and in-race restarts continue the
    // process-level stream (the seed is applied once, above).
    equipment = *race.options.fun_equipment;
    if (qa_prepared_nitro) {
        equipment->extra_capacity = 3U;
        equipment->extra_remaining = 3U;
    }
    if (qa_rounds > 0U) {
        equipment->front[0].remaining = std::max(equipment->front[0].remaining, qa_rounds);
    }
    if (std::getenv("MCR_QA_FUN_TELEMETRY") != nullptr)
        std::cout << "fun_qa_equipment weapon0=" << race.options.fun_front_weapon_ids[0]
                  << " ammo=" << equipment->front[0].remaining
                  << " protection=" << static_cast<unsigned>(equipment->special_remaining)
                  << " extra=" << equipment->extra_remaining << std::endl;
    const auto positions = refill_car_positions();
    if (simulation::fun_initial_pickup_pass_runs(static_cast<bool>(race.options.time_trial))) {
        refill->initialize_original(positions, gameplay_rng.state(),
                                    race.options.fun_session->mode ==
                                        simulation::FunMode::keep_flag);
    } else {
        refill->reset();
    }
    // Static course objects are allocated after the initial pickup pass (FUN_0041fce0
    // 0x4200c4 -> 0x4200d9..0x42018a), in record order, through the shared pool. Each
    // creation draws once from the cosmetic stream (0x40f839).
    if (!course_objects.allocate(race.context.collision_world.hazards(), object_clock,
                                 race.cosmetic_rng.state())) {
        std::cerr << "fun_course_objects=refused (original setup fails at 0x4200cd)\n";
    }
    course_objects.apply(race.context.collision_world, object_clock);
    if (race.callbacks.on_fun_refill) race.callbacks.on_fun_refill(*refill, *equipment, {}, {});
}

void FunRace::reset_controls() {
    race.controls.front.fill(false);
    race.controls.local.fill(false);
    race.controls.rear = false;
    rear_sampler.reset();
    race.controls.extra = false;
    extra_sampler.reset();
    race.laser_impacts.clear();
    race.emp_impacts.clear();
    race.projectile_impacts.clear();
    local_render_anchor.reset();
    if (rear_mines) rear_mines->reset();
    if (front) front->reset(race.options.fun_front_weapon_ids, kLocalParticipant);
    if (extra_front)
        extra_front.emplace(race.context.collision_world, race.options.extra_front_participants);
}

void FunRace::restart() {
    session->reset();
    lifecycle->reset();
    combat->reset();
    if (qa_participants) qa_participants->reset();
    if (race.options.fun_world) race.options.fun_world->reset();
    reset_fun_refill();
    if (race.options.fun_world && race.callbacks.on_fun_world)
        race.callbacks.on_fun_world(*race.options.fun_world);
    if (race.callbacks.on_fun_session) race.callbacks.on_fun_session(*session);
}

std::span<const simulation::FunFlagVehicle> FunRace::flag_vehicles() {
    std::size_t count = 0U;
    flag_buffer[count++] = simulation::FunFlagVehicle{&race.state, &race.context.parameters,
                                                      race.options.fun_probe_half_extent};
    if (qa_participants) {
        for (std::size_t i = 0; i < qa_participants->size(); ++i) {
            flag_buffer[count++] =
                simulation::FunFlagVehicle{&qa_participants->car(i), &qa_participants->params(i),
                                           race.options.fun_probe_half_extent};
        }
    }
    return std::span<const simulation::FunFlagVehicle>(flag_buffer.data(), count);
}

} // namespace mcr::app::drive
