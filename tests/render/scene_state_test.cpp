#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/render/scene_state.hpp"
#include "mcr/render/native_drive_scene.hpp"

#include <array>
#include <bit>
#include <cfenv>
#include <cstddef>
#include <iostream>
#include <limits>

namespace {

int fail(const char* message) {
    std::cerr << "FAIL: " << message << '\n';
    return 1;
}

// Original scene list in r106: both shots bracket the player's car.
int test_laser_scene_depths() {
    const auto matrix = mcr::render::original_race_camera_matrix();
    mcr::render::AffineQueueProjection transform{};
    transform.screen_x_coefficients = {matrix[0], matrix[1], matrix[2]};
    transform.screen_x_translation = matrix[3];
    transform.vertical_depth_coefficients = {matrix[4], matrix[5], matrix[6]};
    transform.vertical_depth_translation = matrix[7];
    const auto first = mcr::render::project_affine_queue_point_bounded(
        transform, {5.6210474967956543F, -1.5092140436172485F, 0.078350566327571869F});
    const auto second = mcr::render::project_affine_queue_point_bounded(
        transform, {5.6210474967956543F, -1.5692139863967896F, 0.078350566327571869F});
    if (!first || !second || first.point.depth != 119004 || second.point.depth != 120050 ||
        !(first.point.depth < 119261 && second.point.depth > 119261)) {
        return fail("Laser depths must bracket the captured original car depth");
    }
    return 0;
}

int test_bounded_affine_projection() {
    using mcr::render::AffineQueueProjection;
    using mcr::render::ProjectionStatus;
    using mcr::render::Vec3f;

    AffineQueueProjection transform{};
    transform.screen_x_coefficients = {1.0F, 0.0F, 0.0F};
    transform.vertical_depth_coefficients = {0.0F, 1.0F, 0.0F};

    auto projected = mcr::render::project_affine_queue_point_bounded(
        transform, Vec3f{1.5F, -0.5F, 0.0F});
    if (!projected || projected.point.x != 2 || projected.point.y != 1 ||
        projected.point.depth != 127) {
        return fail("projection must apply the observed +0.5 then truncate order");
    }

    projected = mcr::render::project_affine_queue_point_bounded(
        transform, Vec3f{-1.5F, 0.0F, 0.0F});
    if (!projected || projected.point.x != -1) {
        return fail("negative screen coordinates must truncate toward zero after bias");
    }

    projected = mcr::render::project_affine_queue_point_bounded(
        transform, Vec3f{40000.0F, 40000.0F, 0.0F});
    if (!projected || projected.point.x != 32767 || projected.point.y != -32767) {
        return fail("screen coordinates must clamp to the observed signed 15-bit bounds");
    }

    transform.screen_y_offset = 40000.0F;
    projected = mcr::render::project_affine_queue_point_bounded(
        transform, Vec3f{});
    if (!projected || projected.point.y != 32767) {
        return fail("upper screen-Y output must clamp to 32767");
    }
    transform.screen_y_offset = 0.0F;

    transform.screen_x_offset = 0.5F;
    projected = mcr::render::project_affine_queue_point_bounded(
        transform, Vec3f{-32768.5F, 0.0F, 0.0F});
    if (!projected || projected.point.x != -32767) {
        return fail("lower screen clamp must exclude -32768");
    }
    transform.screen_x_offset = 0.0F;

    projected = mcr::render::project_affine_queue_point_bounded(
        transform, Vec3f{0.0F, 1.0F / 256.0F, 0.0F});
    if (!projected || projected.point.depth != -1) {
        return fail("positive depth conversion must scale by 256 then negate");
    }
    projected = mcr::render::project_affine_queue_point_bounded(
        transform, Vec3f{0.0F, -2.0F / 256.0F, 0.0F});
    if (!projected || projected.point.depth != 1) {
        return fail("negative depth conversion must preserve truncation asymmetry");
    }

    projected = mcr::render::project_affine_queue_point_bounded(
        transform, Vec3f{3.0e9F, 0.0F, 0.0F});
    if (projected.status != ProjectionStatus::conversion_out_of_int32_bounds) {
        return fail("out-of-domain integer conversions must be rejected explicitly");
    }
    projected = mcr::render::project_affine_queue_point_bounded(
        transform, Vec3f{0.0F, 1.0e7F, 0.0F});
    if (projected.status != ProjectionStatus::conversion_out_of_int32_bounds) {
        return fail("depth conversion outside signed 32-bit range must be rejected");
    }
    projected = mcr::render::project_affine_queue_point_bounded(
        transform, Vec3f{std::numeric_limits<float>::infinity(), 0.0F, 0.0F});
    if (projected.status != ProjectionStatus::non_finite_input) {
        return fail("non-finite source coordinates must be rejected");
    }

    const auto original_rounding = std::fegetround();
    if (original_rounding == FE_TONEAREST &&
        std::fesetround(FE_DOWNWARD) == 0) {
        projected = mcr::render::project_affine_queue_point_bounded(
            transform, Vec3f{});
        (void)std::fesetround(original_rounding);
        if (projected.status != ProjectionStatus::unsupported_rounding_mode) {
            return fail("non-nearest host rounding mode must be reported as unsupported");
        }
    }
    return 0;
}

int test_a1_observed_projection_replay() {
    using Fixture = mcr::render::A1ObservedQueueProjectionFixture;
    if (Fixture::course_resource_id != 0U ||
        Fixture::capture_id != "20261110T214638Z-76879" ||
        Fixture::raster_camera_args !=
            std::array<std::int32_t, 2U>{5143, 1925}) {
        return fail("A1 replay must preserve the captured course and raster-camera arguments");
    }

    const auto source = Fixture::source_point();
    const std::array source_bits{
        std::bit_cast<std::uint32_t>(source.x),
        std::bit_cast<std::uint32_t>(source.y),
        std::bit_cast<std::uint32_t>(source.z),
    };
    if (source_bits != Fixture::source_point_f32_bits) {
        return fail("A1 replay must preserve source XYZ float bits exactly");
    }

    const auto transform = Fixture::transform();
    const std::array matrix_bits{
        std::bit_cast<std::uint32_t>(transform.screen_x_coefficients[0]),
        std::bit_cast<std::uint32_t>(transform.screen_x_coefficients[1]),
        std::bit_cast<std::uint32_t>(transform.screen_x_coefficients[2]),
        std::bit_cast<std::uint32_t>(transform.screen_x_translation),
        std::bit_cast<std::uint32_t>(transform.vertical_depth_coefficients[0]),
        std::bit_cast<std::uint32_t>(transform.vertical_depth_coefficients[1]),
        std::bit_cast<std::uint32_t>(transform.vertical_depth_coefficients[2]),
        std::bit_cast<std::uint32_t>(transform.vertical_depth_translation),
    };
    const std::array offset_bits{
        std::bit_cast<std::uint32_t>(transform.screen_x_offset),
        std::bit_cast<std::uint32_t>(transform.screen_y_offset),
    };
    if (matrix_bits != Fixture::scene_view_matrix_f32_bits ||
        offset_bits != Fixture::scene_view_offset_f32_bits) {
        return fail("A1 replay must preserve captured scene-view float bits exactly");
    }

    const auto projected = mcr::render::project_affine_queue_point_bounded(
        transform, source);
    if (!projected || projected.point.x != Fixture::projected_x ||
        projected.point.y != Fixture::projected_y ||
        projected.point.depth != Fixture::projected_depth) {
        return fail("bounded affine helper must reproduce captured A1 queue output");
    }
    return 0;
}

} // namespace

