#include "mcr/render/native_drive_scene.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace mcr::render {
namespace {

[[nodiscard]] bool finite_state(const simulation::VehicleState& state) noexcept {
    return std::isfinite(state.map_x_units) &&
           std::isfinite(state.map_y_units) &&
           std::isfinite(state.heading_radians);
}

[[nodiscard]] std::int32_t clamp_camera_component(
    long double value, std::int32_t viewport_extent) noexcept {
    const auto minimum = static_cast<long double>(
        std::numeric_limits<std::int32_t>::min());
    const auto maximum = static_cast<long double>(
        std::numeric_limits<std::int32_t>::max()) - viewport_extent;
    return static_cast<std::int32_t>(std::clamp(value, minimum, maximum));
}

} // namespace

std::optional<std::array<std::int32_t, 2U>>
native_drive_course_raster_camera(
    const simulation::VehicleState& state,
    std::array<std::int32_t, 2U> initial_camera,
    double raster_pixels_per_vehicle_unit,
    double raster_heading_offset_radians,
    std::int32_t viewport_width,
    std::int32_t viewport_height) noexcept {
    if (!finite_state(state) ||
        !std::isfinite(raster_pixels_per_vehicle_unit) ||
        !std::isfinite(raster_heading_offset_radians) ||
        raster_pixels_per_vehicle_unit <= 0.0 ||
        viewport_width <= 0 || viewport_height <= 0) {
        return std::nullopt;
    }
    const auto cosine = std::cos(raster_heading_offset_radians);
    const auto sine = std::sin(raster_heading_offset_radians);
    const auto raster_x = cosine * state.map_x_units +
                          sine * state.map_y_units;
    const auto raster_y = sine * state.map_x_units -
                          cosine * state.map_y_units;
    const auto x = static_cast<long double>(initial_camera[0]) +
        std::round(static_cast<long double>(raster_x) *
                   raster_pixels_per_vehicle_unit);
    const auto y = static_cast<long double>(initial_camera[1]) +
        std::round(static_cast<long double>(raster_y) *
                   raster_pixels_per_vehicle_unit);
    return std::array<std::int32_t, 2U>{
        clamp_camera_component(x, viewport_width),
        clamp_camera_component(y, viewport_height)};
}

std::optional<std::array<std::int32_t, 2U>>
native_drive_projection_centering_offsets(
    const NativePickerProjection& projection,
    std::int32_t target_center_x,
    std::int32_t target_center_y) noexcept {
    if (projection.bounds.width <= 0 || projection.bounds.height <= 0) {
        return std::nullopt;
    }
    const auto desired_left = static_cast<std::int64_t>(target_center_x) -
                              projection.bounds.width / 2;
    const auto desired_top = static_cast<std::int64_t>(target_center_y) -
                             projection.bounds.height / 2;
    const auto offset_x = desired_left - projection.bounds.x_origin / 2;
    const auto offset_y = desired_top - projection.bounds.y_origin;
    if (offset_x < std::numeric_limits<std::int32_t>::min() ||
        offset_x > std::numeric_limits<std::int32_t>::max() ||
        offset_y < std::numeric_limits<std::int32_t>::min() ||
        offset_y > std::numeric_limits<std::int32_t>::max()) {
        return std::nullopt;
    }
    return std::array<std::int32_t, 2U>{
        static_cast<std::int32_t>(offset_x),
        static_cast<std::int32_t>(offset_y)};
}

std::optional<NativeDriveShadowPose> pose_native_drive_shadow(
    std::span<const NativeProjectedVertex> captured_polygon,
    double heading_radians,
    double pivot_x,
    double pivot_y) {
    if (captured_polygon.size() < 3U || !std::isfinite(heading_radians) ||
        !std::isfinite(pivot_x) || !std::isfinite(pivot_y)) {
        return std::nullopt;
    }

    NativeDriveShadowPose result;
    result.polygon.assign(captured_polygon.begin(), captured_polygon.end());
    if (heading_radians == 0.0) {
        std::int32_t minimum_x = std::numeric_limits<std::int32_t>::max();
        std::int32_t maximum_x = std::numeric_limits<std::int32_t>::min();
        std::int32_t minimum_y = std::numeric_limits<std::int32_t>::max();
        std::int32_t maximum_y = std::numeric_limits<std::int32_t>::min();
        for (const auto& vertex : captured_polygon) {
            const auto x = static_cast<double>(vertex.x_16_16) / 65536.0;
            minimum_x = std::min(minimum_x, static_cast<std::int32_t>(std::floor(x)));
            maximum_x = std::max(maximum_x, static_cast<std::int32_t>(std::ceil(x)));
            minimum_y = std::min(minimum_y, static_cast<std::int32_t>(vertex.y));
            maximum_y = std::max(maximum_y, static_cast<std::int32_t>(vertex.y));
        }
        result.bounds = {minimum_x, minimum_y, maximum_x, maximum_y};
        return result;
    }

    const double center_x = pivot_x;
    const double center_y = pivot_y;
    const auto cosine = std::cos(heading_radians);
    const auto sine = std::sin(heading_radians);

    double minimum_x = std::numeric_limits<double>::infinity();
    double maximum_x = -std::numeric_limits<double>::infinity();
    double minimum_y = std::numeric_limits<double>::infinity();
    double maximum_y = -std::numeric_limits<double>::infinity();
    for (auto& vertex : result.polygon) {
        const auto x = static_cast<double>(vertex.x_16_16) / 65536.0;
        const auto y = static_cast<double>(vertex.y);
        const auto dx = x - center_x;
        const auto dy = y - center_y;
        const auto posed_x = center_x + cosine * dx - sine * dy;
        const auto posed_y = center_y + sine * dx + cosine * dy;
        const auto fixed_x = std::round(posed_x * 65536.0);
        const auto integer_y = std::round(posed_y);
        if (!std::isfinite(fixed_x) || !std::isfinite(integer_y) ||
            fixed_x < std::numeric_limits<std::int32_t>::min() ||
            fixed_x > std::numeric_limits<std::int32_t>::max() ||
            integer_y < std::numeric_limits<std::int16_t>::min() ||
            integer_y > std::numeric_limits<std::int16_t>::max()) {
            return std::nullopt;
        }
        vertex.x_16_16 = static_cast<std::int32_t>(fixed_x);
        vertex.y = static_cast<std::int16_t>(integer_y);
        minimum_x = std::min(minimum_x, posed_x);
        maximum_x = std::max(maximum_x, posed_x);
        minimum_y = std::min(minimum_y, posed_y);
        maximum_y = std::max(maximum_y, posed_y);
    }
    const auto left = std::floor(minimum_x);
    const auto top = std::floor(minimum_y);
    const auto right = std::ceil(maximum_x);
    const auto bottom = std::ceil(maximum_y);
    if (left < std::numeric_limits<std::int32_t>::min() ||
        top < std::numeric_limits<std::int32_t>::min() ||
        right > std::numeric_limits<std::int32_t>::max() ||
        bottom > std::numeric_limits<std::int32_t>::max()) {
        return std::nullopt;
    }
    result.bounds = {static_cast<std::int32_t>(left),
                     static_cast<std::int32_t>(top),
                     static_cast<std::int32_t>(right),
                     static_cast<std::int32_t>(bottom)};
    return result;
}

} // namespace mcr::render
