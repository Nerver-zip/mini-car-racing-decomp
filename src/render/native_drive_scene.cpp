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
    double target_anchor_x,
    double target_anchor_y) noexcept {
    if (projection.bounds.width <= 0 || projection.bounds.height <= 0) {
        return std::nullopt;
    }
    if (!std::isfinite(target_anchor_x) || !std::isfinite(target_anchor_y)) {
        return std::nullopt;
    }
    // Mode-1 X uses a 2x intermediate coordinate; the reference metadata is
    // relative to the normalized projected origin. Legacy projections still
    // center their full bounds as before.
    const auto anchor_x = projection.reference_anchor.valid
        ? static_cast<double>(projection.reference_anchor.x_16_16) / 131'072.0
        : static_cast<double>(projection.bounds.width) / 4.0;
    const auto anchor_y = projection.reference_anchor.valid
        ? static_cast<double>(projection.reference_anchor.y)
        : static_cast<double>(projection.bounds.height) / 2.0;
    const auto desired_left = std::round(target_anchor_x - anchor_x);
    const auto desired_top = std::round(target_anchor_y - anchor_y);
    if (desired_left < std::numeric_limits<std::int32_t>::min() ||
        desired_left > std::numeric_limits<std::int32_t>::max() ||
        desired_top < std::numeric_limits<std::int32_t>::min() ||
        desired_top > std::numeric_limits<std::int32_t>::max()) {
        return std::nullopt;
    }
    const auto offset_x = static_cast<std::int64_t>(desired_left) -
                          projection.bounds.x_origin / 2;
    const auto offset_y = static_cast<std::int64_t>(desired_top) -
                          projection.bounds.y_origin;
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

std::optional<NativeDriveShadowSource> make_native_drive_shadow_source(
    std::span<const NativeProjectedVertex, 4U> captured_polygon,
    std::span<const float, 16U> row_major_main_matrix,
    std::array<double, 2U> vehicle_anchor,
    std::array<double, 2U> bounds_center_from_axle) noexcept {
    if (!std::isfinite(vehicle_anchor[0]) ||
        !std::isfinite(vehicle_anchor[1]) ||
        !std::isfinite(bounds_center_from_axle[0]) ||
        !std::isfinite(bounds_center_from_axle[1]) ||
        !std::all_of(row_major_main_matrix.begin(),
                     row_major_main_matrix.begin() + 12,
                     [](float value) { return std::isfinite(value); })) {
        return std::nullopt;
    }

    const auto coefficients = native_projection_matrix_coefficients_8_8(
        std::span<const float, 12U>{row_major_main_matrix.data(), 12U});
    // Race mode stores horizontal coordinates in a 2x intermediate and
    // vertical screen coordinates top-down. The matrix is quantized exactly
    // as it is for the zero-heading mode-1 projection.
    NativeDriveShadowSource result;
    result.polygon = {captured_polygon[0], captured_polygon[1],
                      captured_polygon[2], captured_polygon[3]};
    result.screen_from_vehicle_xy = {
        static_cast<double>(coefficients[0]) / 131072.0,
        static_cast<double>(coefficients[1]) / 131072.0,
        -static_cast<double>(coefficients[4]) / 65536.0,
        -static_cast<double>(coefficients[5]) / 65536.0,
    };
    result.vehicle_anchor = vehicle_anchor;
    const auto& basis = result.screen_from_vehicle_xy;
    // The captured quad is the projection of an XY bounds rectangle at a
    // common height. Its centroid locates that rectangle's ground-plane
    // center, including the original view's fixed height correction. Move
    // from that center to the axle in source XY before rotating. Rotating
    // around the projected axle at wheel height instead rotates the height
    // offset itself, making the shadow orbit as the car turns.
    double centroid_x = 0.0;
    double centroid_y = 0.0;
    for (const auto& vertex : captured_polygon) {
        centroid_x += static_cast<double>(vertex.x_16_16) / (4.0 * 65536.0);
        centroid_y += static_cast<double>(vertex.y) / 4.0;
    }
    result.ground_anchor = {
        centroid_x - basis[0] * bounds_center_from_axle[0] -
            basis[1] * bounds_center_from_axle[1],
        centroid_y - basis[2] * bounds_center_from_axle[0] -
            basis[3] * bounds_center_from_axle[1],
    };
    const auto determinant = basis[0] * basis[3] - basis[1] * basis[2];
    const auto basis_scale = std::max({std::abs(basis[0]), std::abs(basis[1]),
                                       std::abs(basis[2]), std::abs(basis[3])});
    if (!std::isfinite(result.ground_anchor[0]) ||
        !std::isfinite(result.ground_anchor[1]) ||
        !std::isfinite(determinant) || basis_scale == 0.0 ||
        std::abs(determinant) <=
            std::numeric_limits<double>::epsilon() * basis_scale * basis_scale) {
        return std::nullopt;
    }
    return result;
}

std::optional<NativeDriveShadowSource>
make_native_drive_shadow_source_from_bounds(
    double min_source_x,
    double min_source_y,
    double max_source_x,
    double max_source_y,
    std::array<double, 2U> axle_source,
    std::span<const float, 16U> row_major_main_matrix,
    std::array<double, 2U> vehicle_anchor,
    std::array<double, 2U> ground_screen_offset) noexcept {
    if (!std::isfinite(min_source_x) || !std::isfinite(min_source_y) ||
        !std::isfinite(max_source_x) || !std::isfinite(max_source_y) ||
        min_source_x >= max_source_x || min_source_y >= max_source_y ||
        !std::isfinite(axle_source[0]) || !std::isfinite(axle_source[1]) ||
        !std::isfinite(vehicle_anchor[0]) || !std::isfinite(vehicle_anchor[1]) ||
        !std::isfinite(ground_screen_offset[0]) ||
        !std::isfinite(ground_screen_offset[1]) ||
        !std::all_of(row_major_main_matrix.begin(),
                     row_major_main_matrix.begin() + 12,
                     [](float value) { return std::isfinite(value); })) {
        return std::nullopt;
    }

    const auto coefficients = native_projection_matrix_coefficients_8_8(
        std::span<const float, 12U>{row_major_main_matrix.data(), 12U});
    NativeDriveShadowSource result;
    result.screen_from_vehicle_xy = {
        static_cast<double>(coefficients[0]) / 131072.0,
        static_cast<double>(coefficients[1]) / 131072.0,
        -static_cast<double>(coefficients[4]) / 65536.0,
        -static_cast<double>(coefficients[5]) / 65536.0,
    };
    const auto& basis = result.screen_from_vehicle_xy;
    const auto determinant = basis[0] * basis[3] - basis[1] * basis[2];
    const auto basis_scale = std::max({std::abs(basis[0]), std::abs(basis[1]),
                                       std::abs(basis[2]), std::abs(basis[3])});
    if (!std::isfinite(determinant) || basis_scale == 0.0 ||
        std::abs(determinant) <=
            std::numeric_limits<double>::epsilon() * basis_scale * basis_scale) {
        return std::nullopt;
    }

    result.vehicle_anchor = vehicle_anchor;
    result.ground_anchor = {
        vehicle_anchor[0] + ground_screen_offset[0],
        vehicle_anchor[1] + ground_screen_offset[1],
    };

    const std::array<std::array<double, 2U>, 4U> corners{{
        {min_source_x - axle_source[0], min_source_y - axle_source[1]},
        {min_source_x - axle_source[0], max_source_y - axle_source[1]},
        {max_source_x - axle_source[0], max_source_y - axle_source[1]},
        {max_source_x - axle_source[0], min_source_y - axle_source[1]},
    }};
    for (std::size_t i = 0; i < 4U; ++i) {
        const double sx = result.ground_anchor[0] +
            basis[0] * corners[i][0] + basis[1] * corners[i][1];
        const double sy = result.ground_anchor[1] +
            basis[2] * corners[i][0] + basis[3] * corners[i][1];
        const double fixed_x = std::round(sx * 65536.0);
        const double int_y = std::round(sy);
        if (!std::isfinite(fixed_x) || !std::isfinite(int_y) ||
            fixed_x < std::numeric_limits<std::int32_t>::min() ||
            fixed_x > std::numeric_limits<std::int32_t>::max() ||
            int_y < std::numeric_limits<std::int16_t>::min() ||
            int_y > std::numeric_limits<std::int16_t>::max()) {
            return std::nullopt;
        }
        result.polygon[i] = NativeProjectedVertex{
            static_cast<std::int32_t>(fixed_x),
            static_cast<std::int16_t>(int_y),
            0,
            0,
        };
    }
    return result;
}

std::optional<std::array<std::int32_t, 2U>>
native_original_world_raster_camera(
    double pos_x,
    double pos_y,
    double pos_z,
    double start_pos_x,
    double start_pos_y,
    std::array<std::int32_t, 2U> start_camera,
    std::int32_t viewport_width,
    std::int32_t viewport_height) noexcept {
    if (!std::isfinite(pos_x) || !std::isfinite(pos_y) ||
        !std::isfinite(pos_z) || !std::isfinite(start_pos_x) ||
        !std::isfinite(start_pos_y) || viewport_width <= 0 ||
        viewport_height <= 0) {
        return std::nullopt;
    }
    // Recovered from FUN_00424f80 telemetry correlation on Course A1:
    // track_X = 199.1213*x + 199.1213*y, track_Y = 68.74*x - 68.74*y - 119.0*z
    constexpr double kMxX = 199.1213;
    constexpr double kMxY = 199.1213;
    constexpr double kMyX = 68.74;
    constexpr double kMyY = -68.74;
    constexpr double kMyZ = -119.0;
    const double dx = pos_x - start_pos_x;
    const double dy = pos_y - start_pos_y;
    const auto cam_x = static_cast<long double>(start_camera[0]) +
        std::round(static_cast<long double>(kMxX * dx + kMxY * dy));
    const auto cam_y = static_cast<long double>(start_camera[1]) +
        std::round(static_cast<long double>(kMyX * dx + kMyY * dy + kMyZ * pos_z));
    return std::array<std::int32_t, 2U>{
        clamp_camera_component(cam_x, viewport_width),
        clamp_camera_component(cam_y, viewport_height)};
}

std::optional<NativeDriveShadowPose> pose_native_drive_shadow(
    const NativeDriveShadowSource& source,
    double heading_radians,
    std::array<double, 2U> current_vehicle_anchor) {
    if (!std::isfinite(heading_radians) ||
        !std::isfinite(current_vehicle_anchor[0]) ||
        !std::isfinite(current_vehicle_anchor[1])) {
        return std::nullopt;
    }

    const auto& basis = source.screen_from_vehicle_xy;
    const auto determinant = basis[0] * basis[3] - basis[1] * basis[2];
    const auto basis_scale = std::max({std::abs(basis[0]), std::abs(basis[1]),
                                       std::abs(basis[2]), std::abs(basis[3])});
    if (!std::isfinite(determinant) || basis_scale == 0.0 ||
        std::abs(determinant) <=
            std::numeric_limits<double>::epsilon() * basis_scale * basis_scale) {
        return std::nullopt;
    }

    NativeDriveShadowPose result;
    result.polygon.assign(source.polygon.begin(), source.polygon.end());
    const bool captured_pose = heading_radians == 0.0 &&
        current_vehicle_anchor == source.vehicle_anchor;
    if (captured_pose) {
        std::int32_t minimum_x = std::numeric_limits<std::int32_t>::max();
        std::int32_t maximum_x = std::numeric_limits<std::int32_t>::min();
        std::int32_t minimum_y = std::numeric_limits<std::int32_t>::max();
        std::int32_t maximum_y = std::numeric_limits<std::int32_t>::min();
        for (const auto& vertex : result.polygon) {
            const auto x = static_cast<double>(vertex.x_16_16) / 65536.0;
            minimum_x = std::min(minimum_x,
                                 static_cast<std::int32_t>(std::floor(x)));
            maximum_x = std::max(maximum_x,
                                 static_cast<std::int32_t>(std::ceil(x)));
            minimum_y = std::min(minimum_y,
                                 static_cast<std::int32_t>(vertex.y));
            maximum_y = std::max(maximum_y,
                                 static_cast<std::int32_t>(vertex.y));
        }
        result.bounds = {minimum_x, minimum_y, maximum_x, maximum_y};
        return result;
    }

    const auto cosine = std::cos(heading_radians);
    const auto sine = std::sin(heading_radians);

    double minimum_x = std::numeric_limits<double>::infinity();
    double maximum_x = -std::numeric_limits<double>::infinity();
    double minimum_y = std::numeric_limits<double>::infinity();
    double maximum_y = -std::numeric_limits<double>::infinity();
    for (auto& vertex : result.polygon) {
        const auto x = static_cast<double>(vertex.x_16_16) / 65536.0;
        const auto y = static_cast<double>(vertex.y);
        const auto screen_dx = x - source.ground_anchor[0];
        const auto screen_dy = y - source.ground_anchor[1];
        const auto local_x =
            (basis[3] * screen_dx - basis[1] * screen_dy) / determinant;
        const auto local_y =
            (-basis[2] * screen_dx + basis[0] * screen_dy) / determinant;
        const auto rotated_x = cosine * local_x - sine * local_y;
        const auto rotated_y = sine * local_x + cosine * local_y;
        const auto posed_x = current_vehicle_anchor[0] - source.vehicle_anchor[0] +
            source.ground_anchor[0] +
            basis[0] * rotated_x + basis[1] * rotated_y;
        const auto posed_y = current_vehicle_anchor[1] - source.vehicle_anchor[1] +
            source.ground_anchor[1] +
            basis[2] * rotated_x + basis[3] * rotated_y;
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
