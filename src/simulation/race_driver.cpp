#include "mcr/simulation/race_driver.hpp"
#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/fun_extra.hpp"
#include "mcr/simulation/vehicle_collision_extents.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace mcr::simulation {

namespace {
VersusResults make_results(std::span<const RaceDriverSetup> grid) {
    if (grid.empty() || grid.size() > 8) throw std::invalid_argument("invalid race roster");
    std::array<bool, 8> computers{};
    for (std::size_t i = 0; i < grid.size(); ++i)
        computers[i] = grid[i].computer_controlled;
    return VersusResults(std::span(computers).first(grid.size()));
}
} // namespace

RaceDriverSetup make_race_driver(const formats::AsphaltDuellCoursePayloadView& course,
    const formats::AsphaltDuellMeshPayloadView& mesh, std::size_t slot, std::size_t model,
    std::size_t paint, std::int32_t laps, OriginalVehicleParameters parameters) {
    const auto start = course.start_slot(slot);
    if (slot >= 8 || !start || laps < 1 || laps > 8)
        throw std::invalid_argument("invalid race grid slot or lap limit");
    parameters.model_contact_anchors = original_model_contact_anchors(mesh);
    if (!parameters.model_contact_anchors || !apply_original_model_collision_ellipse(parameters, mesh))
        throw std::invalid_argument("invalid race model geometry");
    const auto body = original_vehicle_collision_inputs(mesh, parameters);
    if (!body) throw std::invalid_argument("invalid race collision body");
    RaceDriverSetup driver{};
    driver.model = model;
    driver.paint = paint;
    driver.parameters = parameters;
    driver.collision = *body;
    driver.car = make_original_vehicle_start_state(*start, mesh);
    driver.car.current_health = driver.car.max_health = parameters.max_health;
    driver.car.speed = parameters.setup_speed;
    driver.car.face_id = 0;
    driver.route = make_time_trial_config(course, original_model_start_half_extent(mesh),
                                          laps, parameters.max_health);
    return driver;
}

OriginalVersusCpuRoster make_versus_roster(
    std::size_t computers, std::uint32_t money, std::uint32_t seed) {
    constexpr std::array<std::uint32_t, 7> slots{1, 2, 3, 4, 5, 6, 7};
    if (computers > slots.size()) throw std::invalid_argument("invalid Versus computer count");
    auto roster = original_versus_cpu_roster({std::span(slots).first(computers), {}, 0, 0, money, seed});
    if (!roster) throw std::invalid_argument("invalid Versus roster configuration");
    return std::move(*roster);
}

RaceDriverSetup make_versus_cpu(
    const formats::AsphaltDuellCoursePayloadView& course,
    const formats::AsphaltDuellMeshPayloadView& mesh, const OriginalVersusCpuParticipant& row,
    CpuDifficulty difficulty, std::int32_t laps) {
    // 0x42003f..65 subtracts one armor level only for an Easy computer.
    const auto parameters = OriginalVehicleParameters::from_model_index(
        row.model_index, row.motor, row.tires,
        static_cast<int>(row.armor) - (difficulty == CpuDifficulty::easy));
    auto driver = make_race_driver(course, mesh, row.participant_slot, row.model_index,
                                   row.paint_variant, laps, parameters);
    driver.controller = original_cpu_parameters(row.profile_id, difficulty);
    if (!driver.controller) throw std::invalid_argument("invalid CPU controller profile");
    driver.computer_controlled = true;
    driver.front_ids = row.front_ids;
    driver.rear_id = row.rear_id;
    driver.extra_id = row.extra_id;
    driver.car.fun_ram_booster_source = row.special_id == 0;
    // The first qualifying start-line crossing loads the purchased capacities.
    auto& inventory = driver.inventory;
    for (std::size_t j = 0; j < inventory.front.size(); ++j) {
        const auto id = row.front_ids[j];
        if (id >= 0)
            inventory.front[j] = {row.front_levels[j], fun_front_capacity_per_level.at(id), 0};
    }
    inventory.rear_factor = row.rear_level;
    inventory.rear_multiplier = row.rear_id >= 0;
    inventory.extra_capacity = row.extra_level;
    inventory.special_capacity = row.special_id == 1;
    return driver;
}

