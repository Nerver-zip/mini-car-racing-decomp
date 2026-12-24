// A car in the air turns nose down at a fixed rate for as long as it flies,
// and stands on its wheels again in the tick that touches the road.
//
// This is the original's rule (0x40a320..0x40a373, 0x40a63e..0x40a650 and the
// landing at 0x40a385..0x40a5c1), not a missing limit. A long flight, which low
// gravity makes easy, ends nose down or upside down without damage. With
// --trace, analysis/qa_harness/moon_jump.py attitude compares every tick with
// the original's instructions. See analysis/evidence/MOON-JUMP-PROGRESS.md.
#include "../lan/check.hpp"
#include "flat_ground.hpp"

#include <array>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <string_view>

namespace {
using namespace mcr::simulation;

constexpr std::uint32_t moon = 5;
constexpr double degrees = 180 / std::numbers::pi;

struct Flight {
    int ticks{};
    double steepest{}, past_vertical{}, upside_down{}; // the ticks that reach them
    OriginalVehicleState landed;
};

Flight fly(double forwards, double rise, const OriginalVehicleInput& input, std::uint32_t theme, bool trace) {
    const auto world = mcr::test::make_ground_world(16.0F, theme);
    const auto params = OriginalVehicleParameters::from_model_index(5, 0, 0, 0, theme);
    OriginalVehicleState car{};
    car.contact_state = GroundContactState::on_ground;
    car.current_health = car.max_health = 80;
    car.vel_x = car.speed = forwards;
    car.vel_z = rise;
    car.pitch = 0.3; // the ramp's
    Flight result;
    for (int tick = 1; tick <= 2000; ++tick) {
        REQUIRE(step_original_vehicle_motion(car, input, params, world));
        const double z = car.pos_z, vz = car.vel_z;
        step_original_vehicle_contact(car, params, world);
        if (trace)
            std::cout << "A " << theme << ' ' << (forwards < 0) << ' ' << tick << ' ' << int(car.contact_state) << ' '
                      << z << ' ' << vz << ' ' << car.pitch << ' ' << car.vel_z << '\n';
        if (car.contact_state != GroundContactState::airborne) {
            result.ticks = tick;
            result.landed = car;
            return result;
        }
        result.steepest = car.pitch * degrees;
        if (!result.past_vertical && std::abs(result.steepest) > 90) result.past_vertical = tick;
        if (!result.upside_down && std::abs(result.steepest) > 180) result.upside_down = tick;
    }
    REQUIRE(false);
    return result;
}

void run(bool trace) {
    // 27 degrees a second whatever the speed, the keys or the gravity.
    const auto forwards = fly(0.75, 3.6, {}, moon, trace);
    REQUIRE(forwards.ticks == 863);
    REQUIRE(std::abs(forwards.steepest - (0.3 * degrees - 0.225 * 862)) < 1e-3);
    REQUIRE(forwards.past_vertical == 477);
    const auto higher = fly(0.75, 4.1, {}, moon, trace);
    REQUIRE(higher.upside_down == 877);

    // The road sets the attitude. No damage, and the car keeps moving.
    for (const auto* flight : {&forwards, &higher}) {
        REQUIRE(flight->landed.pitch == 0 && flight->landed.roll == 0 && flight->landed.pos_z == 0);
        REQUIRE(flight->landed.current_health == 80 && flight->landed.car_active);
        REQUIRE(flight->landed.vel_x > 0 && !flight->landed.airborne_flag);
    }
    // Backwards the nose rises instead.
    const auto backwards = fly(-0.75, 3.6, {}, moon, trace);
    REQUIRE(backwards.ticks == forwards.ticks);
    REQUIRE(std::abs(backwards.steepest - (0.3 * degrees + 0.225 * 862)) < 1e-3);
    // The same launch under ordinary gravity is over before the car is vertical.
    const auto earth = fly(0.75, 3.6, {}, 0, trace);
    REQUIRE(earth.ticks == 287 && !earth.past_vertical);

    // No key turns the car over or back.
    for (const auto& input : {OriginalVehicleInput{1, 1}, OriginalVehicleInput{-1, -1}, OriginalVehicleInput{0.4F, 0}}) {
        const auto held = fly(0.75, 3.6, input, moon, false);
        REQUIRE(held.ticks == forwards.ticks && held.steepest == forwards.steepest);
    }
}
} // namespace

int main(int argc, char** argv) {
    const bool trace = argc == 2 && std::string_view(argv[1]) == "--trace";
    if (trace) std::cout << std::setprecision(17);
    run(trace);
}
