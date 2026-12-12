#pragma once

#include "mcr/simulation/race_driver.hpp"

#include <array>
#include <cstdint>
#include <iostream>

namespace mcr::qa {

// Setup-only trace, in execution order. No extra RNG calls.
inline void trace_versus_setup(simulation::RaceDrivers& race,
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
    race.initialize_objects(state, {[](void*, simulation::PickupDraw kind, std::uint32_t before,
                                        std::uint32_t value, std::uint32_t after) noexcept {
        constexpr std::array sites{0x421b78, 0x421b99, 0x421bb6, 0x421bd3};
        std::cout << "I," << sites[static_cast<unsigned>(kind)] << ',' << before << ','
                  << value << ',' << after << '\n';
    }});
}

} // namespace mcr::qa
