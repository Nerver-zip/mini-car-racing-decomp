#pragma once

#include "mcr/formats/asphalt_duell_course.hpp"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace mcr::app {

inline constexpr std::size_t confirmed_liga_stage_count = 35U;
inline constexpr std::size_t stages_per_liga = 5U;

[[nodiscard]] constexpr bool is_confirmed_liga_course_resource(
    std::size_t candidate_resource_id) noexcept {
    return candidate_resource_id < confirmed_liga_stage_count;
}

// Candidate browsing stays within the verified A-G range. At either end,
// return no adjacent resource instead of exposing an unverified table row.
[[nodiscard]] constexpr std::optional<std::size_t>
adjacent_confirmed_liga_course_resource(std::size_t candidate_resource_id,
                                        bool next) noexcept {
    if (!is_confirmed_liga_course_resource(candidate_resource_id))
        return std::nullopt;
    if (next) {
        if (candidate_resource_id + 1U >= confirmed_liga_stage_count)
            return std::nullopt;
        return candidate_resource_id + 1U;
    }
    if (candidate_resource_id == 0U) return std::nullopt;
    return candidate_resource_id - 1U;
}

struct ConfirmedCourseStage {
    char liga{};
    std::uint8_t stage{};
};

struct CourseRasterCameraPreset {
    std::int32_t x{};
    std::int32_t y{};
    bool observed{};

    [[nodiscard]] constexpr std::array<std::int32_t, 2U> position() const noexcept {
        return {x, y};
    }
};

enum class CourseRasterStartSource {
    observed_game_camera,
    tile_coverage_navigation_start,
    empty_map_fallback,
};

struct CourseRasterStart {
    std::array<std::int32_t, 2U> position{};
    CourseRasterStartSource source{CourseRasterStartSource::empty_map_fallback};
};

inline constexpr double minimum_course_raster_zoom = 0.5;
inline constexpr double maximum_course_raster_zoom = 4.0;

struct CourseRasterView {
    std::int32_t camera_x{};
    std::int32_t camera_y{};
    double zoom{1.0};

    [[nodiscard]] std::array<std::size_t, 2U> extent(
        std::size_t base_width, std::size_t base_height) const noexcept {
        const auto safe_zoom = std::clamp(
            std::isfinite(zoom) ? zoom : 1.0,
            minimum_course_raster_zoom, maximum_course_raster_zoom);
        const auto scaled = [safe_zoom](std::size_t dimension) {
            return static_cast<std::size_t>(std::max<long long>(
                1LL, std::llround(static_cast<double>(dimension) / safe_zoom)));
        };
        return {scaled(base_width), scaled(base_height)};
    }

    void set_zoom(double requested_zoom, std::size_t base_width,
                  std::size_t base_height) noexcept {
        if (!std::isfinite(requested_zoom)) return;
        const auto next_zoom = std::clamp(requested_zoom,
            minimum_course_raster_zoom, maximum_course_raster_zoom);
        const auto old_extent = extent(base_width, base_height);
        const CourseRasterView next_view{camera_x, camera_y, next_zoom};
        const auto next_extent = next_view.extent(base_width, base_height);
        const auto centered_coordinate = [](std::int32_t coordinate,
                                            std::size_t old_size,
                                            std::size_t new_size) {
            const auto delta = (static_cast<std::int64_t>(old_size) -
                                static_cast<std::int64_t>(new_size)) / 2;
            const auto centered = static_cast<std::int64_t>(coordinate) + delta;
            return static_cast<std::int32_t>(std::clamp<std::int64_t>(
                centered, std::numeric_limits<std::int32_t>::min(),
                std::numeric_limits<std::int32_t>::max()));
        };
        camera_x = centered_coordinate(camera_x, old_extent[0], next_extent[0]);
        camera_y = centered_coordinate(camera_y, old_extent[1], next_extent[1]);
        zoom = next_zoom;
    }
};

