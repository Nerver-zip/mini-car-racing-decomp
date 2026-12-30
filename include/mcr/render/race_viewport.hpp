#pragma once

#include "mcr/formats/asphalt_duell_minimap.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

namespace mcr::render {

// Logical screen coordinates. The scene and the HUD both use native pixels.
struct NativeRaceViewport {
    int x{};
    int y{};
    int width{640};
    int world_height{220};
    int status_height{20};
    int status_y{460};
    std::size_t index{};
    std::size_t count{1};

    [[nodiscard]] bool last() const noexcept { return index + 1 == count; }
};

// FUN_0043c390 places the counters on the outside edges. The minimap
// belongs to the entire screen and is drawn after the last driver's panel.
struct RaceHudLayout {
    long lap_x{};
    long counter_y{};
    long rank_x{160};
    long suffix_offset{9};
    long center_x{320};
    long banner_y{40};
    std::size_t status_x{};
    std::size_t status_y{460};
    long map_x{};
    long map_y{};
    bool compact{};
    bool inset_map{};
};

[[nodiscard]] constexpr RaceHudLayout race_hud_layout(const NativeRaceViewport &view,
                                                       long map_side,
                                                       std::optional<formats::MinimapInk> authored =
                                                           std::nullopt) noexcept {
    if (view.count <= 1) {
        // The drawing of an authored map starts below the lap counter, which
        // ends at row 36, and in line with its label.
        if (authored)
            return {.map_x = 12 - authored->left, .map_y = 42 - authored->top, .inset_map = true};
        return {};
    }
    const bool compact = view.count >= 3;
    const bool upper = view.status_y == 0;
    const long left = view.x ? 520 : 0;
    const long half = map_side / 2;
    return {left, upper ? 22 : compact ? 440 : 418, left + (compact ? 80 : 160), 0,
            view.x + view.width / 2, upper ? 24 : 264,
            static_cast<std::size_t>(view.x), static_cast<std::size_t>(view.status_y),
            compact ? (view.count == 3 ? 480 : 320) - half : 10,
            (view.count == 3 ? 360 : 240) - half, compact};
}

inline void draw_race_dividers(std::span<std::uint16_t> screen, std::size_t count) {
    if (count < 2 || screen.size() != 640 * 480) return;
    std::fill_n(screen.begin() + 240 * 640, 640, 0);
    if (count > 2)
        for (int row = 0; row < 480; ++row) screen[row * 640 + 320] = 0;
}

// Project each camera onto its own 640-wide raster. Quadrants take the
// central columns, leaving the HUD and the final window scaling independent.
inline void compose_race_view(std::vector<std::uint16_t> &screen,
                              std::span<const std::uint16_t> world,
                              const NativeRaceViewport &view) {
    constexpr std::size_t pixels = 640 * 480;
    if (view.index >= view.count || view.count > 4 || view.width <= 0 ||
        view.width > 640 || view.world_height <= 0 || view.world_height > 460 ||
        view.x < 0 || view.x > 640 - view.width || view.y < 0 ||
        view.y > 480 - view.world_height || world.size() != pixels ||
        (view.index && screen.size() != pixels))
        throw std::invalid_argument("invalid race viewport or surface");
    if (!view.index) screen.assign(pixels, 0);
    for (int row = 0; row < view.world_height; ++row) {
        const auto source = world.begin() + row * 640 + (640 - view.width) / 2;
        std::copy_n(source, view.width, screen.begin() + (view.y + row) * 640 + view.x);
    }
}

} // namespace mcr::render
