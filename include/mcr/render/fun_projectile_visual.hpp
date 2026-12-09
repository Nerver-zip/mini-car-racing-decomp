#pragma once

#include "mcr/formats/asphalt_duell_course.hpp"

#include <array>
#include <cstdint>
#include <span>

namespace mcr::render {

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
