#pragma once

#include <array>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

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

// Captured original camera states for Liga A stages 1-3. Other candidates
// retain the resource-0 starting camera until their camera is observed.
[[nodiscard]] constexpr CourseRasterCameraPreset
course_raster_camera_preset(std::size_t candidate_resource_id) noexcept {
    switch (candidate_resource_id) {
    case 0U: return {5143, 1925, true};
    case 1U: return {5751, 2261, true};
    case 2U: return {5914, 1463, true};
    default: return {5143, 1925, false};
    }
}

} // namespace mcr::app
