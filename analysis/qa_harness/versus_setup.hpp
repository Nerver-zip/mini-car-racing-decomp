#pragma once

#include "mcr/simulation/race_driver.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <iostream>
#include <span>

namespace mcr::qa {

// Setup-only trace, in execution order. No extra RNG calls.
inline void trace_versus_objects(simulation::RaceDrivers& race, std::uint32_t& state,
                                  std::ostream& output = std::cout) {
    race.initialize_objects(state, {[](void* context, simulation::PickupDraw kind, std::uint32_t before,
                                        std::uint32_t value, std::uint32_t after) noexcept {
        constexpr std::array sites{0x421b78, 0x421b99, 0x421bb6, 0x421bd3};
        auto& out = *static_cast<std::ostream*>(context);
        out << "I," << sites[static_cast<unsigned>(kind)] << ',' << before << ','
                  << value << ',' << after << '\n';
    }, &output});
}

inline void emit_setup_draw(const auto& draw, std::ostream& out = std::cout) {
    out << "I," << draw.site_va << ',' << draw.state_before << ','
              << draw.value << ',' << draw.state_after << '\n';
}

inline void emit_cpu_setup(const simulation::OriginalVersusCpuParticipant& cpu,
                           std::ostream& out = std::cout) {
    for (const auto& draw : cpu.profile_draws) emit_setup_draw(draw, out);
    for (const auto& draw : cpu.purchase_draws) emit_setup_draw(draw, out);
}

inline std::uint32_t trace_versus_setup(simulation::RaceDrivers& race,
                                        const simulation::OriginalVersusCpuRoster& roster) {
    for (const auto& cpu : roster.computers) emit_cpu_setup(cpu);
    auto state = roster.final_rng_state;
    trace_versus_objects(race, state);
    return state;
}

// The finish hook samples the runout before this update classifies cars.
inline void emit_versus_finish(int tick, const simulation::RaceDrivers& race) {
    if (tick < 499) return;
    const auto& results = race.results();
    std::size_t count = 0;
    for (std::size_t i = 0; i < race.size(); ++i) count += results.place(i).has_value();
    std::cout << "F," << tick << ',' << count << ',' << results.runout_remaining() << '\n';
}

inline void settle_versus_race(const simulation::RaceDrivers& race,
                               simulation::OriginalVersusCpuRoster& roster,
                               simulation::VersusGridState& starts) {
    for (const auto& [standing, award] : race.settle_versus(roster, starts))
        std::cout << "A," << standing.participant << ',' << standing.place << ',' << award.kills << ','
                  << award.accidents << ',' << award.extras << ',' << award.rank_credit << ','
                  << award.points << '\n';
}

inline void emit_live_observation(int tick, std::size_t slot, const simulation::RaceDrivers& race) {
    const auto out = [](auto value) { std::cout << ',' << +value; };
    std::cout << "O," << tick << ',' << slot;
    for (std::size_t i = 0; i < race.size(); ++i) {
        const auto c = simulation::cpu_vehicle(race.car(i), race.parameters(i));
        out(c.x); out(c.y); out(c.z); out(c.radius); out(c.active);
        out(static_cast<int>(c.contact)); out(c.forward_x); out(c.forward_y);
        out(c.response_field_7cc); out(c.last_damage_source);
    }
    const auto o = race.observe_cpu(slot);
    out(o.forward_x); out(o.forward_y); out(o.vx); out(o.vy); out(o.speed);
    out(o.segment); out(o.checkpoint); out(o.layer); out(o.started);
    for (const auto value : o.up) out(value);
    out(o.barrier_seconds); out(o.barrier_longitudinal); out(o.lateral_acceleration);
    out(o.lateral_threshold);
    out(o.tactics.course_field_3f68); out(o.tactics.course_route_count_3f50);
    out(o.tactics.vehicle_pointer_low14); out(o.tactics.vehicle_field_acc);
    out(o.tactics.vehicle_field_964); out(o.tactics.vehicle_rear_id);
    out(o.tactics.vehicle_field_a38); out(o.tactics.vehicle_field_ad3);
    out(o.tactics.vehicle_extra_id); out(o.tactics.vehicle_extra_charges);
    out(o.tactics.positive_contact_latched); out(o.tactics.contact_side);
    out(o.tactics.contact_along); out(o.tactics.contact_mode);
    for (const auto& front : o.front) {
        out(front.available); out(front.flag_1); out(front.flag_2);
        out(front.flag_3); out(front.automatic);
    }
    std::cout << '\n';
}

inline void emit_circuit_decision(int tick, std::size_t slot, const simulation::CpuDrivingState& s) {
    std::cout << "C," << tick << ',' << slot << ',' << s.segment;
    for (const auto v : s.path) std::cout << ',' << v;
    std::cout << ',' << s.fork << ',' << s.backward << ',' << s.reversing << ',' << s.reverse_count
              << ',' << s.extra_timer << ',' << s.nearby_count << ',' << s.nearest;
    for (const auto v : s.eligible) std::cout << ',' << v;
    for (const auto v : s.consecutive) std::cout << ',' << v;
    for (const auto v : s.cooldown) std::cout << ',' << v;
    std::cout << ',' << s.rear_pulse_200 << ',' << s.rear_pulse_wait_204
              << ',' << s.tactic_score_memory_208 << ',' << s.hit_steer_timer_22c
              << ',' << s.steering_override_230 << ',' << s.tactic_score_234
              << ',' << s.command.steering << ',' << s.command.throttle << ','
              << s.command.buttons << '\n';
}

// FUN_00403490 copies 14 profile words. FUN_00403530 applies difficulty
// before the first decision. Serialize fields explicitly, without padding.
inline void emit_cpu_parameters(std::size_t slot, const simulation::OriginalCpuParameters& p) {
    const auto word = [](auto v) { return std::bit_cast<std::uint32_t>(v); };
    std::cout << "V," << slot;
    for (auto value : {word(p.value_110), word(p.value_114), word(p.value_118), word(p.value_11c),
                       word(p.value_120), word(p.value_124), word(p.value_128), word(p.value_12c),
                       word(p.value_130), word(p.value_134), word(p.value_138), word(p.value_13c),
                       word(p.value_140), word(p.value_144), word(p.interval_1ac), word(p.multiplier_1b8)})
        std::cout << ',' << value;
    std::cout << '\n';
}

inline void emit_live_roster(const simulation::RaceDrivers& race,
                      const std::array<simulation::RaceDriverSetup, 8>& grid,
                      const simulation::OriginalVersusCpuRoster& roster) {
    std::array<int, 8> profiles;
    profiles.fill(-1);
    for (const auto& cpu : roster.computers)
        profiles.at(cpu.participant_slot) = static_cast<int>(cpu.profile_id);
    for (std::size_t slot = 0; slot < grid.size(); ++slot) {
        const auto& setup = grid[slot];
        const auto& parameters = setup.parameters;
        const auto& inventory = race.inventory(slot);
        std::cout << "K," << slot << ',' << setup.model << ',' << setup.paint << ',' << profiles[slot];
        for (std::size_t i = 0; i < setup.front_ids.size(); ++i)
            std::cout << ',' << setup.front_ids[i] << ',' << inventory.front[i].factor << ','
                      << inventory.front[i].multiplier;
        std::cout << ',' << setup.rear_id << ',' << inventory.rear_factor << ','
                  << inventory.rear_multiplier << ',' << setup.extra_id << ','
                  << inventory.extra_capacity << ',' << +inventory.special_capacity << ','
                  << +parameters.engine_upgrade_level << ',' << +parameters.tire_upgrade_level
                  << ',' << +parameters.armor_upgrade_level << ',' << parameters.top_speed << ','
                  << parameters.k_drag << ',' << parameters.k_roll << ','
                  << parameters.max_lat_accel << ',' << parameters.base_accel << ','
                  << parameters.steer_sensitivity << ',' << parameters.nominal_speed << ','
                  << parameters.max_health << ',' << race.car(slot).fun_ram_booster_source << '\n';
    }
}

inline void emit_circuit_objects(int t, const simulation::RaceDrivers& race) {
    const auto& pool = race.rear_world().object_clock().pool;
    std::array<int, simulation::FunRearObjectPool::capacity> owners;
    owners.fill(255);
    for (const auto& mine : race.rear_world().mines()) owners.at(mine.slot) = mine.deployer;
    std::cout << "G," << t << ',' << pool.active_count() << '\n';
    for (std::size_t i = 0; i < owners.size(); ++i) {
        const auto& object = pool.at(i);
        if (object.timer < 0) continue;
        const auto animation = object.pickup_animation();
        std::cout << "W," << t << ',' << i << ',' << object.x << ',' << object.y << ','
                  << object.z << ',' << object.kind << ',' << object.timer << ','
                  << owners[i] << ',' << +animation.frame << ',' << +animation.remaining << '\n';
    }
}

inline void emit_versus_equipment(int tick, const simulation::RaceDrivers& race,
                                  std::span<const simulation::RaceDriverSetup> grid) {
    std::cout << "P," << tick;
    for (std::size_t i = 0; i < grid.size(); ++i) {
        const auto& inv = race.inventory(i);
        const auto& row = grid[i];
        for (std::size_t j = 0; j < row.front_ids.size(); ++j)
            std::cout << ',' << row.front_ids[j] << ',' << inv.front[j].factor << ',' << inv.front[j].remaining;
        std::cout << ',' << row.rear_id << ',' << inv.rear_factor << ',' << inv.rear_remaining
                  << ',' << row.extra_id << ',' << inv.extra_capacity << ',' << inv.extra_remaining
                  << ',' << race.car(i).fun_ram_booster_source << ',' << +inv.special_capacity
                  << ',' << +inv.special_remaining << ',' << race.car(i).booster_timer
                  << ',' << race.observe_cpu(i).tactics.vehicle_field_a38
                  << ',' << race.car(i).ctrl_buttons_target << ',' << race.car(i).ctrl_buttons
                  << ',' << race.car(i).previous_action_buttons;
        for (const bool repair : {false, true}) {
            const auto& event = race.pickup_event(i, repair);
            std::cout << ',' << event.count << ',' << event.combo << ',' << event.timer;
        }
    }
    std::cout << '\n';
}

inline void emit_versus_shots(int tick, const simulation::RaceDrivers& race) {
    const auto shots = race.projectiles().shots();
    std::cout << "T," << tick << ',' << shots.size() << '\n';
    for (std::size_t slot = 0; slot < shots.size(); ++slot) {
        const auto& shot = shots[slot];
        const auto& pos = shot.motion.position;
        const auto& dir = shot.motion.direction;
        std::cout << "S," << tick << ',' << slot << ',' << pos.x << ',' << pos.y << ',' << pos.z
                  << ',' << dir.x << ',' << dir.y << ',' << dir.z << ',' << shot.motion.speed
                  << ',' << shot.ground_height << ',' << shot.weapon_id << ',' << +shot.owner
                  << ',' << +shot.owner_immunity << ',' << +shot.layer << ',' << +shot.hit_participant_mask << ',' << shot.lifetime
                  << '\n';
    }
}

} // namespace mcr::qa
