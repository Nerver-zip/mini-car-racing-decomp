#pragma once

#include "mcr/formats/asphalt_duell_course.hpp"

#include <array>
#include <cstdint>
#include <span>

namespace mcr::render {

// FUN_00437ae0 transforms the original's two 1024-byte effect tables once.
// Callers supply the bytes from their local canonical data; proprietary table
// contents are not bundled. See MCR-13-LASER-PRESENTATION.md.
struct OriginalWeaponVisualLookup {
    std::array<std::uint8_t, 1024U> alpha{};
    std::array<std::uint8_t, 1024U> intensity{};
};

[[nodiscard]] OriginalWeaponVisualLookup prepare_original_weapon_visual_lookup(
    std::span<const std::uint8_t, 1024U> alpha_source,
    std::span<const std::uint8_t, 1024U> intensity_source) noexcept;

// FUN_00438020 RGB565 inner-pixel branch; palette is already RGB565 and
// prepared by the original-derived color ramp. Texture sampling, projection
// and visibility are separate operations and not implemented by this helper.
[[nodiscard]] std::uint16_t blend_original_weapon_visual_pixel(
    std::uint16_t destination, std::uint8_t alpha,
    std::uint16_t palette_color) noexcept;

// Bounded approximation of the original Laser subtype-4 visual. Its dimensions
// and green palette use the original initializer; projection of the quad,
// texture, color blending, depth ordering and occlusion are not yet recovered.
void draw_approximate_laser(std::span<std::uint16_t> pixels, std::int32_t width,
                            std::int32_t height,
                            formats::AsphaltDuellCoursePoint position,
                            formats::AsphaltDuellCoursePoint direction,
                            std::span<const float, 16U> camera_matrix,
                            std::array<float, 2U> course_offsets,
                            std::array<std::int32_t, 2U> camera_origin) noexcept;

} // namespace mcr::render