RaceDrivers::RaceDrivers(const CourseCollisionWorld& world, std::span<const RaceDriverSetup> grid,
                         OpponentCourseNavigation navigation)
    : world_(world), results_(make_results(grid)), rear_(world.world_half_extent(), &cosmetics_.state()),
      pickups_(world_, &rear_.object_clock()),
      attribution_(grid.size()),
      navigation_(std::move(navigation)) {
    for (const auto& driver : grid) {
        if (!driver.collision.valid() || driver.route.route_length != grid.front().route.route_length)
            throw std::invalid_argument("invalid collision body or mismatched course");
        controllers_.emplace_back();
        if (driver.controller) {
            if (!driver.computer_controlled || navigation_.links.empty())
                throw std::invalid_argument("invalid live controller setup");
            controllers_.back().emplace(*driver.controller, driver.parameters);
        }
        models_.push_back(driver.model);
        paints_.push_back(driver.paint);
        combat_.emplace_back(world_);
        combat_.back().reset(driver.front_ids, static_cast<std::uint8_t>(cars_.size()));
        cars_.push_back(driver.car);
        cars_.back().lateral_threshold = driver.parameters.max_lat_accel; // 0x40d6a8
        inventory_.push_back(driver.inventory);
        // 0x40362d..0x403699 builds each slot from definition bytes
        // +6, +4, +5 and the nonzero interval at +0x24, respectively.
        auto& slots = front_.emplace_back();
        for (std::size_t j = 0; j < slots.size(); ++j) {
            const auto* row = fun_front_weapon_definition(driver.front_ids[j]);
            if (row)
                slots[j] = {true, row->homing, row->reflects_from_edges, row->follows_ground,
                            row->trigger_interval > 0};
        }
        parameters_.push_back(driver.parameters);
        sessions_.emplace_back(driver.route);
    }
    // Finish allocating storage before borrowing any member or parameter.
    for (std::uint8_t i = 0; i < grid.size(); ++i) {
        cars_[i].fun_self_index = i;
        actions_[i].front_ids = grid[i].front_ids;
        actions_[i].rear_id = grid[i].rear_id;
        actions_[i].extra_id = grid[i].extra_id;
        rear_targets_.push_back({i, cars_[i], parameters_[i], inventory_[i]});
        updates_.push_back({{i, &cars_[i], &inventory_[i], grid[i].collision}, parameters_[i]});
        updates_.back().reapply_each_tick = grid[i].computer_controlled;
    }
}

void RaceDrivers::initialize_objects(std::uint32_t& rng, PickupObserver observer) {
    if (objects_initialized_ || tick_ != -1)
        throw std::logic_error("Versus objects must be initialized once before the first tick");
    std::array<formats::AsphaltDuellCoursePoint, 8> positions{};
    for (std::size_t i = 0; i < size(); ++i)
        positions[i] = {float(cars_[i].pos_x), float(cars_[i].pos_y), float(cars_[i].pos_z)};
    pickups_.initialize_versus(std::span(positions).first(size()), rng, observer);
    if (!course_objects_.allocate(world_.hazards(), rear_.object_clock(), cosmetics_.state()))
        throw std::runtime_error("Versus static object allocation refused");
    course_objects_.apply(world_, rear_.object_clock());
    objects_initialized_ = true;
}

