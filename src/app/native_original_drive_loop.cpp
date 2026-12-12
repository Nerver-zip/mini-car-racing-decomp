#include "mcr/app/native_original_drive_loop.hpp"
#include "mcr/audio/combat_cues.hpp"
#include "mcr/simulation/fun_destruction_effects.hpp"
#include "mcr/simulation/fun_vehicle_lifecycle.hpp"
#include "mcr/simulation/fun_combat_attribution.hpp"
#include "mcr/simulation/fun_extra.hpp"
#include "mcr/simulation/fun_low_health_latch.hpp"
#include "mcr/simulation/fun_course_objects.hpp"
#include "mcr/simulation/fun_qa_stationary_participants.hpp"

#include "mcr/simulation/vehicle_simulation.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <sstream>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace mcr::app {
namespace {

enum Key : std::size_t { w, up, s, down, a, left, d, right, key_count };

// The local human is participant 0 in every Fun structure: projectile owner,
// rear deployer, attribution source, lifecycle and refill. Fixtures use 1..7.
constexpr std::uint8_t kLocalParticipant = 0U;

[[nodiscard]] bool set_key(std::array<bool, key_count>& keys,
                           SDL_Keycode code, bool value) noexcept {
    std::optional<Key> key;
    switch (code) {
    case SDLK_W: key = w; break;
    case SDLK_UP: key = up; break;
    case SDLK_S: key = s; break;
    case SDLK_DOWN: key = down; break;
    case SDLK_A: key = a; break;
    case SDLK_LEFT: key = left; break;
    case SDLK_D: key = d; break;
    case SDLK_RIGHT: key = right; break;
    default: return false;
    }
    const auto index = static_cast<std::size_t>(*key);
    const bool changed = keys[index] != value;
    keys[index] = value;
    return changed;
}

// With configured scancodes (up, down, left, right) only those keys drive.
[[nodiscard]] bool set_bound_key(
    std::array<bool, key_count>& keys,
    const std::array<std::uint16_t, 4U>& bound, SDL_Scancode code,
    bool value) noexcept {
    constexpr std::array<Key, 4U> slots{up, down, left, right};
    for (std::size_t i = 0U; i < bound.size(); ++i) {
        if (bound[i] != static_cast<std::uint16_t>(code)) continue;
        const auto index = static_cast<std::size_t>(slots[i]);
        const bool changed = keys[index] != value;
        keys[index] = value;
        return changed;
    }
    return false;
}

[[nodiscard]] simulation::OriginalVehicleInput make_input(
    const std::array<bool, key_count>& keys) noexcept {
    return map_drive_keys_to_original_input(
        keys[a] || keys[left], keys[d] || keys[right],
        keys[w] || keys[up], keys[s] || keys[down]);
}

[[nodiscard]] bool same_input(simulation::OriginalVehicleInput a,
                              simulation::OriginalVehicleInput b) noexcept {
    return a.steering == b.steering && a.throttle == b.throttle &&
           a.buttons == b.buttons;
}

// QA-only tick-indexed input for live Time Trial sessions. Each line of the
// file named by MCR_QA_INPUT_SCRIPT is "start_tick end_tick mask", with the
// QA shim's key bits (1 up, 2 down, 4 left, 8 right; 0x40/0x80/0x100 front slots).
struct ScriptedInputSpan {
    std::uint64_t start{};
    std::uint64_t end{};
    unsigned mask{};
};

[[nodiscard]] std::vector<ScriptedInputSpan> load_qa_input_script() {
    std::vector<ScriptedInputSpan> spans;
    const char* path = std::getenv("MCR_QA_INPUT_SCRIPT");
    if (path == nullptr || *path == '\0') return spans;
    std::ifstream file(path);
    if (!file) throw std::runtime_error("could not open QA input script");
    ScriptedInputSpan span;
    while (file >> span.start >> span.end >> span.mask) spans.push_back(span);
    if (!file.eof() || spans.empty()) {
        throw std::runtime_error("QA input script is malformed");
    }
    return spans;
}

// QA/TEST-ONLY, NOT ORIGINAL: MCR_QA_FUN_CONTROLLED_PARTICIPANT=<0..7> adds
// that many stationary extra participants to a Fun session. Unset or 0 keeps
// the normal solo session. See fun_qa_stationary_participants.hpp.
[[nodiscard]] std::size_t qa_stationary_participant_count() {
    return simulation::parse_qa_stationary_count(
        std::getenv("MCR_QA_FUN_CONTROLLED_PARTICIPANT"));
}

// QA/TEST-ONLY, NOT ORIGINAL: MCR_QA_FUN_CONTROLLED_ROUNDS=<0..99> sets the
// owner's first front slot to that many rounds at each Fun setup, only when
// controlled participants are present. One Laser pull deals 40 damage, so a
// kill needs two pulls and the purchased single round is not enough.
[[nodiscard]] std::uint32_t qa_controlled_rounds(std::size_t qa_stationary_count) {
    return simulation::parse_qa_controlled_rounds(
        std::getenv("MCR_QA_FUN_CONTROLLED_ROUNDS"), qa_stationary_count);
}

// QA only: teleport tick of the objective fixture (default 369, after green).
[[nodiscard]] std::uint64_t qa_objective_tick() {
    const char* text = std::getenv("MCR_QA_FUN_OBJECTIVE_TICK");
    if (text == nullptr || *text == '\0') return 369U;
    char* end = nullptr;
    const auto value = std::strtoull(text, &end, 10);
    if (end == text || *end != '\0') {
        throw std::invalid_argument("MCR_QA_FUN_OBJECTIVE_TICK must be an unsigned integer");
    }
    return value;
}

// Restores stream flags and precision on scope exit. The QA traces use
// std::setprecision(17); without this guard that format sticks to std::cout.
class StreamFormatGuard {
public:
    explicit StreamFormatGuard(std::ostream& stream)
        : stream_(stream), flags_(stream.flags()), precision_(stream.precision()) {}
    ~StreamFormatGuard() {
        stream_.flags(flags_);
        stream_.precision(precision_);
    }
    StreamFormatGuard(const StreamFormatGuard&) = delete;
    StreamFormatGuard& operator=(const StreamFormatGuard&) = delete;

private:
    std::ostream& stream_;
    std::ios_base::fmtflags flags_;
    std::streamsize precision_;
};

// QA only: "race:tick,race:tick"; races count from 1, ticks from the race load.
[[nodiscard]] std::vector<std::array<std::uint64_t, 2U>> load_qa_race_ticks(
    const char* variable) {
    std::vector<std::array<std::uint64_t, 2U>> ticks;
    const char* text = std::getenv(variable);
    if (text == nullptr || *text == '\0') return ticks;
    std::istringstream stream(text);
    std::array<std::uint64_t, 2U> entry{};
    char separator{};
    while (stream >> entry[0] >> separator >> entry[1] && separator == ':') {
        ticks.push_back(entry);
        if (!(stream >> separator)) return ticks;
        if (separator != ',') break;
    }
    throw std::runtime_error("QA race capture ticks are malformed");
}

[[nodiscard]] unsigned scripted_mask(
    const std::vector<ScriptedInputSpan>& spans, std::uint64_t tick) noexcept {
    unsigned mask = 0U;
    for (const auto& span : spans) {
        if (tick >= span.start && tick < span.end) mask |= span.mask;
    }
    return mask;
}

[[nodiscard]] simulation::OriginalVehicleInput scripted_input(
    const std::vector<ScriptedInputSpan>& spans, std::uint64_t tick) noexcept {
    const unsigned mask = scripted_mask(spans, tick);
    return map_drive_keys_to_original_input(
        (mask & 4U) != 0U, (mask & 8U) != 0U, (mask & 1U) != 0U,
        (mask & 2U) != 0U);
}

void write_replay(const std::filesystem::path& path,
                  const simulation::OriginalVehicleReplay& replay) {
    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path());
    }
    const auto encoded = simulation::serialize_original_vehicle_replay(replay);
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) throw std::runtime_error("could not create original replay: " + path.string());
    file.write(encoded.data(), static_cast<std::streamsize>(encoded.size()));
    if (!file) throw std::runtime_error("could not write original replay: " + path.string());
}

[[nodiscard]] simulation::OriginalVehicleReplayCheckpoint make_checkpoint(
    const simulation::OriginalVehicleState& state,
    const simulation::SkidMarkPool& skidmarks) noexcept {
    return {state.tick,
            simulation::original_vehicle_state_digest(state),
            simulation::original_vehicle_skidmark_digest(skidmarks)};
}

void write_telemetry(std::ostream& out,
                     const simulation::OriginalVehicleState& state,
                     const simulation::SkidMarkPool& skidmarks,
                     simulation::OriginalVehicleInput input,
                     const simulation::TimeTrialSession* session) {
    out << state.tick << ',' << input.steering << ',' << input.throttle << ','
        << state.pos_x << ',' << state.pos_y << ',' << state.pos_z << ','
        << state.vel_x << ',' << state.vel_y << ',' << state.vel_z << ','
        << state.yaw << ',' << state.pitch << ',' << state.roll << ','
        << (state.speed_negative ? -state.speed : state.speed)  // original +0x730 is signed on the full-grip branch
        << ',' << static_cast<unsigned>(state.grip_state) << ','
        << static_cast<unsigned>(state.contact_state) << ','
        << state.face_id << ',' << state.surface_index << ','
        << (state.barrier_collided_this_tick ? 1 : 0) << ','
        << skidmarks.segments().size() << ','
        << state.current_health << ',' << state.max_health << ','
        << state.current_layer << ',' << (state.car_active ? 1 : 0) << ','
        << state.respawn_timer << ',' << state.booster_timer << ','
        << static_cast<unsigned>(state.oil_spin_active) << ','
        << state.push_ticks;
    if (session != nullptr) {
        const auto& d = session->driver();
        out << ',' << session->countdown_stage() << ',' << session->countdown_timer()
            << ',' << d.laps_started << ',' << d.checkpoint_progress << ','
            << d.lap_ticks << ',' << d.total_ticks << ',' << d.destroyed_count
            << ',' << d.last_hud_event;
    }
    out << '\n';
    if (!out) throw std::runtime_error("failed writing original drive telemetry");
}

} // namespace

simulation::OriginalVehicleInput map_drive_keys_to_original_input(
    bool turn_left,
    bool turn_right,
    bool accelerate,
    bool brake_or_reverse) noexcept {
    return simulation::original_input_from_drive_keys(
        turn_left, turn_right, accelerate, brake_or_reverse);
}