[[nodiscard]] inline std::optional<std::array<std::int32_t, 2U>>
course_raster_camera_for_overview_cell(
    std::int32_t minimum_column, std::size_t minimum_row,
    std::size_t overview_width, std::size_t overview_height,
    std::size_t cell_x, std::size_t cell_y,
    const CourseRasterView& view,
    std::size_t base_width, std::size_t base_height) noexcept {
    if (overview_width == 0U || overview_height == 0U ||
        cell_x >= overview_width || cell_y >= overview_height ||
        base_width == 0U || base_height == 0U ||
        minimum_row >= formats::asphalt_duell_course_tile_map_row_count ||
        cell_y >= formats::asphalt_duell_course_tile_map_row_count -
                      minimum_row) {
        return std::nullopt;
    }
    const auto extent = view.extent(base_width, base_height);
    const auto column = static_cast<std::int64_t>(minimum_column) +
                        static_cast<std::int64_t>(cell_x);
    const auto row = static_cast<std::int64_t>(minimum_row + cell_y);
    const auto center_x = column * 16 + 8;
    const auto center_y = row * 16 + 8;
    const auto camera_x = center_x -
                          static_cast<std::int64_t>(extent[0] / 2U);
    const auto camera_y = center_y -
                          static_cast<std::int64_t>(extent[1] / 2U);
    return std::array<std::int32_t, 2U>{
        static_cast<std::int32_t>(std::clamp<std::int64_t>(
            camera_x, std::numeric_limits<std::int32_t>::min(),
            std::numeric_limits<std::int32_t>::max())),
        static_cast<std::int32_t>(std::clamp<std::int64_t>(
            camera_y, std::numeric_limits<std::int32_t>::min(),
            std::numeric_limits<std::int32_t>::max()))};
}

// Map a camera-aligned raster viewport center to normalized overview UVs.
// Returns no marker when the camera center lies outside the populated map.
[[nodiscard]] inline std::optional<std::array<float, 2U>>
course_overview_marker_for_raster_camera(
    std::int32_t camera_x, std::int32_t camera_y,
    std::size_t viewport_width, std::size_t viewport_height,
    std::int32_t minimum_column, std::size_t minimum_row,
    std::size_t overview_width, std::size_t overview_height) noexcept {
    if (viewport_width == 0U || viewport_height == 0U ||
        overview_width == 0U || overview_height == 0U) {
        return std::nullopt;
    }
    const auto center_x = static_cast<double>(camera_x) +
                          static_cast<double>(viewport_width) * 0.5;
    const auto center_y = static_cast<double>(camera_y) +
                          static_cast<double>(viewport_height) * 0.5;
    const auto map_x = center_x / 16.0 -
                       static_cast<double>(minimum_column);
    const auto map_y = center_y / 16.0 -
                       static_cast<double>(minimum_row);
    if (!std::isfinite(map_x) || !std::isfinite(map_y) || map_x < 0.0 ||
        map_y < 0.0 || map_x >= static_cast<double>(overview_width) ||
        map_y >= static_cast<double>(overview_height)) {
        return std::nullopt;
    }
    return std::array<float, 2U>{
        static_cast<float>(map_x / static_cast<double>(overview_width)),
        static_cast<float>(map_y / static_cast<double>(overview_height))};
}

// Convert pointer motion to course-raster camera motion while retaining
// fractional movement across events. Positive pointer motion pans the image
// with the pointer by moving the raster camera in the opposite direction.
[[nodiscard]] inline std::int32_t course_raster_camera_delta_for_drag(
    double screen_delta, double screen_pixels_per_course_pixel,
    double& remainder) noexcept {
    if (!std::isfinite(screen_delta) ||
        !std::isfinite(screen_pixels_per_course_pixel) ||
        screen_pixels_per_course_pixel <= 0.0) return 0;
    const auto movement = -screen_delta / screen_pixels_per_course_pixel +
                          remainder;
    const auto bounded = std::clamp(
        movement,
        static_cast<double>(std::numeric_limits<std::int32_t>::min()),
        static_cast<double>(std::numeric_limits<std::int32_t>::max()));
    const auto integral = std::trunc(bounded);
    remainder = bounded - integral;
    return static_cast<std::int32_t>(integral);
}