CpuObservation RaceDrivers::observe_cpu(std::size_t i) const {
    const auto& session = sessions_.at(i);
    const auto& d = session.driver();
    auto o = cpu_observation(cars_[i], parameters_[i], d.last_segment, d.checkpoint_progress,
                             session.green());
    if (tick_ < 0) o.up = {}; // first publication by motion at 0x409537
    auto& t = o.tactics;
    t.course_field_3f68 = session.config().route_length;
    t.course_route_count_3f50 = static_cast<std::int32_t>(navigation_.links.size());
    t.course_route_records_3e98 = navigation_.route_records;
    // Original coordinator arena, VA 0x21a614 for row zero in the
    // canonical runs. Only the low 14 bits enter the setup calculation.
    t.vehicle_pointer_low14 = (0x2614U + 0xbb8U * i) & 0x3fffU;
    t.vehicle_field_acc = d.route_remaining;
    t.vehicle_field_964 = static_cast<std::int32_t>(inventory_[i].rear_remaining);
    t.vehicle_rear_id = actions_[i].rear_id;
    t.vehicle_extra_id = actions_[i].extra_id;
    t.vehicle_extra_charges = static_cast<std::int32_t>(inventory_[i].extra_remaining);
    t.vehicle_field_a38 = actions_[i].rear_ack;
    t.vehicle_field_ad3 = session.controls_locked();
    o.front = front_[i];
    for (std::size_t j = 0; j < o.front.size(); ++j)
        o.front[j].available = o.front[j].available && inventory_[i].front[j].remaining > 0;
    return o;
}

void RaceDrivers::update_equipment(OriginalSmokePool* smoke) {
    rear_update_ = {};
    auto& manager = combat_.front().world();
    std::array<FunFrontProjectileWorld::Target, 7> targets{};
    for (std::size_t i = 0; i < size(); ++i) {
        auto& update = updates_[i];
        if (i) targets[i-1] = {&cars_[i], &parameters_[i], &inventory_[i], update.member.id};
        auto& actions = actions_[i];
        // Human inputs are polled every sixth tick. The CPU latch is
        // published every tick, including holds. Both use the same edges.
        const auto sample_tick = update.reapply_each_tick ? 0 : tick_;
        auto& car = cars_[i];
        const bool jammed = car.emp.mask != 0;
        const auto first_cue = cues_.events().size();
        const std::array position{static_cast<float>(car.pos_x), static_cast<float>(car.pos_y)};
        const bool rear = actions.rear.step(sample_tick, update.input.buttons & 16U, jammed);
        const bool extra = actions.extra.step(sample_tick, update.input.buttons & 8U, jammed);
        if (rear) {
            const auto deployed = rear_.deploy(car, inventory_[i], update.member.id, actions.rear_id, rear);
            emit_rear_cues(&cues_, deployed, actions.rear_id, position, tick_);
            actions.rear_ack |= deployed.charge_consumed; // 0x40b1e5
            rear_update_.mine_created |= deployed.mine_created;
            rear_update_.charge_consumed |= deployed.charge_consumed;
            rear_update_.object_evicted |= deployed.object_evicted;
            rear_update_.pool_refused |= deployed.pool_refused;
        }
        if (activate_fun_jumpjet(car, inventory_[i], actions.extra_id, extra))
            emit_single_cue(&cues_, audio::CombatCue::jumpjet, tick_, position);
        (void)activate_fun_nitro(car, inventory_[i], actions.extra_id, extra);
        std::array<bool, 3> held{};
        for (std::size_t j = 0; j < held.size(); ++j)
            held[j] = (update.input.buttons & (1U << j)) != 0;
        auto& edges = combat_[i].trigger();
        if (!update.reapply_each_tick) held = edges.sample(tick_, held);
        const auto prior = inventory_[i].front;
        combat_[i].world().launch_into(manager, cars_[i], sessions_[i].config().probe_half_extent,
                                       inventory_[i], held, edges.advance(held), smoke);
        emit_front_fire_cues(&cues_, prior, inventory_[i].front, actions.front_ids, tick_);
        for (auto& cue : cues_.mutable_events().subspan(first_cue)) {
            cue.source_participant = static_cast<std::uint8_t>(i);
            if (cue.cue == audio::CombatCue::front_fire) {
                cue.position = position;
                cue.has_position = true;
            }
        }
    }
    manager.advance(cars_[0], parameters_[0], inventory_[0],
                    std::span(targets).first(size()-1), smoke);
    emit_ordered_projectile_cues(&cues_, manager.cue_requests(), tick_);
    resolve_projectile_cue_sounds(cues_, cosmetics_.state());
    attribution_.observe(manager.hits());
    collected_ = {};
    if (objects_initialized_ || !rear_.mines().empty()) {
        const auto entries = course_objects_.pass_entries(rear_.object_clock(), world_.world_half_extent());
        rear_.contact_pass(rear_targets_, rear_update_, &pickups_, &collected_, nullptr, nullptr, entries);
        for (std::size_t j = 0; j < collected_.contacts.size(); ++j)
            actions_[collected_.participants[j]].events[collected_.contacts[j].definition == 9].collect();
        emit_rear_cues(&cues_, rear_update_, std::nullopt, {}, tick_);
        for (std::size_t j = 0; j < rear_update_.cluster_expirations.size(); ++j)
            manager.spawn_cluster(rear_update_.cluster_expirations[j], rear_update_.cluster_deployers[j]);
        rear_.object_clock().pool.tick([](auto, auto) {});
        for (const auto& hit : rear_update_.contacts)
            if (hit.damage_applied) attribution_.observe_attacker(hit.victim, hit.deployer);
    }
}

