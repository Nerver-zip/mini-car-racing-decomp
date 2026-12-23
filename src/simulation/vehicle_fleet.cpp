#include "mcr/simulation/vehicle_fleet.hpp"
#include "mcr/simulation/fun_extra.hpp"
#include "mcr/simulation/original_camera_anchor.hpp"
#include "mcr/simulation/vehicle_collision_extents.hpp"

#include <bit>
#include <stdexcept>

namespace mcr::simulation {
namespace {
// FUN_0040d440 0x40d751..9d builds +0xabd from the signed ID and
// capacity per level. Neither remaining charges nor extra slots affect it.
bool lap_refill_sound(const RaceDriverSetup &driver) {
    for (std::size_t i = 0; i < driver.front_ids.size(); ++i)
        if (driver.front_ids[i] >= 0 &&
            std::bit_cast<std::int32_t>(driver.inventory.front[i].multiplier) > 0)
            return true;
    return driver.rear_id >= 0 && std::bit_cast<std::int32_t>(driver.inventory.rear_multiplier) > 0;
}

} // namespace

RaceDriverSetup make_fleet_vehicle(const formats::AsphaltDuellCoursePayloadView &course,
                                   const formats::AsphaltDuellMeshPayloadView &mesh,
                                   std::size_t slot, std::size_t model, std::size_t paint,
                                   OriginalVehicleParameters parameters) {
    const auto start = course.start_slot(slot);
    if (slot >= 8 || !start)
        throw std::invalid_argument("invalid race grid slot");
    parameters.model_contact_anchors = original_model_contact_anchors(mesh);
    if (!parameters.model_contact_anchors ||
        !apply_original_model_collision_ellipse(parameters, mesh))
        throw std::invalid_argument("invalid race model geometry");
    const auto body = original_vehicle_collision_inputs(mesh, parameters);
    if (!body)
        throw std::invalid_argument("invalid race collision body");
    RaceDriverSetup driver{};
    driver.model = model;
    driver.paint = paint;
    driver.debris_groups.fill(false);
    for (std::size_t i = 0; i < mesh.face_count; ++i) {
        const auto group = mesh.component_group_id(i);
        if (!group)
            throw std::invalid_argument("missing vehicle component groups");
        if (*group >= 1 && *group <= driver.debris_groups.size())
            driver.debris_groups[*group - 1] = true;
    }
    driver.parameters = parameters;
    driver.collision = *body;
    driver.car = make_original_vehicle_start_state(*start, mesh);
    driver.car.current_health = driver.car.max_health = parameters.max_health;
    driver.car.speed = parameters.setup_speed;
    driver.route.probe_half_extent = original_model_start_half_extent(mesh);
    return driver;
}

VehicleFleet::VehicleFleet(const CourseCollisionWorld &world, std::span<const RaceDriverSetup> grid,
                           FunCosmeticRng *cosmetics)
    : world_(world), cosmetics_(cosmetics ? cosmetics : &local_cosmetics_),
      rear_(world.world_half_extent(), &cosmetics_->state()),
      pickups_(world_, &rear_.object_clock()), attribution_(grid.size()) {
    if (grid.empty() || grid.size() > 8)
        throw std::invalid_argument("invalid race roster");
    std::size_t particle_slots = 0;
    for (const auto &driver : grid) {
        debris_.push_back(make_destruction_ring(driver.debris_groups));
        particle_slots += debris_.back().size();
        if (particle_slots > 120)
            throw std::invalid_argument("oversized debris manager");
        if (!driver.collision.valid() ||
            driver.route.route_length != grid.front().route.route_length)
            throw std::invalid_argument("invalid collision body or mismatched course");
        models_.push_back(driver.model);
        paints_.push_back(driver.paint);
        combat_.emplace_back(world_);
        combat_.back().reset(driver.front_ids, static_cast<std::uint8_t>(cars_.size()));
        cars_.push_back(driver.car);
        cars_.back().lateral_threshold = driver.parameters.max_lat_accel; // 0x40d6a8
        inventory_.push_back(driver.inventory);
        parameters_.push_back(driver.parameters);
    }
    // Finish allocating storage before borrowing any member or parameter.
    for (std::uint8_t i = 0; i < grid.size(); ++i) {
        cars_[i].fun_self_index = i;
        half_extents_[i] = grid[i].route.probe_half_extent;
        computers_[i] = grid[i].computer_controlled;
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

void VehicleFleet::silence() noexcept {
    for (auto &car : cars_) {
        car.barrier_sound_this_tick = false;
        car.collision_spark_this_tick = false;
        car.hazard_sound_count = 0;
    }
}

VehicleFleet::Pose VehicleFleet::pose(std::size_t i) const {
    const auto &car = cars_.at(i);
    return {car.pos_x, car.pos_y, car.pos_z, car.yaw, car.forward_x, car.forward_y};
}

void VehicleFleet::place(std::size_t i, const Pose &pose) {
    auto &car = cars_.at(i);
    car.pos_x = pose.x;
    car.pos_y = pose.y;
    car.pos_z = pose.z;
    car.yaw = pose.yaw;
    car.forward_x = pose.forward_x;
    car.forward_y = pose.forward_y;
}

void VehicleFleet::adopt_streams(const VehicleFleet &other) {
    cosmetics_->state() = other.cosmetics_->state_value();
    for (std::size_t i = 0; i < updates_.size(); ++i) {
        updates_[i].input = other.updates_[i].input;
        updates_[i].motion = other.updates_[i].motion;
        updates_[i].poll = other.updates_[i].poll;
    }
}

std::array<formats::AsphaltDuellCoursePoint, 8> VehicleFleet::positions() const {
    std::array<formats::AsphaltDuellCoursePoint, 8> positions{};
    for (std::size_t i = 0; i < size(); ++i)
        positions[i] = {float(cars_[i].pos_x), float(cars_[i].pos_y), float(cars_[i].pos_z)};
    return positions;
}

void VehicleFleet::place_course_objects() {
    if (!course_objects_.allocate(world_.hazards(), rear_.object_clock(), cosmetics_->state()))
        throw std::runtime_error("Race static object allocation refused");
    course_objects_.apply(world_, rear_.object_clock());
    objects_initialized_ = true;
}

void VehicleFleet::update_equipment(OriginalSmokePool *smoke, FunModeSession *fun,
                                    FunFlagWorld *flags) {
    rear_update_ = {};
    auto &manager = combat_.front().world();
    std::array<FunFrontProjectileWorld::Target, 7> targets{};
    for (std::size_t i = 0; i < size(); ++i) {
        auto &update = updates_[i];
        if (i)
            targets[i - 1] = {&cars_[i], &parameters_[i], &inventory_[i], update.member.id};
        auto &actions = actions_[i];
        // 0x4203b0 and 0x40af38 skip inactive and jammed cars without
        // advancing +0x8a0. Use the post-motion latch, since +0xad3
        // clears +0x89c even when a CPU continues requesting actions.
        auto &car = cars_[i];
        if (!car.car_active || car.emp.mask)
            continue;
        const auto first_cue = cues_.events().size();
        const std::array position{static_cast<float>(car.pos_x), static_cast<float>(car.pos_y)};
        const auto pressed = car.ctrl_buttons & ~car.previous_action_buttons;
        const bool rear = (pressed & 16U) != 0;
        const bool extra = (pressed & 8U) != 0;
        if (rear) {
            if (actions.rear_id >= 0 && !inventory_[i].rear_remaining)
                emit_single_cue(&cues_, audio::CombatCue::empty_weapon, tick_, position);
            const auto deployed =
                rear_.deploy(car, inventory_[i], update.member.id, actions.rear_id, rear);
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
            if (edges[j] && actions.front_ids[j] >= 0 && !inventory_[i].front[j].remaining)
                emit_single_cue(&cues_, audio::CombatCue::empty_weapon, tick_, position);
        }
        const auto prior = inventory_[i].front;
        combat_[i].world().launch_into(manager, car, half_extents_[i], inventory_[i], held, edges,
                                       smoke);
        car.previous_action_buttons = car.ctrl_buttons; // 0x40b446
        emit_front_fire_cues(&cues_, prior, inventory_[i].front, actions.front_ids, tick_);
        for (auto &cue : cues_.mutable_events().subspan(first_cue)) {
            cue.source_participant = static_cast<std::uint8_t>(i);
            if (cue.cue == audio::CombatCue::front_fire) {
                cue.position = position;
                cue.has_position = true;
            }
        }
    }
    manager.advance(cars_[0], parameters_[0], inventory_[0], std::span(targets).first(size() - 1),
                    smoke);
    impacts_.add(manager.hits());
    impacts_.add_terrain(manager.expired());
    emit_ordered_projectile_cues(&cues_, manager.cue_requests(), tick_);
    resolve_projectile_cue_sounds(cues_, cosmetics_->state());
    collected_ = {};
    if (objects_initialized_ || !rear_.mines().empty()) {
        const auto entries =
            course_objects_.pass_entries(rear_.object_clock(), world_.world_half_extent());
        rear_.contact_pass(rear_targets_, rear_update_, &pickups_, &collected_, flags, fun,
                           entries);
        for (const auto &spawn : rear_update_.impact_spawns)
            impacts_.add_world(spawn.slot, spawn.position, spawn.layer);
        for (std::size_t j = 0; j < collected_.contacts.size(); ++j) {
            auto &action = actions_[collected_.participants[j]];
            const bool repair = collected_.contacts[j].definition == 9;
            action.events[repair].collect(fun ? std::optional(fun->mode()) : std::nullopt);
        }
        emit_rear_cues(&cues_, rear_update_, std::nullopt, {}, tick_);
        for (std::size_t j = 0; j < rear_update_.cluster_expirations.size(); ++j)
            manager.spawn_cluster(rear_update_.cluster_expirations[j],
                                  rear_update_.cluster_deployers[j]);
        rear_.object_clock().pool.tick([](auto, auto) {});
    }
}

void VehicleFleet::publish_render_anchors() noexcept {
    // The active mesh pass skips destroyed cars. The later camera pass
    // (0x421610..65d) rewrites +0xb68 for every local view, even then.
    // Attached effects read that value on the following rendered frame.
    for (std::size_t i = 0; i < size(); ++i) {
        const auto &car = cars_[i];
        if (computers_[i]) {
            if (car.car_active)
                render_anchors_[i] = fun_render_anchor(car, parameters_[i]);
            continue;
        }
        const auto &model = parameters_[i].model_contact_anchors;
        const auto anchor = original_race_camera_anchor(
            {car.pos_x, car.pos_y, car.pos_z}, {car.forward_x, car.forward_y, car.forward_z},
            model ? model->center_offset : 0.F);
        if (anchor)
            render_anchors_[i] = {(*anchor)[0], (*anchor)[1], (*anchor)[2]};
    }
}

FunVehicleCollisionReport VehicleFleet::move_and_interact(OriginalSmokePool *smoke,
                                                          FunModeSession *fun,
                                                          FunFlagWorld *flags) {
    if (smoke && tick_ == 0)
        smoke->start_versus(size());
    auto report = step_fun_vehicles(world_, updates_, true, attribution_, nullptr, nullptr,
                                    &cosmetics_->state());
    cues_.clear();
    // FUN_004201b0, 0x420344..72. Barrier sparks are world records
    // with the depth flag clear, before the equipment and burst passes.
    for (const auto &car : cars_) {
        if (car.collision_spark_this_tick)
            impacts_.add_world(11U, car.collision_spark_position,
                               static_cast<std::uint8_t>(car.current_layer), false);
        // 0x409d78..d5 requests a positional voice for every driver.
        if (tick_ >= 0 && car.barrier_sound_this_tick) {
            CombatCueEvent event{audio::CombatCue::collision_barrier,
                                 -1,
                                 static_cast<std::uint64_t>(tick_),
                                 true,
                                 {float(car.pos_x), float(car.pos_y)}};
            event.volume = car.barrier_sound_level;
            event.source_participant = car.fun_self_index;
            cues_.push(event);
        }
    }
    for (const auto &update : updates_) {
        if (update.motion != FunMotion::drive)
            continue;
        // 0x4095e9..fe decrements the timers in the movement pass only.
        auto &actions = actions_[update.member.id];
        for (auto &event : actions.events)
            --event.timer;
        --actions.last_lap;
        --actions.attack.timer;
        --actions.lapping.timer;
    }
    if (tick_ >= 0) {
        for (const auto &cue : report.cues) {
            if (cue.kind == FunVehicleCollisionCue::Kind::shield)
                emit_single_cue(&cues_, audio::CombatCue::shield_block, tick_, cue.position);
            else
                emit_collision_spark_cue(&cues_, tick_, cue.position, cue.intensity);
        }
        update_equipment(smoke, fun, flags);
    } else if (objects_initialized_) {
        // The neutral initialization pass ages the initial pool once before
        // tick 0 (0x4204ec, 0x40fa62..66). Later deployments age on creation.
        rear_.object_clock().pool.tick([](auto, auto) {});
    }
    // FUN_004103a0 at 0x4204cf ages the old rings before any new bursts.
    for (auto &ring : debris_) {
        for (auto &p : ring) {
            if (!p.active)
                continue;
            render::integrate_destruction_particle(p, world_.course_theme());
            render::retire_destruction_particle(p, world_.sample_heightfield(p.x, p.y));
        }
    }
    return report;
}

void VehicleFleet::advance_effects(SkidMarkPool *marks, OriginalSmokePool *smoke,
                                   const SkidEmitter &emit_skid) {
    // The per-car smoke pass follows destruction, including aging on inactive cars.
    if (tick_ >= 0) {
        // 0x420618 ages all trails together even if P0 is inactive. Projectiles
        // publish before this call, wheels after it at 0x420653.
        if (smoke)
            smoke->step_lifetimes();
        for (auto &car : cars_) {
            if (car.car_active)
                emit_original_wheel_effects(car, world_, marks, smoke,
                                            OriginalSmokePool::kWheelCount * car.fun_self_index,
                                            tick_);
        }
        // FUN_0040b460 skips the wheel pass for destroyed drivers. Its
        // raster draws (0x40b680) precede low-health smoke (0x40b770).
        const auto segments =
            marks && emit_skid ? marks->take_emitted_segments() : std::vector<SkidMarkSegment>{};
        for (auto &car : cars_) {
            if (car.car_active) {
                for (const auto &segment : segments)
                    if (segment.participant_index == car.fun_self_index)
                        emit_skid(segment, cosmetics_->state());
            }
            car.step_damage_smoke(&cosmetics_->state());
        }
        impacts_.step();
    }
}

} // namespace mcr::simulation
