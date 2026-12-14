#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace mcr::simulation {

// FUN_00403490 leaves these fields in the existing controller. The first
// forward scan replaces the shortlist once the new race has a segment.
struct CpuRouteMemory {
    std::array<std::int32_t, 6> path{};
    std::int32_t nearby_count{};
    std::int32_t nearest{-1};
};

// Indexed by participant identity. Only the starting slots are reordered.
struct VersusGridState {
    struct Driver {
        std::int32_t face{};
        std::array<float, 3> up{};
        float barrier_longitudinal{};
        // Race setup clears the spin timers but leaves the steering
        // increment at +0x88c in the existing car record.
        float oil_spin_dir{};
        float last_segment_t{};
        std::array<double, 3> render_anchor{};
        CpuRouteMemory controller{};
    };
    std::array<std::size_t, 8> slots{0, 1, 2, 3, 4, 5, 6, 7};
    std::array<Driver, 8> drivers{};
};

} // namespace mcr::simulation
