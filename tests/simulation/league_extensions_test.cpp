// Additions of this port for the Experimental League: surfaces in spare face
// bits and seams. The original's faces and courses must not notice them.
#include "flat_ground.hpp"

#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <bit>
#include <cmath>
#include <iostream>

using namespace mcr::simulation;

namespace {

int failures = 0;
void check(bool ok, const char *what) {
    if (ok) return;
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
}

struct Drive {
    double top{}, slide{}, distance{};
    std::uint64_t bits{};
};
// Three seconds straight ahead, then a second and a half of hard steering.
Drive drive(std::uint8_t flags) {
    const auto world = mcr::test::make_ground_world(64.F, 0U, flags);
    const auto car = OriginalVehicleParameters::from_model_index(7U, 2U, 2U);
    OriginalVehicleState state;
    state.pos_x = -40, state.max_health = state.current_health = 1000;
    Drive result;
    for (int tick = 0; tick < 540; ++tick) {
        const float steering = tick < 360 ? 0.F : 1.F;
        check(step_original_vehicle(state, {steering, 1.F, 0U}, car, world), "the step works");
        const double speed = std::hypot(state.vel_x, state.vel_y);
        result.top = std::max(result.top, speed);
        const double sideways = std::abs(-std::sin(state.yaw) * state.vel_x + std::cos(state.yaw) * state.vel_y);
        if (tick >= 360) result.slide = std::max(result.slide, sideways);
    }
    result.distance = std::hypot(state.pos_x + 40, state.pos_y);
    result.bits = std::bit_cast<std::uint64_t>(state.pos_x) ^ std::rotl(std::bit_cast<std::uint64_t>(state.pos_y), 17);
    return result;
}

void surfaces() {
    for (const std::uint8_t flags : {0, 1, 2, 3}) check(extra_surface(flags) == ExtraSurface::none, "the original's flags name no surface");
    const OriginalSurfaceParameters own{.8F, .5F, 1.2F};
    const auto same = extra_surface_parameters(ExtraSurface::none, own);
    check(same.drag_factor == own.drag_factor, "no surface keeps the course's own values");
    const auto road = drive(0), ice = drive(1U << 2U), mud = drive(2U << 2U), grip = drive(3U << 2U), unknown = drive(9U << 2U);
    check(ice.slide > road.slide * 1.3, "ice slides more than road");
    check(grip.slide < road.slide, "grip slides less");
    check(mud.top < road.top * .8, "mud is slow");
    check(unknown.bits == road.bits, "an unknown surface is plain road");
}

void seam() {
    TimeTrialConfig config;
    config.segments.push_back({0.F, 1.F, 0.F, -1.F, 0, 2U, 0U});
    config.required_checkpoints = 0, config.laps = 2, config.probe_half_extent = .15F, config.max_health = 80;
    // Crossed towards positive y from x 4 to 6, at height 1.
    config.seams.push_back({4.F, 2.F, 6.F, 2.F, 1.F, {-3.F, 3.F, -1.F}});
    const auto cross = [&](double x, double y0, double y1, double z) {
        TimeTrialSession session(config);
        OriginalVehicleState car;
        car.current_health = car.max_health = 80, car.pos_x = x, car.pos_z = z, car.vel_x = 1, car.yaw = .5;
        for (const double y : {y0, y1}) {
            car.pos_y = y;
            (void)session.begin_tick();
            (void)session.pre_step(car);
            session.post_step(car);
        }
        check(car.vel_x == 1 && car.yaw == .5, "a seam changes the place only");
        return car;
    };
    const auto moved = cross(5, 1.99, 2.01, 1);
    check(std::abs(moved.pos_x - 2) < 1e-9 && std::abs(moved.pos_y - 5.01) < 1e-9 && std::abs(moved.pos_z) < 1e-9, "across the seam");
    check(cross(5, 2.01, 1.99, 1).pos_x == 5, "not in the other direction");
    check(cross(7, 1.99, 2.01, 1).pos_x == 7, "not beside it");
    check(cross(5, 1.99, 2.01, 3).pos_x == 5, "not on a road above it");
}

} // namespace

int main() {
    surfaces(), seam();
    return failures ? 1 : 0;
}
