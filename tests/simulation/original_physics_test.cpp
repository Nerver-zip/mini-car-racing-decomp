#include "flat_ground.hpp"

#include "mcr/render/native_drive_scene.hpp"
#include "mcr/simulation/fun_combat_attribution.hpp"
#include "mcr/simulation/fun_vehicle_lifecycle.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <limits>
#include <numbers>
#include <string>
#include <vector>
#if (defined(__GNUC__) || defined(__clang__)) && (defined(__i386__) || defined(__x86_64__))
#include <cpuid.h>
#endif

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

// FUN_00417950 (0x4179a7..0x4179bd) and FUN_00408110 (0x408193..0x40819b) set
// the car's +0x7e8; FUN_00408590 (0x4093ec..0x409434) divides by it.
void test_original_model_wheel_radius() {
    std::array<std::byte, 64U> encoded{};
    auto model = make_model_261_view(encoded);
    auto params = OriginalVehicleParameters::from_model_index(2U);
    assert(apply_original_model_collision_ellipse(params, model));
    assert(params.wheel_radius == 0.018755001947283745F);  // words 0.31, 0.31

    // Unequal words are averaged (shipped model row 0: 0.28 and 0.27).
    model.header_words[6U] = std::bit_cast<std::uint32_t>(0.28F);
    model.header_words[7U] = std::bit_cast<std::uint32_t>(0.27F);
    assert(apply_original_model_collision_ellipse(params, model));
    assert(params.wheel_radius == 0.01663750223815441F);

    auto state = canonical_a1_initial_state();
    state.forward_x = 1.0;
    state.forward_y = 0.0;
    state.yaw = 0.0;
    state.vel_x = 1.0;
    state.wheel_spin = 100.0F;  // beyond 2 pi: the angle is not wrapped
    const auto world = CourseCollisionWorld::flat_plane();
    assert(step_original_vehicle(state, {}, params, world));
    const double forward_speed =
        state.forward_x * state.vel_x + state.forward_y * state.vel_y;
    assert(state.wheel_spin ==
           100.0F + static_cast<float>(
                        forward_speed /
                        (240.0 * static_cast<double>(params.wheel_radius))));

    model.header_words[6U] = 0U;
    model.header_words[7U] = 0U;
    assert(!apply_original_model_collision_ellipse(params, model));
}

