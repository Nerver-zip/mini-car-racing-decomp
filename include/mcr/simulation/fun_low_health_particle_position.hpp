#pragma once

#include "mcr/simulation/extended.hpp"

#include <array>
#include <cstdint>
#include <cstddef>
#include <optional>

namespace mcr::simulation {

// FUN_0040b9c0, 0x40bc8f..0x40be21. History[0] is the newest
// exhaust source and history[23] the oldest. The caller owns particle ages,
// emission, history, and draw ordering; this only reconstructs presentation.
struct FunLowHealthParticlePosition {
    std::array<float, 3> position{};
    std::uint8_t frame{};
};

[[nodiscard]] inline std::optional<FunLowHealthParticlePosition>
original_low_health_particle_position(
    std::int16_t age, std::int32_t tick_rate, std::int32_t frame_count,
    const std::array<float, 3>& offset, const std::array<float, 3>& velocity,
    const std::array<std::array<float, 3>, 24>& history) noexcept {
    const auto divisor = tick_rate / 30;
    if (age < 0 || divisor <= 0 || frame_count <= 0 ||
        static_cast<std::int32_t>(age) / divisor >= frame_count || age > 255) return std::nullopt;
    // x87 keeps arithmetic extended until the explicit float stores at
    // 0x40bce1, 0x40bd1b, 0x40bd29, 0x40bd48 and 0x40bd87.
    const float phase = static_cast<float>(static_cast<Extended>(age) * Extended{23.0} /
                                            (static_cast<Extended>(divisor) * frame_count));
    const auto index = static_cast<std::int32_t>(phase); // x87 truncation helper
    if (index < 0 || index >= 23) return std::nullopt;
    const float fraction = static_cast<float>(static_cast<Extended>(phase) - index);
    const float inverse = static_cast<float>(Extended{1.0} - fraction);
    FunLowHealthParticlePosition out;
    out.frame = static_cast<std::uint8_t>(static_cast<std::uint8_t>(age) / divisor);
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const float base = static_cast<float>(static_cast<Extended>(inverse) * history[index][axis] +
                                              static_cast<Extended>(fraction) * history[index + 1][axis]);
        out.position[axis] = static_cast<float>(static_cast<Extended>(base) +
            (static_cast<Extended>(age) / tick_rate) * velocity[axis] + offset[axis]);
    }
    return out;
}

} // namespace mcr::simulation
