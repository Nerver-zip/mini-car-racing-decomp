#include "mcr/render/native_drive_scene.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <numbers>
#include <vector>

using namespace mcr::simulation;

namespace {

void write_u32_le(std::array<std::byte, 64U>& payload,
                  std::size_t offset, std::uint32_t value) {
    for (std::size_t byte = 0; byte < sizeof(value); ++byte) {
        payload[offset + byte] = static_cast<std::byte>(
            (value >> (byte * 8U)) & 0xffU);
    }
}

[[nodiscard]] mcr::formats::AsphaltDuellMeshPayloadView make_model_261_view(
    std::array<std::byte, 64U>& encoded) {
    const std::array<std::uint32_t, 10U> header{
        1U, 1U, std::bit_cast<std::uint32_t>(1.7F),
        std::bit_cast<std::uint32_t>(-0.99F),
        std::bit_cast<std::uint32_t>(-0.15F),
        std::bit_cast<std::uint32_t>(1.7F),
        std::bit_cast<std::uint32_t>(0.31F),
        std::bit_cast<std::uint32_t>(0.31F),
        std::bit_cast<std::uint32_t>(0.3F), 2U,
    };
    for (std::size_t word = 0; word < header.size(); ++word) {
        write_u32_le(encoded, word * sizeof(std::uint32_t), header[word]);
    }
    const std::array<std::int32_t, 6U> vertices{
        -256, -594, 31,
        255, 675, 313,
    };
    for (std::size_t word = 0; word < vertices.size(); ++word) {
        write_u32_le(encoded, 40U + word * sizeof(std::uint32_t),
                     std::bit_cast<std::uint32_t>(vertices[word]));
    }

    mcr::formats::AsphaltDuellMeshPayloadView model;
    model.encoded = encoded;
    model.header_words = header;
    model.header_word_count = header.size();
    model.mode = 1U;
    model.vertex_count = 2U;
    model.vertices_offset = 40U;
    return model;
}

void test_original_course_start_initializer() {
    std::array<std::byte, 64U> encoded{};
    const auto model = make_model_261_view(encoded);
    const auto half_extent = original_model_start_half_extent(model);
    const auto camera_center = original_model_start_camera_center(model);
    assert(std::abs(static_cast<double>(half_extent) -
                    0.14995020627975464) < 1e-8);
    assert(std::abs(static_cast<double>(camera_center) -
                    0.04218457266688347) < 1e-8);
    auto invalid_model = model;
    invalid_model.mode = 0U;
    assert(std::isnan(original_model_start_half_extent(invalid_model)));
    assert(std::isnan(original_model_start_camera_center(invalid_model)));

    const mcr::formats::AsphaltDuellCourseStartSlot slot{
        .position = {7.0579028F, -8.0243759F, 0.0F},
        .yaw = -std::numbers::pi_v<float>,
    };
    const auto state = make_original_vehicle_start_state(slot, model);
    // Static FUN_0040c100 / FUN_0040d440 path: copy slot XYZ/yaw, then subtract
    // the model half-extent along the heading vector. This is the static slot-0
    // prediction for the captured C2/model-2 setup, not the later tick-5 pose.
    assert(std::abs(state.pos_x - (7.0579028 + 0.14995020627975464)) < 1e-7);
    assert(std::abs(state.pos_y - (-8.0243759)) < 1e-7);
    assert(state.pos_z == 0.0);
    assert(state.ground_z == state.pos_z);
    assert(std::abs(state.yaw - static_cast<double>(slot.yaw)) < 1e-12);
    assert(std::abs(state.forward_x + 1.0) < 1e-7);
    assert(std::abs(state.forward_y) < 1e-7);
    assert(state.contact_state == GroundContactState::on_ground);
    assert(state.grip_state == 1U);

    const mcr::formats::AsphaltDuellCourseStartSlot c2_player_slot{
        .position = {7.0579028F, -8.2543764F, 0.0F},
        .yaw = -std::numbers::pi_v<float>,
    };
    const auto c2_player_state =
        make_original_vehicle_start_state(c2_player_slot, model);
    // C2 runtime sidecar: tick-5 driver0 is input-eligible and its zero-input
    // pose matches slot 1 after the observed +0x80c correction within the
    // source float32/double-store precision.
    assert(std::abs(c2_player_state.pos_x - 7.207853019237517) < 1e-7);
    assert(std::abs(c2_player_state.pos_y - (-8.254376424547052)) < 2e-8);
    assert(std::abs(std::remainder(
                        c2_player_state.yaw - std::numbers::pi,
                        2.0 * std::numbers::pi)) < 1e-6);
    constexpr std::array<float, 2U> c2_course_offsets{
        -5973.63818359375F, 2617.613037109375F};
    const auto c2_player_camera_origin =
        mcr::render::native_original_race_camera_origin(
            {c2_player_state.pos_x, c2_player_state.pos_y,
             c2_player_state.pos_z},
            {c2_player_state.forward_x, c2_player_state.forward_y,
             c2_player_state.forward_z},
            camera_center, c2_course_offsets, 640, 460);
    assert((c2_player_camera_origin ==
            std::array<std::int32_t, 2U>{5454, 3444}));
}

void test_original_time_trial_start_assignment() {
    std::array<std::byte, 64U> encoded{};
    const auto model = make_model_261_view(encoded);
    mcr::formats::AsphaltDuellCoursePayloadView course;
    course.start_grid[0] = {
        .position = {7.0579028F, -8.0243759F, 0.0F},
        .yaw = 0.0F,
    };
    course.start_grid[1] = {
        .position = {7.0579028F, -8.2543764F, 0.0F},
        .yaw = -std::numbers::pi_v<float>,
    };

    const auto slot_index =
        original_player_start_slot(OriginalRaceMode::time_trial);
    assert(slot_index && *slot_index == 1U);
    const auto state = make_original_race_start_state(
        course, model, OriginalRaceMode::time_trial);
    assert(state);
    const auto expected = make_original_vehicle_start_state(
        course.start_grid[1], model);
    assert(state->pos_x == expected.pos_x);
    assert(state->pos_y == expected.pos_y);
    assert(state->pos_z == expected.pos_z);
    assert(state->yaw == expected.yaw);
    assert(state->ground_z == state->pos_z);
    assert(state->contact_state == GroundContactState::on_ground);

    const auto reset_state = make_original_race_start_state(
        course, model, OriginalRaceMode::time_trial);
    assert(reset_state);
    assert(reset_state->pos_x == state->pos_x);
    assert(reset_state->pos_y == state->pos_y);
    assert(reset_state->pos_z == state->pos_z);
    assert(reset_state->yaw == state->yaw);

    const auto unsupported_mode = static_cast<OriginalRaceMode>(0xffU);
    assert(!original_player_start_slot(unsupported_mode));
    assert(!make_original_race_start_state(course, model, unsupported_mode));
}

void test_original_model_contact_anchors() {
    std::array<std::byte, 64U> encoded{};
    const auto model = make_model_261_view(encoded);
    const auto anchors = original_model_contact_anchors(model);
    assert(anchors);

    // FUN_00417950/FUN_00408110 bounds and FUN_00408230 local corner writes,
    // evaluated from the fixture's two vertices and pinned header words.
    constexpr std::array<std::array<float, 3U>, 4U> expected_local{{
        {{0.063926756F, 0.060500003F, 0.0F}},
        {{0.063926756F, -0.060263675F, 0.0F}},
        {{-0.098818243F, -0.060263675F, 0.0F}},
        {{-0.098818243F, 0.060500003F, 0.0F}},
    }};
    for (std::size_t point = 0; point < expected_local.size(); ++point) {
        for (std::size_t axis = 0; axis < 3U; ++axis) {
            assert(std::abs(anchors->local_points[point][axis] -
                            expected_local[point][axis]) < 2e-7F);
        }
    }

    OriginalVehicleState state;
    state.pos_x = 1.0;
    state.pos_y = 2.0;
    state.pos_z = 3.0;
    state.yaw = std::numbers::pi_v<double> * 0.5;
    const auto yawed = transform_original_vehicle_contact_anchors(state, *anchors);
    constexpr std::array<std::array<double, 3U>, 4U> expected_yawed{{
        {{0.957650006, 2.044748783, 3.0}},
        {{1.042184591, 2.044748783, 3.0}},
        {{1.042184591, 1.930827260, 3.0}},
        {{0.957650006, 1.930827260, 3.0}},
    }};
    for (std::size_t point = 0; point < expected_yawed.size(); ++point) {
        for (std::size_t axis = 0; axis < 3U; ++axis) {
            assert(std::abs(yawed[point][axis] - expected_yawed[point][axis]) <
                   2e-6);
        }
    }

    state.yaw = 0.0;
    state.pitch = std::numbers::pi_v<double> / 6.0;
    const auto pitched = transform_original_vehicle_contact_anchors(state, *anchors);
    assert(pitched[0][2] > 3.02 && pitched[2][2] < 2.98);

    state.pitch = 0.0;
    state.roll = std::numbers::pi_v<double> / 6.0;
    const auto rolled = transform_original_vehicle_contact_anchors(state, *anchors);
    assert(rolled[0][2] > 3.02 && rolled[1][2] < 2.98);

    auto params = OriginalVehicleParameters::from_model_index(2U);
    params.model_contact_anchors = *anchors;
    auto stepped = canonical_a1_initial_state();
    stepped.pos_x = 1.0;
    stepped.pos_y = 2.0;
    stepped.pos_z = 0.0;
    stepped.yaw = std::numbers::pi_v<double> * 0.5;
    stepped.forward_x = 0.0;
    stepped.forward_y = 1.0;
    const auto world = CourseCollisionWorld::flat_plane();
    assert(step_original_vehicle(stepped, {}, params, world));
    const auto stepped_anchors =
        transform_original_vehicle_contact_anchors(stepped, *anchors);
    for (std::size_t point = 0; point < stepped_anchors.size(); ++point) {
        for (std::size_t axis = 0; axis < 3U; ++axis) {
            assert(std::abs(stepped.wheel_positions[point][axis] -
                            stepped_anchors[point][axis]) < 1e-12);
        }
    }

    auto invalid_model = model;
    invalid_model.mode = 0U;
    assert(!original_model_contact_anchors(invalid_model));
}

void test_model_parameters_differ() {
    const auto micro_stock = OriginalVehicleParameters::from_model_index(0U, 0U, 0U);
    const auto cruiser_stock = OriginalVehicleParameters::from_model_index(2U, 0U, 0U);
    const auto stallion_stock = OriginalVehicleParameters::from_model_index(7U, 0U, 0U);
    assert(std::abs(micro_stock.top_speed - 5.00) < 1e-4);
    assert(std::abs(cruiser_stock.top_speed - 1.70) < 1e-4);
    assert(std::abs(stallion_stock.top_speed - 3.80) < 1e-4);

    const auto micro = OriginalVehicleParameters::from_model_index(0U);
    const auto kleinwagen = OriginalVehicleParameters::from_model_index(1U);
    const auto cruiser = OriginalVehicleParameters::from_model_index(2U);
    const auto stallion = OriginalVehicleParameters::from_model_index(7U);

    assert(std::abs(micro.top_speed - 5.00 * 1.17 * 1.17) < 1e-4);
    assert(std::abs(cruiser.top_speed - 1.70 * 1.17 * 1.17) < 1e-4);
    assert(std::abs(stallion.top_speed - 3.80 * 1.17 * 1.17) < 1e-4);
    assert(micro.nominal_speed < cruiser.nominal_speed);
    assert(kleinwagen.base_accel > cruiser.base_accel);

    // Verify different models accelerate differently under identical input.
    const auto world = CourseCollisionWorld::flat_plane();
    auto s_micro = canonical_a1_initial_state();
    auto s_cruiser = canonical_a1_initial_state();
    for (int i = 0; i < 120; ++i) {
        assert(step_original_vehicle(s_micro, {0.0F, 1.0F, 0U}, micro, world));
        assert(step_original_vehicle(s_cruiser, {0.0F, 1.0F, 0U}, cruiser, world));
    }
    assert(s_micro.speed_2d > s_cruiser.speed_2d);
}

void test_drift_grip_loss_recovery_and_skid_marks() {
    const auto params = OriginalVehicleParameters::from_model_index(2U);
    const auto world = CourseCollisionWorld::flat_plane();
    SkidMarkPool skid_marks;

    auto state = canonical_a1_initial_state();
    // Accelerate straight for 3 seconds (360 ticks) to reach high speed.
    for (int i = 0; i < 360; ++i) {
        assert(step_original_vehicle(state, {0.0F, 1.0F, 0U}, params, world,
                                     &skid_marks, true));
    }
    assert(state.grip_state == 1U);
    assert(state.speed_2d > 1.0F);

    // Hard left turn at high speed should trigger grip loss (grip_state == 0)
    // and emit skid marks once slip_ratio > 50.0f.
    bool saw_slide = false;
    bool saw_skid_marks = false;
    for (int i = 0; i < 180; ++i) {
        assert(step_original_vehicle(state, {-1.0F, 1.0F, 0U}, params, world,
                                     &skid_marks, true));
        if (state.grip_state == 0U) {
            saw_slide = true;
        }
        if (!skid_marks.segments().empty()) {
            saw_skid_marks = true;
        }
    }
    assert(saw_slide);
    assert(saw_skid_marks);
    assert(std::all_of(skid_marks.segments().begin(), skid_marks.segments().end(),
        [&](const auto& segment) {
            return segment.created_tick < state.tick && segment.surface_material == 0;
        }));
    const auto emitted_segments = skid_marks.take_emitted_segments();
    assert(!emitted_segments.empty() &&
           std::all_of(emitted_segments.begin(), emitted_segments.end(),
               [&](const auto& segment) {
                   return segment.created_tick < state.tick &&
                          segment.surface_material == 0;
               }));
    assert(skid_marks.take_emitted_segments().empty());

    // Release steering & throttle: vehicle should decelerate and recover grip.
    bool recovered_grip = false;
    for (int i = 0; i < 360; ++i) {
        assert(step_original_vehicle(state, {0.0F, 0.0F, 0U}, params, world,
                                     &skid_marks, true));
        if (state.grip_state == 1U) {
            recovered_grip = true;
            break;
        }
    }
    assert(recovered_grip);

    // Skid mark lifetime expiration removes marks in O(1).
    const std::size_t initial_marks = skid_marks.segments().size();
    assert(initial_marks > 0U);
    skid_marks.step_lifetimes(3000);
    assert(skid_marks.segments().empty());
}

void test_skid_pool_capacity_cap() {
    SkidMarkPool pool;
    for (std::size_t i = 0; i < kOriginalSkidMarkPoolCapacity; ++i) {
        pool.add_segment(SkidMarkSegment{
            static_cast<double>(i), 0.0, 0.0, 1.0, 1.0, 0.0, 100, 0U, true});
    }
    assert(pool.segments().size() == kOriginalSkidMarkPoolCapacity);

    // Under this native pool's fixed seed, the first draw is 24,356. The
    // original x86 transform maps it to floor(4000 * draw / 32767) = 2,973.
    pool.add_segment(SkidMarkSegment{5000.0, 0.0, 0.0, 1.0, 1.0, 0.0, 100, 0U, true});
    const auto replaced = std::find_if(
        pool.segments().begin(), pool.segments().end(),
        [](const auto& segment) {
            return segment.render_sequence == kOriginalSkidMarkPoolCapacity;
        });
    assert(replaced != pool.segments().end());
    assert(static_cast<std::size_t>(replaced - pool.segments().begin()) == 2973U);
    const auto emitted = pool.take_emitted_segments();
    assert(emitted.size() == kOriginalSkidMarkPoolCapacity + 1U &&
           emitted.back().render_sequence == kOriginalSkidMarkPoolCapacity &&
           emitted.back().x0 == 5000.0);

    for (std::size_t i = 0; i < 249U; ++i) {
        pool.add_segment(SkidMarkSegment{6000.0 + static_cast<double>(i), 0.0, 0.0,
                                         1.0, 1.0, 0.0, 100, 0U, true});
    }
    const auto newest = std::max_element(
        pool.segments().begin(), pool.segments().end(),
        [](const auto& left, const auto& right) {
            return left.render_sequence < right.render_sequence;
        });
    assert(newest->render_sequence == kOriginalSkidMarkPoolCapacity + 249U);
    const auto generation = pool.render_generation();
    pool.clear();
    assert(pool.render_generation() == generation + 1U);
    pool.add_segment(SkidMarkSegment{0.0, 0.0, 0.0, 1.0, 1.0, 0.0, 100, 0U, true});
    assert(pool.segments().front().render_sequence == 0U);
}

void test_airborne_landing_on_flat_plane() {
    // Test airborne descent and landing restitution on synthetic flat ground.
    // This case does not construct or exercise a ramp.
    const auto world = CourseCollisionWorld::flat_plane();
    const auto params = OriginalVehicleParameters::from_model_index(2U);
    auto state = canonical_a1_initial_state();
    state.pos_z = 0.5;
    state.vel_x = 0.0;
    state.vel_y = 1.5;
    state.vel_z = 0.5;
    state.contact_state = GroundContactState::airborne;
    state.airborne_flag = 1U;

    bool stayed_airborne_initially = false;
    bool landed = false;
    for (int i = 0; i < 240; ++i) {
        assert(step_original_vehicle(state, {0.0F, 0.0F, 0U}, params, world));
        if (i < 5 && state.airborne_flag == 1U) {
            stayed_airborne_initially = true;
        }
        if (state.contact_state != GroundContactState::airborne &&
            state.pos_z == 0.0) {
            landed = true;
            break;
        }
    }
    assert(stayed_airborne_initially);
    assert(landed);
}

void test_steering_direction_forward_and_reverse_two_models() {
    const auto world = CourseCollisionWorld::flat_plane();
    for (const std::size_t model_index : {0U, 2U}) {
        const auto params = OriginalVehicleParameters::from_model_index(model_index);

        // Forward + Left (-1.0F): yaw increases (CCW / left on screen),
        // visual_steer_angle > 0, and car moves toward -X when starting at yaw=pi/2.
        auto left_fwd = canonical_a1_initial_state();
        const double start_x = left_fwd.pos_x;
        const double start_yaw = left_fwd.yaw;
        for (int i = 0; i < 60; ++i) {
            assert(step_original_vehicle(left_fwd, {-1.0F, 1.0F, 0U}, params, world));
        }
        assert(left_fwd.visual_steer_angle > 0.0F);
        assert(left_fwd.yaw > start_yaw);
        assert(left_fwd.pos_x < start_x);

        // Forward + Right (+1.0F): yaw decreases (CW / right on screen),
        // visual_steer_angle < 0, and car moves toward +X when starting at yaw=pi/2.
        auto right_fwd = canonical_a1_initial_state();
        for (int i = 0; i < 60; ++i) {
            assert(step_original_vehicle(right_fwd, {1.0F, 1.0F, 0U}, params, world));
        }
        assert(right_fwd.visual_steer_angle < 0.0F);
        assert(right_fwd.yaw < start_yaw);
        assert(right_fwd.pos_x > start_x);

        // Reverse + Left (-1.0F): visual_steer_angle > 0, and backing up
        // while steered left decreases yaw (nose swings right, rear backs left).
        auto left_rev = canonical_a1_initial_state();
        for (int i = 0; i < 60; ++i) {
            assert(step_original_vehicle(left_rev, {-1.0F, -1.0F, 0U}, params, world));
        }
        assert(left_rev.signed_speed < 0.0F);
        assert(left_rev.visual_steer_angle > 0.0F);
        assert(left_rev.yaw < start_yaw);

        // Reverse + Right (+1.0F): visual_steer_angle < 0, and backing up
        // while steered right increases yaw (nose swings left, rear backs right).
        auto right_rev = canonical_a1_initial_state();
        for (int i = 0; i < 60; ++i) {
            assert(step_original_vehicle(right_rev, {1.0F, -1.0F, 0U}, params, world));
        }
        assert(right_rev.signed_speed < 0.0F);
        assert(right_rev.visual_steer_angle < 0.0F);
        assert(right_rev.yaw > start_yaw);
    }
}

} // namespace

int main() {
    test_original_course_start_initializer();
    test_original_time_trial_start_assignment();
    test_original_model_contact_anchors();
    test_model_parameters_differ();
    test_drift_grip_loss_recovery_and_skid_marks();
        test_skid_pool_capacity_cap();
    test_airborne_landing_on_flat_plane();
    test_steering_direction_forward_and_reverse_two_models();
    std::cout << "original_physics_test passed\n";
    return 0;
}