// Confirmed Liga A-G stages map in order to resources 0-34, five per Liga.
[[nodiscard]] constexpr std::optional<ConfirmedCourseStage>
confirmed_course_stage(std::size_t candidate_resource_id) noexcept {
    if (candidate_resource_id >= confirmed_liga_stage_count) return std::nullopt;
    return ConfirmedCourseStage{
        static_cast<char>('A' + candidate_resource_id / stages_per_liga),
        static_cast<std::uint8_t>(candidate_resource_id % stages_per_liga + 1U)};
}

// Captured original camera states for Liga A stages 1-3. Other resources use
// a DAT-derived coverage start, not an assumed original camera state.
[[nodiscard]] constexpr CourseRasterCameraPreset
course_raster_camera_preset(std::size_t candidate_resource_id) noexcept {
    switch (candidate_resource_id) {
    case 0U: return {5143, 1925, true};
    case 1U: return {5751, 2261, true};
    case 2U: return {5914, 1463, true};
    default: return {0, 0, false};
    }
}

// Unobserved stages start on the viewport containing the most referenced
// course-map cells. Ties favor the region nearest the whole-map centroid. This
// is a navigation default derived from DAT map data, not a game camera state.
[[nodiscard]] inline std::optional<std::array<std::int32_t, 2U>>
course_raster_best_covered_viewport(
    const formats::AsphaltDuellCoursePayloadView& course,
    std::size_t viewport_width, std::size_t viewport_height) {
    if (viewport_width == 0U || viewport_height == 0U ||
        viewport_width > static_cast<std::size_t>(
                             std::numeric_limits<std::int32_t>::max()) ||
        viewport_height > static_cast<std::size_t>(
                              std::numeric_limits<std::int32_t>::max())) {
        return std::nullopt;
    }

    std::vector<std::vector<std::int32_t>> referenced_columns(
        course.tile_map_rows.size());
    long double sum_columns{};
    long double sum_rows{};
    std::size_t referenced_cell_count{};
    for (std::size_t row_index = 0U;
         row_index < course.tile_map_rows.size(); ++row_index) {
        const auto row = course.tile_map_row(row_index);
        if (!row || !row->has_cells()) continue;
        for (auto column = static_cast<std::int64_t>(row->minimum_column);
             column <= row->maximum_column; ++column) {
            if (!course.tile_pattern(row_index,
                                     static_cast<std::int32_t>(column))) {
                continue;
            }
            const auto map_column = static_cast<std::int32_t>(column);
            referenced_columns[row_index].push_back(map_column);
            sum_columns += static_cast<long double>(map_column);
            sum_rows += static_cast<long double>(row_index);
            ++referenced_cell_count;
        }
    }
    if (referenced_cell_count == 0U) return std::nullopt;

    const auto columns_per_view = static_cast<std::int64_t>(
        (viewport_width + 15U) / 16U);
    const auto rows_per_view = std::min(
        referenced_columns.size(), (viewport_height + 15U) / 16U);
    std::map<std::int32_t, std::size_t> active_column_counts;
    const auto update_active_rows = [&](std::size_t row_index, bool add) {
        if (row_index >= referenced_columns.size()) return;
        for (const auto column : referenced_columns[row_index]) {
            if (add) {
                ++active_column_counts[column];
            } else {
                const auto found = active_column_counts.find(column);
                if (found == active_column_counts.end()) continue;
                if (found->second <= 1U)
                    active_column_counts.erase(found);
                else
                    --found->second;
            }
        }
    };
    for (std::size_t row_index = 0U; row_index < rows_per_view; ++row_index)
        update_active_rows(row_index, true);

    std::size_t best_reference_count{};
    long double best_distance = std::numeric_limits<long double>::infinity();
    std::size_t best_top_row{};
    std::int32_t best_minimum_column{};
    std::int32_t best_maximum_column{};
    const auto whole_map_center_column =
        sum_columns / static_cast<long double>(referenced_cell_count);
    const auto whole_map_center_row =
        sum_rows / static_cast<long double>(referenced_cell_count);

    for (std::size_t top_row = 0U;
         top_row < referenced_columns.size(); ++top_row) {
        if (top_row != 0U) {
            update_active_rows(top_row - 1U, false);
            update_active_rows(top_row + rows_per_view - 1U, true);
        }
        const std::vector<std::pair<std::int32_t, std::size_t>> columns(
            active_column_counts.begin(), active_column_counts.end());
        std::size_t left{};
        std::size_t references_in_window{};
        for (std::size_t right = 0U; right < columns.size(); ++right) {
            references_in_window += columns[right].second;
            while (left <= right &&
                   static_cast<std::int64_t>(columns[right].first) -
                           columns[left].first >= columns_per_view) {
                references_in_window -= columns[left].second;
                ++left;
            }
            if (references_in_window == 0U) continue;

            const auto center_column =
                (static_cast<long double>(columns[left].first) +
                 static_cast<long double>(columns[right].first)) / 2.0L;
            const auto center_row = static_cast<long double>(top_row) +
                static_cast<long double>(rows_per_view - 1U) / 2.0L;
            const auto column_delta = center_column - whole_map_center_column;
            const auto row_delta = center_row - whole_map_center_row;
            const auto distance = column_delta * column_delta +
                                 row_delta * row_delta;
            if (references_in_window < best_reference_count ||
                (references_in_window == best_reference_count &&
                 distance >= best_distance)) {
                continue;
            }
            best_reference_count = references_in_window;
            best_distance = distance;
            best_top_row = top_row;
            best_minimum_column = columns[left].first;
            best_maximum_column = columns[right].first;
        }
    }
    if (best_reference_count == 0U) return std::nullopt;

    auto minimum_row = referenced_columns.size();
    std::size_t maximum_row{};
    auto minimum_column = std::numeric_limits<std::int32_t>::max();
    auto maximum_column = std::numeric_limits<std::int32_t>::min();
    const auto row_end = std::min(referenced_columns.size(),
                                  best_top_row + rows_per_view);
    for (std::size_t row_index = best_top_row; row_index < row_end;
         ++row_index) {
        const auto& row_columns = referenced_columns[row_index];
        const auto first = std::lower_bound(row_columns.begin(), row_columns.end(),
                                            best_minimum_column);
        const auto last = std::upper_bound(first, row_columns.end(),
                                           best_maximum_column);
        if (first == last) continue;
        minimum_row = std::min(minimum_row, row_index);
        maximum_row = std::max(maximum_row, row_index);
        minimum_column = std::min(minimum_column, *first);
        maximum_column = std::max(maximum_column, *(last - 1));
    }
    if (minimum_row == referenced_columns.size()) return std::nullopt;

    const auto center_x =
        (static_cast<std::int64_t>(minimum_column) + maximum_column) * 8 + 8;
    const auto center_y =
        (static_cast<std::int64_t>(minimum_row) +
         static_cast<std::int64_t>(maximum_row)) * 8 + 8;
    const auto camera_x = center_x -
                          static_cast<std::int64_t>(viewport_width / 2U);
    const auto camera_y = center_y -
                          static_cast<std::int64_t>(viewport_height / 2U);
    if (camera_x < std::numeric_limits<std::int32_t>::min() ||
        camera_x > std::numeric_limits<std::int32_t>::max() ||
        camera_y < std::numeric_limits<std::int32_t>::min() ||
        camera_y > std::numeric_limits<std::int32_t>::max()) {
        return std::nullopt;
    }
    return std::array<std::int32_t, 2U>{
        static_cast<std::int32_t>(camera_x),
        static_cast<std::int32_t>(camera_y)};
}

[[nodiscard]] inline CourseRasterStart course_raster_start(
    std::size_t candidate_resource_id,
    const formats::AsphaltDuellCoursePayloadView& course,
    std::size_t viewport_width, std::size_t viewport_height) {
    const auto preset = course_raster_camera_preset(candidate_resource_id);
    if (preset.observed) {
        return {preset.position(), CourseRasterStartSource::observed_game_camera};
    }
    if (const auto start = course_raster_best_covered_viewport(
            course, viewport_width, viewport_height)) {
        return {*start,
                CourseRasterStartSource::tile_coverage_navigation_start};
    }
    return {{0, 0}, CourseRasterStartSource::empty_map_fallback};
}

} // namespace mcr::app
