// Native side of the MCR-13 upgrade runtime comparison: for each input line
// "model engine tire armor" prints the bit patterns that the original car bytes
// hold at +0x848 (top), +0x850 (drag), +0x858 (roll), +0x868 (accel), +0x904
// (max health) and +0xaa8 (nominal speed), using OriginalVehicleParameters::
// from_model_index. Build (dev libraries, no game assets needed):
//   c++ -std=c++20 -O1 -Iinclude -o analysis/raw/qa-harness/bin/upgrade_native_dump \
//       analysis/qa_harness/upgrade_native_dump.cpp \
//       build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
#include "mcr/simulation/original_physics.hpp"

#include <bit>
#include <cstdint>
#include <cstdio>
#include <iostream>

int main() {
    using mcr::simulation::OriginalVehicleParameters;
    std::size_t model = 0;
    int engine = 0;
    int tire = 0;
    int armor = 0;
    while (std::cin >> model >> engine >> tire >> armor) {
        const auto p = OriginalVehicleParameters::from_model_index(model, engine, tire, armor);
        std::printf("%zu %d %d %d %016llx %08x %d %08x %016llx %016llx\n", model, engine,
                    tire, armor,
                    static_cast<unsigned long long>(std::bit_cast<std::uint64_t>(p.top_speed)),
                    std::bit_cast<std::uint32_t>(p.base_accel),
                    static_cast<int>(p.max_health),
                    std::bit_cast<std::uint32_t>(p.nominal_speed),
                    static_cast<unsigned long long>(std::bit_cast<std::uint64_t>(p.k_drag)),
                    static_cast<unsigned long long>(std::bit_cast<std::uint64_t>(p.k_roll)));
    }
    return 0;
}
