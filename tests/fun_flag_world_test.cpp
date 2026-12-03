#include "mcr/simulation/fun_flag_world.hpp"

#include <array>
#include <iostream>

using namespace mcr::simulation;

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) { std::cerr << label << "\n"; ++failures; }
    };
    const FunObjectiveCandidate candidate{0, 0, 0, {0.0F, 0.0F, 0.0F}, 0};
    OriginalVehicleState car;
    OriginalVehicleParameters params;
    const std::array<FunFlagVehicle, 1> vehicles{{{&car, &params, 0.1F}}};
    FunFlagWorld world({candidate}, FunCaptureLine{{0.5F, -1.0F}, {0.5F, 1.0F}}, 1);
    FunModeSession capture({FunMode::capture_flag, FunLimitKind::score, 2, 1});
    world.update(capture, vehicles);
    check(capture.carrier() == 0 && !world.ground_flag() && capture.score(0) == 0,
          "contact picks up without capture score");
    car.pos_x = 1.0;
    world.update(capture, vehicles);
    check(!capture.carrier() && capture.score(0) == 1 && world.ground_flag(),
          "crossing target scores and places another flag");
    // Return around the end of the capture line. Going directly from x=1
    // to x=0 crosses it in the pickup tick and legitimately captures again.
    car.pos_y = 2.0;
    world.update(capture, vehicles);
    car.pos_x = 0.0;
    world.update(capture, vehicles);
    car.pos_y = 0.0;
    world.update(capture, vehicles);
    check(capture.carrier() == 0, "second flag can be picked up");
    car.car_active = false;
    world.update(capture, vehicles);
    check(!capture.carrier() && world.ground_flag() && capture.score(0) == 1,
          "carrier destruction replaces flag without score");
    world.update(capture, vehicles);
    check(!capture.carrier(), "inactive vehicle cannot pick up");
    world.reset();
    capture.reset();
    car.car_active = true;
    car.pos_x = 0.0;
    world.update(capture, vehicles);
    check(capture.carrier() == 0 && capture.score(0) == 0, "world and session reset");

    FunFlagWorld same_tick_world({candidate}, FunCaptureLine{{0.5F, -1.0F}, {0.5F, 1.0F}}, 1);
    FunModeSession same_tick({FunMode::capture_flag, FunLimitKind::score, 2, 1});
    car.pos_x = 1.0;
    same_tick_world.update(same_tick, vehicles);
    car.pos_x = 0.0;
    same_tick_world.update(same_tick, vehicles);
    check(same_tick.score(0) == 1 && !same_tick.carrier(),
          "pickup followed by segment crossing is processed in same update");

    FunFlagWorld rebased_world({candidate}, FunCaptureLine{{0.5F, -1.0F}, {0.5F, 1.0F}}, 1);
    FunModeSession rebased({FunMode::capture_flag, FunLimitKind::score, 2, 1});
    car.pos_x = 1.0;
    rebased_world.update(rebased, vehicles);
    car.pos_x = 0.0;
    rebased_world.reset_probe_history();
    rebased_world.update(rebased, vehicles);
    check(rebased.carrier() == 0 && rebased.score(0) == 0,
          "probe reset after reposition prevents teleport from capturing");
    car.pos_x = 1.0;
    rebased_world.update(rebased, vehicles);
    check(!rebased.carrier() && rebased.score(0) == 1,
          "rebased probes still capture a later physical segment crossing");

    FunFlagWorld missing({}, std::nullopt, 1);
    FunModeSession keep({FunMode::keep_flag, FunLimitKind::score, 1, 1});
    missing.update(keep, vehicles);
    check(missing.placement_failed() && !keep.carrier() && keep.score(0) == 0,
          "empty candidates fail safely without fabricated objective");
    FunFlagWorld keep_world({candidate}, std::nullopt, 1);
    car.pos_x = car.pos_y = car.pos_z = 0.0;
    car.car_active = true;
    keep_world.update(keep, vehicles);
    check(keep.carrier() == 0 && keep.score(0) == 1, "keep pickup uses same contact");
    return failures == 0 ? 0 : 1;
}