void test_original_model_contact_anchors() {
    std::array<std::byte, 64U> encoded{};
    const auto model = make_model_261_view(encoded);
    const auto anchors = original_model_contact_anchors(model);
    assert(anchors);

    // FUN_004176d0 (1/256 recenter scale at 0x45c61c), FUN_00417950/FUN_00408110
    // bounds and FUN_00408230 local corner writes, evaluated from the fixture's
    // two vertices and pinned header words.
    constexpr std::array<std::array<float, 3U>, 4U> expected_local{{
        {{0.093278725F, 0.060500003F, 0.0F}},
        {{0.093278725F, -0.060263675F, 0.0F}},
        {{-0.069466293F, -0.060263675F, 0.0F}},
        {{-0.069466293F, 0.060500003F, 0.0F}},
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
        {{0.957650006, 2.065295219, 3.0}},
        {{1.042184591, 2.065295219, 3.0}},
        {{1.042184591, 1.951373577, 3.0}},
        {{0.957650006, 1.951373577, 3.0}},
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
    assert(stepped.original_contact_up_valid);
    assert((stepped.original_contact_up == std::array<float, 3U>{0.0F, 0.0F, 1.0F}));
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

using mcr::test::make_ground_world;

void test_triangle_height_rounding() {
    // Identical synthetic input, distinct x87 spills in FUN_00409ee0
    // and FUN_00412430. Values include the caller's final float store.
    CourseTriangleFace ramp{};
    ramp.vertices = {0, 1, 2};
    const auto world = CourseCollisionWorld::from_triangles(
        {{-1, -1, .02F}, {0, 2, .1F}, {2, 0, .07F}}, {ramp}, 4.F);
    const auto& face = world.faces().front();
    assert(std::bit_cast<std::uint32_t>(face.slope_azimuth) == 0xbff63ea4U);
    assert(std::bit_cast<std::uint32_t>(face.slope_magnitude) == 0x3ccf581dU);
    const auto sloped = CourseCollisionWorld::from_triangles(
        {{.23F, -.54F, .1F}, {0, .92F, .44F}, {.57F, .39F, .76F}}, {ramp}, 4.F);
    assert(std::bit_cast<std::uint32_t>(sloped.faces()[0].slope_azimuth) == 0xc02ffe56U);
    assert(std::bit_cast<std::uint32_t>(sloped.faces()[0].slope_magnitude) == 0x3f7c7324U);
    OriginalVehicleState car{};
    car.pos_x = .5;
    car.pos_y = .4;
    car.pos_z = .1;
    car.car_active = true;
    const auto params = OriginalVehicleParameters::from_model_index(0, 0, 0, 0);
    step_original_vehicle_contact(car, params, world);
    assert(std::bit_cast<std::uint32_t>(static_cast<float>(car.ground_z)) == 0x3d87ef9dU);
    const auto shot = original_projectile_ground(world, {.5F, .4F, .1F}, {.5F, .4F, .1F});
    assert(shot.layer && std::bit_cast<std::uint32_t>(shot.height) == 0x3d87ef9eU);
}

void test_flat_face_signed_azimuth() {
    const auto heading = [](float x, float y, float u, float v) {
        CourseTriangleFace f{};
        f.vertices = {0, 1, 2};
        const auto world = CourseCollisionWorld::from_triangles(
            {{x, y, 0.0F}, {}, {u, v, 0.0F}}, {f}, 2.0F);
        assert(world.faces().front().slope_magnitude == 0.0F);
        return world.faces().front().slope_azimuth;
    };
    const auto positive = heading(1, -1, 1, 0);
    const auto negative = heading(-1, -1, 1, 0);
    assert(positive == 0.0F && !std::signbit(positive));
    assert(negative == 0.0F && std::signbit(negative));
    assert(heading(1, 1, 0, 1) == -std::numbers::pi_v<float>);
    assert(heading(1, 0, 1, 1) == std::numbers::pi_v<float>);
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
    // Time Trial default upgrades: engine=2, tire=2, armor=0.
    assert(cruiser.engine_upgrade_level == 2);
    assert(cruiser.tire_upgrade_level == 2);
    assert(cruiser.armor_upgrade_level == 0);
    assert(cruiser.max_health == 80);
    // Upgrade ladder (FUN_0040d440 multipliers: top_speed 1.17^n, accel 0.85^n * 1.23^m). Values
    // cross-checked against analysis/qa_harness/telemetry.py for model 2; levels other than the
    // Time Trial setting (2/2/0) are formula-verified only, no original capture exists.
    {
        const double expect_top[6] = {1.7, 1.989, 2.32713, 2.72274, 3.18561, 3.72716};
        const double expect_acc[6] = {8.0, 8.364, 8.74456, 9.14244, 9.55842, 9.99333};
        for (int lv = 0; lv < 6; ++lv) {
            const auto p = OriginalVehicleParameters::from_model_index(2U, lv, lv);
            assert(std::abs(p.top_speed - expect_top[lv]) < 1e-4);
            assert(std::abs(static_cast<double>(p.base_accel) - expect_acc[lv]) < 1e-3);
        }
    }
    assert(micro.max_health == 60);
    const auto pickup_upgraded =
        OriginalVehicleParameters::from_model_index(3U, 2, 2, 2);
    assert(pickup_upgraded.max_health == 140);
    assert(std::abs(static_cast<double>(cruiser.base_accel) -
                    8.0 * 0.85 * 0.85 * 1.23 * 1.23) < 1e-4);
    assert(micro.nominal_speed < cruiser.nominal_speed);
    assert(kleinwagen.base_accel > cruiser.base_accel);

    // Verify different models accelerate differently under identical input.
    // A faced ground world is required: model-parameter differences show up
    // through the face-found contact path, the only ground contact
    // FUN_0040a0a0 performs (the face-less heightfield fallback never lands).
    const auto world = make_ground_world(32.0F);
    auto s_micro = canonical_a1_initial_state();
    auto s_cruiser = canonical_a1_initial_state();
    for (int i = 0; i < 120; ++i) {
        assert(step_original_vehicle(s_micro, {0.0F, 1.0F, 0U}, micro, world));
        assert(step_original_vehicle(s_cruiser, {0.0F, 1.0F, 0U}, cruiser, world));
    }
    assert(s_micro.speed_2d > s_cruiser.speed_2d);
}

void test_emp_control_and_expiry_in_vehicle_step() {
    const auto world = make_ground_world(32.0F);
    const auto params = OriginalVehicleParameters::from_model_index(2U);
    auto state = canonical_a1_initial_state();
    state.pos_x = 0.0; state.pos_y = 0.0; state.pos_z = -0.05;
    assert(state.emp.activate(1U, 1));
    assert(step_original_vehicle(state, {0.0F, 1.0F, 0U}, params, world));
    assert(state.ctrl_throttle < 0.0F);
    assert(state.emp.remaining[1] == 0 && state.emp.mask == 2U);
    assert(step_original_vehicle(state, {0.0F, 1.0F, 0U}, params, world));
    assert(state.emp.mask == 0U);
}

void test_wheel_anchors_keep_the_pre_contact_pose() {
    // FUN_00408230 writes the anchors once per tick (0x408534), before course
    // contact moves the car; skid and wheel effects keep that pose.
    OriginalVehicleContactAnchors anchors;
    anchors.wheelbase = 0.2F;
    anchors.local_points = {{{{0.1F, 0.05F, 0.0F}}, {{0.1F, -0.05F, 0.0F}},
                             {{-0.1F, -0.05F, 0.0F}}, {{-0.1F, 0.05F, 0.0F}}}};
    auto params = OriginalVehicleParameters::from_model_index(2U);
    params.model_contact_anchors = anchors;
    const auto world = make_ground_world(32.0F);
    auto state = canonical_a1_initial_state();
    state.pos_x = 0.0;
    state.pos_y = 0.0;
    state.pos_z = -0.05;
    assert(step_original_vehicle(state, {}, params, world));
    const auto settled =
        transform_original_vehicle_contact_anchors(state, anchors);
    assert(state.wheel_positions[0][2] < settled[0][2] - 1e-3);
}

void test_recovery_latch_rounds_alpha_before_blending() {
    OriginalVehicleState car{};
    car.contact_state = GroundContactState::on_ground;
    car.ctrl_steer = -0x1.3f6f28p-1F;
    car.recovery_timer = 89;
    car.recovery_alpha = 89.0 / 90.0;
    latch_original_vehicle_controls(car, {1.F, 1.F});
    assert(car.ctrl_steer == -0x1.36322ep-1F);
    assert(car.ctrl_throttle == 0x1.684bdep-3F);
    assert(car.recovery_alpha == 89.0 / 90.0);
}

void test_drift_grip_loss_recovery_and_skid_marks() {
    const auto params = OriginalVehicleParameters::from_model_index(2U);
    // Grip loss, skid marks and drift smoke are grounded-contact behaviors:
    // drive on a faced ground world so the face-found path of FUN_0040a0a0
    // supplies the ground the original car actually has.
    const auto world = make_ground_world(32.0F);
    SkidMarkPool skid_marks;
    OriginalSmokePool drift_smoke;

    auto state = canonical_a1_initial_state();
    // Accelerate straight for 3 seconds (360 ticks) to reach high speed.
    for (int i = 0; i < 360; ++i) {
        assert(step_original_vehicle(state, {0.0F, 1.0F, 0U}, params, world,
                                     &skid_marks, &drift_smoke, true));
    }
    assert(state.grip_state == 1U);
    assert(state.speed_2d > 1.0F);
    // Full grip produces no drift smoke (FUN_0040b460 requires +0x8b4 == 0).
    assert(drift_smoke.alive_puffs().empty());

    // Driver seven emits into the same mark pool with local wheel IDs 0..3.
    auto opponent = state;
    SkidMarkPool shared_marks;
    // Hard left turn at high speed should trigger grip loss (grip_state == 0)
    // and emit drift smoke once slip_ratio > 30 and skid marks once > 50.
    bool saw_slide = false;
    bool saw_skid_marks = false;
    bool saw_drift_smoke = false;
    for (int i = 0; i < 180; ++i) {
        assert(step_original_vehicle(state, {-1.0F, 1.0F, 0U}, params, world,
                                     &skid_marks, &drift_smoke, true));
        assert(step_original_vehicle_motion(opponent, {-1.0F, 1.0F, 0U}, params, world, true));
        step_original_vehicle_contact(opponent, params, world, &shared_marks, nullptr, nullptr, 28U);
        if (state.grip_state == 0U) {
            saw_slide = true;
        }
        if (!skid_marks.segments().empty()) {
            saw_skid_marks = true;
        }
        if (!drift_smoke.alive_puffs().empty()) {
            saw_drift_smoke = true;
        }
    }
    assert(saw_slide);
    assert(saw_skid_marks);
    assert(saw_drift_smoke);
    const auto remote = shared_marks.take_emitted_segments();
    assert(!remote.empty() && remote.size() == skid_marks.segments().size());
    for (std::size_t i = 0; i < remote.size(); ++i) {
        assert(remote[i].participant_index == 7U && remote[i].wheel_index == i % 4U);
        assert(skid_marks.segments()[i].participant_index == 0U);
    }
    {
        // FUN_00413060: kind-1 puffs live 12 ticks and land at the wheel
        // anchors with the unit planar velocity direction; FUN_00413220 ages
        // them once per tick. FUN_0040b460 emits through the shared 3-tick
        // cursor gate, so at most 4 puffs per wheel are alive at once during a
        // sustained slide.
        const auto puffs = drift_smoke.alive_puffs();
        for (const auto& puff : puffs) {
            assert(puff.lifetime >= 0 && puff.lifetime <= 12);
            assert(std::hypot(static_cast<double>(puff.dir_x),
                              static_cast<double>(puff.dir_y)) <= 1.0 + 1e-6);
        }
        assert(!puffs.empty());
    }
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
                                     &skid_marks, nullptr, true));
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

void test_landing_sine_spill() {
    // Isolate the second Championship course, driver 3, update 2175.
    // Reuse the pre-contact velocity on a synthetic face with the same slope.
    CourseTriangleFace face{};
    face.vertices = {0, 1, 2};
    face.slope_magnitude = 0x1.ab45d4p-3F;
    const auto world = CourseCollisionWorld::from_triangles(
        {{-2, -2, 0}, {0, 2, 0}, {2, -2, 0}}, {face}, 4.F);
    OriginalVehicleState state{};
    state.airborne_flag = 1;
    state.contact_state = GroundContactState::airborne;
    state.vel_x = -0x1.9fd3aa2ab08e4p+0;
    state.vel_y = -0x1.df1d8153bc37dp-2;
    state.vel_z = 0x1.055ce031c99efp-2;
    step_original_vehicle_contact(state, OriginalVehicleParameters::from_model_index(0), world);
    assert(state.contact_state == GroundContactState::landing);
    assert(state.vel_z == 0x1.60936f0bc2ddbp-2);
}

void test_airborne_landing_on_flat_plane() {
    // Test airborne descent and landing restitution on a faced flat ground
    // mesh. This case does not construct or exercise a ramp.
    const auto world = make_ground_world(16.0F);
    const auto params = OriginalVehicleParameters::from_model_index(2U);
    auto state = canonical_a1_initial_state();
    state.pos_z = 0.5;
    state.vel_x = 0.0;
    state.vel_y = 1.5;
    state.vel_z = 0.5;
    state.contact_state = GroundContactState::airborne;
    state.airborne_flag = 1U;

    // RVA 0x92d7 computes slip before the grounded-only friction gate at
    // 0x934a. Airborne updates retain a measured lateral slip for audio.
    auto airborne_slip = state;
    airborne_slip.vel_x = 1.0;
    airborne_slip.grip_state = 0U;
    assert(step_original_vehicle(airborne_slip, {0.0F, 0.0F, 0U}, params, world));
    assert(airborne_slip.contact_state == GroundContactState::airborne);
    assert(airborne_slip.slip_ratio > 0.0F);
    assert(airborne_slip.lateral_threshold == params.max_lat_accel);
    assert(airborne_slip.grip_state == 0U);
    auto airborne_aligned = state;
    airborne_aligned.grip_state = 0U;
    airborne_aligned.vel_y = 0.0;
    assert(step_original_vehicle(airborne_aligned, {}, params, world));
    assert(airborne_aligned.grip_state == 1U);

    // Flat landing, no gravity. The local restitution is a binary32
    // division and the two QWORD factors are widened binary32 constants.
    auto landing = state;
    landing.pos_z = 0.0;
    landing.vel_z = -1.0;
    auto no_gravity = params;
    no_gravity.gravity_scale = 0.0F;
    assert(step_original_vehicle(landing, {}, no_gravity, world));
    assert(landing.contact_state == GroundContactState::landing);
    assert(landing.vel_z == static_cast<double>(1.0F / 3.0F) * 0.85F * 1.10F);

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

    // Pinned no-face behavior: 0x40a217 (jl 0x40a5c3) routes a face-less
    // position straight to the heightfield block, which falls through to the
    // common tail 0x40a63e WITHOUT the landing block 0x40a385..0x40a5c1 - no
    // pos_z = ground_z snap, no vel_z 0.85/1.1 restitution, no contact-state
    // transition. The c4-bounce capture shows the same path at the off-map
    // edge: the original holds z = 0.0238 below ground_z = 0.0245 with
    // vel_z = -3.2799 and never bounces (ticks 2802..2819).
    const auto faceless = CourseCollisionWorld::flat_plane();
    auto falling = canonical_a1_initial_state();
    falling.pos_z = 0.5;
    falling.vel_x = 0.0;
    falling.vel_y = 1.5;
    falling.vel_z = -0.5;
    falling.contact_state = GroundContactState::airborne;
    falling.airborne_flag = 1U;
    for (int i = 0; i < 240; ++i) {
        assert(step_original_vehicle(falling, {0.0F, 0.0F, 0U}, params,
                                      faceless));
        assert(falling.contact_state == GroundContactState::airborne);
        assert(falling.airborne_flag == 1U);
        assert(falling.ground_z == 0.0);
    }
    assert(falling.pos_z < 0.0);  // fell through the heightfield level
}

void test_neutral_steer_yaw_snap_course4_recurrence() {
    // Course-4 ramp+booster jump original telemetry (ignored
    // analysis/raw/qa-harness/c4-ramp-jump): after the landing bounce the
    // tick-888 input latch neutralizes steering while the car is airborne,
    // and the original keeps snapping the yaw toward the 1/32-turn grid.
    // The observed original (yaw, speed) -> yaw sequence is reproduced
    // bit-exactly by original_neutral_steer_yaw_snap.
    const std::array<std::array<double, 3>, 5> seq{{
        {-5.24434900758403, 4.9993, 1.0270001376235351},
        {1.02700013762354, 4.8707, 1.0153994079136353},
        {1.01539940791364, 4.8483, 1.0037986782037354},
        {1.00379867820374, 4.8263, 0.9922938222930908},
        {0.99229382229309, 4.8046, 0.981747704375},
    }};
    for (const auto& item : seq) {
        const double got = original_neutral_steer_yaw_snap(item[0], item[1]);
        assert(std::abs(got - item[2]) < 1e-12);
    }
    // 0x408a1c can reach one full turn before the next input mask.
    const auto full_turn = original_neutral_steer_yaw_snap(-0.001, 1.0);
    assert(full_turn == 6.283185308);
    assert(original_neutral_steer_yaw_snap(full_turn, 1.0) == 0.0);
    // The grid point is a fixed point of the snap.
    assert(original_neutral_steer_yaw_snap(0.981747704375, 4.8046) ==
           0.981747704375);
    // A non-positive step count still performs the quantize+wrap rewrite
    // (dq == 0): the original has no speed gate at 0x408982.
    const double slow = original_neutral_steer_yaw_snap(-5.24434900758403, 0.0);
    const auto theta = static_cast<std::int32_t>(std::trunc(
        -5.24434900758403 / 3.141592502593994 / 2.0 * 65536.0)) & 0xFFFF;
    const double expect_slow =
        (static_cast<double>(theta) / 65536.0) * 6.283185308;
    assert(slow == expect_slow);
    assert(slow > 0.0 && slow < 6.283185308);

    // Integration: an airborne step with neutral latched steering snaps the
    // yaw (wrapped, on the 1/65536 grid); a latched steering input keeps
    // the yaw off-grid while airborne.
    const auto world = CourseCollisionWorld::flat_plane();
    const auto params = OriginalVehicleParameters::from_model_index(2U);
    const auto grid_distance = [](double yaw) {
        const auto theta = static_cast<std::int32_t>(std::trunc(
            yaw / 3.141592502593994 / 2.0 * 65536.0));
        return std::abs(yaw -
                       (static_cast<double>(theta) / 65536.0) * 6.283185308);
    };
    {
        auto state = canonical_a1_initial_state();
        state.pos_z = 0.5;
        state.vel_x = 4.87;
        state.vel_y = 0.0;
        state.vel_z = 0.0;
        state.yaw = 1.0270001376235351;
        state.contact_state = GroundContactState::airborne;
        state.airborne_flag = 1U;
        assert(step_original_vehicle(state, {0.0F, 0.0F, 0U}, params, world));
        assert(state.yaw >= 0.0 && state.yaw < 6.283185308);
        assert(grid_distance(state.yaw) < 1e-9);
    }
    {
        auto state = canonical_a1_initial_state();
        state.pos_z = 0.5;
        state.vel_x = 4.87;
        state.vel_y = 0.0;
        state.vel_z = 0.0;
        state.yaw = 1.0270001376235351;
        state.contact_state = GroundContactState::airborne;
        state.airborne_flag = 1U;
        state.ctrl_steer = -1.0F;          // latched smoothed steering survives
        state.ctrl_steer_target = -1.0F;   // while airborne
        const double yaw_before = state.yaw;
        for (int i = 0; i < 6; ++i) {
            // 6-tick latch + airborne: the smoothed steering keeps its
            // latched value, so both snap-gate inputs stay nonzero and the
            // yaw stays off-grid.
            assert(step_original_vehicle(
                state, {-1.0F, 1.0F, 0U}, params, world, nullptr, nullptr, true));
            assert(grid_distance(state.yaw) > 1e-9);
        }
        assert(state.yaw != yaw_before);  // Branch B sliding yaw still runs.
    }
    {
        // Course-10 bridge round trip telemetry (tick 2748): an airborne car
        // whose 6-tick window switches to a nonzero steering input latches a
        // nonzero TARGET (+0x8a8, FUN_0040d2b0 0x40d2c2 stores it before the
        // airborne test) while the smoothed value stays at its grounded 0.
        // The snap gate needs both fields zero, so the original freezes the
        // yaw there instead of snapping.
        auto state = canonical_a1_initial_state();
        state.pos_z = 0.5;
        state.vel_x = 1.89;
        state.vel_y = 0.0;
        state.vel_z = 0.0;
        state.yaw = 4.667041;
        state.contact_state = GroundContactState::airborne;
        state.airborne_flag = 1U;
        state.ctrl_steer = 0.0F;
        state.ctrl_steer_target = 1.0F;
        for (int i = 0; i < 4; ++i) {
            assert(step_original_vehicle(
                state, {1.0F, 1.0F, 0U}, params, world, nullptr, nullptr, true));
            assert(std::abs(state.yaw - 4.667041) < 1e-12);
        }
    }
}

void test_steering_direction_forward_and_reverse_two_models() {
    // Steering geometry while driving on the ground: use the faced ground
    // world so the face-found contact path supplies real ground contact.
    const auto world = make_ground_world(32.0F);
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

// MCR-14-CPU, Easy rematch. Advance the CPU's observed end-of-tick 389
// state one turn. The old combined drag scale gave 1.065594988549625.
void test_versus_turn_rounding() {
    auto car = canonical_a1_initial_state();
    car.tick = 390;
    car.pos_x = -0.02147820542886758;
    car.pos_y = -2.302021087872071;
    car.vel_x = -0.01091150751589865;
    car.vel_y = 1.035896549176651;
    car.speed = 1.0359540151919695;
    car.yaw = 1.581329332237138;
    car.forward_x = -0.010532810680671642;
    car.forward_y = 0.999944528411034;
    const auto params = OriginalVehicleParameters::from_model_index(0U, 0, 0, -1);
    assert(step_original_vehicle_motion(car, {-0.36072641611099243F, 0.89F, 0U},
                                        params, make_ground_world(8.0F)));
    assert(car.speed == 1.0655949885496248);
}

void test_lan_quarter_turn_heading() {
    // LNP3 natural A1 finish, resource 266, first throttle at tick 416.
    // System libm without the FCOS reduction gives 0xbda2caf4f734899a.
    const auto params = OriginalVehicleParameters::from_model_index(0U, 0, 0, -1);
    const auto world = make_ground_world(8.0F);
    constexpr std::array residual{-0xe.1837b968p-36, -0xe.1837b968p-35, 0xa.9229cb0ep-34};
    for (std::size_t i = 0; i < residual.size(); ++i) {
        auto car = canonical_a1_initial_state();
        car.tick = 416;
        car.yaw = static_cast<double>(i + 1) * 1.570796327;
        assert(step_original_vehicle_motion(car, {0.0F, 1.0F, 0U}, params, world));
        assert((i == 1 ? car.forward_y : car.forward_x) == residual[i]);
        if (i == 0)
            assert(std::bit_cast<std::uint64_t>(car.vel_x) == 0xbda2caf4f7355555ULL);
    }
}

void test_lan_steered_heading() {
    // LNP3 Capture the Flag, tick 706. Leave speed at zero to enter
    // 0x4090c8 with the observed (non-snapped) yaw unchanged.
    const auto params = OriginalVehicleParameters::from_model_index(0U, 0, 0, -1);
    auto car = canonical_a1_initial_state();
    car.tick = 706;
    car.yaw = 0x1.842f73a1ec65ap+1;
    car.grip_state = 1;
    assert(step_original_vehicle_motion(car, {1.0F, 0.0F, 0U}, params, make_ground_world(8.0F)));
    assert(car.yaw == 0x1.842f73a1ec65ap+1);
    assert(car.forward_y == 0x1.bd26abebebf25p-4);
    assert(std::bit_cast<std::uint64_t>(car.forward_y * -0x1.57f379ef95142p+0) ==
           0xbfc2b0b180b15d51ULL);
}

#if (defined(__GNUC__) || defined(__clang__)) && (defined(__i386__) || defined(__x86_64__))
std::string cpu_vendor() {
    unsigned a = 0, b = 0, c = 0, d = 0;
    if (!__get_cpuid(0, &a, &b, &c, &d))
        return {};
    char vendor[13] = {};
    std::memcpy(vendor, &b, 4);
    std::memcpy(vendor + 4, &d, 4);
    std::memcpy(vendor + 8, &c, 4);
    return vendor;
}
#endif

void test_lan_sliding_heading() {
#if (defined(__GNUC__) || defined(__clang__)) && (defined(__i386__) || defined(__x86_64__)) &&     \
    defined(__LDBL_MANT_DIG__) && __LDBL_MANT_DIG__ == 64
    // LNP3 Keep the Flag, guest row 0, tick 1335 -> 1336. The
    // computed radius is 0x1.63ca68p-1. The reduced library cosine
    // ends one extended bit below a binary64 rounding boundary.
    // The expected values are the original's on an Intel CPU. FCOS's last
    // extended bit is processor-specific: AMD EPYC 7763, 9V74 and 9V45
    // round this tie the other way (forward_x and vel_x), as the original
    // game would on them. The arithmetic fingerprint keeps Intel and AMD
    // machines out of each other's LAN sessions (docs/CI.md).
    auto params = OriginalVehicleParameters::from_model_index(1, 0, 0, 0);
    params.model_contact_anchors.emplace().wheelbase = 0x1.383cf4p-3;
    OriginalVehicleState car{};
    car.tick = 1336;
    car.vel_x = 0x1.17fda6d805224p-3;
    car.vel_y = 0x1.5fb84af1de350p+0;
    car.yaw = 0x1.0fcdb7bf42399p+1;
    car.grip_state = 0;
    assert(step_original_vehicle_motion(car, {-1.0F, 1.0F, 0U}, params,
                                        CourseCollisionWorld::flat_plane()));
    if (const auto vendor = cpu_vendor(); vendor != "GenuineIntel") {
        std::printf("x87 on %s: slide heading yaw %a forward_x %a vel %a %a "
                    "(Intel values not required)\n",
                    vendor.c_str(), car.yaw, car.forward_x, car.vel_x, car.vel_y);
        return;
    }
    assert(car.yaw == 0x1.128f08c1eca5cp+1);
    assert(car.forward_x == -0x1.1618ce25a8102p-1);
    assert(car.vel_x == 0x1.d61018ecfe247p-4);
    assert(car.vel_y == 0x1.5f5a70af15cf9p+0);
#endif
}

// MCR-18: Windows x64 may start a thread at 53-bit x87 precision (0x27F).
// The step entry points pin 64-bit precision and restore the caller's word.
void test_step_pins_x87_precision() {
#if (defined(__GNUC__) || defined(__clang__)) && (defined(__i386__) || defined(__x86_64__)) &&     \
    defined(__LDBL_MANT_DIG__) && __LDBL_MANT_DIG__ == 64
    // The slide case of test_lan_sliding_heading, whose result depends on
    // the 64th bit of FCOS. Compare with the same step at the default
    // 64-bit precision on this CPU, so the check holds on any x87 vendor.
    auto params = OriginalVehicleParameters::from_model_index(1, 0, 0, 0);
    params.model_contact_anchors.emplace().wheelbase = 0x1.383cf4p-3;
    OriginalVehicleState start{};
    start.tick = 1336;
    start.vel_x = 0x1.17fda6d805224p-3;
    start.vel_y = 0x1.5fb84af1de350p+0;
    start.yaw = 0x1.0fcdb7bf42399p+1;
    start.grip_state = 0;
    auto reference = start;
    assert(step_original_vehicle_motion(reference, {-1.0F, 1.0F, 0U}, params,
                                        CourseCollisionWorld::flat_plane()));
    std::uint16_t saved{};
    __asm__ volatile("fnstcw %0" : "=m"(saved));
    const std::uint16_t windows_thread = 0x027F;
    __asm__ volatile("fldcw %0" : : "m"(windows_thread) : "memory");
    auto car = start;
    const bool stepped = step_original_vehicle_motion(car, {-1.0F, 1.0F, 0U}, params,
                                                      CourseCollisionWorld::flat_plane());
    std::uint16_t after{};
    __asm__ volatile("fnstcw %0" : "=m"(after));
    __asm__ volatile("fldcw %0" : : "m"(saved) : "memory");
    assert(stepped);
    assert(after == windows_thread);
    assert(car.forward_x == reference.forward_x);
    assert(car.vel_x == reference.vel_x);
    assert(car.vel_y == reference.vel_y);
    assert(car.yaw == reference.yaw);
#endif
}

void test_moon_turn_drag_rounds_the_product() {
    // Course 39, Moon loss diagnostic, row 5 at tick 12969. Remove
    // drive and lateral friction to inspect the velocity after drag.
    auto params = OriginalVehicleParameters::from_model_index(4, 2, 1, 0, 5);
    params.base_accel = 0.0F;
    params.max_lat_accel = 0.0;
    OriginalVehicleState car{};
    car.tick = 12969;
    car.ctrl_steer = -0.45476114749908447F;
    car.vel_x = -1.9289803752371242;
    car.vel_y = 1.9621670426589897;
    car.yaw = 2.5514967426636725;
    car.forward_x = -0.8308873141774078;
    car.forward_y = 0.55644071664378913;
    car.grip_state = 0;
    assert(step_original_vehicle_motion(car, {}, params, CourseCollisionWorld::flat_plane(), true));
    assert(car.vel_x == -1.9187148592935523);
    // Rounding FSIN itself to binary64 first yields 1.9517249161765513.
    if constexpr (std::numeric_limits<long double>::digits > 53) {
        assert(car.vel_y == 1.9517249161765515);
    }
}

void test_near_straight_arc_rounds_before_subtracting_center() {
    // Construct a radius of 2^19, with cos(d_theta) just above the
    // double midpoint that rounds down after the x87 intermediate.
    OriginalVehicleParameters params{};
    params.k_drag = params.k_roll = 0;
    params.nominal_speed = params.steer_sensitivity = 1.F;
    params.front_axle_offset = 0.017508848F;
    params.rear_axle_offset = 0.F;
    OriginalVehicleState car{};
    car.grip_state = 1;
    car.yaw = std::numbers::pi / 2;
    car.forward_x = 0.0;
    car.forward_y = 1.0;
    car.vel_y = 0x1.3985ac7ce3317p-26 * 0x1p19 * 120;
    assert(step_original_vehicle_motion(car, {-0x1p-18F, 0.F}, params,
                                        CourseCollisionWorld::flat_plane()));
    assert(car.pos_x == 0x1p-33);
}

void test_tiny_steer_uses_exact_zero_test() {
    // FUN_00408590 tests delta against 0.0 exactly (0x408f63 and 0x409148, `fcomp` with
    // 0.0 on the steering delta in [esp+0x18]), not against a tolerance. A steer of 1e-9
    // gives a delta near 3e-10, so reverse driving takes the steered branch and reports a
    // signed speed. Exact zero steering keeps the straight branch.
    const auto world = make_ground_world(32.0F);
    const auto params = OriginalVehicleParameters::from_model_index(0U);
    auto tiny = canonical_a1_initial_state();
    for (int i = 0; i < 60; ++i) {
        assert(step_original_vehicle(tiny, {1.0e-9F, -1.0F, 0U}, params, world));
    }
    assert(tiny.signed_speed < 0.0F);
    assert(tiny.speed_negative);
    auto straight = canonical_a1_initial_state();
    for (int i = 0; i < 60; ++i) {
        assert(step_original_vehicle(straight, {0.0F, -1.0F, 0U}, params, world));
    }
    assert(straight.signed_speed < 0.0F);
    assert(!straight.speed_negative);
}

void test_steer_mirror_and_drive_key_mapping() {
    // FUN_00408590 has no sign branch on the steering target or smoothed value (0x408982 and
    // 0x408999 only test for zero), and the yaw law (0x408b04..0x408b39) is linear in it. So a
    // right run is the mirror image of a left run about the start x: x and vx negate, y and vy
    // match, and the heading reflects to pi - yaw (start yaw pi/2 on a flat plane).
    const auto world = make_ground_world(32.0F);
    for (const std::size_t model_index : {0U, 2U, 4U}) {
        const auto params = OriginalVehicleParameters::from_model_index(model_index);
        auto left = canonical_a1_initial_state();
        auto right = canonical_a1_initial_state();
        const double x0 = left.pos_x;
        for (int i = 0; i < 120; ++i) {
            assert(step_original_vehicle(left, {-1.0F, 1.0F, 0U}, params, world));
            assert(step_original_vehicle(right, {1.0F, 1.0F, 0U}, params, world));
        }
        constexpr double kMirrorTolerance = 1e-9;
        assert(std::abs((right.pos_x - x0) + (left.pos_x - x0)) < kMirrorTolerance);
        assert(std::abs(right.pos_y - left.pos_y) < kMirrorTolerance);
        assert(std::abs(right.vel_x + left.vel_x) < kMirrorTolerance);
        assert(std::abs(right.vel_y - left.vel_y) < kMirrorTolerance);
        assert(std::abs(right.yaw + left.yaw - std::numbers::pi) < kMirrorTolerance);
        assert(std::abs(right.visual_steer_angle + left.visual_steer_angle) < kMirrorTolerance);
        assert(left.yaw > std::numbers::pi / 2.0 && right.yaw < std::numbers::pi / 2.0);
    }

    // Key mapping: steering = right - left, throttle = up - down (FUN_00447f50 0x447fa7..0x44800f).
    // Opposite keys cancel; the default bindings are RIGHT, UP, LEFT, DOWN (0x42a000..0x42a0a0).
    const auto none = original_input_from_drive_keys(false, false, false, false);
    assert(none.steering == 0.0F && none.throttle == 0.0F);
    const auto steer_right = original_input_from_drive_keys(false, true, false, false);
    assert(steer_right.steering == 1.0F && steer_right.throttle == 0.0F);
    const auto steer_left = original_input_from_drive_keys(true, false, false, false);
    assert(steer_left.steering == -1.0F && steer_left.throttle == 0.0F);
    const auto reverse = original_input_from_drive_keys(false, false, false, true);
    assert(reverse.steering == 0.0F && reverse.throttle == -1.0F);
    const auto up_right = original_input_from_drive_keys(false, true, true, false);
    assert(up_right.steering == 1.0F && up_right.throttle == 1.0F);
    const auto both_steer = original_input_from_drive_keys(true, true, false, false);
    assert(both_steer.steering == 0.0F);
    const auto both_throttle = original_input_from_drive_keys(false, false, true, true);
    assert(both_throttle.throttle == 0.0F);
    assert(steer_right.buttons == 0U && reverse.buttons == 0U);
}

void append_cw_quad(
    std::vector<mcr::formats::AsphaltDuellCoursePoint>& verts,
    std::vector<CourseTriangleFace>& faces,
    float x0, float y0, float z00,
    float x1, float y1, float z11,
    float z10, float z01,
    std::int8_t layer,
    std::uint8_t flags = 0U,
    std::int16_t face_id_base = 0) {
    const auto base = static_cast<std::int16_t>(verts.size());
    verts.push_back({x0, y0, z00}); // 0: SW
    verts.push_back({x1, y0, z10}); // 1: SE
    verts.push_back({x1, y1, z11}); // 2: NE
    verts.push_back({x0, y1, z01}); // 3: NW
    // CW winding in XY for point_in_triangle_2d:
    // tri0: (0, 3, 2), tri1: (0, 2, 1), internal shared edge 0<->2 open (-1 on outer bounds or closed).
    CourseTriangleFace f0{};
    f0.vertices = {base, static_cast<std::int16_t>(base + 3), static_cast<std::int16_t>(base + 2)};
    f0.neighbors = {0, 0, static_cast<std::int16_t>(faces.size() + 1U)};
    f0.layer = layer;
    f0.flags = flags;
    f0.face_id = face_id_base;
    CourseTriangleFace f1{};
    f1.vertices = {base, static_cast<std::int16_t>(base + 2), static_cast<std::int16_t>(base + 1)};
    f1.neighbors = {static_cast<std::int16_t>(faces.size()), 0, 0};
    f1.layer = layer;
    f1.flags = flags;
    f1.face_id = static_cast<std::int16_t>(face_id_base + 1);
    faces.push_back(f0);
    faces.push_back(f1);
}

void test_multilayer_and_jump_acceptance_cases() {
    const auto params = OriginalVehicleParameters::from_model_index(2U);

    // Cases 1 & 2: Two-layer XY overlap (lower road z=0 layer 0, upper bridge z=0.6 layer 1).
    // Test BOTH triangle insertion orders ([lower, upper] and [upper, lower]) to prove
    // FUN_0040a0a0 prev_ground_z hysteresis (< 0.05) never teleports regardless of bucket order.
    for (const bool upper_first : {false, true}) {
        std::vector<mcr::formats::AsphaltDuellCoursePoint> verts;
        std::vector<CourseTriangleFace> faces;
        if (upper_first) {
            append_cw_quad(verts, faces, -2.0F, 0.0F, 0.6F, 2.0F, 4.0F, 0.6F, 0.6F, 0.6F, 1, 0U, 10);
            append_cw_quad(verts, faces, -2.0F, -2.0F, 0.0F, 2.0F, 6.0F, 0.0F, 0.0F, 0.0F, 0, 0U, 20);
        } else {
            append_cw_quad(verts, faces, -2.0F, -2.0F, 0.0F, 2.0F, 6.0F, 0.0F, 0.0F, 0.0F, 0, 0U, 20);
            append_cw_quad(verts, faces, -2.0F, 0.0F, 0.6F, 2.0F, 4.0F, 0.6F, 0.6F, 0.6F, 1, 0U, 10);
        }
        const auto world = CourseCollisionWorld::from_triangles(std::move(verts), std::move(faces));

        // Case 1: Underpass driving along +Y from y=-1.0 across overlap [0, 4] at z=0.
        OriginalVehicleState under = canonical_a1_initial_state();
        under.pos_x = 0.0;
        under.pos_y = -1.0;
        under.pos_z = 0.0;
        under.ground_z = 0.0;
        bool entered_overlap = false;
        for (int t = 0; t < 360; ++t) {
            assert(step_original_vehicle(under, {0.0F, 1.0F, 0U}, params, world));
            if (under.pos_y >= 0.2 && under.pos_y <= 3.8) {
                entered_overlap = true;
                assert(std::abs(under.pos_z) < 1e-6);
                assert(std::abs(under.ground_z) < 1e-6);
                assert(under.current_layer == 0);
            }
        }
        assert(entered_overlap && under.pos_y > 3.5);

        // Case 2: Overpass driving along +X from x=-1.0 across upper bridge [0, 4] at z=0.6.
        OriginalVehicleState over = canonical_a1_initial_state();
        over.pos_x = -1.0;
        over.pos_y = 2.0;
        over.pos_z = 0.6;
        over.ground_z = 0.6;
        over.yaw = 0.0;
        over.forward_x = 1.0;
        over.forward_y = 0.0;
        bool crossed_overpass = false;
        for (int t = 0; t < 240; ++t) {
            assert(step_original_vehicle(over, {0.0F, 1.0F, 0U}, params, world));
            if (over.pos_x >= -0.8 && over.pos_x <= 1.8) {
                crossed_overpass = true;
                assert(std::abs(over.pos_z - 0.6) < 1e-6);
                assert(std::abs(over.ground_z - 0.6) < 1e-6);
                assert(over.current_layer == 1);
            }
        }
        assert(crossed_overpass && over.pos_x > 1.2);
    }

    // Case 3: Ramp ascent from lower flat z=0 (layer 0) -> sloped ramp [x=0..4, z=0..0.6]
    // -> upper flat deck [x=4..8, z=0.6] (layer 1).
    {
        std::vector<mcr::formats::AsphaltDuellCoursePoint> verts;
        std::vector<CourseTriangleFace> faces;
        append_cw_quad(verts, faces, -3.0F, -1.5F, 0.0F, 0.0F, 1.5F, 0.0F, 0.0F, 0.0F, 0, 0U, 0);
        // Sloped ramp rising in +X: SW(0,-1.5,0), SE(4,-1.5,0.6), NE(4,1.5,0.6), NW(0,1.5,0)
        append_cw_quad(verts, faces, 0.0F, -1.5F, 0.0F, 4.0F, 1.5F, 0.6F, 0.6F, 0.0F, 0, 0U, 2);
        append_cw_quad(verts, faces, 4.0F, -1.5F, 0.6F, 8.0F, 1.5F, 0.6F, 0.6F, 0.6F, 1, 0U, 4);
        const auto world = CourseCollisionWorld::from_triangles(std::move(verts), std::move(faces));

        OriginalVehicleState ramp_car = canonical_a1_initial_state();
        ramp_car.pos_x = -2.0;
        ramp_car.pos_y = 0.0;
        ramp_car.pos_z = 0.0;
        ramp_car.ground_z = 0.0;
        ramp_car.yaw = 0.0;
        ramp_car.forward_x = 1.0;
        ramp_car.forward_y = 0.0;
        bool climbed_ramp = false;
        bool reached_upper_deck = false;
        double prev_z = 0.0;
        for (int t = 0; t < 480; ++t) {
            assert(step_original_vehicle(ramp_car, {0.0F, 1.0F, 0U}, params, world));
            assert(ramp_car.current_health > 0);
            if (ramp_car.pos_x > 0.2 && ramp_car.pos_x < 3.8) {
                climbed_ramp = true;
                assert(ramp_car.pos_z >= prev_z - 1e-4);
                assert(ramp_car.pitch > 0.05); // nose tilted up (+atan(slope); slope_azimuth points downhill so target_pitch > 0 and forward_z = sin(pitch) > 0)
            }
            if (ramp_car.pos_x > 4.5 && ramp_car.pos_z >= 0.59 &&
                ramp_car.current_layer == 1) {
                reached_upper_deck = true;
                break;
            }
            prev_z = ramp_car.pos_z;
        }
        assert(climbed_ramp && reached_upper_deck);
    }

    // Cases 4 & 5: Ramp launch -> ballistic airborne flight -> landing recovery on landing pad.
    {
        std::vector<mcr::formats::AsphaltDuellCoursePoint> verts;
        std::vector<CourseTriangleFace> faces;
        // Approach [x=-4..0, z=0], launch ramp [x=0..4, z=0->0.8], gap [x=4..5.0], landing pad [x=5.0..24, z=0.0]
        append_cw_quad(verts, faces, -4.0F, -2.0F, 0.0F, 0.0F, 2.0F, 0.0F, 0.0F, 0.0F, 0, 0U, 0);
        append_cw_quad(verts, faces, 0.0F, -2.0F, 0.0F, 4.0F, 2.0F, 0.8F, 0.8F, 0.0F, 0, 0U, 2);
        append_cw_quad(verts, faces, 5.0F, -2.0F, 0.0F, 24.0F, 2.0F, 0.0F, 0.0F, 0.0F, 0, 0U, 4);
        // Heightfield well below z=0 (-2.0F) so gap is open air.
        std::vector<float> hmap(16U, -2.0F);
        const auto world = CourseCollisionWorld::from_triangles(
            std::move(verts), std::move(faces), 30.0F, 0U, std::move(hmap), 4U);

        OriginalVehicleState jumper = canonical_a1_initial_state();
        jumper.pos_x = -1.0;
        jumper.pos_y = 0.0;
        jumper.pos_z = 0.0;
        jumper.ground_z = 0.0;
        jumper.yaw = 0.0;
        jumper.forward_x = 1.0;
        jumper.forward_y = 0.0;
        jumper.vel_x = 4.5; // high launch speed so car flies off the ramp lip at x=4
        jumper.speed = 4.5;

        // Pinned no-face semantics (0x40a217 jl 0x40a5c3..0x40a637): over the
        // face-less gap the contact update only stores the heightfield
        // ground_z (-2.0 here). The contact state keeps its on_ground value
        // across the whole gap - the ballistic apex (z > 0.8) happens while
        // the car is still marked on_ground - and the airborne transition
        // first becomes possible over the pad faces (x > 5).
        bool saw_gap_tick = false;
        bool gap_stayed_grounded = true;
        bool went_airborne = false;
        double peak_z = 0.0;
        bool saw_landing_state = false;
        bool recovered_ground_and_grip = false;
        for (int t = 0; t < 480; ++t) {
            assert(step_original_vehicle(jumper, {0.0F, 1.0F, 0U}, params, world));
            peak_z = std::max(peak_z, jumper.pos_z);
            if (jumper.pos_x > 4.0 && jumper.pos_x < 5.0) {
                saw_gap_tick = true;
                gap_stayed_grounded &=
                    jumper.contact_state == GroundContactState::on_ground &&
                    jumper.ground_z == -2.0;
            }
            if (jumper.pos_x > 5.0 &&
                jumper.contact_state == GroundContactState::airborne) {
                went_airborne = true;
                assert(jumper.airborne_flag == 1U);
                assert(jumper.pos_z > jumper.ground_z);
            }
            if (went_airborne && jumper.contact_state == GroundContactState::landing) {
                saw_landing_state = true;
            }
            if (saw_landing_state &&
                jumper.contact_state == GroundContactState::on_ground &&
                jumper.grip_state == 1U && jumper.pos_x > 5.0) {
                recovered_ground_and_grip = true;
                break;
            }
        }
        assert(saw_gap_tick && gap_stayed_grounded);
        assert(went_airborne && peak_z > 0.8);
        assert(saw_landing_state && recovered_ground_and_grip);
        assert(jumper.current_health > 0);
    }

    // Case 6: Repeated alternating crossings of the exact same (0, 2) overlap cell:
    // Start on lower layer (0, -1, z=0), cross under bridge (y=2, z=0), go onto ramp -> upper bridge
    // (0, 2, z=0.6, layer=1), descend back to lower layer and re-cross (0, 2, z=0, layer=0).
    {
        std::vector<mcr::formats::AsphaltDuellCoursePoint> verts;
        std::vector<CourseTriangleFace> faces;
        // Lower north-south road [x=-1.5..1.5, y=-2..8, z=0, layer=0]
        append_cw_quad(verts, faces, -1.5F, -2.0F, 0.0F, 1.5F, 8.0F, 0.0F, 0.0F, 0.0F, 0, 0U, 0);
        // Side loop ramp rising from lower spur [x=1.5..5.5, y=-2..0.5, z=0] -> up along Y -> bridge [x=-1.5..5.5, y=1..3, z=0.6, layer=1]
        append_cw_quad(verts, faces, 1.5F, -2.0F, 0.0F, 5.5F, 0.5F, 0.0F, 0.0F, 0.0F, 0, 0U, 2);
        // Ramp along +X descending to lower left and +Y up to upper bridge:
        // East bridge [x=-2..5.5, y=1..3, z=0.6, layer=1] (crosses x=[-1.5..1.5], y=[1..3] over layer 0!)
        append_cw_quad(verts, faces, -2.0F, 1.0F, 0.6F, 5.5F, 3.0F, 0.6F, 0.6F, 0.6F, 1, 0U, 4);
        // South-side ramp [x=-6..-2, y=1..3, z=0..0.6] going down from x=-2 (z=0.6) to x=-6 (z=0)
        append_cw_quad(verts, faces, -6.0F, 1.0F, 0.0F, -2.0F, 3.0F, 0.6F, 0.6F, 0.0F, 0, 0U, 6);
        // Return connector [x=-6..-1.5, y=-2..1, z=0, layer=0]
        append_cw_quad(verts, faces, -6.0F, -2.0F, 0.0F, -1.5F, 1.0F, 0.0F, 0.0F, 0.0F, 0, 0U, 8);
        // East ramp [x=5.5..9.5, y=1..3, z=0.6..0.0] for descending or climbing from lower east
        append_cw_quad(verts, faces, 5.5F, 1.0F, 0.6F, 9.5F, 3.0F, 0.0F, 0.0F, 0.6F, 0, 0U, 10);
        append_cw_quad(verts, faces, 1.5F, -2.0F, 0.0F, 9.5F, 1.0F, 0.0F, 0.0F, 0.0F, 0, 0U, 12);

        const auto world = CourseCollisionWorld::from_triangles(std::move(verts), std::move(faces));
        OriginalVehicleState loop_car = canonical_a1_initial_state();
        loop_car.pos_x = 0.0;
        loop_car.pos_y = -1.0;
        loop_car.pos_z = 0.0;
        loop_car.ground_z = 0.0;

        auto drive_straight_until = [&](double target_x, double target_y, double yaw,
                                        double expected_z, std::int32_t expected_layer, int max_ticks) {
            loop_car.yaw = yaw;
            loop_car.forward_x = std::cos(yaw);
            loop_car.forward_y = std::sin(yaw);
            loop_car.vel_x = loop_car.forward_x * 1.5;
            loop_car.vel_y = loop_car.forward_y * 1.5;
            loop_car.speed = 1.5;
            loop_car.grip_state = 1U;
            bool checked_overlap = false;
            for (int t = 0; t < max_ticks; ++t) {
                assert(step_original_vehicle(loop_car, {0.0F, 1.0F, 0U}, params, world));
                if (std::abs(loop_car.pos_x) < 1.0 && loop_car.pos_y > 1.2 && loop_car.pos_y < 2.8) {
                    checked_overlap = true;
                    assert(std::abs(loop_car.pos_z - expected_z) < 0.02);
                    assert(loop_car.current_layer == expected_layer);
                }
                if (std::hypot(loop_car.pos_x - target_x, loop_car.pos_y - target_y) < 0.4) {
                    return checked_overlap;
                }
            }
            return checked_overlap;
        };

        // Pass 1: underpass on lower road through (0, 2) -> z=0, layer=0.
        assert(drive_straight_until(0.0, 5.0, std::numbers::pi * 0.5, 0.0, 0, 300));
        // Reposition smoothly via west lower road -> up west ramp -> across bridge overlap (0, 2).
        loop_car.pos_x = -5.5;
        loop_car.pos_y = 2.0;
        loop_car.pos_z = 0.075;
        loop_car.ground_z = 0.075;
        assert(drive_straight_until(4.0, 2.0, 0.0, 0.6, 1, 500));
        // Pass 3: descend east ramp back to lower road and cross under bridge at (0, 2) again -> z=0, layer=0!
        loop_car.pos_x = 0.0;
        loop_car.pos_y = -1.0;
        loop_car.pos_z = 0.0;
        loop_car.ground_z = 0.0;
        assert(drive_straight_until(0.0, 5.0, std::numbers::pi * 0.5, 0.0, 0, 300));
    }
}

void test_offroad_themes_and_fatal_abyss() {
    const auto params = OriginalVehicleParameters::from_model_index(2U);

    // FUN_0044d070 theme surface tables & off-road slowdown (flags & 1 != 0 vs road flags == 0).
    std::vector<mcr::formats::AsphaltDuellCoursePoint> road_verts;
    std::vector<CourseTriangleFace> road_faces;
    append_cw_quad(road_verts, road_faces, -2.0F, -2.0F, 0.0F, 2.0F, 20.0F, 0.0F, 0.0F, 0.0F, 0, 0U, 0);
    const auto road_world = CourseCollisionWorld::from_triangles(road_verts, road_faces, 25.0F, 0U);

    std::vector<CourseTriangleFace> offroad_faces = road_faces;
    for (auto& f : offroad_faces) f.flags = 1U;
    const auto offroad_world = CourseCollisionWorld::from_triangles(road_verts, offroad_faces, 25.0F, 0U);
    const auto snow_world = CourseCollisionWorld::from_triangles(road_verts, offroad_faces, 25.0F, 1U);
    const auto water_theme_world = CourseCollisionWorld::from_triangles(road_verts, offroad_faces, 25.0F, 9U);

    assert(road_world.surface_params(0).throttle_factor == 1.0F);
    assert(offroad_world.surface_params(1).throttle_factor == 0.8F &&
           offroad_world.surface_params(1).traction_factor == 0.5F &&
           offroad_world.surface_params(1).drag_factor == 2.0F);
    assert(snow_world.surface_params(2).throttle_factor == 0.2F &&
           snow_world.surface_params(2).traction_factor == 0.1F &&
           snow_world.surface_params(2).drag_factor == 0.7F);
    assert(water_theme_world.surface_params(2).throttle_factor == 1.0F &&
           water_theme_world.surface_params(2).traction_factor == 0.5F &&
           water_theme_world.surface_params(2).drag_factor == 1.5F);

    auto road_car = canonical_a1_initial_state();
    road_car.pos_x = 0.0;
    road_car.pos_y = 0.0;
    auto offroad_car = road_car;
    for (int t = 0; t < 240; ++t) {
        assert(step_original_vehicle(road_car, {0.0F, 1.0F, 0U}, params, road_world));
        assert(step_original_vehicle(offroad_car, {0.0F, 1.0F, 0U}, params, offroad_world));
        if (t == 0) assert(offroad_car.surface_index == 1);
    }
    assert(road_car.surface_index == 0 && offroad_car.surface_index == 1);
    assert(offroad_car.speed_2d < road_car.speed_2d * 0.85F);

    // FUN_00408590 0x408883..0x40897c theme-9 off-road effect. The original
    // still switches +0x7c8 (surface index) to 1 on the flagged volcanic face;
    // the missing rule is this periodic velocity-derived kick/damage/hop.
    // u = int32((+0x738 + +0x740) * 65536) & 0xff; for u = 0 the timer is
    // (120 * 0x40) / 800 = 9 and one is consumed in the trigger tick, while
    // the steering kick is (0 - 0x80) / 2000 = -0.064.
    {
        auto volcanic_car = canonical_a1_initial_state();
        volcanic_car.pos_x = 0.0;
        volcanic_car.pos_y = 0.0;
        volcanic_car.max_health = volcanic_car.current_health = 80;
        // First step selects the flagged face; the effect runs on the next tick.
        assert(step_original_vehicle(volcanic_car, {0.0F, 0.0F, 0U}, params,
                                     water_theme_world));
        assert(volcanic_car.current_health == 80);
        // vel_x + vel_y = 1.25 -> low byte of int32(1.25 * 65536) is zero.
        volcanic_car.vel_x = 1.0;
        volcanic_car.vel_y = 0.25;
        volcanic_car.speed = std::hypot(1.0, 0.25);
        const double pre_z = volcanic_car.pos_z;
        assert(step_original_vehicle(volcanic_car, {0.0F, 0.0F, 0U}, params,
                                     water_theme_world));
        assert(volcanic_car.surface_index == 1);
        assert(volcanic_car.current_health == 78);
        assert(volcanic_car.oil_spin_timer == 8);
        assert(std::abs(volcanic_car.oil_spin_dir - (-0.064F)) < 1.0e-7F);
        assert(volcanic_car.vel_z > 0.0);
        assert(volcanic_car.pos_z > pre_z);
        assert(volcanic_car.ctrl_steer < 0.0F);
    }
    {
        // Same off-road face and motion on theme 0 must not apply the volcanic
        // damage/hop (the existing course-8/23 class-1 dust path stays silent).
        auto theme0_car = canonical_a1_initial_state();
        theme0_car.pos_x = 0.0;
        theme0_car.pos_y = 0.0;
        theme0_car.max_health = theme0_car.current_health = 80;
        assert(step_original_vehicle(theme0_car, {0.0F, 0.0F, 0U}, params,
                                     offroad_world));
        theme0_car.vel_x = 1.0;
        theme0_car.vel_y = 0.25;
        theme0_car.speed = std::hypot(1.0, 0.25);
        assert(step_original_vehicle(theme0_car, {0.0F, 0.0F, 0U}, params,
                                     offroad_world));
        assert(theme0_car.surface_index == 1);
        assert(theme0_car.current_health == 80);
        assert(theme0_car.oil_spin_timer == 0);
        assert(theme0_car.oil_spin_dir == 0.0F);
        assert(theme0_car.vel_z <= 0.0);
    }

    // Barrier collision damage (FUN_00409650 0x409c21..0x409d24): a full-throttle
    // head-on run into a barrier edge costs 1..10 health; free driving costs none.
    {
        std::vector<mcr::formats::AsphaltDuellCoursePoint> wall_verts{
            {0.0F, -4.0F, 0.0F}, {4.0F, 4.0F, 0.0F}, {0.0F, 4.0F, 0.0F}};
        CourseTriangleFace wall_face;
        wall_face.vertices = {0, 2, 1};  // clockwise
        wall_face.neighbors = {-1, 0, 0};  // edge (0,-4)->(0,4) at x = 0
        wall_face.layer = 0;
        const auto wall_world = CourseCollisionWorld::from_triangles(
            wall_verts, {wall_face}, 25.0F, 0U);
        auto wall_car = canonical_a1_initial_state();
        wall_car.pos_x = 3.0;
        wall_car.pos_y = 3.0;
        wall_car.yaw = std::numbers::pi;
        wall_car.forward_x = -1.0;
        wall_car.forward_y = 0.0;
        wall_car.max_health = wall_car.current_health = 80;
        // V11 driver 3 drew 19020 at 1044 and was eligible again at 1066.
        wall_car.collision_spark_rng = 1690163435U;
        bool hit = false;
        for (int t = 0; t < 2400 && !hit; ++t) {
            assert(step_original_vehicle(wall_car, {0.0F, 1.0F, 0U}, params, wall_world));
            hit = wall_car.barrier_collided_this_tick;
            if (!hit) {
                assert(!wall_car.collision_spark_this_tick);
                assert(wall_car.collision_spark_cooldown == -t - 1);
            }
            if (!hit && wall_car.current_health != 80) { std::cerr << "t=" << t << " hp=" << wall_car.current_health << " x=" << wall_car.pos_x << " y=" << wall_car.pos_y << "\n"; std::abort(); }
        }
        assert(hit);
        assert(wall_car.collision_spark_this_tick);
        assert(wall_car.barrier_sound_this_tick);
        assert(wall_car.collision_spark_rng == 3394011138U);
        assert(wall_car.collision_spark_cooldown == 21);
        assert(std::isfinite(wall_car.collision_spark_position[0]));
        assert(wall_car.current_health < 80 && wall_car.current_health >= 70);
        // Sound byte and damage share the strength s: damage = ftol(10s + .5),
        // byte = ftol((0.9s + 0.1) * 255).
        const int damage = 80 - wall_car.current_health;
        assert(wall_car.barrier_sound_level >=
               static_cast<int>(((damage - 0.5) * 0.09 + 0.1) * 255.0) - 1);
        assert(wall_car.barrier_sound_level <=
               static_cast<int>(((damage + 0.5) * 0.09 + 0.1) * 255.0) + 1);
        auto cooldown_car = wall_car;
        cooldown_car.pos_x = 0.05;
        cooldown_car.vel_x = -2.0;
        cooldown_car.vel_y = 0.0;
        cooldown_car.speed = 2.0;
        cooldown_car.collision_spark_cooldown = 10;
        cooldown_car.barrier_sound_cooldown = 10;
        assert(step_original_vehicle(cooldown_car, {0.0F, 0.0F, 0U}, params, wall_world));
        assert(cooldown_car.barrier_collided_this_tick);
        assert(cooldown_car.vel_x == static_cast<float>(cooldown_car.vel_x));
        assert(cooldown_car.vel_y == static_cast<float>(cooldown_car.vel_y));
        assert(!cooldown_car.collision_spark_this_tick);
        assert(!cooldown_car.barrier_sound_this_tick);

        // The original's signed speed comparison at 0x409a90 rejects a
        // reverse impact even when its speed magnitude exceeds one.
        auto forward_impact = cooldown_car;
        forward_impact.car_active = false;
        forward_impact.pos_x = 0.05;
        forward_impact.pos_y = 0.0;
        forward_impact.vel_x = -2.0;
        forward_impact.vel_y = 0.0;
        forward_impact.speed = 2.0;
        forward_impact.speed_negative = false;
        forward_impact.collision_spark_cooldown = -1;
        for (auto& anchor : forward_impact.wheel_positions) anchor = {0.05, 0.0, 0.0};
        auto resting = forward_impact;
        // Force an exactly axis-aligned normal. The previous moving
        // contact can leave a small lateral component in the heading.
        resting.forward_x = 1.0;
        resting.yaw = resting.forward_y = 0.0;
        resting.speed = resting.vel_x = 0.0;
        assert(step_inactive_original_barriers(resting, params, wall_world));
        assert(resting.barrier_collided_this_tick);
        assert(resting.vel_x == 0.0 && !std::signbit(resting.vel_x));
        assert(resting.vel_y == 0.0 && std::signbit(resting.vel_y));

        auto reverse_impact = forward_impact;
        reverse_impact.speed_negative = true;
        const auto before_spark = reverse_impact.collision_spark_rng;
        assert(step_inactive_original_barriers(forward_impact, params, wall_world));
        assert(step_inactive_original_barriers(reverse_impact, params, wall_world));
        assert(forward_impact.barrier_collided_this_tick && reverse_impact.barrier_collided_this_tick);
        assert(forward_impact.collision_spark_this_tick);
        assert(forward_impact.collision_spark_rng != before_spark);
        assert(!reverse_impact.collision_spark_this_tick);
        assert(reverse_impact.collision_spark_rng == before_spark);
        assert(forward_impact.pos_x == reverse_impact.pos_x);
        assert(forward_impact.vel_x == reverse_impact.vel_x);
        assert(forward_impact.current_health == reverse_impact.current_health);

        // The coordinator still calls FUN_00409650 on inactive cars. This
        // synthetic wall fixture checks the isolated barrier pass without
        // claiming a match with the natural Keep trace's unidentified edge.
        auto inactive_car = wall_car;
        inactive_car.car_active = false;
        inactive_car.pos_x = 0.05;
        inactive_car.pos_y = 0.0;
        inactive_car.pos_z = inactive_car.ground_z = 0.0;
        inactive_car.vel_x = -2.0;
        inactive_car.vel_y = 0.0;
        inactive_car.speed = 2.0;
        inactive_car.current_health = -5;
        for (auto& anchor : inactive_car.wheel_positions) anchor = {0.05, 0.0, 0.0};
        const auto inactive_tick = inactive_car.tick;
        assert(step_inactive_original_barriers(inactive_car, params, wall_world));
        assert(inactive_car.barrier_collided_this_tick && inactive_car.pos_x != 0.05);
        assert(!inactive_car.car_active && inactive_car.tick == inactive_tick);
        assert(inactive_car.current_health <= -5);

        // Time Trial runs the same wall pass while the car waits for its
        // recovery (0x420344), and counts the tick.
        auto wreck = wall_car;
        wreck.car_active = false;
        wreck.pos_x = 0.05;
        wreck.pos_y = wreck.pos_z = wreck.ground_z = wreck.vel_y = 0.0;
        wreck.vel_x = -2.0;
        wreck.speed = 2.0;
        wreck.current_health = -5;
        for (auto& anchor : wreck.wheel_positions) anchor = {0.05, 0.0, 0.0};
        assert(step_time_trial_vehicle(false, wreck, {1.0F, 1.0F}, params, wall_world, nullptr, nullptr));
        assert(!wreck.car_active && wreck.tick == inactive_tick + 1);
        assert(wreck.pos_x == inactive_car.pos_x && wreck.vel_x == inactive_car.vel_x);
        assert(wreck.current_health == inactive_car.current_health && wreck.vel_x > -2.0);

        // Two coincident boundary edges with opposite winding cancel
        // exactly. Exercise the course-38 failure without any course data.
        auto opposite = wall_face;
        opposite.vertices = {2, 0, 1};
        opposite.face_id = 1;
        wall_face.flags = opposite.flags = 2U;
        const auto seam = CourseCollisionWorld::from_triangles(
            wall_verts, {wall_face, opposite}, 25.0F, 0U);
        auto lunar = params;
        lunar.nominal_speed = 3.6172516345977783F;
        auto car = canonical_a1_initial_state();
        car.pos_x = car.pos_y = 0.0;
        car.pos_z = 0.14568639286949292;
        car.forward_x = -1.0;
        car.forward_y = 0.0;
        car.yaw = std::numbers::pi;
        car.contact_state = GroundContactState::airborne;
        car.vel_z = -1.4205552576618401;
        car.vel_x = -0.11402521709740997;
        car.vel_y = 3.147836883958437;
        car.fun_self_index = 6;
        car.current_health = 127;
        car.max_health = 140;
        car.speed = 3.4555990590356869;
        car.collision_spark_cooldown = -1;
        const auto start = car;
        FunVehicleLifecycle life(start, seam);
        step_original_vehicle_contact(car, lunar, seam);
        assert(car.barrier_collided_this_tick && car.barrier_sound_this_tick);
        assert(car.collision_spark_this_tick && car.collision_spark_rng != start.collision_spark_rng);
        assert(car.barrier_pose == BarrierPose::undefined_xy);
        assert(car.current_health == 119 && car.fun_last_damage_source == 6);
        assert(car.vel_x == 0.0 && car.vel_y == 0.0 && car.pos_x == 0.0 && car.pos_y == 0.0);
        life.post_step(car);
        assert(car.car_active && life.pre_step(car));
        assert(step_original_vehicle(car, {}, lunar, seam));
        assert(car.barrier_pose == BarrierPose::undefined_ground);
        assert(car.current_health == -1 && car.fun_last_damage_source == 6);
        assert(car.pos_z < start.pos_z && car.yaw == start.yaw && std::isfinite(car.ground_z));
        life.post_step(car);
        assert(!car.car_active && car.respawn_timer == 120);
        for (int i = 1; i < 120; ++i) assert(!life.pre_step(car));
        car.throttle_dir = 1U;
        car.ctrl_steer = -1.0F;
        assert(life.pre_step(car) && car.barrier_pose == BarrierPose::valid);
        assert(car.throttle_dir == 0U && car.ctrl_steer == -1.0F);
        assert(car.current_health == 140);

        // An already inactive car takes one hit and keeps its countdown.
        car = start;
        car.current_health = -1;
        car.vel_x = 0.10453173518180847;
        car.vel_y = 2.6693642139434814;
        life.post_step(car);
        for (int i = 0; i < 2; ++i) {
            assert(!life.pre_step(car));
            assert(step_inactive_original_barriers(car, lunar, seam));
            assert(car.barrier_collided_this_tick == (i == 0));
            assert(car.barrier_pose == BarrierPose::undefined_xy);
            assert(car.current_health == -7 && car.respawn_timer == 119 - i);
        }
    }

    // Course hazard records (FUN_0040fcd0 kinds 10 and 12; verified against original
    // captures on courses 23 and 24): a type-2 record costs 20 health and arms a
    // 24-tick cooldown, a type-0 record sets the 180-tick recovery counter.
    {
        auto world_with = [&](std::uint16_t type) {
            auto w = road_world;
            w.add_hazard({type, 0.0F, 0.5F, 0.0F});
            return w;
        };
        const auto damage_world = world_with(2U);
        auto car = canonical_a1_initial_state();
        car.pos_x = 0.0;
        car.pos_y = -0.5;
        car.max_health = car.current_health = 80;
        int lost = 0;
        for (int t = 0; t < 200; ++t) {
            const int before = car.current_health;
            assert(step_original_vehicle(car, {0.0F, 1.0F, 0U}, params, damage_world));
            if (car.current_health < before) {
                assert(car.fun_self_source_this_tick);
                lost += before - car.current_health;
            } else {
                assert(!car.fun_self_source_this_tick);
            }
        }
        assert(lost >= 20 && lost % 20 == 0 && lost <= 40);

        auto protected_car = canonical_a1_initial_state();
        protected_car.pos_x = 0.0;
        protected_car.pos_y = -0.5;
        protected_car.max_health = 80;
        protected_car.current_health = 1;
        protected_car.fun_self_damage_penalty = true;
        std::uint8_t protection = 1U;
        for (int t = 0; t < 200 && protection; ++t) {
            assert(step_original_vehicle(protected_car, {0.0F, 1.0F, 0U}, params,
                                         damage_world, nullptr, nullptr, false, &protection));
        }
        assert(protection == 0U && protected_car.current_health == 1 &&
               protected_car.fun_self_damage_penalty && protected_car.hazard_cooldown > 0 &&
               !protected_car.fun_self_source_this_tick &&
               protected_car.fun_shield_block_position.has_value());
        assert(step_original_vehicle(protected_car, {0.0F, 0.0F, 0U}, params,
                                     damage_world, nullptr, nullptr, false, &protection));
        assert(!protected_car.fun_shield_block_position.has_value());

        auto lethal_car = canonical_a1_initial_state();
        lethal_car.pos_x = 0.0;
        lethal_car.pos_y = -0.5;
        lethal_car.current_health = 1;
        FunVehicleLifecycle lifecycle(lethal_car, damage_world);
        FunCombatAttribution attribution(1U);
        FunModeSession match({FunMode::deathmatch, FunLimitKind::score, 10, 1U});
        for (int t = 0; t < 360; ++t) match.tick();
        for (int t = 0; t < 200 && lethal_car.car_active; ++t) {
            assert(step_original_vehicle(lethal_car, {0.0F, 1.0F, 0U}, params, damage_world));
            if (lethal_car.fun_self_source_this_tick) attribution.observe_self_source(0U);
            lifecycle.post_step(lethal_car);
            if (!lethal_car.car_active)
                attribution.destroyed(0U, match, attribution.self_source_eligible(0U, lethal_car.finish_lock));
        }
        assert(!lethal_car.car_active && lethal_car.current_health == -19 &&
               lethal_car.fun_self_damage_penalty && attribution.source(0U) == 0U &&
               match.combat_result(0U, 0U) == 1);

        const auto oil_world = world_with(0U);
        auto oil_car = canonical_a1_initial_state();
        oil_car.pos_x = 0.0;
        oil_car.pos_y = -0.5;
        bool recovering = false;
        for (int t = 0; t < 200 && !recovering; ++t) {
            assert(step_original_vehicle(oil_car, {0.0F, 1.0F, 0U}, params, oil_world));
            recovering = oil_car.recovery_timer > 0;
        }
        assert(recovering);
        assert(oil_car.hazard_sound_count == 1U && oil_car.hazard_sounds_this_tick[0] == mcr::audio::SoundId::oil);
        assert(step_original_vehicle(oil_car, {0.0F, 1.0F, 0U}, params, oil_world));
        assert(oil_car.hazard_sound_count == 0U);
        assert(oil_car.recovery_timer > 0 && oil_car.recovery_timer <= 180);
    }

    // FUN_0040e480 retains a divisor of 120 even on a 40-tick lunar pad.
    for (const auto theme : {0U, 5U}) {
        for (const auto type : {std::uint16_t{3}, std::uint16_t{4}}) {
            auto world = CourseCollisionWorld::from_triangles(road_verts, road_faces, 25.0F, theme);
            world.add_hazard({type, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F});
            auto car = canonical_a1_initial_state();
            car.pos_x = car.pos_y = 0.0;
            auto model = OriginalVehicleParameters::from_model_index(2U, 0, 0, 0, theme);
            model.k_drag = 0.125;
            assert(step_original_vehicle(car, {}, model, world));
            const float strength = type == 3U ? 23.4375F : -15.625F;
            assert(car.push_ticks == (theme == 5U ? 40 : 120));
            assert(car.push_vec[0] == strength * (theme == 5U ? 2.0F : 1.0F) / 120.0F);
        }
    }

    // Type-3 record (green booster, FUN_00408470 / FUN_0040e480): passing over it arms
    // a decaying push along the record direction; the same run without the record is
    // slower (verified against the course 20 capture).
    {
        auto boost_world = road_world;
        boost_world.add_hazard({3U, 0.0F, 0.5F, 0.0F, 0.0F, 1.0F, 0.0F});
        auto boosted = canonical_a1_initial_state();
        auto plain = boosted;
        boosted.pos_x = plain.pos_x = 0.0;
        boosted.pos_y = plain.pos_y = -0.5;
        double best_gain = 0.0;
        for (int t = 0; t < 200; ++t) {
            assert(step_original_vehicle(boosted, {0.0F, 1.0F, 0U}, params, boost_world));
            assert(step_original_vehicle(plain, {0.0F, 1.0F, 0U}, params, road_world));
            best_gain = std::max(best_gain, static_cast<double>(boosted.speed_2d) - static_cast<double>(plain.speed_2d));
        }
        assert(best_gain > 0.5);
    }

    // Neutral-steering yaw snap (0x4089d5): a yaw that sits on an exact 1/65536 quantum
    // (stored with the original 6.283185308 constant) advances by exactly max_steps = 50
    // quanta toward the quadrant; exact 2*pi constants dropped one quantum (one-lap capture,
    // tick 245).
    {
        auto snap = canonical_a1_initial_state();
        snap.vel_y = 2.0;
        snap.speed = 2.0;
        snap.yaw = (24004.0 / 65536.0) * 6.283185308;
        assert(step_original_vehicle(snap, {0.0F, 0.0F, 0U}, params, road_world));
        const double steps = snap.yaw / 6.283185308 * 65536.0;
        assert(std::abs(steps - 24054.0) < 0.01);
    }

    // Finish lock (+0xad3): zero input plus the extra `top_speed * 0.5 / 120` loss per tick
    // slows a coasting car faster than the same car without the lock (verified against the
    // one-lap original capture).
    {
        auto locked = canonical_a1_initial_state();
        locked.pos_x = 0.0;
        locked.pos_y = -0.5;
        locked.vel_y = 2.0;
        locked.speed = 2.0;
        auto free_car = locked;
        locked.finish_lock = true;
        for (int t = 0; t < 120; ++t) {
            assert(step_original_vehicle(locked, {0.0F, 0.0F, 0U}, params, road_world));
            assert(step_original_vehicle(free_car, {0.0F, 0.0F, 0U}, params, road_world));
        }
        assert(locked.speed_2d < free_car.speed_2d - 0.3F);
    }

    // A static course object evicted from the shared pool (MCR-13-REAR-POOL-LIMITS.md, section 21)
    // no longer contacts cars; the same type-0 record with pool_active set does.
    {
        auto evicted_world = road_world;
        evicted_world.add_hazard({0U, 0.0F, 0.5F, 0.0F});
        evicted_world.set_hazard_pool_active(evicted_world.hazards().size() - 1U, false);
        auto car = canonical_a1_initial_state();
        car.pos_x = 0.0;
        car.pos_y = -0.5;
        for (int t = 0; t < 200; ++t) {
            assert(step_original_vehicle(car, {0.0F, 1.0F, 0U}, params, evicted_world));
            assert(car.recovery_timer == 0);
        }

        auto active_world = road_world;
        active_world.add_hazard({0U, 0.0F, 0.5F, 0.0F});
        auto active_car = canonical_a1_initial_state();
        active_car.pos_x = 0.0;
        active_car.pos_y = -0.5;
        bool armed = false;
        for (int t = 0; t < 200 && !armed; ++t) {
            assert(step_original_vehicle(active_car, {0.0F, 1.0F, 0U}, params, active_world));
            armed = active_car.recovery_timer > 0;
        }
        assert(armed);
    }

    // Type-1 record (kind 11, glue): the next tick's drag gains 2 * v^5 without the
    // 1/120 scaling, so a car at speed loses most of it in a tick (UNVERIFIED against
    // an original capture; decoded statically from 0x408c8e..0x408cd9).
    {
        auto glue_world = road_world;
        glue_world.add_hazard({1U, 0.0F, 0.5F, 0.0F});
        auto car = canonical_a1_initial_state();
        car.pos_x = 0.0;
        car.pos_y = -0.5;
        double before = 0.0;
        bool dropped = false;
        for (int t = 0; t < 200 && !dropped; ++t) {
            before = car.speed_2d;
            assert(step_original_vehicle(car, {0.0F, 1.0F, 0U}, params, glue_world));
            if (car.glue_active) {
                assert(car.hazard_sound_count == 1U && car.hazard_sounds_this_tick[0] == mcr::audio::SoundId::glue);
                assert(step_original_vehicle(car, {0.0F, 1.0F, 0U}, params, glue_world));
                assert(car.hazard_sound_count == 0U);
                dropped = car.speed_2d < before * 0.5F;
            }
        }
        assert(dropped);
    }

    // Type-5 record (kind 13, FUN_0040efd0): the spin state forces steering to
    // the direction chosen on the first overlapping tick (UNVERIFIED against an
    // original capture; decoded statically).
    {
        auto spin_world = road_world;
        spin_world.add_hazard({5U, 0.0F, 0.5F, 0.0F});
        auto car = canonical_a1_initial_state();
        car.pos_x = 0.0;
        car.pos_y = -0.5;
        bool spun = false;
        for (int t = 0; t < 200 && !spun; ++t) {
            assert(step_original_vehicle(car, {-1.0F, 1.0F, 0U}, params, spin_world));
            spun = car.spin_active;
        }
        assert(spun && car.oil_spin_dir == -1.0F);
        assert(car.hazard_sound_count == 1U && car.hazard_sounds_this_tick[0] == mcr::audio::SoundId::oil);
        assert(step_original_vehicle(car, {-1.0F, 1.0F, 0U}, params, spin_world));
        assert(car.ctrl_steer == -1.0F);
    }

    // 0x408825..0x40885a. Adjacent double speeds collapse to the same
    // float but take different branches. C21 tick 1014 fixes the quotient.
    {
        const auto spin_throttle = [&](double speed) {
            auto car = canonical_a1_initial_state();
            car.vel_x = 0.0;
            car.vel_y = speed;
            car.vel_z = 0.0;
            car.spin_active = true;
            assert(step_original_vehicle_motion(car, {0.0F, 1.0F, 0U}, params, road_world));
            return car.ctrl_throttle;
        };
        assert(spin_throttle(0.05) == 20.0F);
        assert(spin_throttle(std::nextafter(0.05, 1.0)) == 2.0F);
        assert(std::bit_cast<std::uint32_t>(spin_throttle(0.7649144787327107)) == 0x3e05df06U);
    }

    // Fatal abyss (0x40a5c3..0x40a637): driving off course triangles where pos_z < heightfield
    // triggers current_health = -1, whereas jumping above heightfield does not.
    std::vector<mcr::formats::AsphaltDuellCoursePoint> ledge_verts;
    std::vector<CourseTriangleFace> ledge_faces;
    append_cw_quad(ledge_verts, ledge_faces, -2.0F, -2.0F, 0.0F, 2.0F, 1.0F, 0.0F, 0.0F, 0.0F, 0, 0U, 0);
    std::vector<float> flat_height(16U, 0.0F);
    const auto ledge_world = CourseCollisionWorld::from_triangles(
        std::move(ledge_verts), std::move(ledge_faces), 20.0F, 0U, std::move(flat_height), 4U);

    auto fall_car = canonical_a1_initial_state();
    fall_car.pos_x = 0.0;
    fall_car.pos_y = 0.8;
    fall_car.pos_z = 0.0;
    fall_car.vel_y = 2.0;
    fall_car.speed = 2.0;
    bool destroyed_in_abyss = false;
    int last_support = -1;
    for (int t = 0; t < 60; ++t) {
        assert(step_original_vehicle(fall_car, {0.0F, 1.0F, 0U}, params, ledge_world));
        if (fall_car.face_id >= 0) last_support = fall_car.face_id;
        if (fall_car.current_health == -1) {
            destroyed_in_abyss = true;
            break;
        }
    }
    assert(last_support >= 0 && fall_car.published_face_id() == last_support);
    assert(destroyed_in_abyss && fall_car.face_id == -1 &&
           fall_car.fun_self_source_this_tick && !fall_car.fun_self_damage_penalty);
}

void test_drift_lean_and_offroad_dust() {
    // 1. FUN_0040b9c0 visual drift roll: lat_accel / -300, clamped [-0.3, 0.3],
    // zeroed during spinout.
    OriginalVehicleState lean_state;
    lean_state.lat_accel = 30.0F;
    assert(std::abs(original_vehicle_visual_drift_roll(lean_state) - (-0.1F)) < 1e-6F);
    lean_state.lat_accel = -60.0F;
    assert(std::abs(original_vehicle_visual_drift_roll(lean_state) - 0.2F) < 1e-6F);
    lean_state.lat_accel = 200.0F;
    assert(std::abs(original_vehicle_visual_drift_roll(lean_state) - (-0.3F)) < 1e-6F);
    lean_state.lat_accel = -200.0F;
    assert(std::abs(original_vehicle_visual_drift_roll(lean_state) - 0.3F) < 1e-6F);
    lean_state.spin_active = true;
    assert(original_vehicle_visual_drift_roll(lean_state) == 0.0F);

    // 2. FUN_00408590 Branch B keeps signed lat_accel (+0xb88) across opposite turns.
    const auto params = OriginalVehicleParameters::from_model_index(2U);
    const auto flat_world = make_ground_world(32.0F);
    const auto drive_turn = [&](float steer) {
        auto s = canonical_a1_initial_state();
        for (int i = 0; i < 360; ++i) {
            assert(step_original_vehicle(s, {0.0F, 1.0F, 0U}, params, flat_world,
                                         nullptr, nullptr, true));
        }
        float slide_lat_accel = 0.0F;
        bool saw_slide = false;
        for (int i = 0; i < 60; ++i) {
            assert(step_original_vehicle(s, {steer, 1.0F, 0U}, params, flat_world,
                                         nullptr, nullptr, true));
            if (s.grip_state == 0U && s.slip_ratio > 10.0F) {
                saw_slide = true;
                slide_lat_accel = s.lat_accel;
                assert(std::abs(std::abs(s.lat_accel) - s.slip_ratio / 4.0F) < 1e-4F);
                break;
            }
        }
        assert(saw_slide);
        return slide_lat_accel;
    };
    const float left_lat = drive_turn(-1.0F);
    const float right_lat = drive_turn(1.0F);
    assert(left_lat != 0.0F && right_lat != 0.0F &&
           (left_lat > 0.0F) != (right_lat > 0.0F));

    // 3. FUN_0040b460 off-road dust theme mapping, 72-tick suppression & skid gate.
    assert(original_offroad_dust_kind_for_theme(0U) == 2U);
    assert(original_offroad_dust_kind_for_theme(1U) == 4U);
    assert(original_offroad_dust_kind_for_theme(8U) == 2U);
    assert(original_offroad_dust_kind_for_theme(9U) == 5U);
    assert(original_smoke_initial_lifetime(1U, 0) == 12);
    assert(original_smoke_initial_lifetime(2U, 0) == 16);

    const auto make_offroad_world = [](std::uint32_t theme, std::uint8_t flags) {
        std::vector<mcr::formats::AsphaltDuellCoursePoint> verts{
            {-32.0F, -32.0F, 0.0F},
            {32.0F, -32.0F, 0.0F},
            {32.0F, 32.0F, 0.0F},
            {-32.0F, 32.0F, 0.0F},
        };
        std::vector<CourseTriangleFace> faces{
            {{0, 3, 2}, {1, -1, -1}, 0, flags, 0, 0.0F, 0.0F},
            {{0, 2, 1}, {-1, -1, 0}, 0, flags, 1, 0.0F, 0.0F},
        };
        return CourseCollisionWorld::from_triangles(
            std::move(verts), std::move(faces), 32.0F, theme);
    };
    const auto theme1_offroad = make_offroad_world(1U, 1U);
    SkidMarkPool offroad_skids;
    OriginalSmokePool offroad_smoke;
    assert(offroad_smoke.cursor_gate() == 0U);
    {
        // Gate observed in the original (+0x62d4): (-g) mod 3 after
        // coordinator tick g; green-start replay tick 0 is g = 360.
        OriginalSmokePool gate;
        for (int g = 1; g <= 6; ++g) {
            gate.step_lifetimes(1);
            assert(gate.cursor_gate() == static_cast<std::uint32_t>((600 - g) % 3));
        }
        OriginalSmokePool replay;
        replay.step_lifetimes(kOriginalSmokeStepsBeforeGreen);
        replay.step_lifetimes(1);
        assert(replay.cursor_gate() == 0U);
    }
    {
        // r141: projectile emit occurs before the shared aging pass; at
        // captured gate 0 the six-step history retains sequences 6, 3, 0.
        OriginalSmokePool pool;
        const auto emitter = pool.allocate_dynamic();
        assert(emitter && *emitter == 4U);
        OriginalSmokePuff puff{};
        puff.lifetime = 12; puff.kind = 3;
        pool.emit_projectile(*emitter, puff);
        for (int i = 0; i < 6; ++i) {
            pool.step_lifetimes();
            pool.emit_projectile(*emitter, puff);
        }
        const auto trail = pool.wheel_trail_puffs(*emitter);
        assert(trail.size() == 3U);
        assert(trail[0].sequence == 6 && trail[0].lifetime == 11);
        assert(trail[1].sequence == 3 && trail[1].lifetime == 8);
        assert(trail[2].sequence == 0 && trail[2].lifetime == 5);
        pool.step_lifetimes(12);
        assert(pool.wheel_trail_puffs(*emitter).empty());
        assert(pool.allocate_dynamic() == emitter);
        OriginalSmokePool multiplayer_pool;
        multiplayer_pool.reserve_participant_emitters(2U);
        assert(multiplayer_pool.allocate_dynamic() == 8U);
        multiplayer_pool.clear();
        assert(multiplayer_pool.allocate_dynamic() == 8U);
    }
    {
        // FUN_00413220 retains the divisor across the emitter loop.
        OriginalSmokePool pool;
        OriginalSmokePuff puff{};
        puff.lifetime = 12;
        puff.x = 6.0; puff.y = -3.0; puff.z = 1.0;
        pool.emit(0U, puff);
        pool.emit(1U, puff);
        const auto positions = pool.scene_sort_positions();
        assert(positions[0] && positions[1] && !positions[2]);
        assert((*positions[0])[0] == 6.0F && (*positions[0])[1] == -3.0F);
        assert((*positions[1])[0] == 3.0F && (*positions[1])[1] == -1.5F);
    }
    auto offroad_car = canonical_a1_initial_state();
    // Force high slip while touching an off-road face (flag 1): should arm
    // 72 ticks, emit theme-1 kind-4 dust, and suppress skid marks completely.
    offroad_car.vel_x = 1.5;
    offroad_car.vel_y = 1.5;
    offroad_car.speed = std::hypot(1.5, 1.5);
    offroad_car.grip_state = 0U;
    assert(step_original_vehicle(offroad_car, {0.0F, 1.0F, 0U}, params,
                                 theme1_offroad, &offroad_skids,
                                 &offroad_smoke, true));
    assert(offroad_car.smoke_suppress_ticks == 71);
    assert(offroad_skids.segments().empty());
    const auto trail0 = offroad_smoke.wheel_trail_puffs(0U);
    assert(trail0.size() == 1U && trail0[0].kind == 4U &&
           trail0[0].sequence == 0U && trail0[0].lifetime == (71 * 100 / 72) * 24 / 100);
    // Run 18 more ticks on a road face (flag 0) while still sliding: multiple
    // dust ribbon slots accumulate newest-to-oldest and skid marks stay suppressed.
    const auto road_world = make_offroad_world(1U, 0U);
    for (int t = 0; t < 18; ++t) {
        offroad_car.grip_state = 0U;
        offroad_car.vel_x = 1.5;
        assert(step_original_vehicle(offroad_car, {-1.0F, 1.0F, 0U}, params,
                                     road_world, &offroad_skids,
                                     &offroad_smoke, true));
    }
    const auto trail_mid = offroad_smoke.wheel_trail_puffs(0U);
    assert(trail_mid.size() == 7U &&
           trail_mid.front().kind == 4U &&
           trail_mid.front().sequence > trail_mid.back().sequence);
    assert(offroad_skids.segments().empty());

    // Finish the remaining 53 cooldown ticks: on tick 72 (`smoke_suppress_ticks`
    // reaches 0 -> `life_pct == 0`), FUN_00413060 uses kind-4 default 70% = 16 ticks,
    // and skid marks remain suppressed throughout.
    for (int t = 0; t < 53; ++t) {
        offroad_car.grip_state = 0U;
        offroad_car.vel_x = 1.5;
        assert(step_original_vehicle(offroad_car, {-1.0F, 1.0F, 0U}, params,
                                     road_world, &offroad_skids,
                                     &offroad_smoke, true));
    }
    assert(offroad_car.smoke_suppress_ticks == 0);
    assert(offroad_skids.segments().empty());
    const auto trail_after = offroad_smoke.wheel_trail_puffs(0U);
    assert(!trail_after.empty() &&
           trail_after.front().kind == 4U &&
           trail_after.front().lifetime == 16);
}

} // namespace

int main() {
    {
        // +0xab8 is a signed countdown with 32-bit wrap, independent of
        // the positive-only hazard cooldown at +0x7a8.
        const auto flat = CourseCollisionWorld::flat_plane();
        OriginalVehicleState car;
        const auto params = OriginalVehicleParameters::from_model_index(2);
        for (int i = 1; i <= 362; ++i) {
            assert(step_original_vehicle(car, {}, params, flat));
            assert(car.barrier_sound_cooldown == -i);
            assert(car.hazard_cooldown == 0);
        }
        car.barrier_sound_cooldown = std::numeric_limits<std::int32_t>::min();
        assert(step_original_vehicle(car, {}, params, flat));
        assert(car.barrier_sound_cooldown == std::numeric_limits<std::int32_t>::max());
    }
    {
        // The active boost must participate in the real portable physics step,
        // not only the action/timer model used by the Fun session fixture.
        auto boosted = canonical_a1_initial_state();
        auto control = boosted;
        boosted.booster_timer = 1;
        boosted.booster_accel = 4.0F;
        const auto params = OriginalVehicleParameters::from_model_index(2U);
        const auto world = CourseCollisionWorld::flat_plane();
        assert(step_original_vehicle(boosted, {}, params, world));
        assert(step_original_vehicle(control, {}, params, world));
        assert(boosted.booster_timer == 0 && boosted.booster_accel == 4.0F);
        assert(std::hypot(boosted.vel_x - control.vel_x, boosted.vel_y - control.vel_y) > 0.001);
        assert(step_original_vehicle(boosted, {}, params, world));
        assert(boosted.booster_accel == 0.0F);
    }
    {
        auto car = canonical_a1_initial_state();
        car.finish_lock = true;
        car.booster_timer = 8;
        car.booster_accel = 0.35F;
        car.push_ticks = 8;
        car.tick = 6;
        const auto params = OriginalVehicleParameters::from_model_index(2U);
        assert(step_original_vehicle(car, {1.0F, 1.0F, 0U}, params, make_ground_world(8.0F)));
        assert(car.ctrl_steer_target == 1.0F && car.ctrl_throttle_target == 1.0F);
        assert(car.ctrl_steer == 0.0F && car.ctrl_throttle == 0.0F);
        assert(car.booster_timer == 0 && car.booster_accel == 0.0F && car.push_ticks == 7);
    }
    test_emp_control_and_expiry_in_vehicle_step();
    test_original_course_start_initializer();
    test_original_time_trial_start_assignment();
    test_original_model_contact_anchors();
    test_wheel_anchors_keep_the_pre_contact_pose();
    test_original_model_wheel_radius();
    test_triangle_height_rounding();
    test_flat_face_signed_azimuth();
    test_model_parameters_differ();
    test_recovery_latch_rounds_alpha_before_blending();
    test_drift_grip_loss_recovery_and_skid_marks();
    test_skid_pool_capacity_cap();
    test_landing_sine_spill();
    test_airborne_landing_on_flat_plane();
    test_neutral_steer_yaw_snap_course4_recurrence();
    test_steering_direction_forward_and_reverse_two_models();
    test_versus_turn_rounding();
    test_moon_turn_drag_rounds_the_product();
    test_lan_quarter_turn_heading();
    test_lan_steered_heading();
    test_lan_sliding_heading();
    test_step_pins_x87_precision();
    test_near_straight_arc_rounds_before_subtracting_center();
    test_tiny_steer_uses_exact_zero_test();
    test_steer_mirror_and_drive_key_mapping();
    test_multilayer_and_jump_acceptance_cases();
    test_offroad_themes_and_fatal_abyss();
    test_drift_lean_and_offroad_dust();
    std::cout << "original_physics_test passed\n";
    return 0;
}
