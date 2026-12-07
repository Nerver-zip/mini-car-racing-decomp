// Low-health latch (original +0xa14) and the Armor Up pickup (definition 9).
// Evidence: analysis/evidence/MCR-13-EQUIPMENT-CAPACITY.md, FUN_0040b460 0x40b4c8..0x40b802,
// pickup branch 0x410034..0x410081. Deterministic.

#include "mcr/simulation/fun_low_health_latch.hpp"

#include <cstdio>

namespace {

using mcr::simulation::FunLowHealthLatch;
using mcr::simulation::OriginalVehicleState;

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

void test_set_below_thirty_only() {
    FunLowHealthLatch latch;
    check(!latch.tick(30, true) && !latch.latched(), "health 30 does not latch (strictly below 30)");
    check(!latch.latched(), "latch stays clear at health 30");
    latch.tick(29, true);
    check(latch.latched(), "health 29 sets the latch");
    latch.tick(80, true);
    check(latch.latched(), "a latch stays set after health recovers until cleared");
}

void test_presentation_only_while_alive_and_latched() {
    FunLowHealthLatch latch;
    check(!latch.tick(10, true), "the presentation branch first runs one tick after the set");
    check(latch.tick(10, true), "a latched, alive car runs the presentation branch");
    check(!latch.tick(10, false), "a dead car never runs the presentation branch");
}

void test_dead_car_refresh_quirk() {
    // 0x40b7d7 clears the latch and then falls into the set test (0x40b7ef), so a
    // destroyed car (health < 0) is latched again in the same tick.
    FunLowHealthLatch latch;
    latch.tick(10, true);
    latch.tick(-20, false);
    check(latch.latched(), "a dead car with health below 30 is latched again");
    latch.tick(80, false);
    check(!latch.latched(), "a dead car with health >= 30 is unlatched");
}

void test_respawn_clear() {
    FunLowHealthLatch latch;
    latch.tick(-20, false);
    latch.clear();  // activation path FUN_0040ab00 (0x40ab56)
    check(!latch.latched(), "respawn clears the latch");
}

void test_armor_up_pickup_restores_and_clears() {
    FunLowHealthLatch latch;
    latch.tick(12, true);
    OriginalVehicleState car;
    car.max_health = 60;
    car.current_health = 12;
    mcr::simulation::fun_armor_up_pickup(car, latch);
    check(car.current_health == 60, "Armor Up sets health to the upgraded maximum");
    check(!latch.latched(), "Armor Up clears the low-health latch");

    // Armor Up does not compare with the current health: full health is restored
    // from any value, and the pickup still clears the latch.
    car.current_health = 59;
    latch.tick(59, true);
    mcr::simulation::fun_armor_up_pickup(car, latch);
    check(car.current_health == 60 && !latch.latched(), "Armor Up at near-full health restores fully");
}

} // namespace

int main() {
    test_set_below_thirty_only();
    test_presentation_only_while_alive_and_latched();
    test_dead_car_refresh_quirk();
    test_respawn_clear();
    test_armor_up_pickup_restores_and_clears();
    if (failures != 0) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::puts("fun-low-health-latch: all checks passed");
    return 0;
}
