#pragma once

#include "mcr/simulation/extended.hpp"

#include <bit>
#include <cstdint>

namespace mcr::simulation::physics {

inline constexpr std::uint32_t kOriginalRandomMaximum = 0x7fffU;

[[nodiscard]] inline std::int32_t wrap_add_i32(
    std::int32_t left, std::int32_t right) noexcept {
    const auto bits = std::bit_cast<std::uint32_t>(left) +
                      std::bit_cast<std::uint32_t>(right);
    return std::bit_cast<std::int32_t>(bits);
}

[[nodiscard]] inline std::int32_t wrap_sub_i32(
    std::int32_t left, std::int32_t right) noexcept {
    const auto bits = std::bit_cast<std::uint32_t>(left) -
                      std::bit_cast<std::uint32_t>(right);
    return std::bit_cast<std::int32_t>(bits);
}

[[nodiscard]] inline float store_x87_float(Extended value) noexcept {
    return static_cast<float>(value);
}

} // namespace mcr::simulation::physics
