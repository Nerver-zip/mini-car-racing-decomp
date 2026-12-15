// Nitro exhaust flame emitter (FUN_0040b9c0 0x40be41..0x40c0f8). Synthetic
// inputs only; no original pixels or captured values. Evidence:
// analysis/evidence/MCR-13-NITRO-FLAME-EMITTER.md. Deterministic.

#include "mcr/simulation/fun_nitro_flame_emitter.hpp"

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <vector>

namespace {

using mcr::simulation::FunNitroFlameInputs;
using mcr::simulation::FunNitroFlameRecord;
using mcr::simulation::original_nitro_flame_records;

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

bool near(float a, float b, float tolerance) {
    return std::fabs(a - b) <= tolerance;
}

FunNitroFlameInputs identity_car() {
    FunNitroFlameInputs in;
    in.matrix = {{{1.0F, 0.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 1.0F, 0.0F}}};
    in.position = {10.0, 20.0, 30.0};
    in.nozzle_base = {1.0F, 2.0F, 3.0F};
    in.nozzle_lateral = {0.09F, -0.09F};  // synthetic lateral, not the model values
    in.booster_timer = 168;
    in.car_active = true;
    in.count = 10;
    in.layer = 7;
    return in;
}

// Returns a fixed 15-bit value and counts how many draws were made.
struct FixedRng {
    std::uint32_t value;
    std::size_t draws{};
    std::uint32_t operator()() {
        ++draws;
        return value;
    }
};

void test_gate_and_capacity() {
    FunNitroFlameInputs in = identity_car();
    FixedRng rng{16383U};

    in.booster_timer = 0;
    check(original_nitro_flame_records(in, rng).empty(), "booster timer 0 emits nothing");
    in.booster_timer = 168;
    in.car_active = false;
    check(original_nitro_flame_records(in, rng).empty(), "inactive car emits nothing");
    in.car_active = true;
    in.count = 0;
    check(original_nitro_flame_records(in, rng).empty(), "count 0 emits nothing");
    in.count = 11;
    check(original_nitro_flame_records(in, rng).empty(), "count above the 10-sample block is refused");
    check(rng.draws == 0U, "refused gates make no RNG draw");
}

void test_order_and_draws() {
    FunNitroFlameInputs in = identity_car();
    FixedRng rng{16383U};
    const auto records = original_nitro_flame_records(in, rng);
    check(records.size() == 20U, "count 10 emits two nozzles by ten records");
    check(rng.draws == 60U, "three cosmetic draws per sample, 60 per tick");
    for (std::size_t n = 0U; n < records.size(); ++n) {
        const auto expected_nozzle = static_cast<std::uint8_t>(n / 10U);
        const auto expected_sample = static_cast<std::uint8_t>(n % 10U);
        check(records[n].nozzle == expected_nozzle && records[n].sample == expected_sample,
              "records are ordered nozzle-major then sample");
        check(records[n].layer == 7U, "record layer is the car layer byte");
    }
}

void test_frame_selection_uses_float_u() {
    // u = float(j / 10) and the frame is trunc(10 * u). Two samples fall just
    // below their integer because float(0.7) and float(0.9) round down.
    const std::uint8_t expected[10] = {0U, 1U, 2U, 3U, 4U, 5U, 6U, 6U, 8U, 8U};
    FunNitroFlameInputs in = identity_car();
    FixedRng rng{16383U};
    const auto records = original_nitro_flame_records(in, rng);
    for (std::size_t n = 0U; n < records.size(); ++n) {
        check(records[n].frame == expected[n % 10U], "frame is trunc(float(count) * float(j / count))");
    }
}

void test_zero_noise_geometry() {
    // RNG value 16383 gives r = 0, so the noise term is zero. With the identity
    // rotation, sample i at u = 0 is B_i + T_i, where B is the base with
    // y += lateral / 4 and T is the position.
    FunNitroFlameInputs in = identity_car();
    FixedRng rng{16383U};
    const auto records = original_nitro_flame_records(in, rng);
    const FunNitroFlameRecord& first = records.front(); // nozzle 0, sample 0
    check(near(first.position[0], 11.0F, 0.0F), "x equals base x plus position x at u = 0");
    check(near(first.position[1], 2.0F + 0.09F / 4.0F + 20.0F, 1.0e-5F), "y includes lateral / 4");
    check(near(first.position[2], 33.0F, 0.0F), "z equals base z plus position z");

    // Sample 5 (u = 0.5, v = 0.5) mixes out1 (x 11.0) and out2 (A x 0.9 + 10 = 10.9).
    const FunNitroFlameRecord& half = records[5];
    check(near(half.position[0], 0.5F * 11.0F + 0.5F * 10.9F, 1.0e-5F), "u mixes out1 and out2");
}

void test_noise_bound_at_start() {
    // With r = -16383 at u = 0 the noise is about -1.25e-3. Its magnitude is
    // bounded by 0.2 * 16384 / 32767 * 0.1 / 8.
    FunNitroFlameInputs in = identity_car();
    FixedRng rng{0U};
    const auto records = original_nitro_flame_records(in, rng);
    check(near(records.front().position[0], 11.0F, 0.002F), "noise stays within the stated bound");
}

void test_shared_world_records() {
    using namespace mcr::simulation;
    check(original_nitro_flame_count(0) == 0 && original_nitro_flame_count(1) == 1 &&
              original_nitro_flame_count(9) == 9 && original_nitro_flame_count(10) == 10 &&
              original_nitro_flame_count(11) == 10 && original_nitro_flame_count(23) == 10 &&
              original_nitro_flame_count(0xffff) == -1,
          "bank frame count is signed and capped at ten");
    std::array<OriginalVehicleState, 4> cars{};
    for (std::size_t i = 0; i < cars.size(); ++i) {
        auto& car = cars[i];
        car.car_active = i != 1;
        car.booster_timer = i == 3 ? 0 : 45;
        car.current_layer = static_cast<int>(i + 2);
        car.surface_material = 9;
        car.pos_x = static_cast<double>(i) * 10;
        car.nitro_nozzle_base = identity_car().nozzle_base;
        car.nitro_nozzle_lateral = identity_car().nozzle_lateral;
    }
    // Car 0 turned during contact after publishing an identity matrix.
    // Car 2 starts at x = 20 before its first movement update.
    cars[0].movement_rotation = original_vehicle_rotation_matrix(cars[0]);
    cars[0].yaw = 1.5;
    cars[0].pos_x = 1.0;
    std::vector<FunNitroFlameRecord> scene;
    std::uint32_t state = 17U, expected = state;
    emit_nitro_flames(cars, 23, state, scene);
    for (int i = 0; i < 120; ++i) (void)next_fun_cosmetic_random(expected);
    check(state == expected, "two emitting cars consume one set of draws each");
    check(scene.size() == 40, "only active boosting rows emit");
    if (scene.size() == 40) {
        const auto offset = (*cars[0].nitro_nozzle_base)[0];
        check(std::abs(scene.front().position[0] - (1.0F + offset)) < 0.002F,
              "post-contact translation uses movement orientation");
        check(std::abs(scene[20].position[0] - (20.0F + offset)) < 0.002F,
              "pre-movement car uses its initial orientation");
    }
    for (std::size_t i = 0; i < scene.size(); ++i) {
        check(scene[i].layer == (i < 20 ? 2 : 4), "row order and current layer");
        check(scene[i].nozzle == i / 10 % 2 && scene[i].sample == i % 10,
              "sample order within each car");
    }
    emit_nitro_flames(cars, 2, state, scene);
    for (int i = 0; i < 24; ++i) (void)next_fun_cosmetic_random(expected);
    check(scene.size() == 8 && state == expected, "a short bank reduces samples and RNG draws");
    emit_nitro_flames(cars, 0, state, scene);
    check(scene.empty() && state == expected, "a missing bank clears the scene without draws");
    cars[0].booster_timer = 0;
    cars[2].nitro_nozzle_base.reset();
    emit_nitro_flames(cars, 23, state, scene);
    check(scene.empty() && state == expected, "no stale flames or draws in the next scene");
}

} // namespace

int main() {
    test_gate_and_capacity();
    test_order_and_draws();
    test_frame_selection_uses_float_u();
    test_zero_noise_geometry();
    test_noise_bound_at_start();
    test_shared_world_records();
    if (failures == 0) std::puts("fun-nitro-flame-emitter: all checks passed");
    return failures == 0 ? 0 : 1;
}
