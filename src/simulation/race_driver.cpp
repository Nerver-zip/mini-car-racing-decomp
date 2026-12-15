#include "mcr/simulation/race_driver.hpp"
#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/fun_extra.hpp"
#include "mcr/simulation/original_camera_anchor.hpp"
#include "mcr/simulation/vehicle_collision_extents.hpp"

#include <bit>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace mcr::simulation {

namespace {
// FUN_0040d440 0x40d751..9d builds +0xabd from the signed ID and
// capacity per level. Neither remaining charges nor extra slots affect it.
bool lap_refill_sound(const RaceDriverSetup& driver) {
    for (std::size_t i = 0; i < driver.front_ids.size(); ++i)
        if (driver.front_ids[i] >= 0 &&
            std::bit_cast<std::int32_t>(driver.inventory.front[i].multiplier) > 0)
            return true;
    return driver.rear_id >= 0 && std::bit_cast<std::int32_t>(driver.inventory.rear_multiplier) > 0;
}

VersusResults make_results(std::span<const RaceDriverSetup> grid) {
    if (grid.empty() || grid.size() > 8) throw std::invalid_argument("invalid race roster");
    std::array<bool, 8> computers{};
    for (std::size_t i = 0; i < grid.size(); ++i)
        computers[i] = grid[i].computer_controlled;
    return VersusResults(std::span(computers).first(grid.size()));
}
} // namespace

