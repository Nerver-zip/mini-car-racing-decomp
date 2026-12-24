#include "mcr/app/shortcut_warning.hpp"

#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <initializer_list>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>

namespace {
using namespace mcr::simulation;
using mcr::app::ShortcutWarnings;

#define CHECK(ok) \
    do { \
        if (!(ok)) throw std::runtime_error(std::string(#ok) + " in line " + std::to_string(__LINE__)); \
    } while (false)

constexpr int lines = 24;
constexpr double radius = 8;

// A counterclockwise loop with the finish at line 0 and one checkpoint for each
// line in `checkpoints`, all driven through the race's own rules.
TimeTrialConfig loop(std::initializer_list<int> checkpoints) {
    TimeTrialConfig config;
    int passed = 0;
    for (int i = 0; i < lines; ++i) {
        const double angle = i * 2 * std::numbers::pi / lines;
        const auto x = std::cos(angle), y = std::sin(angle);
        TimeTrialSegment line{float(7 * x), float(7 * y), float(9 * x), float(9 * y)};
        const bool checkpoint = std::ranges::find(checkpoints, i) != checkpoints.end();
        passed += checkpoint;
        line.kind = i == 0 ? 2 : checkpoint ? 1 : 0;
        line.checkpoint_index = static_cast<std::int16_t>(passed);
        line.aux = static_cast<std::uint32_t>(2400 - 100 * i);
        config.segments.push_back(line);
    }
    config.required_checkpoints = static_cast<std::int32_t>(checkpoints.size());
    config.laps = 2;
    config.probe_half_extent = 0.15F;
    config.start_stage = 4;
    return config;
}

struct Driver {
    TimeTrialSession session;
    OriginalVehicleState car;
    ShortcutWarnings warnings;

    explicit Driver(std::initializer_list<int> checkpoints = {6, 12, 18}) : session(loop(checkpoints)) {
        car.current_health = car.max_health = 80;
        car.rear_probe_offset = -0.15F;
        car.car_active = true;
        at(0, false);
        tick();
    }
    [[nodiscard]] bool told() const { return warnings.visible(0); }
    [[nodiscard]] const TimeTrialDriverState &state() const { return session.driver(); }

    void tick() {
        (void)session.begin_tick();
        (void)session.pre_step(car);
        session.post_step(car);
        warnings.step(session, car);
    }
    void at(int line, bool after, bool along = true) {
        const double angle = line * 2 * std::numbers::pi / lines, side = after ? 0.2 : -0.2;
        car.pos_x = radius * std::cos(angle) - side * std::sin(angle);
        car.pos_y = radius * std::sin(angle) + side * std::cos(angle);
        car.yaw = angle + (along ? 0.5 : -0.5) * std::numbers::pi;
        car.forward_x = std::cos(car.yaw);
        car.forward_y = std::sin(car.yaw);
        car.vel_x = car.forward_x, car.vel_y = car.forward_y;
    }
    // Get to a line past everything between, then drive over it.
    void cross(int line, bool along = true) {
        at(line, !along, along);
        car.car_active = false;
        tick();
        car.car_active = true;
        tick();
        at(line, along, along);
        tick();
    }
    void drive(int first, int last) {
        for (int i = first; i <= last; ++i) cross(i % lines);
    }
    void back(int first, int last) {
        for (int i = first; i >= last; --i) cross((i + lines) % lines, false);
    }
};

void appears() {
    // Beside checkpoint 1 at line 6, and on.
    Driver d;
    d.drive(0, 5);
    d.cross(7);
    d.cross(8);
    CHECK(!d.told()); // one or two may belong to a neighbouring road
    d.cross(9);
    CHECK(d.told());
    d.drive(10, 12); // the next checkpoint does not count, and changes nothing
    CHECK(d.told() && d.state().checkpoint_progress == 0);

    // The same after a jump over it: once the car has touched the ground there,
    // even if it goes on hopping.
    Driver jump;
    jump.drive(0, 5);
    jump.car.airborne_flag = true;
    jump.drive(7, 10);
    CHECK(!jump.told());
    jump.car.airborne_flag = false;
    jump.tick();
    CHECK(!jump.told());
    jump.car.airborne_flag = true;
    jump.cross(11);
    CHECK(jump.told());

    // The finish has to be crossed as well.
    Driver finish;
    finish.drive(0, 23);
    finish.drive(1, 3);
    CHECK(finish.told());
    finish.cross(0);
    CHECK(!finish.told() && finish.state().laps_started == 1);

    // From just before the checkpoint past it and the finish: the start of a lap
    // is allowed ground, but not on this way.
    Driver round({19});
    round.drive(0, 17);
    round.drive(25, 26);
    CHECK(!round.told());
    round.cross(3);
    CHECK(round.told() && round.state().laps_started == 0);

    // Onto the road beyond it against the direction of the race, and turned.
    Driver turned;
    turned.drive(0, 5);
    turned.back(16, 14);
    CHECK(!turned.told()); // already on the way back
    turned.drive(14, 16);
    CHECK(turned.told());

    // Two checkpoints missed at once: back to the first of them.
    Driver two;
    two.drive(0, 4);
    two.drive(14, 16);
    CHECK(two.told());
    two.back(16, 7);
    CHECK(two.told() && two.state().checkpoint_progress == 0);
    two.cross(6, false);
    CHECK(!two.told() && two.state().checkpoint_progress == 1);
}

void disappears() {
    for (const bool forwards : {false, true}) {
        // At the checkpoint, in either direction.
        Driver d;
        d.drive(0, 5);
        d.drive(7, 9);
        CHECK(d.told());
        d.back(9, 7);
        CHECK(d.told());
        d.cross(6, forwards);
        CHECK(!d.told() && d.state().checkpoint_progress == 1);
        d.drive(7, 24); // and stays away for the rest of a good lap
        CHECK(!d.told() && d.state().laps_started == 1);
    }

    // Back beside the checkpoint once more: it is ahead again.
    Driver d;
    d.drive(0, 5);
    d.drive(7, 9);
    d.back(9, 7);
    d.cross(5, false);
    CHECK(!d.told());
    d.drive(5, 5);
    d.drive(7, 9);
    CHECK(d.told());

    // Half a lap on, the way forward is the shorter one. The finish refuses
    // the lap in between.
    Driver on;
    on.drive(0, 5);
    on.drive(7, 18);
    CHECK(on.told());
    on.cross(19);
    CHECK(!on.told());
    on.back(19, 17); // turned round after all
    CHECK(on.told());
    on.drive(17, 24);
    CHECK(!on.told() && on.state().laps_started == 0);
    on.drive(1, 5);
    CHECK(!on.told());
    on.drive(7, 9); // missed again
    CHECK(on.told());

    // Past more than half of the lap: back through the cut is still the shorter
    // way for a while.
    Driver far;
    far.drive(0, 3);
    far.drive(20, 21);
    CHECK(!far.told());
    far.cross(22);
    CHECK(far.told());
    far.drive(23, 24); // 700 back, 600 on
    CHECK(!far.told() && far.state().laps_started == 0);
    far.back(23, 22);
    CHECK(far.told());
    far.back(3, 2); // through the cut
    CHECK(!far.told());
    far.drive(2, 24);
    CHECK(!far.told() && far.state().laps_started == 1);
    // Back along the road the cut is forgotten: when the next checkpoint is
    // missed as well, only the road counts.
    Driver road;
    road.drive(0, 3);
    road.drive(17, 19);
    road.back(19, 6);
    CHECK(!road.told() && road.state().checkpoint_progress == 1);
    road.drive(7, 11);
    road.drive(13, 24);
    CHECK(road.told());
    road.cross(1);
    CHECK(!road.told());
    // Nobody can fly back.
    Driver drop;
    drop.drive(0, 3);
    drop.car.airborne_flag = true;
    drop.tick();
    drop.car.airborne_flag = false;
    for (const int line : {20, 21, 22, 23, 0}) {
        drop.cross(line);
        CHECK(!drop.told());
    }
    // But a flight before the cut does not matter.
    Driver hop;
    hop.drive(0, 1);
    hop.car.airborne_flag = true;
    hop.tick();
    hop.car.airborne_flag = false;
    hop.drive(2, 3);
    hop.drive(20, 22);
    CHECK(hop.told());
    // After a second cut only the road back is sure.
    Driver twice;
    twice.drive(0, 5);
    twice.drive(7, 9);
    CHECK(twice.told());
    twice.drive(15, 17);
    CHECK(twice.told());
    twice.drive(21, 23);
    CHECK(!twice.told());
    twice.drive(12, 12); // back by a cut, but not to the checkpoint
    CHECK(twice.told());

    // Not for a wreck or after the race.
    Driver wreck;
    wreck.drive(0, 5);
    wreck.drive(7, 9);
    wreck.car.car_active = false;
    wreck.tick();
    CHECK(!wreck.told());
    wreck.car.car_active = true;
    wreck.tick();
    CHECK(wreck.told());
    wreck.warnings.restart();
    CHECK(!wreck.told());
}

void stays_hidden() {
    // Good laps to the end of the race and beyond.
    Driver good;
    for (int lap = 0; lap < 3; ++lap)
        for (int i = 0; i < lines; ++i) {
            good.cross(i);
            CHECK(!good.told());
        }
    CHECK(good.state().laps_started == 2);

    // The longest cuts that the game accepts.
    Driver cut;
    for (const int line : {0, 6, 12, 18, 0, 5, 6, 11, 12, 17, 18, 23, 0}) {
        cut.cross(line);
        CHECK(!cut.told());
    }
    CHECK(cut.state().laps_started == 2);

    // Lines of a neighbouring road from the verge, in turn with the own ones.
    Driver verge;
    for (const int line : {0, 1, 9, 2, 10, 3, 11, 4, 5}) {
        verge.cross(line);
        CHECK(!verge.told());
    }
    verge.back(11, 9); // or against its direction
    CHECK(!verge.told());
    verge.drive(4, 6);
    CHECK(!verge.told() && verge.state().checkpoint_progress == 1);

    // Over other parts of the course in the air, and back on the own road.
    Driver flight;
    flight.drive(0, 4);
    flight.car.airborne_flag = true;
    flight.drive(9, 13);
    flight.car.airborne_flag = false;
    flight.tick();
    CHECK(!flight.told());
    flight.cross(5);
    CHECK(!flight.told());
    flight.cross(6);
    CHECK(!flight.told() && flight.state().checkpoint_progress == 1);

    // From a bridge onto an earlier part of the course, behind the checkpoints
    // that already count.
    Driver fall;
    fall.drive(0, 14);
    fall.drive(4, 17);
    CHECK(!fall.told() && fall.state().checkpoint_progress == 2);
    fall.drive(18, 24);
    CHECK(!fall.told() && fall.state().laps_started == 1);

    // Backwards over the start and forwards again. On this course the only
    // checkpoint is late in the lap, so the place alone looks like a shortcut.
    Driver reverse({19});
    reverse.drive(0, 1);
    reverse.back(1, -2);
    CHECK(!reverse.told());
    reverse.drive(22, 25);
    CHECK(!reverse.told());
    // From further on a real cut to the same place is one.
    reverse.drive(2, 10);
    reverse.drive(20, 22);
    CHECK(reverse.told());
    // A turn back on the way to the late checkpoint is none.
    Driver turn({19});
    turn.drive(0, 10);
    turn.drive(5, 8);
    CHECK(!turn.told());
    turn.drive(9, 24);
    CHECK(!turn.told() && turn.state().laps_started == 1);

    // Before the start, from the grid backwards.
    Driver grid;
    grid.back(23, 20);
    CHECK(!grid.told());
    grid.drive(20, 24);
    CHECK(!grid.told() && grid.state().laps_started == 0);
}

void without_a_route() {
    TimeTrialSession session(TimeTrialConfig{});
    OriginalVehicleState car;
    ShortcutWarnings warnings;
    warnings.step(session, car);
    CHECK(!warnings.visible(0) && !warnings.visible(7));
}

} // namespace

int main() try {
    appears();
    disappears();
    stays_hidden();
    without_a_route();
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}
