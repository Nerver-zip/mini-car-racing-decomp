#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>

namespace mcr::render {

struct CourseMinimapRect {
    int x{};
    int y{};
    int width{};
    int height{};
};

// Place the tile-map inset at the top-right in window pixel coordinates.
[[nodiscard]] inline std::optional<CourseMinimapRect> course_minimap_layout(
    int window_width, int window_height, std::size_t map_width,
    std::size_t map_height) noexcept {
    if (window_width < 240 || window_height < 180 || map_width == 0U ||
        map_height == 0U) {
        return std::nullopt;
    }
    constexpr int margin = 16;
    const auto map_aspect = static_cast<double>(map_width) /
                            static_cast<double>(map_height);
    if (!std::isfinite(map_aspect) || map_aspect <= 0.0)
        return std::nullopt;

    const auto maximum_width = std::min(window_width / 3, 280);
    const auto maximum_height = std::min(window_height / 3, 210);
    auto minimap_width = maximum_width;
    auto minimap_height = std::max(
        1, static_cast<int>(std::lround(
               static_cast<double>(minimap_width) / map_aspect)));
    if (minimap_height > maximum_height) {
        minimap_height = maximum_height;
        minimap_width = std::max(
            1, static_cast<int>(std::lround(
                   static_cast<double>(minimap_height) * map_aspect)));
    }
    return CourseMinimapRect{window_width - minimap_width - margin, margin,
                             minimap_width, minimap_height};
}

[[nodiscard]] inline std::optional<std::array<std::size_t, 2U>>
course_minimap_cell_from_pointer(
    const CourseMinimapRect& rect, std::size_t map_width,
    std::size_t map_height, int pointer_x, int pointer_y) noexcept {
    if (rect.width <= 0 || rect.height <= 0 || map_width == 0U ||
        map_height == 0U || pointer_x < rect.x ||
        pointer_x >= rect.x + rect.width || pointer_y < rect.y ||
        pointer_y >= rect.y + rect.height) {
        return std::nullopt;
    }
    const auto local_x = static_cast<std::size_t>(pointer_x - rect.x);
    const auto local_y = static_cast<std::size_t>(pointer_y - rect.y);
    const auto cell_x = static_cast<std::size_t>(
        static_cast<double>(local_x) * static_cast<double>(map_width) /
        static_cast<double>(rect.width));
    const auto cell_y = static_cast<std::size_t>(
        static_cast<double>(local_y) * static_cast<double>(map_height) /
        static_cast<double>(rect.height));
    return std::array<std::size_t, 2U>{
        std::min(cell_x, map_width - 1U),
        std::min(cell_y, map_height - 1U)};
}

} // namespace mcr::render
