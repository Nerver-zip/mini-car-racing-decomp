#pragma once

#include <algorithm>
#include <cmath>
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

// The first column and row with ink. An empty mask gives its corner.
struct MinimapInk {
    long left{};
    long top{};
};

[[nodiscard]] MinimapInk course_minimap_ink(const CourseMinimapMask &mask) noexcept;

// World position -> minimap mask pixel (fitted, see MCR-10-RACE-LIFECYCLE.md): a 45 degree
// rotation, y flipped, `minimap_world_scale` (5.16667) pixels per world unit, centred near
// (75.5, 75.5). With it the Time Trial start slot of 34 of the 35 Liga courses lies within
// 1 px of the decoded outline (mean 0.57 px); the translation is only determined to about
// +-2 px and the exact original transform has not been located.
struct MinimapPoint {
    double x{};
    double y{};
};

inline constexpr double course_minimap_origin = 75.5;

[[nodiscard]] inline MinimapPoint course_minimap_position(double world_x, double world_y,
                                                          double world_scale) noexcept {
    constexpr double c = 0.70710678118654752;  // cos(pi / 4) == sin(pi / 4)
    const double a = world_x;
    const double b = -world_y;
    return {course_minimap_origin + (a * c - b * c) * world_scale,
            course_minimap_origin + (a * c + b * c) * world_scale};
}

// Top-left frame pixel of the HUD vehicle marker, recovered from the race HUD
// routine (RVA 0x3c390, 0x3d18c..0x3d243; executable SHA-256 75df2508...): the
// world position is rotated by the stored angle, scaled, rounded by adding 0.5
// and truncating toward zero, then moved by half the 155-pixel mask width less
// 2 on both axes. Negative results clamp to 0 and a row over 480 becomes 474.
struct MinimapPixel {
    long x{};
    long y{};
    // What the whole pixel leaves out, for renderers with smaller pixels.
    double rest_x{};
    double rest_y{};
};

// The authored map samples each pixel at its centre. Centre the 5x5 dot on the
// same projection, keeping the fraction for HUDs with subpixel placement.
[[nodiscard]] inline MinimapPixel authored_course_minimap_marker(
    double world_x, double world_y, float world_scale) noexcept {
    const auto p = course_minimap_position(world_x, world_y, world_scale);
    const auto x = std::lround(p.x - 2.5);
    const auto y = std::lround(p.y - 2.5);
    return {x, y, p.x - 2.5 - static_cast<double>(x), p.y - 2.5 - static_cast<double>(y)};
}

[[nodiscard]] inline MinimapPixel course_minimap_marker_pixel(
    double world_x, double world_y, float world_scale) noexcept {
    constexpr double angle = -0.78539815;  // double at VA 0x45d7f0
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    constexpr long offset = 155 / 2 - 2;
    const double exact_x = (world_x * c - world_y * s) * world_scale;
    const double exact_y = -(world_x * s + world_y * c) * world_scale;
    long x = static_cast<long>(exact_x + 0.5) + offset;
    long y = static_cast<long>(exact_y + 0.5) + offset;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    else if (y > 480) y = 474;
    const auto rest = [](double exact, long whole) {
        return std::clamp(exact + offset - static_cast<double>(whole), -0.5, 0.5);
    };
    return {x, y, rest(exact_x, x), rest(exact_y, y)};
}

} // namespace mcr::formats
