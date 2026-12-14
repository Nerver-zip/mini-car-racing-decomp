#pragma once

#include <cstdint>

namespace mcr::simulation {

inline constexpr std::uint32_t kOriginalIntegrationDivisor = 120U;

// FUN_0044d750 and FUN_0044d770 feed both car setup and destruction debris.
// Only the first value depends on the theme. Keep the binary32 constants.
[[nodiscard]] constexpr float original_course_mass_scale(std::uint32_t theme) noexcept {
    return theme == 5U ? 0.2F : 0.6F;
}

inline constexpr float kOriginalGravityScale = 5.0F;

} // namespace mcr::simulation