int main() {
    using mcr::render::effect_vehicle_draw_phase;
    if (mcr::render::original_biased_scene_depth(125480) != 135480 ||
        mcr::render::original_biased_scene_depth(std::numeric_limits<std::int32_t>::max()) != -2147473649)
        return fail("flagged type-1 depth must use the original wrapping bias");
    if (!(130652 < 139993 && mcr::render::original_biased_scene_depth(130652) > 139993))
        return fail("type-2 smoke depth bias must change the owner-relative ordering");
    // r161 tick 529: target, active EMP, world burst, contact burst, owner.
    if (effect_vehicle_draw_phase(136300, 139993, 129010) != 1 ||
        effect_vehicle_draw_phase(136498, 139993, 129010) != 1 ||
        effect_vehicle_draw_phase(137559, 139993, 129010) != 1 ||
        effect_vehicle_draw_phase(128000, 139993, 129010) != 0 ||
        effect_vehicle_draw_phase(140000, 139993, 129010) != 2 ||
        effect_vehicle_draw_phase(136300, 129010, 139993) != 1 ||
        effect_vehicle_draw_phase(128000, 139993) != 0 ||
        effect_vehicle_draw_phase(140000, 139993) != 2)
        return fail("EMP effects must be split around observed vehicle depths");
    if (test_laser_scene_depths() != 0) return 1;
    if (test_bounded_affine_projection() != 0) return 1;
    if (test_a1_observed_projection_replay() != 0) return 1;

    using mcr::render::SceneLayer;
    using mcr::render::SceneState;

    auto state = SceneState::canonical_a1();
    if (state.course_resource_id != 0U || state.vehicle.model_index() != 2U ||
        state.vehicle.variant() != 8 || state.vehicle.dat_resource_id() != 261U) {
        return fail("canonical A1 must select observed active-race vehicle resource 261");
    }
    if (!state.background_raster_camera ||
        *state.background_raster_camera != std::array<std::int32_t, 2U>{5143, 1925}) {
        return fail("A1 must carry its observed raster camera independently");
    }
    if (state.vehicle_pose.original_source_position ||
        state.vehicle_pose.original_source_heading ||
        state.vehicle_pose.reconstructed_game_position ||
        state.vehicle_pose.reconstructed_game_heading ||
        state.vehicle_pose.camera_space_position ||
        state.vehicle_pose.screen_space_position ||
        state.projection.original_projection_type ||
        state.projection.original_projection_scale) {
        return fail("unrecovered race pose and projection fields must remain unknown");
    }
    if (state.viewport.width != 640 || state.viewport.height != 460) {
        return fail("reference course surface viewport must remain 640 by 460");
    }
    if (state.render_order() != std::array{SceneLayer::course_background,
                                            SceneLayer::vehicle}) {
        return fail("the observed tile background must precede generic vehicle submission");
    }

    for (std::size_t model = 0U;
         model < mcr::formats::asphalt_duell_vehicle_model_count; ++model) {
        if (!state.select_vehicle_model(model) || state.vehicle.variant() != 8 ||
            state.vehicle.dat_resource_id() !=
                mcr::formats::asphalt_duell_vehicle_model_resource_id(model, 8)) {
            return fail("vehicle model selection must reuse the established resource map");
        }
    }
    if (state.select_vehicle_model(mcr::formats::asphalt_duell_vehicle_model_count) ||
        state.vehicle.model_index() != 7U) {
        return fail("unsupported vehicle selection must fail without changing selection");
    }

    if (!state.select_course(1U) || state.course_resource_id != 1U ||
        !state.background_raster_camera ||
        *state.background_raster_camera != std::array<std::int32_t, 2U>{5751, 2261}) {
        return fail("A2 selection must use its observed raster camera");
    }
    if (!state.select_course(34U) || state.course_resource_id != 34U ||
        state.background_raster_camera) {
        return fail("confirmed later courses must load without inventing a camera state");
    }
    if (state.select_course(35U) || state.course_resource_id != 34U) {
        return fail("unconfirmed course selection must fail without changing state");
    }

    state.vehicle_pose.original_source_position = mcr::render::Vec3d{1.0, 2.0, 3.0};
    state.projection.original_projection_type = 2;
    state.viewport = {5, 6, 320, 240};
    state.reset_to_canonical_a1();
    const auto reset_again = SceneState::canonical_a1();
    if (state.course_resource_id != 0U || state.vehicle.model_index() != 2U ||
        state.vehicle.variant() != 8 || state.background_raster_camera !=
            reset_again.background_raster_camera ||
        state.vehicle_pose.original_source_position ||
        state.projection.original_projection_type || state.viewport.x != 0 ||
        state.viewport.y != 0 || state.viewport.width != 640 ||
        state.viewport.height != 460) {
        return fail("reset must reproduce canonical A1 and clear diagnostic pose data");
    }

    return 0;
}
