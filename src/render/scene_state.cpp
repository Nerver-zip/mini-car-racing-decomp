#include "mcr/render/scene_state.hpp"

#include "mcr/app/course_viewer_navigation.hpp"

#include <algorithm>
#include <bit>
#include <cfenv>
#include <cmath>
#include <limits>

namespace mcr::render {
namespace {

bool finite_transform(const AffineQueueProjection& transform) noexcept {
    for (const auto coefficient : transform.screen_x_coefficients) {
        if (!std::isfinite(coefficient)) return false;
    }
    for (const auto coefficient : transform.vertical_depth_coefficients) {
        if (!std::isfinite(coefficient)) return false;
    }
    return std::isfinite(transform.screen_x_translation) &&
           std::isfinite(transform.vertical_depth_translation) &&
           std::isfinite(transform.screen_x_offset) &&
           std::isfinite(transform.screen_y_offset);
}

bool truncate_to_int32(double value, std::int32_t& result) noexcept {
    if (!std::isfinite(value)) return false;
    const auto truncated = std::trunc(value);
    constexpr auto lower = static_cast<double>(
        std::numeric_limits<std::int32_t>::min());
    constexpr auto upper = static_cast<double>(
        std::numeric_limits<std::int32_t>::max());
    if (truncated < lower || truncated > upper) return false;
    result = static_cast<std::int32_t>(truncated);
    return true;
}

} // namespace

Vec3f A1ObservedQueueProjectionFixture::source_point() noexcept {
    static_assert(sizeof(float) == sizeof(std::uint32_t));
    static_assert(std::numeric_limits<float>::is_iec559 &&
                  std::numeric_limits<float>::digits == 24);
    return {std::bit_cast<float>(source_point_f32_bits[0]),
            std::bit_cast<float>(source_point_f32_bits[1]),
            std::bit_cast<float>(source_point_f32_bits[2])};
}

AffineQueueProjection A1ObservedQueueProjectionFixture::transform() noexcept {
    static_assert(sizeof(float) == sizeof(std::uint32_t));
    static_assert(std::numeric_limits<float>::is_iec559 &&
                  std::numeric_limits<float>::digits == 24);
    const auto f32 = [](std::uint32_t bits) noexcept {
        return std::bit_cast<float>(bits);
    };
    return {
        {f32(scene_view_matrix_f32_bits[0]),
         f32(scene_view_matrix_f32_bits[1]),
         f32(scene_view_matrix_f32_bits[2])},
        f32(scene_view_matrix_f32_bits[3]),
        {f32(scene_view_matrix_f32_bits[4]),
         f32(scene_view_matrix_f32_bits[5]),
         f32(scene_view_matrix_f32_bits[6])},
        f32(scene_view_matrix_f32_bits[7]),
        f32(scene_view_offset_f32_bits[0]),
        f32(scene_view_offset_f32_bits[1]),
    };
}

BoundedProjectionResult project_affine_queue_point_bounded(
    const AffineQueueProjection& transform, Vec3f source_point) noexcept {
    if constexpr (!std::numeric_limits<double>::is_iec559 ||
                  std::numeric_limits<double>::digits != 53) {
        return {ProjectionStatus::unsupported_host_precision, {}};
    }

    if (std::fegetround() != FE_TONEAREST) {
        return {ProjectionStatus::unsupported_rounding_mode, {}};
    }
    if (!finite_transform(transform) || !std::isfinite(source_point.x) ||
        !std::isfinite(source_point.y) || !std::isfinite(source_point.z)) {
        return {ProjectionStatus::non_finite_input, {}};
    }

    // Keep the original x87 operation order. The source values and matrix
    // coefficients are binary32; on supported binary64 hosts, each separate
    // statement rounds the intermediate to 53-bit precision.
    double screen_x = static_cast<double>(source_point.z) *
                      transform.screen_x_coefficients[2];
    screen_x = screen_x + static_cast<double>(source_point.y) *
                              transform.screen_x_coefficients[1];
    screen_x = screen_x + static_cast<double>(source_point.x) *
                              transform.screen_x_coefficients[0];
    screen_x = screen_x - transform.screen_x_offset;
    screen_x = screen_x + transform.screen_x_translation;
    screen_x = screen_x + 0.5;

    double vertical = static_cast<double>(source_point.z) *
                      transform.vertical_depth_coefficients[2];
    vertical = vertical + static_cast<double>(source_point.y) *
                              transform.vertical_depth_coefficients[1];
    vertical = vertical + static_cast<double>(source_point.x) *
                              transform.vertical_depth_coefficients[0];
    vertical = vertical + transform.vertical_depth_translation;

    // The original uses FSUBR for screen Y and a separate scaled conversion
    // of the same vertical row for depth.
    double screen_y = transform.screen_y_offset - vertical;
    screen_y = screen_y + 0.5;
    double scaled_depth = vertical * 256.0;
    scaled_depth = scaled_depth + 0.5;

    std::int32_t x_integer{};
    std::int32_t y_integer{};
    std::int32_t depth_integer{};
    if (!truncate_to_int32(screen_x, x_integer) ||
        !truncate_to_int32(screen_y, y_integer) ||
        !truncate_to_int32(scaled_depth, depth_integer)) {
        return {ProjectionStatus::conversion_out_of_int32_bounds, {}};
    }

    const auto wrapped_negative_depth = std::bit_cast<std::int32_t>(
        std::uint32_t{0} - static_cast<std::uint32_t>(depth_integer));
    constexpr auto min_screen = std::int32_t{-32767};
    constexpr auto max_screen = std::int32_t{32767};
    const auto clamped_x = std::clamp(x_integer, min_screen, max_screen);
    const auto clamped_y = std::clamp(y_integer, min_screen, max_screen);
    return {ProjectionStatus::projected,
            {static_cast<std::int16_t>(clamped_x),
             static_cast<std::int16_t>(clamped_y), wrapped_negative_depth}};
}

SceneState SceneState::canonical_a1() noexcept {
    SceneState state{};
    state.reset_to_canonical_a1();
    return state;
}

void SceneState::reset_to_canonical_a1() noexcept {
    course_resource_id = 0U;
    vehicle = VehicleCatalogSelection{};
    (void)vehicle.select_model(2U);
    (void)vehicle.select_variant(8);
    vehicle_pose = {};
    projection = {};
    viewport = {};
    const auto camera = app::course_raster_camera_preset(course_resource_id);
    background_raster_camera = camera.observed
        ? std::optional{camera.position()}
        : std::nullopt;
}

bool SceneState::select_course(std::size_t resource_id) noexcept {
    if (!app::is_confirmed_liga_course_resource(resource_id)) return false;
    course_resource_id = resource_id;
    const auto camera = app::course_raster_camera_preset(resource_id);
    background_raster_camera = camera.observed
        ? std::optional{camera.position()}
        : std::nullopt;
    return true;
}

bool SceneState::select_vehicle_model(std::size_t model_index) noexcept {
    return vehicle.select_model(model_index);
}

} // namespace mcr::render