FunVehicleCollisionReport RaceDrivers::step(std::span<const RaceRequest> requests,
                                            SkidMarkPool* marks, OriginalSmokePool* smoke) {
    if (requests.size() != cars_.size()) throw std::invalid_argument("missing driver request");
    std::array<CpuVehicle, 8> participants{};
    for (std::size_t i = 0; i < cars_.size(); ++i)
        participants[i] = cpu_vehicle(cars_[i], parameters_[i]);
    // VA 0x420250 precedes every motion call. Each computer driver gets
    // one call, including held commands on the three intervening ticks.
    for (auto& update : updates_) {
        const auto i = update.member.id;
        const auto& request = requests[i];
        if (request.source && (!update.reapply_each_tick || controllers_[i]))
            throw std::invalid_argument("conflicting decision sources");
        const RaceObservation observation{tick_, i, tick_ < 0 || tick_ % 4 == 0,
            cars_[i].car_active, cars_[i].forward_x, sessions_[i].driver().checkpoint_progress};
        if (request.clear_contact) {
            if (controllers_[i] || !update.reapply_each_tick || !observation.refresh)
                throw std::invalid_argument("invalid recorded contact effect");
            cars_[i].original_contact_latched = false;
        }
        if (controllers_[i]) {
            update.input = controllers_[i]->decide(observation.refresh, observe_cpu(i),
                std::span(participants).first(cars_.size()), i, navigation_);
            if (observation.refresh && decision(i).vehicle_field_a38_consumed)
                actions_[i].rear_ack = false;
            if (observation.refresh && decision(i).contact_latch_consumed)
                cars_[i].original_contact_latched = false;
        } else {
            update.input = request.source ? request.source->command(observation) : request.input;
            // 0x403d61 consumes a pending rear acknowledgement on any refresh,
            // including the recorded-command and substitution paths.
            if (update.reapply_each_tick && observation.refresh) actions_[i].rear_ack = false;
        }
        if ((update.input.buttons & ~31U) || !(std::abs(update.input.steering) <= 1.0F) ||
            !(std::abs(update.input.throttle) <= 1.0F))
            throw std::invalid_argument("unsupported race command");
    }
    for (auto& update : updates_) {
        auto& car = *update.member.car;
        auto& session = sessions_[update.member.id];
        advance_fun_damage_clock(car);
        if (tick_ >= 0) {
            (void)session.begin_tick();
            const bool was_active = car.car_active;
            update.motion = session.pre_step(car, update.input) ? FunMotion::drive : FunMotion::inactive;
            if (!was_active && car.car_active) attribution_.clear(update.member.id);
        }
    }
    for (auto& d : updates_) d.skid_marks = marks;
    if (smoke) smoke->reserve_participant_emitters(size());
    for (auto& d : updates_) d.smoke = smoke;
    auto report = step_fun_vehicles(world_, updates_, true, attribution_, nullptr, nullptr,
                                    &cosmetics_.state());
    for (auto& d : updates_) d.skid_marks = nullptr;
    for (auto& d : updates_) d.smoke = nullptr;
    cues_.clear();
    for (auto& update : updates_)
        if (update.motion == FunMotion::drive)
            for (auto& event : actions_[update.member.id].events)
                --event.timer; // 0x4095e9..fe, movement only
    if (tick_ >= 0) {
        for (const auto& cue : report.cues) {
            if (cue.kind == FunVehicleCollisionCue::Kind::shield)
                emit_single_cue(&cues_, audio::CombatCue::shield_block, tick_, cue.position);
            else emit_collision_spark_cue(&cues_, tick_, cue.position, cue.intensity);
        }
        update_equipment(smoke);
    } else if (objects_initialized_) {
        // The neutral initialization pass ages the initial pool once before
        // tick 0 (0x4204ec, 0x40fa62..66). Later deployments age on creation.
        rear_.object_clock().pool.tick([](auto, auto) {});
    }
    for (std::size_t i = 0; i < cars_.size(); ++i) {
        if (tick_ < 0) cars_[i].tick = 0;
        else {
            if (updates_[i].motion == FunMotion::inactive) {
                ++cars_[i].tick;
                if (i == 0 && smoke) smoke->step_lifetimes(1);
            }
            const auto laps = sessions_[i].driver().laps_started;
            const bool active = cars_[i].car_active;
            sessions_[i].post_step(cars_[i]);
            if (active && !cars_[i].car_active) {
                // 0x4205a2..ef runs before the checkpoint update.
                if (laps < sessions_[i].config().laps && !sessions_[i].controls_locked())
                    results_.record_destruction(i, attribution_.source(i));
                emit_single_cue(&cues_, audio::CombatCue::destruction, tick_,
                    std::array{float(cars_[i].pos_x), float(cars_[i].pos_y)});
            }
            // 0x40cd75..0x40cdb8. The next decision sees the refill.
            const auto next_lap = sessions_[i].driver().laps_started;
            if (next_lap != laps) {
                if (next_lap == sessions_[i].config().laps && size() > 1) {
                    // 0x40cc4c..0x40cd1f precedes this tick's rank publication.
                    const auto rank = results_.finish_sound_rank(i);
                    const std::array position{float(cars_[i].pos_x), float(cars_[i].pos_y)};
                    if (rank < size() - 1)
                        emit_segment_tracked_cue(&cues_, tick_, position, rank, static_cast<int>(size()));
                    else
                        emit_single_cue(&cues_, audio::CombatCue::finish, tick_, position);
                }
                refill_fun_equipment(inventory_[i]);
            }
        }
    }
    // The per-car smoke pass follows destruction, including aging on inactive cars.
    if (tick_ >= 0) {
        for (auto& car : cars_) car.step_damage_smoke(&cosmetics_.state());
    }
    update_race_movement_scales(sessions_, parameters_);
    if (tick_ >= 0) {
        std::array<VersusResultDriverState, 8> finish{};
        for (std::size_t i = 0; i < size(); ++i) {
            const auto& session = sessions_[i];
            finish[i] = {session.driver().laps_started, session.config().laps, session.controls_locked(),
                         session.driver().route_remaining};
        }
        results_.update(std::span(finish).first(size()));
    }
    ++tick_;
    return report;
}

} // namespace mcr::simulation
