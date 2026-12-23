// Laps and checkpoints on a network guest that guessed wrong. The guess may
// drive over the finish line, or past a checkpoint, that the confirmed race
// never reached. Taking the confirmed race over must undo the count, and the
// real crossing must then count once.
#include "../fun/combat_test_model.hpp"
#include "check.hpp"
#include "mcr/lan/checkpoint.hpp"
#include "mcr/simulation/deterministic_math.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <array>

namespace {
using namespace mcr::simulation;
using namespace mcr::lan;

constexpr std::size_t drivers = 2;

RaceDrivers race() {
    CourseTriangleFace a{}, b{};
    a.vertices = {0, 3, 2};
    a.neighbors = {0, 0, 1};
    b.vertices = {0, 2, 1};
    b.face_id = 1;
    const auto flat = CourseCollisionWorld::from_triangles(
        {{-16, -16, 0}, {16, -16, 0}, {16, 16, 0}, {-16, 16, 0}}, {a, b}, 16);
    std::array<std::byte, 64> encoded{};
    const auto mesh = combat_test::make_combat_test_model(encoded);
    std::array<RaceDriverSetup, drivers> grid{};
    for (std::size_t i = 0; i < grid.size(); ++i) {
        auto &d = grid[i];
        d.car.pos_x = -2;
        d.car.pos_y = static_cast<double>(i);
        d.car.forward_x = 1;
        d.car.forward_y = 0;
        d.car.face_id = 0;
        d.parameters = OriginalVehicleParameters::from_model_index(0);
        REQUIRE(apply_original_model_collision_ellipse(d.parameters, mesh));
        d.collision = {{-.045F, .045F, -.1F, .1F}, 2.25F};
        // The finish at x = 0, then the one required checkpoint at x = 2.
        d.route.segments = {{0, 8, 0, -8, 0, 2, 1000}, {2, 8, 2, -8, 1, 1, 800}};
        d.route.required_checkpoints = 1;
        d.route.route_length = 1000;
        d.route.laps = 3;
        d.route.probe_half_extent = .09F;
        d.route.start_stage = 4;
        d.car.current_health = d.car.max_health = d.parameters.max_health;
    }
    return RaceDrivers(flat, grid);
}

struct Guest {
    RaceDrivers confirmed = race(), guess = race();
    std::array<RaceRequest, drivers> truth{}, other{};

    Guest() {
        for (auto *requests : {&truth, &other})
            for (auto &request : *requests) request.network = true;
    }
    static void run(RaceDrivers &race, std::array<RaceRequest, drivers> &requests, float throttle, int ticks) {
        requests[1].input.throttle = throttle;
        for (int i = 0; i < ticks; ++i) {
            (void)race.step(requests);
            race.publish_render_anchors();
        }
    }
    void truth_for(float throttle, int ticks) { run(confirmed, truth, throttle, ticks); }
    void guess_for(float throttle, int ticks) { run(guess, other, throttle, ticks); }
    void correct() {
        guess.resume_from(confirmed);
        Checkpoint a, b;
        a.circuit(confirmed);
        b.circuit(guess);
        REQUIRE(a.digest() == b.digest());
    }
    static const TimeTrialDriverState &rival(const RaceDrivers &race) { return race.session(1).driver(); }
};

void finish_line_that_was_not_reached() {
    Guest g;
    // The rival lets go, but the guest goes on guessing full throttle.
    g.truth_for(1, 12);
    g.guess_for(1, 12);
    g.truth_for(0, 240);
    g.guess_for(1, 240);
    REQUIRE(Guest::rival(g.confirmed).laps_started == -1);
    REQUIRE(Guest::rival(g.guess).laps_started == 0);
    g.correct();
    REQUIRE(Guest::rival(g.guess).laps_started == -1);
    REQUIRE(Guest::rival(g.guess).last_segment == -1);

    // The real crossing counts once, on both.
    for (int i = 0; i < 100; ++i) {
        g.truth_for(1, 8);
        g.guess_for(1, 8);
        REQUIRE(Guest::rival(g.confirmed).laps_started == Guest::rival(g.guess).laps_started);
        if (Guest::rival(g.confirmed).last_segment == 1) break;
    }
    REQUIRE(Guest::rival(g.confirmed).laps_started == 0);
    REQUIRE(Guest::rival(g.confirmed).checkpoint_progress == 1);
    g.correct();
}

void warning_that_was_not_deserved() {
    Guest g;
    g.truth_for(1, 360);
    g.correct();
    REQUIRE(Guest::rival(g.confirmed).laps_started == 0);
    // The guess rolls back over the lines. The confirmed car stays ahead of them.
    g.truth_for(0, 4);
    g.guess_for(-1, 900);
    REQUIRE(!Guest::rival(g.guess).crossing_flag);
    REQUIRE(Guest::rival(g.confirmed).crossing_flag);
    g.correct();
    REQUIRE(Guest::rival(g.guess).crossing_flag);
}
} // namespace

int main() {
    const dmath::PortableTrigonometry shared;
    finish_line_that_was_not_reached();
    warning_that_was_not_deserved();
}
