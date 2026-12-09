#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_drive_scene.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace mcr::render {

OriginalWeaponVisualLookup prepare_original_weapon_visual_lookup(
    std::span<const std::uint8_t, 1024U> alpha_source,
    std::span<const std::uint8_t, 1024U> intensity_source) noexcept {
    OriginalWeaponVisualLookup result;
    for (std::size_t i = 0; i < result.alpha.size(); ++i) {
        result.alpha[i] = static_cast<std::uint8_t>(8U - (alpha_source[i] * 9U >> 8U));
        result.intensity[i] = static_cast<std::uint8_t>(intensity_source[i] * 31U >> 8U);
    }
    return result;
}

std::uint16_t blend_original_weapon_visual_pixel(
    std::uint16_t destination, std::uint8_t alpha, std::uint16_t palette_color) noexcept {
    if (alpha == 0U) return destination;
    if (alpha >= 8U) return palette_color;
    const unsigned inverse = 8U - alpha;
    const auto blend = [&](unsigned mask) {
        return (((destination & mask) * inverse + (palette_color & mask) * alpha) >> 3U) & mask;
    };
    return static_cast<std::uint16_t>(blend(0xf800U) | blend(0x07e0U) | blend(0x001fU));
}

void draw_approximate_laser(std::span<std::uint16_t> pixels, std::int32_t width,
                            std::int32_t height,
                            formats::AsphaltDuellCoursePoint p,
                            formats::AsphaltDuellCoursePoint d,
                            std::span<const float, 16U> matrix,
                            std::array<float, 2U> offsets,
                            std::array<std::int32_t, 2U> camera) noexcept {
    if (width <= 0 || height <= 0 ||
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) > pixels.size()) return;
    const double length = std::hypot(static_cast<double>(d.x), static_cast<double>(d.y));
    if (!std::isfinite(length) || length < 1e-8 || !std::isfinite(d.z)) return;
    const double dx = d.x / length, dy = d.y / length;
    // FUN_00437ae0 initializes local vertices at +/-17 and +/-4 in an
    // coordinate system. Treating those coordinates as 8-bit fractional,
    // orientation and rasterization here are approximations, not a port of
    // FUN_00437e70.
    constexpr double half_length = 17.0 / 256.0;
    constexpr double half_width = 4.0 / 256.0;
    const auto project = [&](double x, double y, double z) {
        return project_original_race_world_point({x, y, z}, matrix, offsets);
    };
    const auto a = project(p.x - half_length * dx, p.y - half_length * dy,
                           p.z - half_length * d.z / length);
    const auto b = project(p.x + half_length * dx, p.y + half_length * dy,
                           p.z + half_length * d.z / length);
    const auto c = project(p.x, p.y, p.z);
    const auto edge = project(p.x - half_width * dy, p.y + half_width * dx, p.z);
    if (!a || !b || !c || !edge) return;
    const double ax = static_cast<double>((*a)[0]) - camera[0];
    const double ay = static_cast<double>((*a)[1]) - camera[1];
    const double bx = static_cast<double>((*b)[0]) - camera[0];
    const double by = static_cast<double>((*b)[1]) - camera[1];
    const double vx = bx - ax, vy = by - ay;
    const double squared = vx * vx + vy * vy;
    if (squared < 1.0) return;
    // The original blends the quad's edges. A narrow opaque core is a
    // temporary visual approximation, tuned against the captured Laser frame.
    const double radius = std::clamp(0.35 * std::hypot(
        static_cast<double>((*edge)[0]) - (*c)[0],
        static_cast<double>((*edge)[1]) - (*c)[1]), 0.75, 2.0);
    const double left = std::max(0.0, std::floor(std::min(ax, bx) - radius));
    const double right = std::min(static_cast<double>(width - 1), std::ceil(std::max(ax, bx) + radius));
    const double top = std::max(0.0, std::floor(std::min(ay, by) - radius));
    const double bottom = std::min(static_cast<double>(height - 1), std::ceil(std::max(ay, by) + radius));
    if (left > right || top > bottom) return;
    for (auto y = static_cast<std::int32_t>(top); y <= static_cast<std::int32_t>(bottom); ++y) {
        for (auto x = static_cast<std::int32_t>(left); x <= static_cast<std::int32_t>(right); ++x) {
            const double t = ((x - ax) * vx + (y - ay) * vy) / squared;
            if (t < 0.0 || t > 1.0) continue;
            const double distance = std::abs((x - ax) * vy - (y - ay) * vx) / std::sqrt(squared);
            if (distance > radius) continue;
            // Bright green with a pale center, approximating the observed ramp.
            const auto core = static_cast<std::uint16_t>(std::max(0.0, 1.0 - distance / radius) * 12.0);
            pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] =
                static_cast<std::uint16_t>(0x07e0U | (core << 11U) | core);
        }
    }
}

} // namespace mcr::render
