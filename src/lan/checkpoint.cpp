#include "mcr/lan/checkpoint.hpp"

namespace mcr::lan {
namespace {
using namespace simulation;

template <typename... Fields> void fields(Hash &hash, const Fields &...values) noexcept {
    (hash.add(values), ...);
}

void pickup(Hash &hash, const FunInitialPickup &p) {
    const auto &v = p.placement;
    fields(hash, p.definition, p.creation_order, static_cast<std::uint16_t>(p.pool_slot),
           v.position.x, v.position.y, v.position.z, v.face_index, v.layer);
}

void cpu(Hash &hash, const CpuDrivingState &c) {
    fields(hash, c.command.steering, c.command.throttle, c.command.buttons, c.segment, c.path,
           c.fork, c.backward, c.reversing, c.stuck_damage, c.reverse_count, c.extra_timer,
           c.nearby_count, c.nearest, c.refresh_count, c.eligible, c.consecutive, c.cooldown,
           c.clipped_near, c.rear_pulse_200, c.rear_pulse_wait_204, c.hit_steer_timer_22c,
           c.steering_override_230, c.tactic_score_memory_208, c.tactic_score_234,
           c.tactic_memory_initialized, c.vehicle_field_a38_consumed, c.contact_latch_consumed);
}
} // namespace

Digest Checkpoint::digest() const noexcept {
    Hash h;
    fields(h, cars.value(), route.value(), controller.value(), objects.value(), events.value());
    return h.value();
}

void Checkpoint::vehicle(const OriginalVehicleState &c, const FunRefillState &v) {
    fields(cars, c.tick, c.pos_x, c.pos_y, c.pos_z, c.vel_x, c.vel_y, c.vel_z, c.speed,
           c.speed_negative, c.forward_x, c.forward_y, c.forward_z, c.yaw, c.pitch, c.roll,
           c.movement_rotation.has_value());
    if (c.movement_rotation)
        cars.add(*c.movement_rotation);
    fields(cars, c.original_contact_up, c.original_contact_up_valid, c.ground_z, c.ctrl_steer,
           c.ctrl_steer_target, c.ctrl_throttle, c.ctrl_throttle_target, c.ctrl_buttons_target,
           c.ctrl_buttons, c.previous_action_buttons, c.lat_accel, c.slip_ratio, c.signed_speed,
           c.speed_2d, static_cast<std::uint8_t>(c.contact_state), c.airborne_flag, c.grip_state,
           c.throttle_dir, c.wall_drag_active, c.barrier_seconds, c.barrier_longitudinal,
           c.skidmark_active, c.wheel_skid_active, c.airborne_pitch_rate, c.target_pitch,
           c.target_roll, c.slope_magnitude, c.slope_azimuth, c.surface_material, c.surface_index,
           c.face_id, c.last_face_id, c.face_flags, c.prev_ground_z, c.current_layer, c.max_health,
           c.current_health, c.fun_self_damage_penalty, c.fun_self_source_this_tick,
           c.fun_self_index, c.fun_last_damage_source, c.fun_recent_damage_ticks,
           c.fun_ram_booster_source, c.car_active, static_cast<std::uint8_t>(c.barrier_pose),
           c.respawn_timer, c.booster_timer, c.booster_accel, c.oil_spin_active, c.oil_spin_dir,
           c.oil_spin_timer, c.recovery_timer, c.hazard_cooldown, c.spin_active, c.glue_active,
           c.finish_lock, c.push_ticks, c.push_vec, c.original_contact_latched,
           c.original_contact_side, c.original_contact_along, c.original_contact_mode, c.glue_prev,
           c.spin_prev, c.recovery_alpha, c.wheel_positions, c.prev_wheel_positions,
           c.wheel_positions_valid, c.lateral_threshold, c.barrier_collided_this_tick,
           c.collision_spark_rng, c.emp.mask, c.emp.remaining);
    for (const auto &front : v.front)
        fields(objects, front.factor, front.multiplier, front.remaining);
    fields(objects, v.rear_factor, v.rear_multiplier, v.rear_remaining, v.extra_capacity,
           v.extra_remaining, v.special_capacity, v.special_remaining);
}

void Checkpoint::contacts(const FunVehicleCollisionReport &report) {
    fields(events, static_cast<std::uint16_t>(report.pairs_tested),
           static_cast<std::uint16_t>(report.contacts),
           static_cast<std::uint16_t>(report.damage.size()));
    for (const auto &d : report.damage)
        fields(events, d.victim, d.source, d.amount, d.blocked);
    events.add(static_cast<std::uint16_t>(report.cues.size()));
    for (const auto &c : report.cues)
        fields(events, static_cast<std::uint8_t>(c.kind), c.position, c.intensity);
}

void Checkpoint::equipment(const FunRefillWorld &pickups,
                           const FunRefillWorld::Collected &collected,
                           const FunFrontProjectileWorld &shots, const FunRearMineWorld &mines) {
    objects.add(static_cast<std::uint16_t>(pickups.objects().size()));
    for (const auto &p : pickups.objects())
        pickup(objects, p);
    events.add(static_cast<std::uint16_t>(collected.contacts.size()));
    for (const auto &p : collected.contacts)
        pickup(events, p);
    for (auto owner : collected.participants)
        events.add(owner);
    objects.add(static_cast<std::uint16_t>(shots.shots().size()));
    for (const auto &s : shots.shots()) {
        const auto &p = s.motion.position;
        const auto &d = s.motion.direction;
        fields(objects, s.owner, s.weapon_id, p.x, p.y, p.z, d.x, d.y, d.z, s.motion.speed,
               s.lifetime, s.layer, s.ground_height, s.owner_immunity, s.damage,
               s.hit_participant_mask);
    }
    events.add(static_cast<std::uint16_t>(shots.hits().size()));
    for (const auto &hit : shots.hits())
        fields(events, hit.attacker, hit.victim, hit.weapon_id, hit.blocked,
               hit.crossed_death_threshold, hit.position, hit.layer, hit.impact_z, hit.emp_started);
    objects.add(static_cast<std::uint16_t>(mines.mines().size()));
    for (const auto &m : mines.mines())
        fields(objects, m.deployer, m.definition, m.x, m.y, m.z, m.lifetime, m.owner_separated,
               m.layer);
}

void Checkpoint::circuit(const RaceDrivers &grid) {
    const auto &results = grid.results();
    fields(route, grid.tick(), results.race_finished(), results.runout_remaining());
    events.add(results.destructions());
    for (std::size_t i = 0; i < grid.size(); ++i) {
        vehicle(grid.car(i), grid.inventory(i));
        const auto &d = grid.session(i).driver();
        fields(route, d.laps_started, d.checkpoint_progress, d.route_remaining, d.lap_ticks,
               d.total_ticks, d.last_segment, d.last_segment_t, d.crossing_flag, d.start_line_flag,
               d.destroyed_count, d.false_start, d.false_start_ticks, d.wrong_way_ticks,
               d.finish_lock, grid.session(i).retired(), static_cast<std::uint8_t>(grid.rank(i)),
               static_cast<std::uint8_t>(results.place(i).value_or(0xff)), results.lap_passes(i),
               results.lap_leads(i), grid.last_lap_timer(i));
        for (const auto &e : {grid.pickup_event(i, false), grid.pickup_event(i, true),
                              grid.attack_bonus(i), grid.lapping_bonus(i)})
            fields(events, e.count, e.combo, e.timer);
        controller.add(results.computer_controlled(i));
        if (grid.has_controller(i))
            cpu(controller, grid.decision(i));
    }
    objects.add(grid.cosmetic_state());
    equipment(grid.pickups(), grid.collected(), grid.projectiles(), grid.rear_world());
}

void Checkpoint::arena(const FunDrivers &grid) {
    const auto &session = grid.session();
    fields(route, grid.tick(), static_cast<std::uint8_t>(session.mode()), grid.countdown_stage(),
           session.score_limit(), session.remaining_ticks(), session.finished(),
           session.finish_runout_remaining(),
           static_cast<std::uint8_t>(session.carrier().value_or(0xff)), session.keep_counter());
    for (std::size_t i = 0; i < grid.size(); ++i) {
        vehicle(grid.car(i), grid.inventory(i));
        for (const auto &e : {grid.pickup_event(i, false), grid.pickup_event(i, true)})
            fields(events, e.count, e.combo, e.timer);
        const auto &bonus = session.attack_bonus(i);
        fields(route, grid.retired(i), session.score(i), bonus.ticks, bonus.combo,
               static_cast<std::uint8_t>(grid.rank(i)),
               static_cast<std::uint8_t>(grid.place(i).value_or(0xff)));
        for (std::size_t j = 0; j < grid.size(); ++j)
            events.add(session.combat_result(i, j));
    }
    fields(objects, grid.gameplay_state(), grid.cosmetic_state());
    if (const auto &flags = grid.flags()) {
        const auto &position = grid.flag_position();
        fields(objects, position.x, position.y, position.z);
        const auto ground = flags->ground_flag();
        fields(objects, flags->pass_order(), flags->placement_failed(), ground.has_value());
        if (ground) {
            const auto &p = ground->position;
            fields(objects, ground->face_index, ground->grid_x, ground->grid_y, p.x, p.y, p.z,
                   ground->layer);
        }
        events.add(static_cast<std::uint8_t>(flags->flag_collected_by().value_or(0xff)));
    }
    for (const auto &event : grid.score_events())
        events.add(static_cast<std::uint8_t>(event));
    equipment(grid.pickups(), grid.collected(), grid.projectiles(), grid.rear_world());
}
} // namespace mcr::lan