RaceDriverSetup make_race_driver(const formats::AsphaltDuellCoursePayloadView& course,
    const formats::AsphaltDuellMeshPayloadView& mesh, std::size_t participant, std::size_t model,
    std::size_t paint, std::int32_t laps, OriginalVehicleParameters parameters,
    const VersusGridState& starts) {
    const auto slot = starts.slots.at(participant);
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
    driver.debris_groups.fill(false);
    for (std::size_t i = 0; i < mesh.face_count; ++i) {
        const auto group = mesh.component_group_id(i);
        if (!group) throw std::invalid_argument("missing vehicle component groups");
        if (*group >= 1 && *group <= driver.debris_groups.size())
            driver.debris_groups[*group - 1] = true;
    }
    driver.parameters = parameters;
    driver.collision = *body;
    driver.car = make_original_vehicle_start_state(*start, mesh);
    driver.car.current_health = driver.car.max_health = parameters.max_health;
    driver.car.speed = parameters.setup_speed;
    const auto& prior = starts.drivers[participant];
    driver.car.face_id = prior.face;
    driver.car.original_contact_up = prior.up;
    driver.car.barrier_longitudinal = prior.barrier_longitudinal;
    driver.car.oil_spin_dir = prior.oil_spin_dir;
    driver.car.original_contact_up_valid = true;
    driver.previous_route = prior.controller;
    driver.previous_render_anchor = prior.render_anchor;
    driver.route = make_time_trial_config(course, original_model_start_half_extent(mesh),
                                          laps, parameters.max_health);
    driver.route.initial_segment_t = prior.last_segment_t;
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
    CpuDifficulty difficulty, std::int32_t laps, const VersusGridState& starts) {
    // 0x42003f..65 subtracts one armor level only for an Easy computer.
    const auto parameters = OriginalVehicleParameters::from_model_index(
        row.model_index, row.motor, row.tires,
        static_cast<int>(row.armor) - (difficulty == CpuDifficulty::easy),
        course.course_theme());
    auto driver = make_race_driver(course, mesh, row.participant_slot, row.model_index,
                                   row.paint_variant, laps, parameters, starts);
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
                         OpponentCourseNavigation navigation, FunCosmeticRng* cosmetics)
    : world_(world), results_(make_results(grid)), cosmetics_(cosmetics ? *cosmetics : local_cosmetics_),
      rear_(world.world_half_extent(), &cosmetics_.state()),
      pickups_(world_, &rear_.object_clock()),
      attribution_(grid.size()),
      navigation_(std::move(navigation)) {
    std::size_t particle_slots = 0;
    for (const auto& driver : grid) {
        debris_.push_back(make_destruction_ring(driver.debris_groups));
        particle_slots += debris_.back().size();
        if (particle_slots > 120) throw std::invalid_argument("oversized debris manager");
        if (!driver.collision.valid() || driver.route.route_length != grid.front().route.route_length)
            throw std::invalid_argument("invalid collision body or mismatched course");
        controllers_.emplace_back();
        if (driver.controller) {
            if (!driver.computer_controlled || navigation_.links.empty())
                throw std::invalid_argument("invalid live controller setup");
            controllers_.back().emplace(*driver.controller, driver.parameters, driver.previous_route);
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
        render_anchors_[i] = grid[i].previous_render_anchor;
        actions_[i].lap_refill_sound = lap_refill_sound(grid[i]);
        actions_[i].front_ids = grid[i].front_ids;
        actions_[i].rear_id = grid[i].rear_id;
        actions_[i].extra_id = grid[i].extra_id;
        rear_targets_.push_back({i, cars_[i], parameters_[i], inventory_[i]});
        updates_.push_back({{i, &cars_[i], &inventory_[i], grid[i].collision}, parameters_[i]});
        if (grid[i].computer_controlled)
            updates_.back().poll = ControlPoll::every_tick;
        updates_.back().wheels = WheelEffects::deferred;
    }
}

void RaceDrivers::carry_grid(const VersusStanding& standing, VersusGridState& next) const {
    const auto id = standing.participant;
    next.slots[id] = standing.place;
    auto& carry = next.drivers[id];
    carry.face = cars_[id].published_face_id();
    carry.up = cars_[id].original_contact_up;
    carry.barrier_longitudinal = cars_[id].barrier_longitudinal;
    carry.oil_spin_dir = cars_[id].oil_spin_dir;
    carry.last_segment_t = sessions_[id].driver().last_segment_t;
    carry.render_anchor = render_anchors_[id];
    // Scripted opponents count as CPU finishers but have no live route memory.
    if (const auto& controller = controllers_[id]) {
        const auto& cpu = controller->state();
        carry.controller = {cpu.path, cpu.nearby_count, cpu.nearest};
    }
}

std::vector<VersusResultRow> RaceDrivers::settle_versus(
    OriginalVersusCpuRoster& roster, VersusGridState& next) const {
    if (roster.computers.size() >= size())
        throw std::logic_error("mismatched Versus roster");
    const auto humans = size() - roster.computers.size();
    auto rows = circuit_results(next);
    for (const auto &[standing, award] : rows) {
        if (standing.computer_controlled != (standing.participant >= humans))
            throw std::logic_error("mismatched Versus owner");
        if (standing.computer_controlled)
            advance_versus_cpu(roster.computers.at(standing.participant - humans), award.credits());
    }
    return rows;
}

std::vector<VersusResultRow> RaceDrivers::circuit_results(VersusGridState& next) const {
    std::vector<VersusResultRow> rows;
    for (const auto& standing : results_.result_rows(!results_.race_finished())) {
        const auto id = standing.participant;
        const auto award = results_.award(standing, pickup_event(id, false).count);
        carry_grid(standing, next);
        rows.push_back({standing, award});
    }
    return rows;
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
    if (tick_ < 0 && !cars_[i].original_contact_up_valid) o.up = {}; // first write at 0x409537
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
        // 0x4203b0 and 0x40af38 skip inactive and jammed cars without
        // advancing +0x8a0. Use the post-motion latch, since +0xad3
        // clears +0x89c even when a CPU continues requesting actions.
        auto& car = cars_[i];
        if (!car.car_active || car.emp.mask) continue;
        const auto first_cue = cues_.events().size();
        const std::array position{static_cast<float>(car.pos_x), static_cast<float>(car.pos_y)};
        const auto pressed = car.ctrl_buttons & ~car.previous_action_buttons;
        const bool rear = (pressed & 16U) != 0;
        const bool extra = (pressed & 8U) != 0;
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
        std::array<bool, 3> held{}, edges{};
        for (std::size_t j = 0; j < held.size(); ++j) {
            held[j] = (car.ctrl_buttons & (1U << j)) != 0;
            edges[j] = (pressed & (1U << j)) != 0;
        }
        const auto prior = inventory_[i].front;
        combat_[i].world().launch_into(manager, car, sessions_[i].config().probe_half_extent,
                                       inventory_[i], held, edges, smoke);
        car.previous_action_buttons = car.ctrl_buttons; // 0x40b446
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
    impacts_.add(manager.hits());
    impacts_.add_terrain(manager.expired());
    emit_ordered_projectile_cues(&cues_, manager.cue_requests(), tick_);
    resolve_projectile_cue_sounds(cues_, cosmetics_.state());
    collected_ = {};
    if (objects_initialized_ || !rear_.mines().empty()) {
        const auto entries = course_objects_.pass_entries(rear_.object_clock(), world_.world_half_extent());
        rear_.contact_pass(rear_targets_, rear_update_, &pickups_, &collected_, nullptr, nullptr, entries);
        for (const auto& spawn : rear_update_.impact_spawns)
            impacts_.add_world(spawn.slot, spawn.position, spawn.layer);
        for (std::size_t j = 0; j < collected_.contacts.size(); ++j)
            actions_[collected_.participants[j]].events[collected_.contacts[j].definition == 9].collect();
        emit_rear_cues(&cues_, rear_update_, std::nullopt, {}, tick_);
        for (std::size_t j = 0; j < rear_update_.cluster_expirations.size(); ++j)
            manager.spawn_cluster(rear_update_.cluster_expirations[j], rear_update_.cluster_deployers[j]);
        rear_.object_clock().pool.tick([](auto, auto) {});
    }
}

void RaceDrivers::publish_render_anchors() noexcept {
    // The active mesh pass skips destroyed cars. The later camera pass
    // (0x421610..65d) rewrites +0xb68 for every local view, even then.
    // Attached effects read that value on the following rendered frame.
    for (std::size_t i = 0; i < size(); ++i) {
        const auto& car = cars_[i];
        if (results_.computer_controlled(i)) {
            if (car.car_active) render_anchors_[i] = fun_render_anchor(car, parameters_[i]);
            continue;
        }
        const auto& model = parameters_[i].model_contact_anchors;
        const auto anchor = original_race_camera_anchor(
            {car.pos_x, car.pos_y, car.pos_z}, {car.forward_x, car.forward_y, car.forward_z},
            model ? model->center_offset : 0.F);
        if (anchor) render_anchors_[i] = {(*anchor)[0], (*anchor)[1], (*anchor)[2]};
    }
}

FunVehicleCollisionReport RaceDrivers::step(std::span<const RaceRequest> requests,
                                            SkidMarkPool* marks, OriginalSmokePool* smoke,
                                            const SkidEmitter& emit_skid) {
    if (requests.size() != cars_.size()) throw std::invalid_argument("missing driver request");
    // Network requests are applied before controllers and inactive-car checks.
    // The intervening three ticks retain the latched values, including recovery
    // smoothing. Reapplying the same input on every tick would blend it again.
    for (std::size_t i = 0; i < size(); ++i) {
        const auto &request = requests[i];
        if (!request.network && !request.retire)
            continue;
        if (!request.network || updates_[i].poll == ControlPoll::every_tick || request.source ||
            request.clear_contact)
            throw std::invalid_argument("invalid network control source");
        updates_[i].poll = ControlPoll::delivered;
        if (tick_ < 0 || tick_ % 4 != 0 || sessions_[i].retired())
            continue;
        if (request.retire) {
            // 0x44816d..198, 0x4233f0. A dropped driver receives no kill credit.
            if (cars_[i].car_active) {
                (void)apply_fun_projectile_damage(cars_[i], inventory_[i], 1'000'000);
                record_fun_damage_penalty(cars_[i], -1, i);
            }
            sessions_[i].retire();
            results_.retire(i);
        } else {
            latch_original_vehicle_controls(cars_[i], request.input);
        }
    }
    std::array<CpuVehicle, 8> participants{};
    for (std::size_t i = 0; i < cars_.size(); ++i)
        participants[i] = cpu_vehicle(cars_[i], parameters_[i]);
    // VA 0x420250 precedes every motion call. Each computer driver gets
    // one call, including held commands on the three intervening ticks.
    for (auto& update : updates_) {
        const auto i = update.member.id;
        const auto& request = requests[i];
        if (request.source && (update.poll != ControlPoll::every_tick || controllers_[i]))
            throw std::invalid_argument("conflicting decision sources");
        const RaceObservation observation{tick_, i, tick_ < 0 || tick_ % 4 == 0,
            cars_[i].car_active, cars_[i].forward_x, sessions_[i].driver().checkpoint_progress};
        if (request.clear_contact) {
            if (controllers_[i] || update.poll != ControlPoll::every_tick || !observation.refresh)
                throw std::invalid_argument("invalid recorded contact effect");
            cars_[i].original_contact_latched = false;
        }
        if (controllers_[i]) {
            update.input = controllers_[i]->decide(observation.refresh, observe_cpu(i),
                std::span(participants).first(cars_.size()), i, navigation_);
            if (observation.refresh && decision(i).stuck_damage) {
                // FUN_00403df0 calls the damage routine before the motion
                // pass decrements +0xb0c. This hit cannot consume a shield.
                (void)apply_fun_projectile_damage(cars_[i], inventory_[i], 1);
                record_fun_damage_penalty(cars_[i], -1, i);
            }
            if (observation.refresh && decision(i).vehicle_field_a38_consumed)
                actions_[i].rear_ack = false;
            if (observation.refresh && decision(i).contact_latch_consumed)
                cars_[i].original_contact_latched = false;
        } else {
            update.input = request.source ? request.source->command(observation) : request.input;
            // 0x403d61 consumes a pending rear acknowledgement on any refresh,
            // including the recorded-command and substitution paths.
            if (update.poll == ControlPoll::every_tick && observation.refresh)
                actions_[i].rear_ack = false;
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
            update.motion = session.pre_step(car, update.input, update.poll) ? FunMotion::drive
                                                                             : FunMotion::inactive;
            if (!was_active && car.car_active) attribution_.clear(update.member.id);
        }
    }
    if (smoke && tick_ == 0) smoke->start_versus(size());
    auto report = step_fun_vehicles(world_, updates_, true, attribution_, nullptr, nullptr,
                                    &cosmetics_.state());
    cues_.clear();
    // FUN_004201b0, 0x420344..72. Barrier sparks are world records
    // with the depth flag clear, before the equipment and burst passes.
    for (const auto& car : cars_) {
        if (car.collision_spark_this_tick)
            impacts_.add_world(11U, car.collision_spark_position,
                               static_cast<std::uint8_t>(car.current_layer), false);
        // 0x409d78..d5 requests a positional voice for every driver.
        if (tick_ >= 0 && car.barrier_sound_this_tick) {
            CombatCueEvent event{audio::CombatCue::collision_barrier, -1,
                                 static_cast<std::uint64_t>(tick_), true,
                                 {float(car.pos_x), float(car.pos_y)}};
            event.volume = car.barrier_sound_level;
            event.source_participant = car.fun_self_index;
            cues_.push(event);
        }
    }
    for (const auto& update : updates_) {
        if (update.motion != FunMotion::drive) continue;
        // 0x4095e9..fe decrements the timers in the movement pass only.
        auto& actions = actions_[update.member.id];
        for (auto& event : actions.events) --event.timer;
        --actions.last_lap;
        --actions.attack.timer;
    }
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
    // FUN_004103a0 at 0x4204cf ages the old rings before any new bursts.
    for (auto& ring : debris_) {
        for (auto& p : ring) {
            if (!p.active) continue;
            render::integrate_destruction_particle(p, world_.course_theme());
            render::retire_destruction_particle(p, world_.sample_heightfield(p.x, p.y));
        }
    }
    for (std::size_t i = 0; i < cars_.size(); ++i) {
        if (tick_ < 0) {
            cars_[i].tick = 0;
        } else {
            if (updates_[i].motion == FunMotion::inactive) ++cars_[i].tick;
            const auto laps = sessions_[i].driver().laps_started;
            const bool active = cars_[i].car_active;
            sessions_[i].post_step(cars_[i], checkpoint_query_);
            // 0x420548..59d consumes the shared cosmetic stream and adds
            // one world sprite at the previous +0xb68, also for CPUs.
            if (active && !cars_[i].car_active) {
                emit_fun_destruction(cars_[i], render_anchors_[i], tick_, cosmetics_.state(),
                                     impacts_, debris_[i]);
                inventory_[i].special_remaining = 0; // 0x40d406
                // 0x4205a2..ef runs before the checkpoint update.
                // +0xa0c is the final accepted cause, including terrain,
                // false starts and uncredited recovery damage (0x4205a2).
                const auto cause = cars_[i].fun_last_damage_source;
                if (cause >= 0 && laps < sessions_[i].config().laps && !sessions_[i].controls_locked()) {
                    const auto source = static_cast<std::size_t>(cause);
                    if (source != i && source < size())
                        actions_[source].attack.collect(); // 0x4205bc..d7, event 1
                    results_.record_destruction(i, source);
                }
                emit_single_cue(&cues_, audio::CombatCue::destruction, tick_,
                    std::array{float(cars_[i].pos_x), float(cars_[i].pos_y)});
            }
            // 0x40cd75..0x40cdb8. The next decision sees the refill.
            const auto next_lap = sessions_[i].driver().laps_started;
            if (next_lap != laps) {
                if (next_lap == sessions_[i].config().laps - 1)
                    actions_[i].last_lap = 180; // 0x40cc2b..46, 3 * 120 / 2
                if (next_lap == sessions_[i].config().laps && size() > 1) {
                    // 0x40cc4c..0x40cd1f precedes this tick's rank publication.
                    const auto rank = results_.finish_sound_rank(i);
                    const std::array position{float(cars_[i].pos_x), float(cars_[i].pos_y)};
                    if (rank < size() - 1)
                        emit_segment_tracked_cue(&cues_, tick_, position, rank, static_cast<int>(size()));
                    else
                        emit_single_cue(&cues_, audio::CombatCue::finish, tick_, position);
                } else if (next_lap != sessions_[i].config().laps && actions_[i].lap_refill_sound) {
                    // 0x40cd21..58 includes the initial line crossing.
                    emit_single_cue(&cues_, audio::CombatCue::ammo_pickup, tick_,
                                    std::array{float(cars_[i].pos_x), float(cars_[i].pos_y)});
                }
                refill_fun_equipment(inventory_[i]);
            }
        }
    }
    // The per-car smoke pass follows destruction, including aging on inactive cars.
    if (tick_ >= 0) {
        // 0x420618 ages all trails together even if P0 is inactive. Projectiles
        // publish before this call, wheels after it at 0x420653.
        if (smoke) smoke->step_lifetimes();
        for (auto& car : cars_) {
            if (car.car_active)
                emit_original_wheel_effects(car, world_, marks, smoke,
                    OriginalSmokePool::kWheelCount * car.fun_self_index, tick_);
        }
        // FUN_0040b460 skips the wheel pass for destroyed drivers. Its
        // raster draws (0x40b680) precede low-health smoke (0x40b770).
        const auto segments = marks && emit_skid ? marks->take_emitted_segments()
                                                : std::vector<SkidMarkSegment>{};
        for (auto& car : cars_) {
            if (car.car_active) {
                for (const auto& segment : segments)
                    if (segment.participant_index == car.fun_self_index)
                        emit_skid(segment, cosmetics_.state());
            }
            car.step_damage_smoke(&cosmetics_.state());
        }
        impacts_.step();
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
