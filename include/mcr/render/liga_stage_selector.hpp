#pragma once

#include "mcr/app/course_viewer_navigation.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>

namespace mcr::render {

inline constexpr int liga_stage_selector_art_width = 260;
inline constexpr int liga_stage_selector_art_height = 244;

struct LigaStageSelectorLayout {
    int x{};
    int y{};
    int width{};
    int height{};
    double scale{};

    [[nodiscard]] constexpr bool contains(double pointer_x,
                                          double pointer_y) const noexcept {
        return width > 0 && height > 0 && pointer_x >= x &&
               pointer_x < x + width && pointer_y >= y &&
               pointer_y < y + height;
    }
};

[[nodiscard]] inline LigaStageSelectorLayout liga_stage_selector_layout(
    int viewport_width, int viewport_height) noexcept {
    if (viewport_width <= 0 || viewport_height <= 0) return {};
    constexpr double margin = 16.0;
    const auto scale = std::min(
        1.0, std::min((static_cast<double>(viewport_width) - margin * 2.0) /
                          liga_stage_selector_art_width,
                      (static_cast<double>(viewport_height) - margin * 2.0) /
                          liga_stage_selector_art_height));
    if (!std::isfinite(scale) || scale <= 0.0) return {};
    const auto width = std::max(
        1, static_cast<int>(std::lround(liga_stage_selector_art_width * scale)));
    const auto height = std::max(
        1, static_cast<int>(std::lround(liga_stage_selector_art_height * scale)));
    const auto scaled_margin = static_cast<int>(std::lround(margin * scale));
    return {viewport_width - scaled_margin - width, scaled_margin, width, height,
            scale};
}

// Convert a viewport-pixel click in the selector to the confirmed resource
// order. Only the 35 visible stage buttons accept a selection.
[[nodiscard]] inline std::optional<std::size_t>
liga_stage_selector_resource_at(const LigaStageSelectorLayout& layout,
                                double pointer_x,
                                double pointer_y) noexcept {
    if (!layout.contains(pointer_x, pointer_y) || layout.scale <= 0.0)
        return std::nullopt;
    const auto art_x = (pointer_x - layout.x) / layout.scale;
    const auto art_y = (pointer_y - layout.y) / layout.scale;
    constexpr double first_button_x = 54.0;
    constexpr double first_button_y = 58.0;
    constexpr double button_width = 34.0;
    constexpr double button_height = 20.0;
    constexpr double button_stride_x = 38.0;
    constexpr double button_stride_y = 25.0;
    if (art_x < first_button_x || art_y < first_button_y) return std::nullopt;
    const auto relative_x = art_x - first_button_x;
    const auto relative_y = art_y - first_button_y;
    const auto column = static_cast<std::size_t>(relative_x / button_stride_x);
    const auto row = static_cast<std::size_t>(relative_y / button_stride_y);
    if (column >= app::stages_per_liga || row >= app::confirmed_liga_stage_count /
                                                   app::stages_per_liga ||
        relative_x - static_cast<double>(column) * button_stride_x >=
            button_width ||
        relative_y - static_cast<double>(row) * button_stride_y >=
            button_height) {
        return std::nullopt;
    }
    const auto resource = row * app::stages_per_liga + column;
    if (!app::is_confirmed_liga_course_resource(resource)) return std::nullopt;
    return resource;
}

} // namespace mcr::render
