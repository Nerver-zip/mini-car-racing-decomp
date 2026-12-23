#pragma once

#include "mcr/simulation/extended.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <optional>

namespace mcr::simulation {

// FUN_004215c0, 0x421646..0x42165d. Each mapped camera writes +0xb68
// from QWORD position and direction, even for an inactive driver.
// The independent mesh pass uses rounded DWORD operands instead.
[[nodiscard]] inline std::optional<std::array<float, 3U>> original_race_camera_anchor(
    std::array<double, 3U> position,
    std::array<double, 3U> source_vector,
    float camera_center) noexcept {
    if (!std::isfinite(camera_center)) return std::nullopt;
    std::array<float, 3U> anchor{};
    for (std::size_t axis = 0; axis < 3U; ++axis) {
        if (!std::isfinite(position[axis]) ||
            !std::isfinite(source_vector[axis])) {
            return std::nullopt;
        }
        const Extended value =
            static_cast<Extended>(position[axis]) -
            static_cast<Extended>(source_vector[axis]) *
                static_cast<Extended>(camera_center);
        anchor[axis] = static_cast<float>(value);
        if (!std::isfinite(anchor[axis])) return std::nullopt;
    }
    return anchor;
}

} // namespace mcr::simulation
