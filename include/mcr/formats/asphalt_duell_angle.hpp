#pragma once

#include <cmath>
#include <cstdint>

namespace mcr::formats {

// The live mesh and the ghost record both store wheel angles as bytes.
// 0x40bb86..c3 uses the binary32 value at 0x45c3d8 (also widened at
// 0x45c468). The live front-wheel steering divisor is 1.3f instead of 2.
inline constexpr double original_angle_pi = 3.141592502593994;

[[nodiscard]] inline std::uint8_t encode_wheel_angle(double radians,
                                                     double divisor = 2.0) noexcept {
    const double value = radians / divisor / original_angle_pi * 255.99989318847656;
    if (!std::isfinite(value) || std::abs(value) >= 1.0e15) return 0;
    return static_cast<std::uint8_t>(static_cast<std::int64_t>(value));
}

// 0x424237 and 0x424256 multiply by the stored byte step at 0x45cfa8.
[[nodiscard]] constexpr float decode_wheel_angle(std::uint8_t value) noexcept {
    return static_cast<float>(value) * 0.02454369142651558F;
}

} // namespace mcr::formats
