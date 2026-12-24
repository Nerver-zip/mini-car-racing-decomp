// What a car must do to complete a lap, and what raises "Wrong Way".
//
// The rules are those of FUN_0040c9f0. Each situation here also runs on every
// real course against the original's own code (analysis/qa_harness/
// route_oracle.py --cases). See analysis/evidence/ROUTE-PROGRESS.md.
#include "../lan/check.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/time_trial_session.hpp"
#include "mcr/simulation/versus_results.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace {
using namespace mcr::simulation;

constexpr int lines = 12;
constexpr double radius = 8;

// A counterclockwise loop. Line 0 is the finish, lines 3, 6 and 9 are the
// required checkpoints 1, 2 and 3, and the others only measure the way left.
TimeTrialConfig loop(std::int32_t laps = 3) {
    TimeTrialConfig config;
    for (int i = 0; i < lines; ++i) {
        const double angle = i * std::numbers::pi / 6;
        const auto x = std::cos(angle), y = std::sin(angle);
        TimeTrialSegment line{float(7 * x), float(7 * y), float(9 * x), float(9 * y)};
        line.kind = i == 0 ? 2 : i % 3 == 0 ? 1 : 0;
        line.checkpoint_index = static_cast<std::int16_t>(i / 3);
        line.aux = static_cast<std::uint32_t>(1200 - 100 * i);
        config.segments.push_back(line);
    }
    config.required_checkpoints = 3;
    config.laps = laps;
    config.probe_half_extent = 0.15F;
    config.start_stage = 4; // the countdown has its own tests
    return config;
}

struct Driver {
    TimeTrialSession session;
    OriginalVehicleState car;

    explicit Driver(std::int32_t laps = 3) : session(loop(laps)) {
        car.current_health = car.max_health = 80;
        car.rear_probe_offset = -0.15F;
        at(0, false);
        tick();
    }
    [[nodiscard]] const TimeTrialDriverState& state() const { return session.driver(); }

    void tick() {
        (void)session.begin_tick();
        (void)session.pre_step(car);
        session.post_step(car);
    }
    // Beside a line, before or after it, facing along the course or against it.
    void at(int line, bool after, bool along = true) {
        const double angle = line * std::numbers::pi / 6;
        const double side = after ? 0.2 : -0.2;
        car.pos_x = radius * std::cos(angle) - side * std::sin(angle);
        car.pos_y = radius * std::sin(angle) + side * std::cos(angle);
        car.yaw = angle + (along ? 0.5 : -0.5) * std::numbers::pi;
        car.forward_x = std::cos(car.yaw);
        car.forward_y = std::sin(car.yaw);
        gear(1);
    }
    void gear(double speed) {
        car.vel_x = speed * car.forward_x;
        car.vel_y = speed * car.forward_y;
    }
    // Go to a line without testing what lies between, then drive across it.
    void cross(int line, bool along = true) {
        at(line, !along, along);
        car.car_active = false;
        tick();
        car.car_active = true;
        tick();
        at(line, along, along);
        tick();
    }
    void cross_all(std::initializer_list<int> order) {
        for (const int line : order) cross(line);
    }
    void whole_lap() { cross_all({0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}); }
};

void valid_laps() {
    Driver d;
    REQUIRE(d.state().laps_started == -1 && d.state().checkpoint_progress == 3);
    d.whole_lap();
    REQUIRE(d.state().laps_started == 0 && d.state().checkpoint_progress == 3);
    REQUIRE(d.state().route_remaining == 100);
    d.cross(0);
    REQUIRE(d.state().laps_started == 1 && d.state().checkpoint_progress == 0);
    REQUIRE(d.state().route_remaining == 1200 && d.state().wrong_way_ticks == 0);

    // The longest legal shortcut: no order or distance check on ordinary lines.
    d.cross_all({3, 6, 9, 0});
    REQUIRE(d.state().laps_started == 2);
    // Neither checkpoints nor the finish look at the direction of travel.
    for (const int line : {3, 6, 9, 0}) d.cross(line, false);
    REQUIRE(d.state().laps_started == 3 && d.session.finished());
}

void refused_laps() {
    Driver d;
    d.cross_all({0, 1, 2, 4, 5});
    REQUIRE(d.state().checkpoint_progress == 0);
    REQUIRE(d.state().route_remaining == 1000); // the way left stops at the missed checkpoint
    d.cross_all({6, 9, 11, 0});
    REQUIRE(d.state().laps_started == 0 && d.state().start_line_flag);
    REQUIRE(d.state().checkpoint_progress == 0 && d.state().route_remaining == 1000);
    REQUIRE(d.state().wrong_way_ticks == 0); // a refused lap is not "Wrong Way"
    // Nothing is lost: the missed checkpoint counts whenever it is reached.
    d.cross_all({3, 6, 9, 0});
    REQUIRE(d.state().laps_started == 1);

    // Out of order: the later one is ignored, not remembered.
    d.cross_all({6, 3});
    REQUIRE(d.state().checkpoint_progress == 1);
    d.cross_all({9, 0});
    REQUIRE(d.state().laps_started == 1);
}

