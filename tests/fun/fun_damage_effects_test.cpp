// Deterministic checks for the damage, Active-armor, EMP and recent-hit
// attribution rules. Expected values come from the x86 decode recorded in
// analysis/evidence/MCR-13-DAMAGE-HANDLING-EFFECTS.md (FUN_0040ef00,
// FUN_0040e5a0, FUN_00409650 source selection, FUN_00408470 window decrement),
// not from the implementation output.

#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/fun_emp_state.hpp"
#include "mcr/simulation/fun_vehicle_lifecycle.hpp"

#include <limits>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>

using namespace mcr::simulation;

namespace {

int failures = 0;

void check(bool ok, const char* label) {
    if (!ok) {
        std::cerr << "FAIL: " << label << "\n";
        ++failures;
    }
}

// FUN_0040ef00: the armor window is strictly 15 < amount < 1000.
void test_armor_window_boundaries() {
    const std::int32_t cases[] = {15, 16, 999, 1000};
    const bool blocked_expected[] = {false, true, true, false};
    for (std::size_t i = 0; i < 4; ++i) {
        OriginalVehicleState car{};
        car.current_health = 500;
        FunRefillState armor{};
        armor.special_remaining = 1U;
        const bool applied = apply_fun_projectile_damage(car, armor, cases[i]);
        const bool blocked = !applied;
        check(blocked == blocked_expected[i], "armor window boundary decision");
        if (blocked) {
            check(car.current_health == 500, "blocked hit leaves health unchanged");
            check(armor.special_remaining == 0U, "blocked hit consumes the one charge");
            check(car.fun_shield_block_position.has_value(),
                  "blocked hit records the shield position");
        } else {
            check(car.current_health == 500 - cases[i], "accepted hit subtracts the amount");
            check(armor.special_remaining == 1U, "accepted hit keeps the charge");
            check(!car.fun_shield_block_position.has_value(),
                  "accepted hit has no shield position");
        }
    }
}

// FUN_0040ef00 writes +0xa0c and +0xb0c on accepted hits only; a shield block
// writes neither, so the recent-hit window stays closed.
void test_window_written_only_on_accepted_hits() {
    OriginalVehicleState car{};
    car.current_health = 500;
    FunRefillState armor{};
    armor.special_remaining = 1U;
    check(!apply_fun_projectile_damage(car, armor, 20), "setup: 20 is blocked");
    check(car.fun_recent_damage_ticks == 0 && car.fun_last_damage_source == -1,
          "shield-blocked hit does not open the recent-hit window");

    record_fun_damage_penalty(car, 2, 0);
    check(car.fun_last_damage_source == 2 && car.fun_recent_damage_ticks == 40,
          "accepted hit records source 2 and a 40-tick window");
}

// Latch: `health < 0 && source == victim`, evaluated on the post-damage health.
void test_self_damage_latch() {
    OriginalVehicleState car{};
    car.fun_self_index = 0;
    car.current_health = -5;
    record_fun_damage_penalty(car, 2, 0);
    check(!car.fun_self_damage_penalty, "other-source lethal hit clears the latch");
    record_fun_damage_penalty(car, 0, 0);
    check(car.fun_self_damage_penalty, "self-source lethal hit sets the latch");
    car.current_health = 10;
    record_fun_damage_penalty(car, 0, 0);
    check(!car.fun_self_damage_penalty, "self hit that leaves health positive clears the latch");
}

// FUN_00409650 0x409cfb..0x409d05: the last hit source while the window is
// open, otherwise the car's own index. The window is 40 ticks (+0xb0c).
void test_barrier_source_window() {
    OriginalVehicleState car{};
    car.fun_self_index = 0;
    check(fun_barrier_damage_source(car) == 0, "no hit: barrier impact is self");

    record_fun_damage_source(car, 3);
    check(fun_barrier_damage_source(car) == 3, "recent hit: barrier impact uses the hit source");
    check(kFunRecentDamageTicks == 40, "recent-hit window is 40 ticks");

    CourseCollisionWorld world;
    FunVehicleLifecycle lifecycle(car, world);
    for (int tick = 0; tick < 39; ++tick) (void)lifecycle.pre_step(car);
    check(fun_barrier_damage_source(car) == 3, "window still open after 39 decrements");
    (void)lifecycle.pre_step(car);
    check(fun_barrier_damage_source(car) == 0, "window closed after 40 decrements");
    (void)lifecycle.pre_step(car);
    check(car.fun_recent_damage_ticks == -1, "counter continues below zero");
    car.fun_recent_damage_ticks = std::numeric_limits<std::int32_t>::min();
    (void)lifecycle.pre_step(car);
    check(car.fun_recent_damage_ticks == std::numeric_limits<std::int32_t>::max(),
          "the original 32-bit decrement wraps at INT_MIN");
}

// Barrier damage from another source sets no latch even when lethal.
void test_barrier_other_source_no_latch() {
    OriginalVehicleState car{};
    car.fun_self_index = 0;
    car.current_health = 4;
    record_fun_damage_source(car, 2);
    const auto source = fun_barrier_damage_source(car);
    car.current_health -= 10;
    record_fun_damage_penalty(car, source, car.fun_self_index);
    check(!car.fun_self_damage_penalty, "lethal barrier hit from another source: no latch");
}

// FUN_0040e5a0 (0x40e664..0x40e68e): the timer is assigned 360 on every
// activation (renewal) and the return value means "the mask was previously
// zero". FUN_00408590 0x409600..0x40963f: a live slot decrements while greater
// than 0 and clears on the first tick it is already 0.
void test_emp_renewal_and_expiry() {
    FunEmpState emp{};
    check(emp.activate(2U, 360), "first activation reports an empty mask");
    check(emp.mask == 4U && emp.remaining[2] == 360, "activation sets bit 2 and 360 ticks");

    for (int tick = 1; tick <= 360; ++tick) emp.tick();
    check(emp.mask == 4U && emp.remaining[2] == 0,
          "bit stays set for 360 decrements, timer reaches 0");
    emp.tick();
    check(emp.mask == 0U, "bit clears on the 361st tick");

    FunEmpState renewed{};
    (void)renewed.activate(1U, 360);
    for (int tick = 0; tick < 100; ++tick) renewed.tick();
    check(!renewed.activate(1U, 360), "re-activation while active reports a non-empty mask");
    check(renewed.remaining[1] == 360, "re-activation renews to 360, not additive");
    for (int tick = 0; tick < 360; ++tick) renewed.tick();
    check(renewed.mask == 2U, "renewed bit stays set for a full 360 decrements");
}

// FUN_00409650 0x409c21..0x409d24: the strength and amount are stored as float at
// each x87 store. Case found by a float-grid search on nominal speed (MCR-13
// round 12): the double chain gives strength 0.14999998 and amount 1, the float
// chain gives 0.15000001 and amount 2. Geometry: forward (0.6, 0.8), normal
// (-0.8, 0.6), velocity (0.36, -0.15).
void test_barrier_impact_float_stores() {
    const double fx = 0.6, fy = 0.8, nx = -0.8, ny = 0.6, vx = 0.36, vy = -0.15;
    const float nominal = 1.7640000581741333F;
    const auto impact = original_barrier_impact(fx, fy, nx, ny, vx, vy, nominal);
    check(impact.damage == 2, "barrier impact: float store gives amount 2");
    check(impact.strength == static_cast<float>(impact.strength), "barrier impact: strength is float");
    check(std::fabs(impact.strength - 0.15F) < 1.0e-6F, "barrier impact: strength near 0.15");

    // Reference with the previous double-only chain, for the same inputs.
    const double d = fx * nx + fy * ny;
    const double head = std::clamp(1.0 + d, 0.0, 0.5) + 0.5;
    const double speed = std::sqrt(vx * vx + vy * vy);
    const double ratio = std::clamp((vx * nx + vy * ny) / speed, -1.0, 0.0);
    const double raw = -(head * ratio) * speed;
    const double double_strength =
        std::clamp(raw / (static_cast<double>(nominal) / 2.0) * 1.4 - 0.45, 0.0, 1.0);
    check(static_cast<std::int32_t>(double_strength * 10.0 + 0.5) == 1,
          "barrier impact: the double-only chain gives amount 1 on the same inputs");

    // Clamps: head-on (forward against the normal) and a stopped car.
    const auto head_on = original_barrier_impact(0.0, 1.0, 0.0, -1.0, 0.0, -2.0, 1.7F);
    check(head_on.damage >= 0 && head_on.damage <= 10, "barrier impact: amount within 0..10");
    const auto parked = original_barrier_impact(1.0, 0.0, 0.0, 1.0, 0.0, 0.0, 1.7F);
    check(parked.damage == 0 && parked.strength == 0.0F, "barrier impact: zero speed gives 0");
}

}  // namespace

int main() {
    test_armor_window_boundaries();
    test_barrier_impact_float_stores();
    test_window_written_only_on_accepted_hits();
    test_self_damage_latch();
    test_barrier_source_window();
    test_barrier_other_source_no_latch();
    test_emp_renewal_and_expiry();
    if (failures != 0) {
        std::cerr << failures << " damage effect check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "fun damage effects tests passed\n";
    return EXIT_SUCCESS;
}
