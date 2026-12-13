#include "mcr/render/native_drive_scene.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <utility>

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
        ? static_cast<double>(projection.reference_anchor.y) /
              projection.vertical_samples
        : static_cast<double>(projection.bounds.height) / 2.0 /
              projection.vertical_samples;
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
                          projection.bounds.y_origin /
                              projection.vertical_samples;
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
    std::array<double, 2U> vehicle_anchor) noexcept {
    if (!std::isfinite(min_source_x) || !std::isfinite(min_source_y) ||
        !std::isfinite(max_source_x) || !std::isfinite(max_source_y) ||
        min_source_x >= max_source_x || min_source_y >= max_source_y ||
        !std::isfinite(axle_source[0]) || !std::isfinite(axle_source[1]) ||
        !std::isfinite(vehicle_anchor[0]) || !std::isfinite(vehicle_anchor[1]) ||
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
    // Keep the uncalibrated per-model bounds approximation centered on the
    // projected vehicle anchor. The former fixed pixel offset had no matching
    // original field or source-coordinate derivation.
    result.ground_anchor = vehicle_anchor;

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

std::array<float, 16U> original_race_camera_matrix() noexcept {
    // FUN_004234f0 calls identity, rotates axis 2 then axis 0, and finally
    // scales every spatial row by 281.6f. The angle and scale operands are
    // preserved as their original float32 bit patterns.
    std::array<float, 16U> matrix{};
    matrix[0] = matrix[5] = matrix[10] = matrix[15] = 1.0F;

    const float axis2_angle = std::bit_cast<float>(0xbf490fdbU);
    const double c2 = std::cos(static_cast<double>(axis2_angle));
    const double s2 = std::sin(static_cast<double>(axis2_angle));
    for (std::size_t column = 0; column < 4U; ++column) {
        const float old0 = matrix[column];
        const float old1 = matrix[4U + column];
        matrix[column] = static_cast<float>(
            c2 * static_cast<double>(old0) -
            s2 * static_cast<double>(old1));
        matrix[4U + column] = static_cast<float>(
            c2 * static_cast<double>(old1) +
            s2 * static_cast<double>(old0));
    }

    const float axis0_angle = std::bit_cast<float>(0xbf9c61aaU);
    const double c0 = std::cos(static_cast<double>(axis0_angle));
    const double s0 = std::sin(static_cast<double>(axis0_angle));
    for (std::size_t column = 0; column < 4U; ++column) {
        const float old1 = matrix[4U + column];
        const float old2 = matrix[8U + column];
        matrix[4U + column] = static_cast<float>(
            c0 * static_cast<double>(old1) -
            s0 * static_cast<double>(old2));
        matrix[8U + column] = static_cast<float>(
            c0 * static_cast<double>(old2) +
            s0 * static_cast<double>(old1));
    }

    const float scale = std::bit_cast<float>(0x438ccccdU);
    for (std::size_t row = 0; row < 3U; ++row) {
        for (std::size_t column = 0; column < 4U; ++column) {
            const auto index = row * 4U + column;
            matrix[index] = static_cast<float>(
                static_cast<double>(matrix[index]) *
                static_cast<double>(scale));
        }
    }
    return matrix;
}

std::optional<std::array<float, 3U>> original_race_camera_anchor(
    std::array<double, 3U> position,
    std::array<double, 3U> source_vector,
    float camera_center) noexcept {
    if (!std::isfinite(camera_center)) return std::nullopt;
    std::array<float, 3U> anchor{};
    for (std::size_t axis = 0; axis < 3U; ++axis) {
        if (!std::isfinite(position[axis]) ||
            !std::isfinite(source_vector[axis])) {
            return std::nullopt;
        }
        const long double value =
            static_cast<long double>(position[axis]) -
            static_cast<long double>(source_vector[axis]) *
                static_cast<long double>(camera_center);
        anchor[axis] = static_cast<float>(value);
        if (!std::isfinite(anchor[axis])) return std::nullopt;
    }
    return anchor;
}

std::optional<std::array<std::int32_t, 2U>>
project_original_race_camera_anchor(
    std::array<float, 3U> anchor,
    std::span<const float, 16U> matrix,
    std::array<float, 2U> course_offsets,
    std::int32_t viewport_width,
    std::int32_t viewport_height) noexcept {
    if (viewport_width <= 0 || viewport_height <= 0 ||
        !std::all_of(anchor.begin(), anchor.end(),
                     [](float value) { return std::isfinite(value); }) ||
        !std::all_of(course_offsets.begin(), course_offsets.end(),
                     [](float value) { return std::isfinite(value); }) ||
        !std::all_of(matrix.begin(), matrix.begin() + 8,
                     [](float value) { return std::isfinite(value); })) {
        return std::nullopt;
    }

    // Keep the left-to-right x87 accumulation order and its extended
    // intermediate precision. FUN_00451f30 truncates toward zero before the
    // viewport half-size is subtracted.
    long double projected_x =
        static_cast<long double>(anchor[2]) * matrix[2];
    projected_x += static_cast<long double>(anchor[1]) * matrix[1];
    projected_x += static_cast<long double>(anchor[0]) * matrix[0];
    projected_x -= static_cast<long double>(course_offsets[0]);
    projected_x += static_cast<long double>(matrix[3]);
    projected_x += 0.5L;

    long double projected_y =
        static_cast<long double>(anchor[2]) * matrix[6];
    projected_y += static_cast<long double>(anchor[1]) * matrix[5];
    projected_y += static_cast<long double>(anchor[0]) * matrix[4];
    projected_y = static_cast<long double>(course_offsets[1]) - projected_y;
    projected_y -= static_cast<long double>(matrix[7]);
    projected_y += 0.5L;

    projected_x = std::trunc(projected_x) - viewport_width / 2;
    projected_y = std::trunc(projected_y) - viewport_height / 2;
    const auto min_i32 = static_cast<long double>(
        std::numeric_limits<std::int32_t>::min());
    const auto max_i32 = static_cast<long double>(
        std::numeric_limits<std::int32_t>::max());
    if (!std::isfinite(projected_x) || !std::isfinite(projected_y) ||
        projected_x < min_i32 || projected_x > max_i32 ||
        projected_y < min_i32 || projected_y > max_i32) {
        return std::nullopt;
    }
    return std::array<std::int32_t, 2U>{
        static_cast<std::int32_t>(projected_x),
        static_cast<std::int32_t>(projected_y)};
}

std::optional<std::array<std::int32_t, 2U>>
project_original_race_world_point(
    std::array<double, 3U> point,
    std::span<const float, 16U> matrix,
    std::array<float, 2U> course_offsets) noexcept {
    if (!std::all_of(point.begin(), point.end(),
                     [](double value) { return std::isfinite(value); }) ||
        !std::all_of(course_offsets.begin(), course_offsets.end(),
                     [](float value) { return std::isfinite(value); }) ||
        !std::all_of(matrix.begin(), matrix.begin() + 8,
                     [](float value) { return std::isfinite(value); })) {
        return std::nullopt;
    }

    long double projected_x =
        static_cast<long double>(point[2]) * matrix[2];
    projected_x += static_cast<long double>(point[1]) * matrix[1];
    projected_x += static_cast<long double>(point[0]) * matrix[0];
    projected_x -= static_cast<long double>(course_offsets[0]);
    projected_x += static_cast<long double>(matrix[3]);
    projected_x += 0.5L;

    long double projected_y =
        static_cast<long double>(point[2]) * matrix[6];
    projected_y += static_cast<long double>(point[1]) * matrix[5];
    projected_y += static_cast<long double>(point[0]) * matrix[4];
    projected_y = static_cast<long double>(course_offsets[1]) - projected_y;
    projected_y -= static_cast<long double>(matrix[7]);
    projected_y += 0.5L;

    projected_x = std::trunc(projected_x);
    projected_y = std::trunc(projected_y);
    const auto min_i32 = static_cast<long double>(
        std::numeric_limits<std::int32_t>::min());
    const auto max_i32 = static_cast<long double>(
        std::numeric_limits<std::int32_t>::max());
    if (!std::isfinite(projected_x) || !std::isfinite(projected_y) ||
        projected_x < min_i32 || projected_x > max_i32 ||
        projected_y < min_i32 || projected_y > max_i32) {
        return std::nullopt;
    }
    return std::array<std::int32_t, 2U>{
        static_cast<std::int32_t>(projected_x),
        static_cast<std::int32_t>(projected_y)};
}

std::optional<std::array<std::int32_t, 2U>>
native_original_race_camera_origin(
    std::array<double, 3U> position,
    std::array<double, 3U> source_vector,
    float camera_center,
    std::array<float, 2U> course_offsets,
    std::int32_t viewport_width,
    std::int32_t viewport_height) noexcept {
    const auto anchor = original_race_camera_anchor(
        position, source_vector, camera_center);
    if (!anchor) return std::nullopt;
    const auto matrix = original_race_camera_matrix();
    return project_original_race_camera_anchor(
        *anchor, matrix, course_offsets, viewport_width, viewport_height);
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

std::optional<NativeSkidWalk> NativeSkidTrails::emit(
    const simulation::SkidMarkSegment& segment, const NativeVisibilityMap* visibility,
    std::array<float, 2> offsets, std::uint32_t* cosmetic_rng) {
    const auto matrix = original_race_camera_matrix();
    const auto a = project_original_race_world_point({segment.x0, segment.y0, segment.z0}, matrix, offsets);
    const auto b = project_original_race_world_point({segment.x1, segment.y1, segment.z1}, matrix, offsets);
    if (!a || !b) return std::nullopt;
    auto& trail = wheels.at(segment.participant_index).at(segment.wheel_index);
    const NativeSkidRasterPoint projected{(*a)[0], (*a)[1]};
    const auto start = trail.start(segment.created_tick, projected);
    const NativeSkidRasterPoint end{(*b)[0], (*b)[1]};
    const auto clip = [](std::int64_t value) {
        return static_cast<std::int32_t>(std::clamp<std::int64_t>(value, -32768, 32767));
    };
    // 0x4395b5..615 uses the minima as the origin. Expanding the left
    // edge by one can expose a previous tile's inclusive right endpoint.
    const NativeVisibilityBounds bounds{
        clip(std::min(start.x, end.x)), clip(std::min(start.y, end.y)),
        clip(std::max(start.x, end.x) + 1LL), clip(std::max(start.y, end.y) + 1LL)};
    NativeVisibilityRuns runs;
    if (visibility) {
        auto built = build_native_visibility_runs(visibility->grid(), bounds, 0, 0);
        if (auto* decoded = std::get_if<NativeVisibilityRuns>(&built)) runs = std::move(*decoded);
    }
    const auto result = rasterize_native_skid_line(start, end, trail.pattern_state,
        runs, bounds.top, native_skid_visibility_mode(segment.surface_material));
    const auto* line = std::get_if<NativeSkidRasterLine>(&result);
    if (!line) return std::nullopt;
    trail.pattern_state = line->pattern_state;
    trail.store(segment.created_tick, line->endpoint);
    for (const auto& record : line->records) {
        if (cosmetic_rng) pool.add_record(record, *cosmetic_rng);
        else pool.add_record(record);
    }
    return NativeSkidWalk{projected, start, end, line->endpoint};
}

} // namespace mcr::render