void repeated_finish() {
    Driver d;
    d.whole_lap();
    for (int i = 0; i < 5; ++i) {
        d.cross(0);
        d.cross(0, false);
    }
    REQUIRE(d.state().laps_started == 1 && d.state().checkpoint_progress == 0);
    // Backwards to the last checkpoint and over the line again is no lap either.
    d.cross(9, false);
    d.cross(0);
    REQUIRE(d.state().laps_started == 1);
}

void jumps() {
    // Back: the same lines again change nothing, and nothing warns.
    Driver d;
    d.cross_all({0, 1, 2, 3, 4});
    REQUIRE(d.state().route_remaining == 800);
    d.cross_all({1, 2, 3});
    REQUIRE(d.state().checkpoint_progress == 1 && d.state().route_remaining == 800);
    REQUIRE(d.state().last_segment == 3 && d.state().wrong_way_ticks == 0);

    // Height and attitude do not matter while a flight passes over the lines.
    d.car.pos_z = 5;
    d.car.pitch = 0.7;
    d.car.airborne_flag = true;
    d.cross_all({6, 9});
    REQUIRE(d.state().checkpoint_progress == 3);

    // A flight that leaves the road takes no line it does not pass over.
    Driver across;
    across.cross(0);
    across.at(1, false);
    across.tick();
    across.at(5, true);
    across.tick();
    REQUIRE(across.state().checkpoint_progress == 0); // the chord passes inside line 3
}

void warning() {
    Driver d;
    d.cross_all({0, 1, 2});
    // A U-turn between two lines says nothing yet.
    d.at(2, true, false);
    for (int i = 0; i < 400; ++i) d.tick();
    REQUIRE(d.state().wrong_way_ticks == 0);
    d.at(2, false, false);
    for (int i = 1; i <= 240; ++i) {
        d.tick();
        REQUIRE(d.state().wrong_way_ticks == i && !d.state().wrong_way());
    }
    d.tick();
    REQUIRE(d.state().wrong_way());

    // Stopping or reverse gear hides it at once. The direction is still wrong.
    d.gear(-1);
    d.tick();
    REQUIRE(d.state().wrong_way_ticks == 0 && !d.state().crossing_flag);
    d.gear(0);
    d.tick();
    REQUIRE(d.state().wrong_way_ticks == 0);
    d.gear(1);
    for (int i = 0; i < 241; ++i) d.tick();
    REQUIRE(d.state().wrong_way());

    // Turning round keeps it until any line goes by forwards.
    d.at(2, false);
    d.tick();
    REQUIRE(d.state().wrong_way_ticks == 242);
    d.cross(7);
    REQUIRE(d.state().wrong_way_ticks == 0 && d.state().crossing_flag);
    REQUIRE(d.state().laps_started == 0 && d.state().checkpoint_progress == 0);

    // Forwards over the line in reverse gear, facing back, never warns.
    d.at(8, false, false);
    d.gear(-1);
    d.tick();
    d.at(8, true, false);
    d.gear(-1);
    d.tick();
    REQUIRE(d.state().crossing_flag && d.state().wrong_way_ticks == 0);
}

void recovery() {
    // After a shortcut the car returns to the line it crossed last.
    Driver d;
    d.cross_all({0, 1, 8});
    d.car.current_health = -1;
    d.tick();
    REQUIRE(!d.car.car_active);
    const auto progress = d.state();
    for (int i = 0; i < 119; ++i) d.tick();
    REQUIRE(!d.car.car_active);
    d.tick();
    REQUIRE(d.car.car_active);
    REQUIRE(d.state().laps_started == progress.laps_started);
    REQUIRE(d.state().checkpoint_progress == progress.checkpoint_progress);
    REQUIRE(d.state().route_remaining == progress.route_remaining);
    const double angle = 8 * std::numbers::pi / 6;
    REQUIRE(std::hypot(d.car.pos_x - 8 * std::cos(angle), d.car.pos_y - 8 * std::sin(angle)) < 0.2);
    REQUIRE(d.car.forward_x * -std::sin(angle) + d.car.forward_y * std::cos(angle) > 0.99);

    // The warning's count waits while the car is away. The direction stays
    // wrong until the next line, although the car now faces the right way.
    d.cross(5, false);
    const auto count = d.state().wrong_way_ticks;
    REQUIRE(count > 0 && !d.state().crossing_flag);
    d.car.current_health = -1;
    for (int i = 0; i < 120; ++i) d.tick();
    REQUIRE(d.state().wrong_way_ticks == count && !d.state().crossing_flag);

    // Destroyed in the tick that carries it over the finish: no lap.
    Driver late;
    late.whole_lap();
    late.at(0, false);
    late.tick();
    late.at(0, true);
    late.car.current_health = -1;
    late.tick();
    REQUIRE(late.state().laps_started == 0 && late.state().checkpoint_progress == 3);
}

