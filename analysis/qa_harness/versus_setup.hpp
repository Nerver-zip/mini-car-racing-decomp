#pragma once

#include "mcr/simulation/race_driver.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <span>

namespace mcr::qa {

// Setup-only trace, in execution order. No extra RNG calls.
inline void trace_versus_objects(simulation::RaceDrivers& race, std::uint32_t& state) {
    race.initialize_objects(state, {[](void*, simulation::PickupDraw kind, std::uint32_t before,
                                        std::uint32_t value, std::uint32_t after) noexcept {
        constexpr std::array sites{0x421b78, 0x421b99, 0x421bb6, 0x421bd3};
        std::cout << "I," << sites[static_cast<unsigned>(kind)] << ',' << before << ','
                  << value << ',' << after << '\n';
    }});
}

inline void emit_setup_draw(const auto& draw) {
    std::cout << "I," << draw.site_va << ',' << draw.state_before << ','
              << draw.value << ',' << draw.state_after << '\n';
}

inline std::uint32_t trace_versus_setup(simulation::RaceDrivers& race,
                                        const simulation::OriginalVersusCpuRoster& roster) {
    for (const auto& cpu : roster.computers) {
        for (const auto& draw : cpu.profile_draws) emit_setup_draw(draw);
        for (const auto& draw : cpu.purchase_draws) emit_setup_draw(draw);
    }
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

inline void emit_live_roster(const simulation::RaceDrivers& race,
                      const std::array<simulation::RaceDriverSetup, 8>& grid,
                      const simulation::OriginalVersusCpuRoster& roster) {
    for (std::size_t slot = 0; slot < grid.size(); ++slot) {
        const auto& setup = grid[slot];
        const auto& parameters = setup.parameters;
        const auto& inventory = race.inventory(slot);
        const auto profile = slot == 0 ? -1 : static_cast<int>(
            roster.computers.at(slot - 1).profile_id);
        std::cout << "K," << slot << ',' << setup.model << ',' << setup.paint << ',' << profile;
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