NativeOriginalDriveLoopExit run_native_original_drive_loop(
    SDL_Window* window,
    OriginalVehicleDriveContext context,
    NativeOriginalDriveLoopCallbacks callbacks,
    NativeOriginalDriveLoopOptions options) {
    if (window == nullptr || !callbacks.update_scene || !callbacks.render) {
        throw std::invalid_argument(
            "original drive loop requires a window and scene/render callbacks");
    }
    if (!options.versus_grid.empty() && (!options.versus_objects_rng || options.time_trial || options.playback_replay ||
                                         options.record_trace_path || options.fun_session))
        throw std::invalid_argument("Versus requires an independent race session");
    if (options.time_trial && options.record_trace_path) {
        throw std::invalid_argument(
            "the Time Trial session cannot be combined with replay recording");
    }
    if (options.record_trace_path && options.playback_replay) {
        throw std::invalid_argument("recording and playing an original replay cannot be combined");
    }
    if (options.playback_live_clock && !options.playback_replay) {
        throw std::invalid_argument("live original replay requires a replay trace");
    }

    // The garage Ram-Booster flag is set on context.initial_state by the caller
    // (fun_apply_ram_booster). Nothing in the solo loop calls the car-to-car
    // routine, so the flag stays inert here. Future multiplayer/AI would step
    // resolve_vehicle_collision for each unordered pair (j < i) after vehicle physics.
    simulation::OriginalVehicleState state = context.initial_state;
    simulation::OriginalVehicleState hud_shadow_state = context.initial_state;
    bool hud_shadow_initialized = false;
    bool hud_shadow_authoritative = false;
    simulation::SkidMarkPool skidmarks;
    simulation::OriginalSmokePool smoke_pool;
    // Replays start at green; only the shared gate's phase depends on this.
    if (options.playback_replay) {
        smoke_pool.step_lifetimes(simulation::kOriginalSmokeStepsBeforeGreen);
    }
    if (options.fun_session && (options.time_trial || options.playback_replay ||
                                options.record_trace_path)) {
        throw std::invalid_argument("Fun session cannot use Time Trial or replay");
    }
    const std::size_t qa_stationary_count =
        options.fun_session ? qa_stationary_participant_count() : 0U;
    const std::uint32_t qa_rounds = qa_controlled_rounds(qa_stationary_count);
    const std::uint64_t qa_objective_teleport_tick =
        options.fun_session ? qa_objective_tick() : 369U;
    std::optional<simulation::FunModeSession> fun_session;
    simulation::FunModeSessionConfig fun_config{};
    if (!options.fun_session && !options.extra_front_participants.empty())
        throw std::invalid_argument("extra front participants require a Fun session");
    if (options.fun_vehicle_collisions) {
        if (!options.fun_session || !options.fun_equipment)
            throw std::invalid_argument("vehicle collisions require a Fun session with equipment");
        if (!options.fun_local_collision || !options.fun_local_collision->valid())
            throw std::invalid_argument("vehicle collisions need valid collision inputs for the owner");
        for (const auto& spec : options.extra_front_participants) {
            if (!spec.collision || !spec.collision->valid())
                throw std::invalid_argument(
                    "vehicle collisions need valid collision inputs for every hosted car");
        }
    }
    if (options.fun_session) {
        fun_config = *options.fun_session;
        fun_config.participants += qa_stationary_count + options.extra_front_participants.size();
        simulation::validate_extra_front_layout(options.extra_front_participants,
                                                qa_stationary_count, fun_config.participants);
        fun_session.emplace(fun_config);
        smoke_pool.reserve_participant_emitters(fun_config.participants);
        std::cout << "fun_session=mode=" << static_cast<unsigned>(fun_config.mode)
                  << " limit_kind=" << (fun_config.limit_kind == simulation::FunLimitKind::minutes ? "minutes" : "score")
                  << " limit=" << fun_config.limit
                  << " participants=" << fun_config.participants << std::endl;
    }
    std::optional<simulation::FunVehicleLifecycle> fun_lifecycle;
    if (fun_session) fun_lifecycle.emplace(context.initial_state, context.collision_world);
    std::optional<simulation::FunCombatAttribution> fun_combat;
    if (fun_session) fun_combat.emplace(fun_config.participants);
    simulation::FunObjectClock fun_object_clock;
    // Static course objects share the pool with pickups, rear items and the flag.
    simulation::FunCourseObjectRegistry fun_course_objects;
    struct FlagObjectClockLease {
        simulation::FunFlagWorld* world{};
        ~FlagObjectClockLease() { if (world) world->use_shared_object_clock(nullptr); }
    } flag_object_clock_lease{options.fun_world ? &*options.fun_world : nullptr};
    if (flag_object_clock_lease.world)
        flag_object_clock_lease.world->use_shared_object_clock(&fun_object_clock);
    std::optional<simulation::FunRefillWorld> fun_refill;
    std::optional<simulation::FunRefillState> fun_equipment;
    // Original +0xa14 low-health latch of the local car. State only: the
    // presentation countdown and its cosmetic draws are modelled; the particle
    // ring is not rendered. Armor Up clears the latch.
    std::optional<simulation::FunLowHealthLatch> fun_low_health;
    // Process-level stream from the caller (or loop-local for standalone runs).
    // Only the first Fun launch seeds it; setup, restarts and mode switches
    // continue the same state, as the original's coordinator does.
    simulation::FunGameplayRng local_fun_rng;
    simulation::FunGameplayRng& fun_rng = options.fun_rng ? *options.fun_rng : local_fun_rng;
    simulation::FunCosmeticRng local_cosmetic_rng;
    simulation::FunCosmeticRng& cosmetic_rng = options.fun_cosmetic_rng
        ? *options.fun_cosmetic_rng : local_cosmetic_rng;
    if (fun_session && !fun_rng.seeded()) {
        // The original seeds from GetTickCount/timeGetTime; steady_clock is a
        // stand-in (see DEVIATIONS). A QA-only override replays a recorded seed.
        const auto now = std::chrono::steady_clock::now().time_since_epoch();
        auto seed = static_cast<std::uint32_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
        if (const char* override_seed = std::getenv("MCR_QA_FUN_RNG_SEED"))
            seed = static_cast<std::uint32_t>(std::strtoul(override_seed, nullptr, 0));
        fun_rng.seed_once(seed);
    }
    // Attached regardless of fun_equipment so flag placement always draws from the shared stream.
    if (options.fun_world) options.fun_world->use_shared_rng(fun_rng.state());
    // Front-weapon state of the local car (world, trigger edges), shared with CombatScenario.
    simulation::FunLaserImpactEffects laser_impacts;
    simulation::FunEmpImpactEffects emp_impacts;
    simulation::FunProjectileImpactEffects projectile_impacts;
    // Render anchor of the local car at the end of the previous tick (run_fun_destroyed_pass).
    std::optional<std::array<double, 3U>> local_render_anchor;
    std::optional<simulation::FunParticipantFrontCombat> fun_front;
    if (fun_session && options.fun_equipment) {
        fun_front.emplace(context.collision_world);
        fun_front->reset(options.fun_front_weapon_ids, kLocalParticipant);
    }
    // Extra participants hosted for future multiplayer or AI (MCR-13). Created only
    // when the caller lists specs; their worlds target hosted cars, not the local car.
    std::optional<simulation::FunExtraFrontHost> extra_front;
    std::vector<simulation::FunVehicleUpdate> fun_vehicle_updates;
    if (!options.extra_front_participants.empty() && !fun_front)
        throw std::invalid_argument("extra front participants require Fun equipment");
    if (fun_front && !options.extra_front_participants.empty())
        extra_front.emplace(context.collision_world, options.extra_front_participants);
    // Opt-in local keyboard participant (MCR-13): the hosted spec with the same id must
    // be live-fire. Nothing is read from the keyboard unless the caller sets it.
    std::optional<std::size_t> local_fire_index;
    if (options.local_fire_participant) {
        if (!extra_front)
            throw std::invalid_argument("local fire participant requires a hosted live-fire spec");
        for (std::size_t i = 0; i < options.extra_front_participants.size(); ++i) {
            if (options.extra_front_participants[i].id == options.local_fire_participant->participant_id)
                local_fire_index = i;
        }
        if (!local_fire_index || !extra_front->is_live_fire(*local_fire_index))
            throw std::invalid_argument("local fire participant must name a live-fire hosted spec");
        for (const auto code : options.local_fire_participant->fire_scancodes) {
            if (code == 0U) continue;
            const bool taken =
                code == options.fun_rear_scancode || code == options.fun_extra_scancode ||
                std::find(options.fun_front_scancodes.begin(), options.fun_front_scancodes.end(), code) !=
                    options.fun_front_scancodes.end();
            if (taken) throw std::invalid_argument("local fire participant keys must not repeat the owner's keys");
        }
    }
    // QA/TEST-ONLY controlled extra participants. They are fixed by default;
    // an explicit QA option runs their production vehicle physics. They share
    // combat attribution, destruction, respawn, score and limit handling.
    std::optional<simulation::FunQaStationaryParticipants> qa_participants;
    if (qa_stationary_count > 0U) {
        if (!fun_front) {
            throw std::invalid_argument(
                "MCR_QA_FUN_CONTROLLED_PARTICIPANT requires Fun equipment");
        }
        double qa_distance = 2.0;
        if (const char* text = std::getenv("MCR_QA_FUN_TARGET_DISTANCE"); text && *text) {
            char* end = nullptr;
            qa_distance = std::strtod(text, &end);
            if (end == text || *end != '\0' || !std::isfinite(qa_distance) ||
                qa_distance < 0.5 || qa_distance > 10.0)
                throw std::invalid_argument("MCR_QA_FUN_TARGET_DISTANCE must be 0.5..10");
        }
        if (std::getenv("MCR_QA_FUN_TARGET_DROP") && !std::getenv("MCR_QA_FUN_TARGET_PHYSICS"))
            throw std::invalid_argument("MCR_QA_FUN_TARGET_DROP requires MCR_QA_FUN_TARGET_PHYSICS");
        qa_participants.emplace(context.collision_world, context.initial_state,
                                context.parameters, qa_stationary_count, qa_distance,
                                std::getenv("MCR_QA_FUN_TARGET_PHYSICS") != nullptr);
        std::cout << "fun_qa_fixture=controlled_participants count="
                  << qa_stationary_count << " original=0" << std::endl;
    }
    std::array<bool, 3U> fun_fire_held{};
    // Front levels of the opt-in local keyboard participant (see local_fire_index).
    std::array<bool, 3U> local_fire_held{};
    std::optional<simulation::FunRearMineWorld> fun_rear_mines;
    if (fun_session && options.fun_equipment)
        fun_rear_mines.emplace(context.collision_world.world_half_extent(), &cosmetic_rng.state(), &fun_object_clock);
    bool fun_rear_held = false;
    simulation::FunRearActionSampler fun_rear_sampler;
    bool fun_extra_held = false;
    simulation::FunRearActionSampler fun_extra_sampler;
    // QA-only counterpart of the prepared original Nitro loadout: the first
    // car normally cannot mount Nitro, but is needed for a like-for-like trace.
    const bool qa_prepared_nitro = fun_session && std::getenv("MCR_QA_FUN_NITRO_PREPARED");
    // FUN_00422e00 checks the placement against every participant, including
    // inactive ones; keep the same participant set for initial and later items.
    const auto refill_car_positions = [&] {
        std::vector<formats::AsphaltDuellCoursePoint> positions;
        const auto add = [&](const simulation::OriginalVehicleState& car) {
            positions.push_back({static_cast<float>(car.pos_x), static_cast<float>(car.pos_y),
                                 static_cast<float>(car.pos_z)});
        };
        add(state);
        if (qa_participants)
            for (std::size_t i = 0; i < qa_participants->size(); ++i) add(qa_participants->car(i));
        if (extra_front)
            for (std::size_t i = 0; i < extra_front->size(); ++i) add(extra_front->car(i));
        return positions;
    };
    const auto reset_fun_refill = [&] {
        if (!fun_refill || !options.fun_equipment) return;
        // No reseed here: per-race setup and in-race restarts continue the
        // process-level stream (the seed is applied once, above).
        fun_equipment = *options.fun_equipment;
        if (qa_prepared_nitro) {
            fun_equipment->extra_capacity = 3U;
            fun_equipment->extra_remaining = 3U;
        }
        if (qa_rounds > 0U) {
            fun_equipment->front[0].remaining =
                std::max(fun_equipment->front[0].remaining, qa_rounds);
        }
        if (std::getenv("MCR_QA_FUN_TELEMETRY") != nullptr)
            std::cout << "fun_qa_equipment weapon0=" << options.fun_front_weapon_ids[0]
                      << " ammo=" << fun_equipment->front[0].remaining
                      << " protection=" << static_cast<unsigned>(fun_equipment->special_remaining)
                      << " extra=" << fun_equipment->extra_remaining
                      << std::endl;
        const auto positions = refill_car_positions();
        if (simulation::fun_initial_pickup_pass_runs(static_cast<bool>(options.time_trial))) {
            fun_refill->initialize_original(positions, fun_rng.state(),
                                            options.fun_session->mode == simulation::FunMode::keep_flag);
        } else {
            fun_refill->reset();
        }
        // Static course objects are allocated after the initial pickup pass (FUN_0041fce0
        // 0x4200c4 -> 0x4200d9..0x42018a), in record order, through the shared pool. Each
        // creation draws once from the cosmetic stream (0x40f839).
        if (!fun_course_objects.allocate(context.collision_world.hazards(), fun_object_clock,
                                         cosmetic_rng.state())) {
            std::cerr << "fun_course_objects=refused (original setup fails at 0x4200cd)\n";
        }
        fun_course_objects.apply(context.collision_world, fun_object_clock);
        if (callbacks.on_fun_refill) callbacks.on_fun_refill(*fun_refill, *fun_equipment, {}, {});
    };
    if (fun_session && options.fun_equipment) {
        fun_refill.emplace(context.collision_world, &fun_object_clock);
        fun_low_health.emplace();
        reset_fun_refill();
    }
    if (fun_session && std::getenv("MCR_QA_FUN_TELEMETRY"))
        std::cout << "fun_qa_vehicle_setup motor=" << context.parameters.engine_upgrade_level
                  << " tires=" << context.parameters.tire_upgrade_level
                  << " armor=" << context.parameters.armor_upgrade_level
                  << " base=" << context.parameters.base_accel
                  << " power=" << context.parameters.top_speed
                  << " max_health=" << context.parameters.max_health << std::endl;
    std::optional<simulation::TimeTrialSession> session;
    if (options.time_trial) session.emplace(*options.time_trial);
    std::optional<simulation::RaceDrivers> versus;
    std::array<simulation::RaceRequest, 8> race_inputs{};
    const bool log_versus = std::getenv("MCR_QA_VERSUS_LOG") != nullptr;
    const auto publish_versus = [&] {
        state = versus->car(0);
        if (log_versus && (versus->tick() % 120 == 0 || versus->results().race_finished())) {
            for (std::size_t i = 0; i < versus->size(); ++i) {
                const auto& route = versus->session(i).driver();
                std::cout << "versus_state tick=" << versus->tick() << " id=" << i
                          << " x=" << versus->car(i).pos_x << " y=" << versus->car(i).pos_y
                          << " segment=" << route.last_segment << " laps=" << route.laps_started
                          << " lock=" << route.finish_lock << " hp=" << versus->car(i).current_health
                          << " active=" << versus->car(i).car_active << " rank=" << versus->rank(i);
                if (options.versus_grid[i].controller) {
                    const auto& cpu = versus->decision(i);
                    std::cout << " target=" << cpu.nearest << " next=" << cpu.path[0]
                              << " steering=" << cpu.command.steering << " throttle=" << cpu.command.throttle
                              << " buttons=" << cpu.command.buttons;
                }
                std::cout << std::endl;
            }
        }
        if (log_versus && versus->tick() >= 0 && versus->tick() <= 600 &&
            versus->tick() % 6 == 0 && std::getenv("MCR_QA_VERSUS_MOTION")) {
            for (std::size_t i = 0; i < versus->size(); ++i) {
                const auto& params = versus->parameters(i);
                const auto& car = versus->car(i);
                std::cout << "versus_motion tick=" << versus->tick() << " id=" << i
                          << " motor=" << params.engine_upgrade_level
                          << " tires=" << params.tire_upgrade_level
                          << " power=" << params.top_speed << " grip=" << params.base_accel
                          << " speed=" << std::hypot(car.vel_x, car.vel_y)
                          << " throttle=" << car.ctrl_throttle << " nitro=" << car.booster_timer
                          << " extra=" << +versus->inventory(i).extra_remaining
                          << " hp=" << car.current_health << '\n';
            }
        }
        if (callbacks.on_session) callbacks.on_session(versus->session(0));
        if (callbacks.on_versus) callbacks.on_versus(*versus);
        if (callbacks.on_fun_refill)
            callbacks.on_fun_refill(versus->pickups(), versus->inventory(0), versus->collected(), {});
        if (callbacks.on_fun_rear_mines)
            callbacks.on_fun_rear_mines(versus->rear_world(), versus->rear_update(), state);
        if (callbacks.on_fun_projectiles) callbacks.on_fun_projectiles(versus->projectiles().shots());
    };
    const auto start_versus = [&] {
        versus.emplace(context.collision_world, options.versus_grid, options.versus_navigation);
        versus->initialize_objects(*options.versus_objects_rng);
        race_inputs = {};
        (void)versus->step(std::span(race_inputs).first(versus->size())); // coordinator initialization
        publish_versus();
    };
    if (!options.versus_grid.empty()) start_versus();
    std::optional<simulation::OriginalVehicleReplayResult> expected_playback;
    if (options.playback_replay) {
        const simulation::OriginalVehicleReplayEnvironment environment{
            context.identity, context.initial_state, context.parameters,
            &context.collision_world};
        expected_playback = simulation::run_original_vehicle_replay(
            *options.playback_replay, environment);
        if (!*expected_playback) {
            throw std::invalid_argument(
                "original replay validation failed (error=" +
                std::to_string(static_cast<unsigned>(expected_playback->error)) +
                ", tick=" + std::to_string(expected_playback->failure_tick) + ")");
        }
    }

    simulation::OriginalVehicleReplay recording;
    recording.identity = context.identity;
    recording.parameters = context.parameters;
    recording.initial_state_digest =
        simulation::original_vehicle_state_digest(state);
    recording.fixed_step_seconds = simulation::kOriginalTimestepSeconds;

    std::ofstream telemetry;
    if (options.diagnostic_trace_path) {
        if (!options.diagnostic_trace_path->parent_path().empty()) {
            std::filesystem::create_directories(
                options.diagnostic_trace_path->parent_path());
        }
        telemetry.open(*options.diagnostic_trace_path,
                       std::ios::out | std::ios::trunc);
        if (!telemetry) {
            throw std::runtime_error("could not create original telemetry: " +
                                     options.diagnostic_trace_path->string());
        }
        telemetry << "tick,input_steering,input_throttle,pos_x,pos_y,pos_z,"
                     "vel_x,vel_y,vel_z,yaw,pitch,roll,speed,grip,contact,"
                     "face_id,surface_index,barrier_collision,skid_segments,"
                     "health,max_health,layer,car_active,respawn_timer,"
                     "booster_timer,oil_spin_active,push_ticks";
        if (session) {
            telemetry << ",countdown_stage,countdown_timer,laps_started,"
                         "checkpoint_progress,lap_ticks,total_ticks,"
                         "destroyed_count,hud_event";
        }
        telemetry << '\n';
    }

    simulation::FixedStepClock clock;
    std::array<bool, key_count> keys{};
    simulation::OriginalVehicleInput applied_input{};
    simulation::OriginalVehicleInput replay_input{};
    std::size_t transition_index{};
    std::size_t reset_index{};
    std::size_t checkpoint_index{};
    std::uint64_t processed_steps{};
    const auto qa_script = (options.time_trial || options.fun_session || versus) && !options.playback_replay
        ? load_qa_input_script() : std::vector<ScriptedInputSpan>{};
    std::uint64_t qa_script_tick{};
    std::uint64_t qa_race{1U};
    const auto qa_captures = qa_script.empty()
        ? std::vector<std::array<std::uint64_t, 2U>>{}
        : load_qa_race_ticks("MCR_QA_RACE_CAPTURE_TICKS");
    // QA only: presses Escape after drawing the given race tick, so that a
    // pause can be phase matched.
    const auto qa_pauses = qa_script.empty()
        ? std::vector<std::array<std::uint64_t, 2U>>{}
        : load_qa_race_ticks("MCR_QA_RACE_PAUSE_TICKS");
    bool qa_pause_due = false;
    // QA only: later race attempts than this get no scripted input.
    const char* qa_input_races_text = std::getenv("MCR_QA_INPUT_RACES");
    const std::uint64_t qa_input_races = qa_input_races_text != nullptr
        ? std::strtoull(qa_input_races_text, nullptr, 10) : 0U;
    bool qa_capture_due = false;
    std::uint64_t scene_updates{};
    std::uint64_t rendered_frames{};
    auto previous_frame = std::chrono::steady_clock::now();
    const auto start_time = previous_frame;
    bool running = true;
    bool scene_changed = true;
    auto drive_exit = NativeOriginalDriveLoopExit::window_closed;
    const bool context_changes_allowed =
        !options.record_trace_path && !options.playback_replay &&
        !options.diagnostic_trace_path && !versus;

    auto reset_at_current_tick = [&] {
        if (!options.playback_replay) return;
        const auto& resets = options.playback_replay->reset_events;
        while (reset_index < resets.size() &&
               resets[reset_index].tick == state.tick) {
            const auto session_tick = state.tick;
            state = context.initial_state;
            state.tick = session_tick;
            skidmarks.clear();
            smoke_pool.clear();
            replay_input = {};
            applied_input = {};
            if (callbacks.on_reset) callbacks.on_reset();
            ++reset_index;
            scene_changed = true;
        }
    };
    auto check_playback_checkpoint = [&] {
        if (!options.playback_replay) return;
        const auto& checkpoints = options.playback_replay->checkpoints;
        if (checkpoint_index < checkpoints.size() &&
            checkpoints[checkpoint_index].tick == state.tick) {
            const auto actual = make_checkpoint(state, skidmarks);
            if (actual.state_digest != checkpoints[checkpoint_index].state_digest ||
                actual.skidmark_digest != checkpoints[checkpoint_index].skidmark_digest) {
                throw std::runtime_error("original replay checkpoint mismatch at tick " +
                                         std::to_string(state.tick));
            }
            ++checkpoint_index;
        }
    };
    const auto reset_active_session = [&] {
        const auto session_tick = state.tick;
        state = context.initial_state;
        state.tick = session_tick;
        hud_shadow_state = context.initial_state;
        hud_shadow_state.tick = session_tick;
        hud_shadow_initialized = false;
        hud_shadow_authoritative = false;
        skidmarks.clear();
        smoke_pool.clear();
        replay_input = {};
        keys.fill(false);
        fun_fire_held.fill(false);
        local_fire_held.fill(false);
        fun_rear_held = false;
        fun_rear_sampler.reset();
        fun_extra_held = false;
        fun_extra_sampler.reset();
        laser_impacts.clear();
        emp_impacts.clear();
        projectile_impacts.clear();
        local_render_anchor.reset();
        if (fun_rear_mines) fun_rear_mines->reset();
        if (fun_front)
            fun_front->reset(options.fun_front_weapon_ids, kLocalParticipant);
        if (extra_front) {
            extra_front.reset();
            extra_front.emplace(context.collision_world, options.extra_front_participants);
        }
        applied_input = {};
        if (callbacks.on_reset) callbacks.on_reset();
        if (session) session.emplace(*options.time_trial);
        if (versus) start_versus();
        if (fun_session) {
            fun_session->reset();
            fun_lifecycle->reset();
            fun_combat->reset();
            if (qa_participants) qa_participants->reset();
            if (options.fun_world) options.fun_world->reset();
            reset_fun_refill();
            if (fun_low_health) fun_low_health->clear();
            if (options.fun_world && callbacks.on_fun_world) callbacks.on_fun_world(*options.fun_world);
            if (callbacks.on_fun_session) callbacks.on_fun_session(*fun_session);
        }
        qa_script_tick = 0U;
        ++qa_race;
        if (options.record_trace_path &&
            (recording.reset_events.empty() ||
             recording.reset_events.back().tick != session_tick)) {
            recording.reset_events.push_back({session_tick});
        }
        if (!recording.checkpoints.empty() &&
            recording.checkpoints.back().tick == session_tick) {
            recording.checkpoints.back() = make_checkpoint(state, skidmarks);
        }
        clock.reset();
        previous_frame = std::chrono::steady_clock::now();
        scene_changed = true;
    };

    reset_at_current_tick();
    check_playback_checkpoint();
    if (session && callbacks.on_session) callbacks.on_session(*session);
    if (fun_session && callbacks.on_fun_session) callbacks.on_fun_session(*fun_session);
    const bool qa_fun_telemetry = fun_session && std::getenv("MCR_QA_FUN_TELEMETRY") != nullptr;
    // Isolated QA only: reposition the car; world contact/crossing still
    // decides pickup and scoring. Never used by normal interactive play.
    const bool qa_fun_objective = fun_session && options.fun_world &&
        std::getenv("MCR_QA_FUN_OBJECTIVE_FIXTURE") != nullptr;
    const bool qa_fun_fatal_flag = qa_fun_objective &&
        std::getenv("MCR_QA_FUN_FATAL_FLAG_FIXTURE") != nullptr;
    // Flag world vehicles are indexed by participant ID: owner first, then the
    // QA stationary participants in ID order (owner is participant 0).
    std::array<simulation::FunFlagVehicle,
               1U + simulation::FunQaStationaryParticipants::maximum_count> flag_buffer{};
    const auto flag_vehicles = [&]() -> std::span<const simulation::FunFlagVehicle> {
        std::size_t count = 0U;
        flag_buffer[count++] = simulation::FunFlagVehicle{
            &state, &context.parameters, options.fun_probe_half_extent};
        if (qa_participants) {
            for (std::size_t i = 0; i < qa_participants->size(); ++i) {
                flag_buffer[count++] = simulation::FunFlagVehicle{
                    &qa_participants->car(i), &qa_participants->params(i),
                    options.fun_probe_half_extent};
            }
        }
        return std::span<const simulation::FunFlagVehicle>(flag_buffer.data(), count);
    };
    const auto log_fun_pose = [&] {
        if (qa_fun_telemetry)
            std::cout << "fun_qa_pose tick=" << fun_session->ticks()
                      << " x=" << state.pos_x << " y=" << state.pos_y
                      << " z=" << state.pos_z << " active=" << state.car_active
                      << " flag_carried=" << (fun_session->carrier().has_value() ? 1 : 0)
                      << " score=" << fun_session->score(0) << std::endl;
    };
    log_fun_pose();
    if (qa_participants && callbacks.on_fun_qa_target)
        callbacks.on_fun_qa_target(qa_participants->car(0), qa_participants->low_health(0));
    callbacks.update_scene(state, skidmarks, smoke_pool);
    ++scene_updates;
    if (options.playback_replay) {
        std::cout << "original_replay=mode="
                  << (options.playback_live_clock ? "live_clocked" : "trace_paced")
                  << " steps=" << options.playback_replay->step_count
                  << " start_tick=" << state.tick << '\n';
    } else {
        std::cout << "original_drive_controls=W/Up accelerate; S/Down brake/reverse; "
                     "A/Left steer left; D/Right steer right; R reset; Esc exit\n";
    }

    const bool bound_keys =
        options.drive_scancodes != std::array<std::uint16_t, 4U>{};
    const auto drive_key = [&](const SDL_KeyboardEvent& key, bool pressed) {
        return bound_keys ? set_bound_key(keys, options.drive_scancodes,
                                          key.scancode, pressed)
                          : set_key(keys, key.key, pressed);
    };
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_EVENT_QUIT:
                running = false;
                break;
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                keys.fill(false);
                fun_fire_held.fill(false);
                local_fire_held.fill(false);
                fun_rear_held = false;
                fun_extra_held = false;
                break;
            case SDL_EVENT_KEY_DOWN:
                if ((fun_session || versus) && !event.key.repeat && options.fun_extra_scancode != 0U &&
                    options.fun_extra_scancode == static_cast<std::uint16_t>(event.key.scancode))
                    fun_extra_held = true;
                if ((fun_rear_mines || versus) && !event.key.repeat && options.fun_rear_scancode != 0U &&
                    options.fun_rear_scancode == static_cast<std::uint16_t>(event.key.scancode)) {
                    fun_rear_held = true;
                }
                if ((fun_front || versus) && !event.key.repeat) {
                    for (std::size_t i = 0; i < fun_fire_held.size(); ++i) {
                        if (options.fun_front_scancodes[i] != 0U &&
                            options.fun_front_scancodes[i] == static_cast<std::uint16_t>(event.key.scancode)) {
                            fun_fire_held[i] = true;
                        }
                    }
                }
                if (local_fire_index) {
                    for (std::size_t i = 0; i < local_fire_held.size(); ++i) {
                        if (options.local_fire_participant->fire_scancodes[i] != 0U &&
                            options.local_fire_participant->fire_scancodes[i] ==
                                static_cast<std::uint16_t>(event.key.scancode))
                            local_fire_held[i] = true;
                    }
                }
                if (event.key.key == SDLK_ESCAPE) {
                    if (!callbacks.on_pause) {
                        running = false;
                    } else {
                        const auto choice = callbacks.on_pause();
                        switch (choice) {
                        case NativeDrivePauseChoice::resume:
                            keys.fill(false);
                            fun_fire_held.fill(false);
                            local_fire_held.fill(false);
                            fun_rear_held = false;
                            fun_extra_held = false;
                            applied_input = {};
                            clock.reset();
                            previous_frame = std::chrono::steady_clock::now();
                            scene_changed = true;
                            break;
                        case NativeDrivePauseChoice::restart:
                            reset_active_session();
                            break;
                        case NativeDrivePauseChoice::cancel_race:
                            drive_exit = NativeOriginalDriveLoopExit::race_cancelled;
                            running = false;
                            break;
                        case NativeDrivePauseChoice::window_closed:
                            running = false;
                            break;
                        }
                    }
                } else if (!options.playback_replay && event.key.key == SDLK_R &&
                           !event.key.repeat) {
                    reset_active_session();
                } else if (!options.playback_replay && !event.key.repeat &&
                           !drive_key(event.key, true) &&
                           callbacks.on_key_down) {
                    auto next_context = callbacks.on_key_down(
                        event.key.key, context_changes_allowed);
                    if (next_context && context_changes_allowed && !session) {
                        const auto session_tick = state.tick;
                        const bool ram_booster = context.initial_state.fun_ram_booster_source;
                        context = std::move(*next_context);
                        context.initial_state.tick = session_tick;
                        context.initial_state.fun_ram_booster_source = ram_booster;
                        state = context.initial_state;
                        skidmarks.clear();
                        smoke_pool.clear();
                        keys.fill(false);
                        applied_input = {};
                        if (callbacks.on_reset) callbacks.on_reset();
                        clock.reset();
                        previous_frame = std::chrono::steady_clock::now();
                        scene_changed = true;
                        std::cout << "original_drive_context=course="
                                  << context.identity.course_resource_id
                                  << " vehicle_resource="
                                  << context.identity.vehicle_resource_id
                                  << " model=" << context.identity.model_index
                                  << " variant=" << context.identity.variant
                                  << " tick=" << state.tick << '\n';
                    }
                }
                break;
            case SDL_EVENT_KEY_UP:
                if (options.fun_extra_scancode != 0U &&
                    options.fun_extra_scancode == static_cast<std::uint16_t>(event.key.scancode))
                    fun_extra_held = false;
                if (options.fun_rear_scancode != 0U &&
                    options.fun_rear_scancode == static_cast<std::uint16_t>(event.key.scancode))
                    fun_rear_held = false;
                for (std::size_t i = 0; i < fun_fire_held.size(); ++i) {
                    if (options.fun_front_scancodes[i] != 0U &&
                        options.fun_front_scancodes[i] == static_cast<std::uint16_t>(event.key.scancode))
                        fun_fire_held[i] = false;
                }
                if (local_fire_index) {
                    for (std::size_t i = 0; i < local_fire_held.size(); ++i) {
                        if (options.local_fire_participant->fire_scancodes[i] != 0U &&
                            options.local_fire_participant->fire_scancodes[i] ==
                                static_cast<std::uint16_t>(event.key.scancode))
                            local_fire_held[i] = false;
                    }
                }
                (void)drive_key(event.key, false);
                break;
            case SDL_EVENT_WINDOW_RESTORED:
            case SDL_EVENT_WINDOW_SHOWN:
            case SDL_EVENT_WINDOW_EXPOSED:
                scene_changed = true;
                break;
            default:
                break;
            }
        }
        if (!running) break;
        reset_at_current_tick();
        if (options.playback_replay &&
            processed_steps >= options.playback_replay->step_count) break;

        const auto frame_time = std::chrono::steady_clock::now();
        const auto elapsed_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
            frame_time - previous_frame).count();
        previous_frame = frame_time;
        auto step_count = clock.advance(elapsed_ns).steps;
        auto input_now = make_input(keys);
        if (std::getenv("MCR_DEBUG_AUTOTHROTTLE") != nullptr) {
            input_now.throttle = 1.0F;  // QA aid: headless full-throttle drive
        }
        if (options.playback_replay) {
            const auto remaining = options.playback_replay->step_count - processed_steps;
            if (options.playback_live_clock) {
                step_count = static_cast<std::uint32_t>(
                    std::min<std::uint64_t>(remaining, step_count));
            } else {
                const auto cap = options.playback_render_every_tick
                                     ? 1U
                                     : simulation::FixedStepClock::
                                           maximum_steps_per_frame;
                step_count = static_cast<std::uint32_t>(
                    std::min<std::uint64_t>(remaining, cap));
            }
        }

        if (!qa_script.empty() &&
            std::getenv("MCR_QA_INPUT_PACED") == nullptr) {
            // Run ahead of real time; results depend only on the tick index.
            // MCR_QA_INPUT_PACED keeps real time for audio recordings.
            step_count = simulation::FixedStepClock::maximum_steps_per_frame;
        }

        for (std::uint32_t step = 0; step < step_count; ++step) {
            simulation::OriginalVehicleInput input = input_now;
            if (!qa_script.empty()) {
                input = scripted_input(qa_script, qa_script_tick++);
                if (qa_input_races != 0U && qa_race > qa_input_races) input = {};
                qa_capture_due = std::find(qa_captures.begin(), qa_captures.end(),
                    std::array<std::uint64_t, 2U>{qa_race, qa_script_tick - 1U}) !=
                    qa_captures.end();
                qa_pause_due = std::find(qa_pauses.begin(), qa_pauses.end(),
                    std::array<std::uint64_t, 2U>{qa_race, qa_script_tick - 1U}) !=
                    qa_pauses.end();
            }
            if (options.playback_replay) {
                const auto& transitions = options.playback_replay->input_transitions;
                while (transition_index < transitions.size() &&
                       transitions[transition_index].tick == state.tick) {
                    replay_input = transitions[transition_index].input;
                    ++transition_index;
                }
                input = replay_input;
                if (options.playback_replay->finish_lock_tick &&
                    state.tick >= *options.playback_replay->finish_lock_tick) {
                    state.finish_lock = true;
                }
            } else if (options.record_trace_path &&
                       !same_input(input, applied_input)) {
                recording.input_transitions.push_back({state.tick, input});
                applied_input = input;
            }
            // QA-only counterpart of the prepared original r102 pose. Keep
            // this behind a scripted Fun run and leave projectile simulation
            // and rendering on their ordinary paths.
            if (fun_session && !qa_script.empty() && qa_script_tick == 400U &&
                (std::getenv("MCR_QA_FUN_QUANTUM_OCCLUSION") != nullptr ||
                 std::getenv("MCR_QA_FUN_LASER_OCCLUSION") != nullptr)) {
                state.pos_x = 5.482646;
                state.pos_y = -1.539214;
                state.pos_z = 0.04;
                state.yaw = 0.0;
                state.forward_x = 1.0;
                state.forward_y = 0.0;
                state.forward_z = 0.0;
                state.vel_x = state.vel_y = 0.0;
                std::cout << "fun_qa_fixture=weapon_occlusion_pose tick=399" << std::endl;
            }
            // QA-only counterpart of the prepared Original machine-gun pose
            // (MCR-13 pass V5, FUN_PREPARE_POSE at race tick 499 for the run
            // mcr13-v4-mg-line-c). Native tick 400 is Original tick 504, the first
            // machine-gun fire; the car is static until then, as in the Original.
            if (fun_session && !qa_script.empty() && qa_script_tick == 400U &&
                std::getenv("MCR_QA_FUN_MG_POSE") != nullptr) {
                state.pos_x = 5.482646;
                state.pos_y = -2.439214;
                state.pos_z = 0.0;
                state.yaw = 3.141593;
                state.forward_x = -1.0;
                state.forward_y = 0.0;
                state.forward_z = 0.0;
                state.vel_x = state.vel_y = 0.0;
                // The Original v4 target (participant 1) is already stationary at
                // (4.85264635, -2.43921354), yaw pi/2, at tick 400 (fun_duel_pose.bin of
                // mcr13-v4-mg-line-c). That is the EMP non-same-model prepared pose.
                if (qa_participants) qa_participants->prepare_emp_impact_pose(false);
                std::cout << "fun_qa_fixture=mg_pose tick=400" << std::endl;
            }
            // QA-only counterpart of the Original laser target's prepared height
            // (FUN_PREPARE_POSE z = 40000 um at race tick 499, run mcr13-r5-laser-original-a).
            // The Original target then falls under the vehicle physics to the ground at
            // tick 518 (fun_duel_pose.bin rows 499 to 518). With the drop applied here, the
            // sidecar of native tick N matches Original tick N + 104 for z, forward y and
            // the hit (max |dz| 3.1e-10 over native 394 to 420).
            if (qa_participants && fun_session && !qa_script.empty() && qa_script_tick == 396U &&
                std::getenv("MCR_QA_FUN_TARGET_DROP") != nullptr) {
                qa_participants->prepare_original_drop_height(0.04);
                std::cout << "fun_qa_fixture=target_drop tick=396" << std::endl;
            }
            // Prepared world-43 Missile ascent, matching the Original car at
            // its tick 503; projectile updates remain on the normal path.
            if (fun_session && !qa_script.empty() && qa_script_tick == 400U &&
                (std::getenv("MCR_QA_FUN_STEEP_MISSILE") != nullptr ||
                 std::getenv("MCR_QA_FUN_STEEP_PLASMA") != nullptr)) {
                state.pos_x = -3.37;
                state.pos_y = 3.2;
                state.pos_z = 0.0;
                state.yaw = 1.5707004532007447;
                state.forward_x = 9.587359400504985e-05;
                state.forward_y = 0.999999995404127;
                state.forward_z = 0.0;
                state.vel_x = state.vel_y = 0.0;
                // The prepared Original starts its projectile at gate 0;
                // align the opt-in fixture's smoke-pool phase before firing.
                smoke_pool.step_lifetimes(1);
                std::cout << "fun_qa_fixture=steep_missile_pose tick=399" << std::endl;
            }
            // QA-only prepared pose of the Original clustermine run
            // (mcr13-visual-cluster-orig, FUN_PREPARE_POSE at Original tick 499).
            // The native script index is 102 earlier (rear drop 402 versus
            // Original 504); the scripted keys follow the same offset.
            if (fun_session && !qa_script.empty() && qa_script_tick == 398U &&
                std::getenv("MCR_QA_FUN_CLUSTER_MATCH") != nullptr) {
                state.pos_x = 4.852646; state.pos_y = -1.2; state.pos_z = 0.0;
                state.yaw = 1.570796;
                state.forward_x = 0.0; state.forward_y = 1.0; state.forward_z = 0.0;
                state.vel_x = state.vel_y = 0.0;
                std::cout << "fun_qa_fixture=cluster_match_pose tick=397" << std::endl;
            }
            // QA-only r204 banked Plasma setup, seeded from Original tick 503.
            if (fun_session && !qa_script.empty() && qa_script_tick == 400U &&
                std::getenv("MCR_QA_FUN_BANK_PLASMA") != nullptr) {
                state.pos_x = 4.99992899306288; state.pos_y = 3.199889422070198;
                state.pos_z = state.ground_z = 0.255295991897583;
                state.prev_ground_z = state.ground_z;
                state.vel_x = -0.0030320391156623576; state.vel_y = -0.0047217444109940495;
                state.yaw = 0.9999637262335206; state.pitch = 0.0908764973282814;
                state.roll = -0.14097008109092712;
                state.forward_x = 0.5381031843986549; state.forward_y = 0.8379791970188377;
                state.forward_z = 0.09075146447133088;
                std::cout << "fun_qa_fixture=bank_plasma_pose tick=399" << std::endl;
            }
            // Counterpart of the prepared r135 Original Swarmer pose. Only
            // the car pose is prepared; firing and projectile state remain
            // on the ordinary simulation path.
            if (fun_session && !qa_script.empty() && qa_script_tick == 400U &&
                (std::getenv("MCR_QA_FUN_SWARMER_MATCH") != nullptr ||
                 std::getenv("MCR_QA_FUN_MISSILE_MATCH") != nullptr ||
                 std::getenv("MCR_QA_FUN_HOMING_MATCH") != nullptr ||
                 std::getenv("MCR_QA_FUN_EMP_MISSILE_MATCH") != nullptr)) {
                state.pos_x = 5.482646;
                state.pos_y = -2.439214;
                state.pos_z = 0.0;
                state.yaw = 3.141593;
                state.forward_x = -1.0;
                state.forward_y = 0.0;
                state.forward_z = 0.0;
                state.vel_x = state.vel_y = 0.0;
                if (qa_participants && std::getenv("MCR_QA_FUN_EMP_IMPACT") != nullptr) {
                    const bool same_model_capture = std::getenv("MCR_QA_FUN_EMP_SAME_MODEL") != nullptr;
                    if (same_model_capture) {
                        state.pos_y = -2.486243;
                        state.forward_y = -4.1020685703470686e-10;
                    }
                    qa_participants->prepare_emp_impact_pose(same_model_capture);
                }
                // r141 records gate 0 after Original tick 504; the native
                // fixture is 104 ticks earlier, so align this visual phase.
                smoke_pool.step_lifetimes(1);
                std::cout << "fun_qa_fixture=swarmer_match_pose tick=399" << std::endl;
            }
            if (qa_fun_objective && fun_session->ticks() == qa_objective_teleport_tick) {
                if (const auto flag = options.fun_world->ground_flag()) {
                    state.pos_x = flag->position.x; state.pos_y = flag->position.y;
                    state.pos_z = flag->position.z;
                    state.vel_x = state.vel_y = state.vel_z = state.speed = 0.0;
                    if (qa_fun_fatal_flag) {
                        state.current_health = -1;
                        fun_combat->observe_self_source(kLocalParticipant);
                        std::cout << "fun_qa_fixture=fatal_flag_contact" << std::endl;
                    }
                    options.fun_world->reset_probe_history();
                    std::cout << "fun_qa_fixture=flag_contact" << std::endl;
                }
            }
            if (qa_fun_objective && options.fun_capture_line && fun_session->carrier() &&
                fun_session->mode() == simulation::FunMode::capture_flag &&
                (fun_session->ticks() == 389U || fun_session->ticks() == 390U)) {
                const auto& line = *options.fun_capture_line;
                const double dx = line.end.x - line.start.x;
                const double dy = line.end.y - line.start.y;
                const double length = std::hypot(dx, dy);
                if (length > 0.0) {
                    const double sign = fun_session->ticks() == 389U ? -1.0 : 1.0;
                    state.pos_x = (line.start.x + line.end.x) * 0.5 - sign * dy / length;
                    state.pos_y = (line.start.y + line.end.y) * 0.5 + sign * dx / length;
                    state.vel_x = state.vel_y = state.vel_z = state.speed = 0.0;
                    if (fun_session->ticks() == 389U)
                        options.fun_world->reset_probe_history();
                    std::cout << "fun_qa_fixture=capture_crossing side=" << sign << std::endl;
                }
            }
            bool run_physics = true;
            if (session && options.playback_replay) {
                // HUD-only session during deterministic playback: mirror the
                // coordinator tick order (0x4201bc begin, physics, then the
                // destroyed/probe/countdown passes) on a copy of the replayed
                // car, without mutating the replayed physics state.
                (void)session->begin_tick();
            } else if (session) {
                if (session->begin_tick()) input = {};
                run_physics = session->pre_step(state, input);
                // Keep latched targets after finishing. The vehicle step
                // zeros applied controls after the latch (0x40850d..21).
            }
            // Pool evictions from the previous tick decide which static course objects still act.
            if (fun_session) fun_course_objects.apply(context.collision_world, fun_object_clock);
            if (fun_lifecycle) {
                const bool was_active = state.car_active;
                run_physics = fun_lifecycle->pre_step(state);
                if (!was_active && state.car_active) {
                    fun_combat->clear(kLocalParticipant);
                    if (fun_low_health) fun_low_health->clear();  // 0x40ab56
                }
            }
            if (qa_participants) {
                const auto respawned = qa_participants->pre_step(*fun_combat);
                if (respawned > 0U && qa_fun_telemetry)
                    std::cout << "fun_qa_participant_respawn tick=" << fun_session->ticks()
                              << " count=" << respawned << std::endl;
            }
            if (extra_front) extra_front->pre_step(*fun_combat);
            // NOTE: the sessionless replay path (record/playback) intentionally
            // does NOT mirror the coordinator destroyed pass (0x420512..0x420537
            // -> FUN_0040d380 clears +0x795): the destruction function and
            // respawn are deferred to dedicated tracing (MCR-10 scope is
            // pre-death behavior only). A replay whose driver dies therefore
            // keeps integrating past the death tick; the c4-bounce compare
            // accepts divergence after tick 2801 for this reason.
            // Fun motion runs with the hosted cars in the group update below.
            if (versus) {
                for (std::size_t j = 0; j < fun_fire_held.size(); ++j)
                    if (fun_fire_held[j]) input.buttons |= 1U << j;
                bool extra = fun_extra_held;
                if (!qa_script.empty() && std::getenv("MCR_QA_WEAPON_PHYSICAL") == nullptr)
                    extra = (!qa_input_races || qa_race <= qa_input_races) &&
                            (scripted_mask(qa_script, qa_script_tick - 1U) & 0x400U) != 0U;
                if (extra) input.buttons |= 8U;
                if (fun_rear_held) input.buttons |= 16U;
                race_inputs[0].input = input;
                (void)versus->step(std::span(race_inputs).first(versus->size()), &skidmarks, &smoke_pool);
                const auto& shots = versus->projectiles();
                laser_impacts.add(shots.hits());
                emp_impacts.add(shots.hits());
                projectile_impacts.add(shots.hits());
                projectile_impacts.add_terrain(shots.expired());
                for (const auto& spawn : versus->rear_update().impact_spawns)
                    projectile_impacts.add_world(spawn.slot, spawn.position, spawn.layer);
                for (const auto& attachment : versus->rear_update().emp_attachments)
                    emp_impacts.add_mine_start(attachment.victim, attachment.layer);
                laser_impacts.step();
                emp_impacts.step();
                projectile_impacts.step();
                publish_versus();
                if (callbacks.on_fun_combat_cues && !versus->cues().empty())
                    callbacks.on_fun_combat_cues(versus->cues());
            } else if (run_physics) {
                if (!fun_session && !simulation::step_original_vehicle(
                               state, input, context.parameters, context.collision_world,
                               &skidmarks, &smoke_pool, true,
                               fun_equipment ? &fun_equipment->special_remaining : nullptr)) {
                    throw std::runtime_error("original physics rejected a fixed step");
                }
            } else {
                // Destroyed driver (+0x795 == 0): dynamics and ground contact
                // are skipped; the coordinator still checks road barriers.
                // Global FUN_00413220 also ages already-emitted trails.
                smoke_pool.step_lifetimes(1);
                state.collision_spark_this_tick = false;
                state.barrier_sound_this_tick = false;
                state.hazard_sound_count = 0U;
                // Fun: the barrier pass and the tick follow the car-to-car pass.
                if (!fun_session) ++state.tick;
            }
            if (session) {
                if (options.playback_replay) {
                    // Keep the session-managed fields (health, active flag,
                    // respawn timer) across ticks while following the
                    // replayed kinematic state. Once the shadow session has
                    // handled a destruction, the deterministic replay car is
                    // integrating past death; the shadow car becomes the
                    // presentation authority so it can respawn and fall from
                    // the original respawn lift.
                    if (!hud_shadow_initialized) {
                        hud_shadow_state = state;
                        hud_shadow_initialized = true;
                    } else if (!hud_shadow_authoritative) {
                        hud_shadow_state.pos_x = state.pos_x;
                        hud_shadow_state.pos_y = state.pos_y;
                        hud_shadow_state.pos_z = state.pos_z;
                        // Keep the shadow session's impact velocity current:
                        // its destroyed pass captures these fields to seed the
                        // deterministic presentation particle burst.
                        hud_shadow_state.vel_x = state.vel_x;
                        hud_shadow_state.vel_y = state.vel_y;
                        hud_shadow_state.vel_z = state.vel_z;
                        hud_shadow_state.forward_x = state.forward_x;
                        hud_shadow_state.forward_y = state.forward_y;
                        hud_shadow_state.forward_z = state.forward_z;
                        hud_shadow_state.yaw = state.yaw;
                        hud_shadow_state.pitch = state.pitch;
                        hud_shadow_state.roll = state.roll;
                    }
                    hud_shadow_state.tick = state.tick;
                    hud_shadow_state.collision_spark_this_tick = false;
                    hud_shadow_state.barrier_sound_this_tick = false;
                    hud_shadow_state.hazard_sound_count = 0U;
                    (void)session->pre_step(hud_shadow_state, input);
                    if (hud_shadow_authoritative &&
                        hud_shadow_state.car_active) {
                        // Step the respawned car with the trace input; the
                        // pools are intentionally null so the replay digest
                        // validation remains untouched.
                        if (!simulation::step_original_vehicle(
                                hud_shadow_state, input, context.parameters,
                                context.collision_world, nullptr, nullptr,
                                true)) {
                            throw std::runtime_error(
                                "respawned HUD shadow physics rejected a fixed step");
                        }
                    }
                    session->post_step(hud_shadow_state);
                    hud_shadow_authoritative =
                        session->driver().destroyed_count > 0;
                    if (std::getenv("MCR_DEBUG_SHADOW_STATE") != nullptr) {
                        std::cout << "shadow tick=" << hud_shadow_state.tick
                                  << " active=" << (hud_shadow_state.car_active ? 1 : 0)
                                  << " pos=" << hud_shadow_state.pos_x << ','
                                  << hud_shadow_state.pos_y << ','
                                  << hud_shadow_state.pos_z
                                  << " vel=" << hud_shadow_state.vel_x << ','
                                  << hud_shadow_state.vel_y << ','
                                  << hud_shadow_state.vel_z
                                  << " yaw=" << hud_shadow_state.yaw
                                  << " pitch=" << hud_shadow_state.pitch
                                  << " roll=" << hud_shadow_state.roll
                                  << '\n';
                    }
                } else {
                    session->post_step(state);
                }
                if (callbacks.on_session) callbacks.on_session(*session);
            }
            if (fun_session) {
                fun_vehicle_updates.clear();
                const auto body = options.fun_local_collision.value_or(simulation::FunCollisionInputs{});
                fun_vehicle_updates.push_back({
                    {kLocalParticipant, &state, fun_equipment ? &*fun_equipment : nullptr, body},
                    context.parameters, input,
                    run_physics ? simulation::FunMotion::drive : simulation::FunMotion::inactive,
                    &skidmarks, &smoke_pool, true});
                if (qa_participants) qa_participants->append_vehicle_updates(fun_vehicle_updates, body);
                if (extra_front) {
                    extra_front->set_inputs_enabled(!fun_session->finished());
                    extra_front->append_vehicle_updates(fun_vehicle_updates);
                }
                const auto collisions = simulation::step_fun_vehicles(context.collision_world,
                    fun_vehicle_updates, options.fun_vehicle_collisions, *fun_combat);
                if (qa_participants) qa_participants->refresh_targets();
                if (options.fun_vehicle_collisions) {
                    if (callbacks.on_fun_combat_cues && !collisions.cues.empty()) {
                        // One collision_barrier cue per pair with a positive max impulse
                        // (the enqueue at FUN_0040d9b0 0x40e43e, key 368). The intensity
                        // travels as the SetVolume byte of FUN_00443fc0 (0x40e46c).
                        simulation::CombatCueLog spark_cues;
                        for (const auto& cue : collisions.cues) {
                            if (cue.kind == simulation::FunVehicleCollisionCue::Kind::shield)
                                simulation::emit_single_cue(&spark_cues, audio::CombatCue::shield_block,
                                                            fun_session->ticks(), cue.position);
                            else
                                simulation::emit_collision_spark_cue(&spark_cues, fun_session->ticks(),
                                                                     cue.position, cue.intensity);
                        }
                        callbacks.on_fun_combat_cues(spark_cues.events());
                    }
                    if (qa_fun_telemetry)
                        for (const auto& damage : collisions.damage)
                            std::cout << "fun_qa_vehicle_collision tick=" << fun_session->ticks()
                                      << " victim=" << static_cast<unsigned>(damage.victim)
                                      << " source=" << static_cast<unsigned>(damage.source)
                                      << " amount=" << damage.amount
                                      << " blocked=" << (damage.blocked ? 1 : 0) << std::endl;
                }
                simulation::FunRearMineWorld::Update rear_update{};
                if (fun_equipment) {
                    // The QA traces below use std::setprecision(17); restore std::cout at block end.
                    const StreamFormatGuard format_guard(std::cout);
                    bool held = fun_extra_held;
                    if (!qa_script.empty() && std::getenv("MCR_QA_WEAPON_PHYSICAL") == nullptr) {
                        const unsigned mask = qa_input_races != 0U && qa_race > qa_input_races
                            ? 0U : scripted_mask(qa_script, qa_script_tick - 1U);
                        held = (mask & 0x400U) != 0U;
                    }
                    if (fun_session->finished()) held = false;
                    const bool pressed = fun_extra_sampler.step(fun_session->ticks(), held,
                                                                state.emp.mask != 0U);
                    const bool jumpjet = simulation::activate_fun_jumpjet(
                        state, *fun_equipment, qa_prepared_nitro ? 1 : options.fun_extra_id, pressed);
                    const bool nitro = simulation::activate_fun_nitro(
                        state, *fun_equipment, qa_prepared_nitro ? 1 : options.fun_extra_id, pressed);
                    if (jumpjet && callbacks.on_fun_jumpjet) callbacks.on_fun_jumpjet(state);
                    if (nitro && qa_fun_telemetry)
                        std::cout << "fun_qa_nitro tick=" << fun_session->ticks()
                                  << " ammo=" << fun_equipment->extra_remaining
                                  << " timer=" << state.booster_timer << std::endl;
                    if (qa_prepared_nitro && qa_fun_telemetry &&
                        (fun_session->ticks() == 402U || fun_session->ticks() == 403U ||
                         fun_session->ticks() == 408U || fun_session->ticks() == 414U ||
                         fun_session->ticks() == 420U || fun_session->ticks() == 438U ||
                         fun_session->ticks() == 462U || fun_session->ticks() == 498U ||
                         fun_session->ticks() == 548U || fun_session->ticks() == 570U ||
                         (fun_session->ticks() >= 571U && fun_session->ticks() <= 580U) ||
                         fun_session->ticks() == 590U || fun_session->ticks() == 599U ||
                         fun_session->ticks() == 600U))
                        std::cout << "fun_qa_nitro_motion tick=" << fun_session->ticks()
                                  << " x=" << std::setprecision(17) << state.pos_x
                                  << " y=" << state.pos_y << " vx=" << state.vel_x
                                  << " vy=" << state.vel_y << " timer=" << state.booster_timer
                                  << " ammo=" << fun_equipment->extra_remaining
                                  << " grip=" << static_cast<unsigned>(state.grip_state)
                                  << " slip=" << state.slip_ratio
                                  << " lat=" << state.lat_accel
                                  << " maxlat=" << context.parameters.max_lat_accel << std::endl;
                    if (jumpjet && qa_fun_telemetry)
                        std::cout << "fun_qa_jumpjet tick=" << fun_session->ticks()
                                  << " ammo=" << fun_equipment->extra_remaining
                                  << " vel_z=" << std::setprecision(17) << state.vel_z << std::endl;
                    if (qa_fun_telemetry && std::getenv("MCR_QA_FUN_UPGRADED_MOTION_TRACE") &&
                        (fun_session->ticks() == 498U || fun_session->ticks() == 500U ||
                         fun_session->ticks() == 503U || fun_session->ticks() == 504U ||
                         fun_session->ticks() == 505U || fun_session->ticks() == 510U ||
                         fun_session->ticks() == 516U || fun_session->ticks() == 522U ||
                         fun_session->ticks() == 540U || fun_session->ticks() == 560U ||
                         fun_session->ticks() == 580U || fun_session->ticks() == 600U ||
                         fun_session->ticks() == 650U || fun_session->ticks() == 680U))
                        std::cout << "fun_qa_upgraded_motion tick=" << fun_session->ticks()
                                  << " x=" << std::setprecision(17) << state.pos_x
                                  << " y=" << state.pos_y << " z=" << state.pos_z
                                  << " vx=" << state.vel_x << " vy=" << state.vel_y
                                  << " vz=" << state.vel_z << " pitch=" << state.pitch
                                  << " air=" << static_cast<unsigned>(state.airborne_flag)
                                  << " ammo=" << fun_equipment->extra_remaining << std::endl;
                    if (qa_fun_telemetry && std::getenv("MCR_QA_FUN_JUMPJET_TRACE") &&
                        (fun_session->ticks() == 403U || fun_session->ticks() == 408U ||
                         fun_session->ticks() == 420U || fun_session->ticks() == 438U))
                        std::cout << "fun_qa_jumpjet_motion tick=" << fun_session->ticks()
                                  << " z=" << std::setprecision(17) << state.pos_z
                                  << " vel_z=" << state.vel_z << std::endl;
                }
                fun_combat->observe_vehicle_self_damage(kLocalParticipant, state);
                if (fun_rear_mines && fun_equipment) {
                    if (std::getenv("MCR_QA_FUN_REAR_CONTACT") && !fun_rear_mines->mines().empty() &&
                        (fun_session->ticks() == 425U || fun_session->ticks() == 440U)) {
                        const auto& mine = fun_rear_mines->mines().front();
                        // On world 43, moving +X from the starting mine leaves the
                        // drivable mesh and destroys the car before its return.
                        state.pos_x = static_cast<double>(mine.x) +
                            (fun_session->ticks() == 425U ? -0.2 : 0.0);
                        state.pos_y = mine.y;
                        state.pos_z = mine.z;
                        state.wheel_positions_valid = false;
                    }
                    bool held = fun_rear_held;
                    if (!qa_script.empty() && std::getenv("MCR_QA_WEAPON_PHYSICAL") == nullptr) {
                        const unsigned mask = qa_input_races != 0U && qa_race > qa_input_races
                            ? 0U : scripted_mask(qa_script, qa_script_tick - 1U);
                        held = (mask & 0x200U) != 0U;
                    }
                    if (fun_session->finished()) held = false;
                    const bool pressed = fun_rear_sampler.step(fun_session->ticks(), held,
                                                               state.emp.mask != 0U);
                    if (pressed && state.car_active && !fun_session->finished() &&
                        state.emp.mask == 0U && options.fun_rear_weapon_id >= 0 &&
                        fun_equipment->rear_remaining <= 0 &&
                        callbacks.on_fun_empty_weapon) {
                        callbacks.on_fun_empty_weapon(state);
                    }
                    // Deploy before the projectile update; the object contact
                    // and expiry pass runs after it.
                    rear_update = fun_rear_mines->deploy(state, *fun_equipment, kLocalParticipant,
                                                         options.fun_rear_weapon_id, pressed);
                    if (extra_front) {
                        // Hosted controls lock with the owner's after the finish.
                        extra_front->set_inputs_enabled(!fun_session->finished());
                        extra_front->deploy_rear(*fun_rear_mines, rear_update);
                    }
                }
                if (fun_front && fun_equipment) {
                    auto held = fun_fire_held;
                    if (!qa_script.empty() && std::getenv("MCR_QA_WEAPON_PHYSICAL") == nullptr) {
                        const unsigned mask = qa_input_races != 0U && qa_race > qa_input_races
                            ? 0U : scripted_mask(qa_script, qa_script_tick - 1U);
                        for (std::size_t i = 0; i < held.size(); ++i)
                            held[i] = (mask & (0x40U << i)) != 0U;
                    } else {
                        held = fun_front->trigger().sample(fun_session->ticks(), held);
                    }
                    auto pressed = fun_front->trigger().advance(held);
                    if (fun_session->finished()) { held.fill(false); pressed.fill(false); }
                    // QA-only prepared self-hit after a purchased Laser shot.
                    if (std::getenv("MCR_QA_FUN_SHIELD_HIT") && fun_session->ticks() == 416U &&
                        !fun_front->world().shots().empty()) {
                        const auto shot = fun_front->world().shots().front().motion.position;
                        state.pos_x = static_cast<double>(shot.x) + 0.03;
                        state.pos_y = static_cast<double>(shot.y) + 0.06;
                    }
                    if (std::getenv("MCR_QA_FUN_CLUSTER_HIT") && fun_session->ticks() == 630U &&
                        !fun_front->world().shots().empty() &&
                        fun_front->world().shots()[0].weapon_id == 9 &&
                        fun_front->world().shots()[0].owner_immunity == 0U) {
                        const auto shot = fun_front->world().shots()[0].motion.position;
                        state.pos_x = static_cast<double>(shot.x) + 0.06;
                        state.pos_y = shot.y;
                    }
                    const auto prior_front = fun_equipment->front;
                    if (state.car_active && !fun_session->finished() &&
                        state.emp.mask == 0U && callbacks.on_fun_empty_weapon) {
                        for (std::size_t i = 0; i < pressed.size(); ++i) {
                            if (pressed[i] && options.fun_front_weapon_ids[i] >= 0 &&
                                fun_equipment->front[i].remaining <= 0) {
                                callbacks.on_fun_empty_weapon(state);
                            }
                        }
                    }
                    // All drivers launch before the shared manager visits slot zero.
                    std::vector<simulation::FunFrontProjectileWorld::Target> local_shot_targets;
                    if (qa_participants) {
                        const auto fixtures = qa_participants->targets();
                        local_shot_targets.insert(local_shot_targets.end(), fixtures.begin(), fixtures.end());
                    }
                    if (extra_front) extra_front->append_targets(local_shot_targets);
                    auto& manager = fun_front->world();
                    manager.launch_into(manager, state, options.fun_model_half_extent,
                                        *fun_equipment, held, pressed, &smoke_pool);
                    std::vector<std::array<simulation::FunRefillSlot, 3U>> hosted_front_before;
                    if (extra_front) {
                        extra_front->set_inputs_enabled(!fun_session->finished());
                        if (local_fire_index)
                            extra_front->set_live_fire(*local_fire_index, local_fire_held);
                        if (callbacks.on_fun_combat_cues) {
                            hosted_front_before.reserve(extra_front->size());
                            for (std::size_t i = 0; i < extra_front->size(); ++i)
                                hosted_front_before.push_back(extra_front->equipment(i).front);
                        }
                        extra_front->launch_into(manager, &smoke_pool);
                    }
                    manager.advance(state, context.parameters, *fun_equipment, local_shot_targets, &smoke_pool);
                    if (qa_fun_telemetry && prior_front[0].remaining != fun_equipment->front[0].remaining)
                        std::cout << "fun_qa_fire tick=" << fun_session->ticks()
                                  << " ammo=" << fun_equipment->front[0].remaining
                                  << " projectiles=" << fun_front->world().shots().size() << std::endl;
                    if (qa_fun_telemetry)
                        for (const auto& event : fun_front->world().expired())
                            std::cout << "fun_qa_expired tick=" << fun_session->ticks()
                                      << " slot=" << event.slot << " weapon=" << event.weapon_id
                                      << " reason=" << static_cast<int>(event.reason)
                                      << " position=" << event.position.x << ',' << event.position.y << ','
                                      << event.position.z << std::endl;
                    if (callbacks.on_fun_combat_cues) {
                        // Read-only: one fire cue per unit of front ammunition removed this tick.
                        simulation::CombatCueLog fire_cues;
                        simulation::emit_front_fire_cues(&fire_cues, prior_front, fun_equipment->front,
                                                         options.fun_front_weapon_ids, fun_session->ticks());
                        if (!fire_cues.events().empty())
                            callbacks.on_fun_combat_cues(fire_cues.events());
                    }
                    if (extra_front && callbacks.on_fun_combat_cues) {
                        for (std::size_t i = 0; i < extra_front->size(); ++i) {
                            simulation::CombatCueLog fire_cues;
                            simulation::emit_front_fire_cues(&fire_cues, hosted_front_before[i],
                                extra_front->equipment(i).front,
                                extra_front->spec(i).front_weapon_ids, fun_session->ticks());
                            for (auto& cue : fire_cues.mutable_events())
                                cue.source_participant = extra_front->spec(i).id;
                            if (!fire_cues.events().empty()) callbacks.on_fun_combat_cues(fire_cues.events());
                        }
                    }
                    fun_combat->observe(fun_front->world().hits());
                    laser_impacts.add(fun_front->world().hits());
                    emp_impacts.add(fun_front->world().hits());
                    projectile_impacts.add(fun_front->world().hits());
                    projectile_impacts.add_terrain(fun_front->world().expired());
                    if (qa_fun_telemetry && qa_participants)
                        for (const auto& hit : fun_front->world().hits())
                            if (hit.victim > 0U)
                                std::cout << "fun_qa_participant_hit tick=" << fun_session->ticks()
                                          << " victim=" << static_cast<unsigned>(hit.victim)
                                          << " weapon=" << hit.weapon_id
                                          << " blocked=" << hit.blocked << std::endl;
                    if (qa_fun_telemetry && !fun_front->world().hits().empty())
                        for (const auto& hit : fun_front->world().hits())
                            if (hit.weapon_id == 9)
                                std::cout << "fun_qa_cluster_hit tick=" << fun_session->ticks()
                                          << " health=" << state.current_health
                                          << " blocked=" << hit.blocked << std::endl;
                    if (callbacks.on_fun_projectile_hits || callbacks.on_extra_front_hits) {
                        if (!extra_front) {
                            if (callbacks.on_fun_projectile_hits) callbacks.on_fun_projectile_hits(manager.hits());
                        } else {
                            // Preserve the owner-scoped observer API. Attribution, effects
                            // and audio above/below consume the global sequence directly.
                            std::vector<simulation::FunFrontProjectileWorld::Hit> hits;
                            const auto select = [&](std::uint8_t id) {
                                hits.clear();
                                for (const auto& hit : manager.hits())
                                    if (hit.attacker == id) hits.push_back(hit);
                            };
                            if (callbacks.on_fun_projectile_hits) {
                                select(kLocalParticipant);
                                callbacks.on_fun_projectile_hits(hits);
                            }
                            if (callbacks.on_extra_front_hits)
                                for (std::size_t i = 0; i < extra_front->size(); ++i) {
                                    select(extra_front->spec(i).id);
                                    if (!hits.empty()) callbacks.on_extra_front_hits(i, hits);
                                }
                        }
                    }
                    {
                        simulation::CombatCueLog projectile_cues;
                        simulation::emit_ordered_projectile_cues(&projectile_cues,
                            fun_front->world().cue_requests(), fun_session->ticks());
                        simulation::resolve_projectile_cue_sounds(projectile_cues, cosmetic_rng.state());
                        if (callbacks.on_fun_combat_cues && !projectile_cues.events().empty())
                            callbacks.on_fun_combat_cues(projectile_cues.events());
                    }
                }
                simulation::FunRefillWorld::Collected collected_pickups{};
                const bool qa_repair = std::getenv("MCR_QA_FUN_REPAIR_FIXTURE") &&
                        fun_session->ticks() == 499U;
                const bool qa_ammo = std::getenv("MCR_QA_FUN_AMMO_PICKUP_FIXTURE") &&
                        fun_session->ticks() == 499U;
                const bool qa_extra_ammo = std::getenv("MCR_QA_FUN_EXTRA_AMMO_PICKUP_FIXTURE") &&
                        fun_session->ticks() == 650U;
                if (fun_refill && fun_equipment) {
                    if (qa_repair || qa_ammo || qa_extra_ammo) {
                        const auto& objects = fun_refill->objects();
                        const auto item = std::find_if(objects.begin(), objects.end(),
                            [qa_repair](const auto& obj) { return obj.definition == (qa_repair ? 9U : 10U); });
                        if (item != objects.end()) {
                            const auto& p = item->placement.position;
                            state.pos_x = p.x; state.pos_y = p.y; state.pos_z = p.z;
                            state.wheel_positions_valid = false;
                            if (qa_repair) {
                                state.current_health = 20;
                                std::cout << "fun_qa_repair_prepared before=20" << std::endl;
                            } else if (qa_extra_ammo) {
                                std::cout << "fun_qa_extra_ammo_contact before="
                                          << fun_equipment->extra_remaining << " capacity="
                                          << fun_equipment->extra_capacity << std::endl;
                            } else {
                                // Keep the purchased loadout and the ammo
                                // produced by firing intact. The smoke fixture
                                // prepares contact only; it must prove that
                                // Ammo Up replenishes a real consumed round.
                                const auto& slot = fun_equipment->front[0];
                                std::cout << "fun_qa_ammo_contact before="
                                          << slot.remaining << " capacity="
                                          << slot.factor * slot.multiplier << std::endl;
                            }
                        }
                    }
                }
                // The original projectile manager runs before the object contact and expiry pass.
                if (fun_rear_mines && fun_equipment) {
                    std::vector<simulation::RearContactTarget> rear_targets;
                    rear_targets.push_back({kLocalParticipant, state, context.parameters,
                                            *fun_equipment, fun_low_health ? &*fun_low_health : nullptr});
                    if (qa_participants) qa_participants->append_rear_targets(rear_targets);
                    if (extra_front) extra_front->append_rear_targets(rear_targets);
                    // The ground flag and the static course objects join this pass (stage_update
                    // tests the flag only without a pass; the vehicle pre-pass skips course records
                    // registered here).
                    const auto course_pass_entries = fun_course_objects.pass_entries(
                        fun_object_clock, context.collision_world.world_half_extent());
                    fun_rear_mines->contact_pass(rear_targets, rear_update, fun_refill ? &*fun_refill : nullptr,
                                                 fun_refill ? &collected_pickups : nullptr,
                                                 options.fun_world ? &*options.fun_world : nullptr,
                                                 fun_session ? &*fun_session : nullptr, course_pass_entries);
                    // Attribution: every unblocked rear cause, victim and deployer
                    // (the local owner in the solo case, as before).
                    for (const auto& contact : rear_update.contacts) {
                        if (contact.damage_applied)
                            fun_combat->observe_attacker(contact.victim, contact.deployer);
                    }
                    // The course-object pass can supply a later self cause (0x40e566).
                    for (const auto& target : rear_targets)
                        fun_combat->observe_vehicle_self_damage(target.participant, target.car);
                    if (qa_fun_telemetry && (rear_update.charge_consumed || rear_update.owner_contacts))
                        std::cout << "fun_qa_rear tick=" << fun_session->ticks()
                                  << " ammo=" << fun_equipment->rear_remaining
                                  << " mines=" << fun_rear_mines->mines().size()
                                  << " contacts=" << rear_update.owner_contacts
                                  << " health=" << state.current_health
                                  << " recovery=" << state.recovery_timer
                                  << " glue=" << state.glue_active
                                  << " emp=" << state.emp.mask << std::endl;
                    if (callbacks.on_fun_rear_mines)
                        callbacks.on_fun_rear_mines(*fun_rear_mines, rear_update, state);
                    // Object-pass effects: contact effects (slots 12, 13) and the cluster
                    // expiry, then the EMP-mine attachment (slot 18).
                    for (const auto& spawn : rear_update.impact_spawns)
                        projectile_impacts.add_world(spawn.slot, spawn.position, spawn.layer);
                    for (const auto& attachment : rear_update.emp_attachments)
                        emp_impacts.add_mine_start(attachment.victim, attachment.layer);
                    for (std::size_t i = 0; i < rear_update.cluster_expirations.size(); ++i) {
                        const auto deployer = rear_update.cluster_deployers[i];
                        const auto& position = rear_update.cluster_expirations[i];
                        if (fun_front) fun_front->world().spawn_cluster(position, deployer);
                    }
                    if (qa_fun_telemetry && fun_front && !rear_update.cluster_expirations.empty())
                        std::cout << "fun_qa_cluster tick=" << fun_session->ticks()
                                  << " projectiles=" << fun_front->world().shots().size() << std::endl;
                }
                if (fun_front && callbacks.on_fun_projectiles)
                    callbacks.on_fun_projectiles(fun_front->world().shots());
                if (fun_refill && fun_equipment) {
                    if (qa_repair && fun_refill->armor_collected())
                        std::cout << "fun_qa_repair after=" << state.current_health
                                  << " max=" << state.max_health << std::endl;
                    if (qa_ammo && collected_pickups.ammo)
                        std::cout << "fun_qa_ammo after=" << fun_equipment->front[0].remaining << std::endl;
                    if (qa_extra_ammo && collected_pickups.ammo)
                        std::cout << "fun_qa_extra_ammo after=" << fun_equipment->extra_remaining << std::endl;
                }
                if (options.fun_world) {
                    const auto vehicles = flag_vehicles();
                    options.fun_world->stage_update(*fun_session, vehicles);
                }
                // The tick index follows the cue convention below (state.tick is one ahead).
                const std::uint64_t coordinator_tick = state.tick ? state.tick - 1U : 0U;
                const bool was_active = state.car_active;
                fun_lifecycle->post_step(
                    state, fun_equipment ? &fun_equipment->special_remaining : nullptr);
                // FUN_004201b0 destroyed pass (0x420528..0x42059d): the burst on the shared
                // cosmetic LCG, then the explosion effect, at the previous tick's anchor.
                simulation::run_fun_destroyed_pass(was_active, state, context.parameters,
                                                   local_render_anchor, coordinator_tick,
                                                   &cosmetic_rng.state(), &projectile_impacts);
                if (was_active && !state.car_active) {
                    // Prepared original solo destructions before and after green
                    // had lap fields -1/0; broader lap guards remain open. A hosted
                    // attacker's kill is credited under the finish lock alone, as
                    // CombatScenario does for every other participant.
                    const auto attacker = fun_combat->source(kLocalParticipant);
                    const bool eligible = attacker && *attacker != kLocalParticipant
                        ? !state.finish_lock
                        : fun_combat->self_source_eligible(kLocalParticipant, state.finish_lock);
                    fun_combat->finalize_destruction(kLocalParticipant, state, *fun_session, eligible);
                    if (callbacks.on_fun_combat_cues) {
                        // FUN_0040d380 enqueues key 364 with the driver position (MCR-13).
                        simulation::CombatCueLog death_cues;
                        simulation::emit_single_cue(
                            &death_cues, audio::CombatCue::destruction, state.tick ? state.tick - 1U : 0U,
                            std::array<float, 2U>{static_cast<float>(state.pos_x),
                                                  static_cast<float>(state.pos_y)});
                        callbacks.on_fun_combat_cues(death_cues.events());
                    }
                }
                if (qa_participants) {
                    const auto destroyed = qa_participants->post_step(
                        *fun_session, *fun_combat, &cosmetic_rng.state(), coordinator_tick,
                        &projectile_impacts);
                    if (destroyed && qa_fun_telemetry)
                        std::cout << "fun_qa_participant_destroyed tick=" << fun_session->ticks()
                                  << " owner_score=" << fun_session->score(0)
                                  << " combat_0_1=" << fun_session->combat_result(0, 1) << std::endl;
                }
                if (extra_front)
                    extra_front->post_step(*fun_session, *fun_combat, &cosmetic_rng.state(),
                                           coordinator_tick, &projectile_impacts);
                // Latch evaluated after every destroyed pass of this update (0x420653 follows the
                // destroyed loop in FUN_004201b0). The exact position in the tick is unverified. A
                // destroyed car is latched again in the same evaluation (see the latch header).
                if (fun_low_health)
                    fun_low_health->tick(state.current_health, state.car_active, &cosmetic_rng.state(), static_cast<std::uint8_t>(state.current_layer));
                if (fun_refill && fun_equipment) {
                    const auto positions = refill_car_positions();
                    const auto spawned_pickups = fun_refill->replace(positions, collected_pickups, fun_rng.state());
                    // A replacement can evict a rear object from the shared pool.
                    // Publish its pruned list without replaying the contact cues.
                    if (!spawned_pickups.empty() && fun_rear_mines && callbacks.on_fun_rear_mines)
                        callbacks.on_fun_rear_mines(*fun_rear_mines, {}, state);
                    if (callbacks.on_fun_refill)
                        callbacks.on_fun_refill(*fun_refill, *fun_equipment, collected_pickups,
                                                spawned_pickups);
                }
                if (options.fun_world) {
                    const auto vehicles = flag_vehicles();
                    const auto prior_carrier = fun_session->carrier();
                    const int prior_score = fun_session->score(0);
                    options.fun_world->update(*fun_session, vehicles);
                    if (options.fun_world->allocation_evicted()) {
                        if (fun_refill && callbacks.on_fun_refill_objects)
                            callbacks.on_fun_refill_objects(*fun_refill);
                        if (fun_rear_mines && callbacks.on_fun_rear_mines)
                            callbacks.on_fun_rear_mines(*fun_rear_mines, {}, state);
                    }
                    // A pass collection already reached the ordered cue list (via on_fun_rear_mines).
                    const bool cue_sent_by_pass = options.fun_world->flag_collected_in_pass() &&
                                                  callbacks.on_fun_rear_mines;
                    if (callbacks.on_fun_combat_cues && options.fun_world->flag_collected_by() &&
                        !cue_sent_by_pass) {
                        // FUN_0040fcd0 kind 23 (0x410083): the flag object is consumed and key 421 is
                        // enqueued without a position (MCR-13 round 16).
                        simulation::CombatCueLog flag_cues;
                        simulation::emit_single_cue(&flag_cues, audio::CombatCue::flag_pickup,
                                                    state.tick ? state.tick - 1U : 0U, std::nullopt);
                        callbacks.on_fun_combat_cues(flag_cues.events());
                    }
                    if (qa_fun_objective && (prior_carrier != fun_session->carrier() ||
                                              prior_score != fun_session->score(0)))
                        std::cout << "fun_qa_objective tick=" << fun_session->ticks()
                                  << " carrier=" << (fun_session->carrier() ? 1 : 0)
                                  << " score=" << fun_session->score(0) << std::endl;
                    if (callbacks.on_fun_world) callbacks.on_fun_world(*options.fun_world);
                }
                // Original effect update follows projectile creation in this step.
                laser_impacts.step();
                emp_impacts.step();
                projectile_impacts.step();
                fun_session->tick();
                for (const auto event : fun_session->take_score_events()) {
                    if (callbacks.on_fun_score_event)
                        callbacks.on_fun_score_event(event, fun_session->ticks() - 1U);
                }
                if (qa_fun_fatal_flag && fun_session->ticks() >= 370U &&
                    fun_session->ticks() <= 371U)
                    std::cout << "fun_qa_fatal tick=" << fun_session->ticks()
                              << " active=" << (state.car_active ? 1 : 0)
                              << " carrier=" << (fun_session->carrier() ? 1 : 0)
                              << " score=" << fun_session->score(0)
                              << " counter=" << fun_session->keep_counter() << std::endl;
                if (fun_session->finished()) state.finish_lock = true;
                if (qa_fun_telemetry && fun_session->ticks() % 120U == 0U)
                    log_fun_pose();
                if (callbacks.on_fun_session) callbacks.on_fun_session(*fun_session);
            }
            skidmarks.step_lifetimes(1);
            ++processed_steps;
            if (telemetry.is_open()) write_telemetry(telemetry, state, skidmarks, input,
                                                    session ? &*session : nullptr);
            if (options.record_trace_path && state.tick % 120U == 0U) {
                recording.checkpoints.push_back(make_checkpoint(state, skidmarks));
            }
            reset_at_current_tick();
            check_playback_checkpoint();
            const auto& presentation_state =
                hud_shadow_authoritative ? hud_shadow_state : state;
            if (callbacks.on_step) {
                callbacks.on_step(presentation_state, skidmarks);
            } else {
                (void)skidmarks.take_emitted_segments();
            }
            scene_changed = true;
            if (session && callbacks.on_finish && !options.playback_replay &&
                session->post_finish_elapsed()) {
                break;
            }
            if ((versus && versus->results().race_finished()) ||
                (fun_session && fun_session->ready_for_results()) ||
                qa_capture_due || qa_pause_due) break;
        }

        if (scene_changed) {
            const auto& presentation_state =
                hud_shadow_authoritative ? hud_shadow_state : state;
            if (qa_participants && callbacks.on_fun_qa_target)
                callbacks.on_fun_qa_target(qa_participants->car(0), qa_participants->low_health(0));
            if (callbacks.on_fun_laser_impacts) {
                std::vector<simulation::FunLaserImpactVisual> visuals;
                for (const auto& effect : laser_impacts.effects()) {
                    const simulation::OriginalVehicleState* car = nullptr;
                    const simulation::OriginalVehicleParameters* params = nullptr;
                    if (effect.victim == kLocalParticipant) { car = &state; params = &context.parameters; }
                    if (versus && effect.victim < versus->size()) {
                        car = &versus->car(effect.victim);
                        params = &versus->parameters(effect.victim);
                    }
                    if (qa_participants) for (std::size_t i = 0; i < qa_participants->size(); ++i)
                        if (qa_participants->participant(i) == effect.victim) {
                            car = &qa_participants->car(i); params = &qa_participants->params(i);
                        }
                    if (extra_front) for (std::size_t i = 0; i < extra_front->size(); ++i)
                        if (extra_front->spec(i).id == effect.victim) {
                            car = &extra_front->car(i); params = &extra_front->spec(i).params;
                        }
                    if (!car || !params || !params->model_contact_anchors) continue;
                    const auto& point = effect.local;
                    visuals.push_back({simulation::original_attached_effect_position(
                        *car, params->model_contact_anchors->center_offset, {point.x, point.y, point.z}),
                        effect.frame, effect.layer});
                }
                callbacks.on_fun_laser_impacts(visuals);
            }
            if (callbacks.on_fun_emp_impacts) {
                const auto participant = [&](std::uint8_t id) {
                    std::pair<const simulation::OriginalVehicleState*,
                              const simulation::OriginalVehicleParameters*> found{nullptr, nullptr};
                    if (id == kLocalParticipant) found = {&state, &context.parameters};
                    if (versus && id < versus->size())
                        found = {&versus->car(id), &versus->parameters(id)};
                    if (qa_participants) for (std::size_t i = 0; i < qa_participants->size(); ++i)
                        if (qa_participants->participant(i) == id)
                            found = {&qa_participants->car(i), &qa_participants->params(i)};
                    if (extra_front) for (std::size_t i = 0; i < extra_front->size(); ++i)
                        if (extra_front->spec(i).id == id)
                            found = {&extra_front->car(i), &extra_front->spec(i).params};
                    return found;
                };
                emp_impacts.remove_inactive_emp([&](std::uint8_t id) {
                    const auto [car, params] = participant(id);
                    (void)params;
                    return car && car->emp.mask != 0U;
                });
                std::vector<simulation::FunEmpImpactVisual> visuals;
                for (const auto& effect : emp_impacts.effects()) {
                    const auto& p = effect.position;
                    std::array<float, 3U> point{p.x, p.y, p.z};
                    if (effect.attached) {
                        const auto [car, params] = participant(effect.victim);
                        if (!car || !params || !params->model_contact_anchors) continue;
                        point = simulation::original_attached_effect_position(
                            *car, params->model_contact_anchors->center_offset, point);
                    }
                    visuals.push_back({point, effect.effect_id, effect.frame, effect.layer});
                }
                // Accepted-hit effects of other IDs share the EMP visual path.
                for (const auto& effect : projectile_impacts.effects()) {
                    const auto& p = effect.position;
                    std::array<float, 3U> point{p.x, p.y, p.z};
                    if (effect.attached) {
                        const auto [car, params] = participant(effect.victim);
                        if (!car || !params || !params->model_contact_anchors) continue;
                        point = simulation::original_attached_effect_position(
                            *car, params->model_contact_anchors->center_offset, point);
                    }
                    visuals.push_back({point, effect.slot, effect.frame, effect.layer});
                }
                callbacks.on_fun_emp_impacts(visuals);
            }
            if (fun_low_health && callbacks.on_fun_low_health)
                callbacks.on_fun_low_health(presentation_state, *fun_low_health);
            callbacks.update_scene(presentation_state, skidmarks, smoke_pool);
            ++scene_updates;
            scene_changed = false;
        }
        const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            frame_time - start_time).count();
        if (elapsed_ms >= 0 && elapsed_ms % 250 < 17) {
            std::ostringstream title;
            title << (fun_session ? "Asphalt Duell Fun practice (partial rules) | speed "
                                  : "Asphalt Duell Original Drive | speed ")
                  << std::fixed << std::setprecision(2) << state.speed_2d
                  << " | tick " << state.tick;
            if (session) {
                // HUD data model (no original HUD layout recovered yet): race time
                // in the time-table format and the gantry lamp state.
                const auto text = simulation::format_original_race_time(
                    session->driver().total_ticks);
                const auto lamps = session->lamps();
                title << " | " << text.data() << " lamps="
                      << ((lamps & simulation::kLampRed) ? 'R' : '-')
                      << ((lamps & simulation::kLampYellow) ? 'Y' : '-')
                      << ((lamps & simulation::kLampGreen) ? 'G' : '-')
                      << " lap " << std::max(0, session->driver().laps_started)
                      << '/' << session->config().laps
                      << (session->driver().destroyed_count > 0 ? " DESTROYED" : "");
            }
            (void)SDL_SetWindowTitle(window, title.str().c_str());
        }
        callbacks.render(hud_shadow_authoritative ? hud_shadow_state : state,
                         skidmarks);
        if (qa_capture_due && callbacks.on_qa_capture) {
            callbacks.on_qa_capture(hud_shadow_authoritative ? hud_shadow_state : state,
                                    qa_race, qa_script_tick - 1U);
        }
        qa_capture_due = false;
        if (qa_pause_due) {
            if (fun_session && qa_fun_telemetry)
                std::cout << "fun_qa_pause tick=" << fun_session->ticks()
                          << " countdown_stage=" << fun_session->countdown_stage() << std::endl;
            SDL_Event escape{};
            escape.type = SDL_EVENT_KEY_DOWN;
            escape.key.key = SDLK_ESCAPE;
            (void)SDL_PushEvent(&escape);
            qa_pause_due = false;
        }
        if (session && callbacks.on_finish && !options.playback_replay &&
            session->post_finish_elapsed()) {
            const auto result = callbacks.on_finish(session->driver().total_ticks);
            if (result.choice != NativeDriveFinishChoice::race_again) {
                if (result.choice == NativeDriveFinishChoice::leave) {
                    drive_exit = NativeOriginalDriveLoopExit::race_finished;
                }
                break;
            }
            options.time_trial->best_record_ticks = result.best_record_ticks;
            reset_active_session();
        }
        if (versus && versus->results().race_finished()) {
            if (callbacks.on_versus_finish) callbacks.on_versus_finish(*versus);
            drive_exit = NativeOriginalDriveLoopExit::race_finished;
            break;
        }
        if (fun_session && fun_session->ready_for_results()) {
            const auto choice = callbacks.on_fun_finish
                ? callbacks.on_fun_finish() : NativeDriveFinishChoice::leave;
            if (choice == NativeDriveFinishChoice::race_again) {
                reset_active_session();
            } else {
                if (choice == NativeDriveFinishChoice::leave)
                    drive_exit = NativeOriginalDriveLoopExit::race_finished;
                break;
            }
        }
        ++rendered_frames;
        int swap_interval{};
        if (!SDL_GL_GetSwapInterval(&swap_interval) || swap_interval == 0) {
            SDL_Delay(1);
        }
    }

    if (options.playback_replay) {
        const auto& expected = *expected_playback;
        if (processed_steps == options.playback_replay->step_count &&
            (simulation::original_vehicle_state_digest(state) !=
                 simulation::original_vehicle_state_digest(expected.final_state) ||
             simulation::original_vehicle_skidmark_digest(skidmarks) !=
                 simulation::original_vehicle_skidmark_digest(expected.final_skidmarks))) {
            throw std::runtime_error("original replay final state disagrees with deterministic replay");
        }
        std::cout << "original_replay_playback=steps=" << processed_steps
                  << " expected=" << options.playback_replay->step_count
                  << " status=" << (processed_steps == options.playback_replay->step_count
                                          ? "verified" : "interrupted") << '\n';
    }
    if (options.record_trace_path) {
        recording.step_count = state.tick - context.initial_state.tick;
        if (recording.checkpoints.empty() ||
            recording.checkpoints.back().tick != state.tick) {
            recording.checkpoints.push_back(make_checkpoint(state, skidmarks));
        }
        write_replay(*options.record_trace_path, recording);
        std::cout << "original_replay_recorded=" << options.record_trace_path->string()
                  << " steps=" << recording.step_count
                  << " inputs=" << recording.input_transitions.size()
                  << " resets=" << recording.reset_events.size()
                  << " checkpoints=" << recording.checkpoints.size() << '\n';
    }
    if (telemetry.is_open()) {
        telemetry.flush();
        if (!telemetry) throw std::runtime_error("failed flushing original telemetry");
        std::cout << "original_drive_telemetry="
                  << options.diagnostic_trace_path->string() << '\n';
    }
    if (options.collect_diagnostics) {
        std::cout << "original_drive_perf=frames=" << rendered_frames
                  << " scene_updates=" << scene_updates
                  << " ticks=" << processed_steps
                  << " final_tick=" << state.tick
                  << " skid_segments=" << skidmarks.segments().size() << '\n';
    }
    if (callbacks.on_reset) callbacks.on_reset();
    return drive_exit;
}

} // namespace mcr::app