// Lost off the road before any line: back on the last road face, in the middle
// of the edges it shares with others. The heading stays.
void recovery_before_any_line() {
    CourseTriangleFace a{}, b{};
    a.vertices = {0, 3, 2};
    a.neighbors = {0, 0, 1};
    b.vertices = {0, 2, 1};
    b.neighbors = {0, -1, 0};
    b.face_id = 1;
    const auto course = CourseCollisionWorld::from_triangles(
        {{-16, -16, 0}, {16, -16, 1}, {16, 16, 2}, {-16, 16, 0}}, {a, b}, 16);
    const auto lost = [&](std::int32_t face, std::int32_t last_face) {
        TimeTrialSession session(loop());
        OriginalVehicleState car;
        car.pos_x = 100;
        car.pos_z = -5;
        car.yaw = 0.5;
        car.max_health = 80;
        car.current_health = -1;
        car.face_id = face;
        car.last_face_id = last_face;
        for (int i = 0; i <= 120; ++i) {
            (void)session.begin_tick();
            (void)session.pre_step(car, {}, false, &course);
            session.post_step(car);
        }
        REQUIRE(car.car_active && car.yaw == 0.5 && session.driver().last_segment == -1);
        return std::array{car.pos_x, car.pos_y, car.pos_z};
    };
    const double lift = 0.2F;
    REQUIRE((lost(-1, 1) == std::array{0.0, -8.0, 0.75 + lift}));
    // With road below, or without any road so far, it stays where it is.
    REQUIRE((lost(1, 1) == std::array{100.0, 0.0, -5 + lift}));
    REQUIRE((lost(-1, -1) == std::array{100.0, 0.0, -5 + lift}));
}

void after_the_last_lap() {
    Driver d(1);
    d.whole_lap();
    d.cross(0);
    REQUIRE(d.session.finished());
    d.cross_all({3, 6, 9, 0});
    REQUIRE(d.state().laps_started == 1 && d.state().checkpoint_progress == 0);
    REQUIRE(d.state().route_remaining == 1200);
    d.cross(11, false);
    REQUIRE(d.state().wrong_way_ticks > 0);
}

// 0x42068a..0x4206c8 orders the cars by laps left and then by the way left.
void places() {
    std::vector<Driver> cars(3);
    constexpr std::array<bool, 3> computers{};
    VersusResults results(computers);
    const auto rank = [&] {
        std::array<VersusResultDriverState, 3> rows{};
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const auto& d = cars[i].state();
            rows[i] = {d.laps_started, 3, false, d.route_remaining, false};
        }
        results.update(rows);
        return std::array{results.rank(0), results.rank(1), results.rank(2)};
    };
    for (auto& car : cars) car.cross(0);
    // Car 2 is farthest along the road, but it cut past checkpoint 1: its way
    // left stays at the finish line's, and it is last.
    cars[0].cross_all({1, 2});
    cars[1].cross_all({1, 2, 3});
    cars[2].cross_all({4, 5});
    REQUIRE((rank() == std::array<std::size_t, 3>{1, 0, 2}));
    // Car 0 cuts from line 2 over the checkpoint to line 5. That is legal, and
    // it leads at once.
    cars[0].cross_all({3, 5});
    REQUIRE((rank() == std::array<std::size_t, 3>{0, 1, 2}));
    // A refused lap leaves its driver last, however often the finish goes by.
    cars[2].cross_all({6, 9, 0, 0});
    cars[0].cross_all({6, 9, 0});
    REQUIRE((rank() == std::array<std::size_t, 3>{0, 1, 2}));
    REQUIRE(cars[2].state().laps_started == 0 && cars[0].state().laps_started == 1);

    // The booster jump of the first Moon race: the leader flies past the end of
    // checkpoint 1's line and lands beyond it. It falls back while nobody passes
    // it on the road, and has its place again once it drives back over the line,
    // in whichever direction, and on.
    for (auto& car : cars) car = Driver{};
    cars[0].cross_all({0, 1, 2, 5});
    cars[1].cross_all({0, 1});
    cars[2].cross_all({0});
    REQUIRE((rank() == std::array<std::size_t, 3>{0, 1, 2}));
    cars[1].cross_all({2, 3});
    cars[2].cross_all({1, 2, 3, 4});
    REQUIRE((rank() == std::array<std::size_t, 3>{2, 1, 0}));
    cars[0].cross(3, false);
    REQUIRE(cars[0].state().checkpoint_progress == 1);
    cars[0].cross(5);
    REQUIRE((rank() == std::array<std::size_t, 3>{0, 2, 1}));
}
} // namespace

int main() {
    valid_laps();
    refused_laps();
    repeated_finish();
    jumps();
    warning();
    recovery();
    recovery_before_any_line();
    after_the_last_lap();
    places();
}
