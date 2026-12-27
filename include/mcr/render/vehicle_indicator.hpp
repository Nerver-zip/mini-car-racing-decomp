#pragma once

// Portable 3D hidden-vehicle indicator arrow reconstructed from the pinned
// AsphaltDuell.exe (SHA-256 75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af):
//   FUN_00439090 (mesh), FUN_004388e0 (pose transform),
//   FUN_004389b0 (8.8 -> 16.16 screen bounds + even rounding),
//   FUN_00438f70 (viewport intersection test),
//   FUN_00438970 / FUN_00438b40 (half-open scanline fill + RGB565 blend),
//   0x420b1d..0x420b4a (120 Hz alpha advance: +4 capped at 255 / -8 while >= 0),
//   0x421885..0x4218b8 (composite before HUD while alpha > 0),
//   0x42433e..0x424370 (update projected mesh only when car drew 0 body spans).

#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/race_viewport.hpp"
#include "mcr/render/time_trial_hud.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace mcr::render {

// Exact binary32 quarter-turn constant added to heading in FUN_004388e0.
inline constexpr float kVehicleIndicatorQuarterTurn = std::bit_cast<float>(0x3fc90fdaU);

// Local 7-vertex arrow polygon from FUN_00439090 (shaft quad [0..3], head tri [4..6]).
inline constexpr std::array<std::array<int, 3>, 7> kVehicleIndicatorLocalVertices{{
    {-25, -5, 0},
    {-25, 5, 0},
    {7, 5, 0},
    {7, -5, 0},
    {7, 15, 0},
    {38, 0, 0},
    {7, -15, 0},
}};

// Evaluates FUN_004389b0 + FUN_00438f70 screen-space bounds visibility for a
// viewport-local 7-vertex shape.
[[nodiscard]] constexpr bool vehicle_indicator_bounds_visible(
    const std::array<OriginalWeaponVisualVertex, 7>& shape,
    std::int32_t viewport_width,
    std::int32_t viewport_height) noexcept {
    std::int32_t min_x_16 = std::numeric_limits<std::int32_t>::max();
    std::int32_t max_x_16 = std::numeric_limits<std::int32_t>::min();
    std::int32_t min_y = std::numeric_limits<std::int32_t>::max();
    std::int32_t max_y = std::numeric_limits<std::int32_t>::min();
    for (const auto& v : shape) {
        min_x_16 = std::min(min_x_16, v.x_16_16);
        max_x_16 = std::max(max_x_16, v.x_16_16);
        min_y = std::min(min_y, static_cast<std::int32_t>(v.y));
        max_y = std::max(max_y, static_cast<std::int32_t>(v.y));
    }
    // 0x438a85..0x438b33: floor min_x, compute even-rounded width/height.
    const std::int32_t min_x_floor_16 =
        static_cast<std::int32_t>(static_cast<std::uint32_t>(min_x_16) & 0xffff0000U);
    const std::int32_t x_origin = min_x_floor_16 >> 16;
    const std::int32_t y_origin = min_y;
    std::int32_t width = (max_x_16 - min_x_floor_16) >> 16;
    std::int32_t height = max_y - min_y;
    if (width & 1) ++width;
    if (height & 1) ++height;
    // 0x438fdc..0x43900e: reject when entirely outside [0, W) x [0, H).
    return (y_origin + height >= 0) && (x_origin + width >= 0) &&
           (x_origin < viewport_width) && (y_origin < viewport_height);
}

struct VehicleIndicator {
    int alpha{-1};
    bool hidden{};
    using Shape = std::array<OriginalWeaponVisualVertex, 7>;
    std::optional<Shape> candidate;
    std::optional<Shape> vertices;

    void reset() noexcept {
        alpha = -1;
        hidden = false;
        candidate.reset();
        vertices.reset();
    }

    // Advance opacity once per 120 Hz simulation tick (FUN_004201b0 0x420b1d..0x420b4a).
    void advance_alpha() noexcept {
        alpha = hidden_vehicle_arrow_next_alpha(alpha, hidden);
    }

    // What the player sees. `alpha` rests below zero while there is no arrow.
    [[nodiscard]] std::uint8_t opacity() const noexcept {
        return static_cast<std::uint8_t>(std::clamp(alpha, 0, 255));
    }

    // FUN_004388e0 undoes the car mesh's quarter turn before composing with the camera basis.
    void project(std::span<const float, 16> camera, std::array<float, 3> angles,
                 std::array<std::int32_t, 2> origin) noexcept {
        angles[0] += kVehicleIndicatorQuarterTurn;
        const auto transform = compose_original_scene_transform(camera, angles);
        std::array<std::int32_t, 12> fixed{};
        for (std::size_t i = 0; i < fixed.size(); ++i)
            fixed[i] = native_projection_coefficient_to_8_8(transform[i]);
        auto& shape = candidate.emplace();
        for (std::size_t i = 0; i < kVehicleIndicatorLocalVertices.size(); ++i)
            shape[i] = project_original_weapon_visual_vertex(
                kVehicleIndicatorLocalVertices[i], fixed, origin);
    }

    // Decide from what was just drawn whether the car needs its arrow.
    void observe(const NativeRaceViewport& view, std::size_t visible_spans) noexcept {
        const std::int32_t view_offset_x_16 = ((640 - view.width) / 2) * 65536;
        // 0x42433e updates the mesh only when the subject drew no body spans.
        // 0x4218a1 can still draw the last mesh while its opacity decays.
        hidden = false;
        if (candidate && visible_spans == 0U) {
            Shape local = *candidate;
            for (auto& p : local) p.x_16_16 -= view_offset_x_16;
            hidden = vehicle_indicator_bounds_visible(local, view.width, view.world_height);
            vertices = candidate;
        }
    }

    void composite(std::vector<std::uint16_t>& canvas, std::size_t canvas_width,
                   const NativeRaceViewport& view, std::size_t visible_spans,
                   std::uint16_t color) noexcept {
        observe(view, visible_spans);
        const std::int32_t view_offset_x_16 = ((640 - view.width) / 2) * 65536;
        if (alpha <= 0 || !vertices) return;
        const auto polygon = [&]<std::size_t N>(std::size_t start) {
            std::array<std::int32_t, N> x{}, y{};
            for (std::size_t i = 0; i < N; ++i) {
                const auto& p = (*vertices)[start + i];
                x[i] = p.x_16_16 - view_offset_x_16;
                y[i] = p.y;
            }
            rasterize_hidden_vehicle_polygon(
                static_cast<std::size_t>(view.width), static_cast<std::size_t>(view.world_height),
                x, y, [&](std::int64_t col, std::int32_t row) {
                    const auto idx =
                        static_cast<std::size_t>(row + view.y) * canvas_width +
                        static_cast<std::size_t>(col + view.x);
                    if (idx >= canvas.size()) return;
                    auto& dst = canvas[idx];
                    const auto blend = [&](unsigned mask) {
                        return (((dst & mask) * static_cast<unsigned>(255 - alpha) +
                                 (color & mask) * static_cast<unsigned>(alpha)) >>
                                8U) &
                               mask;
                    };
                    dst = static_cast<std::uint16_t>(
                        blend(0xf800U) | blend(0x07e0U) | blend(0x001fU));
                });
        };
        polygon.template operator()<4>(0);
        polygon.template operator()<3>(4);
    }
};

} // namespace mcr::render
