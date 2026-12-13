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

inline std::uint32_t trace_versus_setup(simulation::RaceDrivers& race,
                                        const simulation::OriginalVersusCpuRoster& roster) {
    const auto emit = [](const auto& draw) {
        std::cout << "I," << draw.site_va << ',' << draw.state_before << ','
                  << draw.value << ',' << draw.state_after << '\n';
    };
    for (const auto& cpu : roster.computers) {
        for (const auto& draw : cpu.profile_draws) emit(draw);
        for (const auto& draw : cpu.purchase_draws) emit(draw);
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
