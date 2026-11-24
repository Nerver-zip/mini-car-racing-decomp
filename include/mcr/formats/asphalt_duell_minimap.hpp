#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::formats {

// Course minimap slice (`AsphaltDuellCoursePayloadView::minimap_rle_bytes()`).
//
// Observed layout (course 0: 1,667 bytes; course 5: 2,567 bytes): `u32 width`,
// `u32 height` (155 x 155), `height` little-endian u32 row offsets (from the start
// of the slice), then per-row byte pairs `(x, v)` with the same run coding as
// the HUD sprites: `v = alpha << 5 | (run - 1)`, coverage `8 - alpha`, and the
// run starts at pixel `x`. The original full frames show a ~6 px thick
// anti-aliased outline; interpreting `v` as a raw mask paints a 1 px skeleton
// (the earlier decoder's result), so the run coding is verified by the frames.
struct CourseMinimapMask {
    std::uint32_t width{};
    std::uint32_t height{};
    // width * height bytes: coverage 0..8 per pixel (8 = solid).
    std::vector<std::uint8_t> pixels;
};

[[nodiscard]] std::optional<CourseMinimapMask> decode_course_minimap_mask(
    std::span<const std::byte> slice);

// World position -> minimap mask pixel (fitted, see MCR-10-RACE-LIFECYCLE.md): a 45 degree
// rotation, y flipped, `minimap_world_scale` (5.16667) pixels per world unit, centred near
// (75.5, 75.5). With it the Time Trial start slot of 34 of the 35 Liga courses lies within
// 1 px of the decoded outline (mean 0.57 px); the translation is only determined to about
// +-2 px and the exact original transform has not been located.
struct MinimapPoint {
    double x{};
    double y{};
};

[[nodiscard]] inline MinimapPoint course_minimap_position(double world_x, double world_y,
                                                          double world_scale) noexcept {
    constexpr double c = 0.70710678118654752;  // cos(pi / 4) == sin(pi / 4)
    const double a = world_x;
    const double b = -world_y;
    return {75.5 + (a * c - b * c) * world_scale, 75.5 + (a * c + b * c) * world_scale};
}

} // namespace mcr::formats
