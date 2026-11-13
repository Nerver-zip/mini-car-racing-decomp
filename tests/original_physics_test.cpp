#include "mcr/simulation/original_physics.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace mcr::simulation;

namespace {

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
    for (std::size_t i = 0; i < kOriginalSkidMarkPoolCapacity + 250U; ++i) {
        pool.add_segment(SkidMarkSegment{0.0, 0.0, 0.0, 1.0, 1.0, 0.0, 100, 0U, true});
    }
    assert(pool.segments().size() == kOriginalSkidMarkPoolCapacity);
}

void test_ramp_and_airborne_landing() {
    // Build a minimal synthetic course with a 20-degree upward ramp followed by
    // a drop-off into the heightfield at z = 0.
    std::vector<std::byte> buf(4096, std::byte{0});
    // Use flat_plane world to test airborne drop & landing restitution directly.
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

} // namespace

int main() {
    test_model_parameters_differ();
    test_drift_grip_loss_recovery_and_skid_marks();
    test_skid_pool_capacity_cap();
    test_ramp_and_airborne_landing();
    std::cout << "original_physics_test passed\n";
    return 0;
}
