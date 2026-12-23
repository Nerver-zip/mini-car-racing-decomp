// A guest that lost the host guesses on a second race and later takes the
// confirmed one over again. Whatever it guessed must leave no trace. The same
// race must also give one digest on every processor. No assets are needed.
#include "../fun/combat_test_model.hpp"
#include "check.hpp"
#include "mcr/lan/checkpoint.hpp"
#include "mcr/simulation/deterministic_math.hpp"
#include "mcr/simulation/fun_drivers.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <array>
#include <cinttypes>
#include <cstdio>
#include <optional>
#include <span>

namespace {
using namespace mcr::simulation;
using namespace mcr::lan;

constexpr std::size_t drivers = 3;
using Requests = std::array<RaceRequest, drivers>;

CourseCollisionWorld flat() {
    CourseTriangleFace a{}, b{};
    a.vertices = {0, 3, 2};
    a.neighbors = {0, 0, 1};
    b.vertices = {0, 2, 1};
    b.face_id = 1;
    return CourseCollisionWorld::from_triangles(
        {{-16, -16, 0}, {16, -16, 0}, {16, 16, 0}, {-16, 16, 0}}, {a, b}, 16);
}

// Close together, armed at the front and the rear, and facing three ways.
std::array<RaceDriverSetup, drivers> grid() {
    std::array<RaceDriverSetup, drivers> grid{};
    std::array<std::byte, 64> encoded{};
    const auto mesh = combat_test::make_combat_test_model(encoded);
    for (std::size_t i = 0; i < grid.size(); ++i) {
        auto &d = grid[i];
        d.car.pos_x = -.4 + .4 * static_cast<double>(i);
        d.car.pos_y = 3.0 + .05 * static_cast<double>(i);
        d.car.forward_x = 1;
        d.car.forward_y = 0;
        d.car.face_id = 0;
        d.parameters = OriginalVehicleParameters::from_model_index(static_cast<std::uint32_t>(i));
        REQUIRE(apply_original_model_collision_ellipse(d.parameters, mesh));
        d.collision = {{-.045F, .045F, -.1F, .1F}, 2.25F};
        d.route.probe_half_extent = .09F;
        d.route.laps = 4;
        d.car.current_health = d.car.max_health = d.parameters.max_health;
        d.front_ids[0] = 0;
        d.rear_id = 0;
        d.inventory.front[0] = {1, 60, 60};
    }
    return grid;
}

// Steering, pedals and triggers that change at every window. A different
// `player` is a different way of driving.
void drive(Requests &requests, std::uint32_t tick, std::uint32_t player) {
    const auto window = tick / ticks_per_input;
    for (std::size_t i = 0; i < requests.size(); ++i) {
        const auto n = window * 37 + 611 * static_cast<std::uint32_t>(i) + 977 * player;
        Command command;
        command.steering = static_cast<std::int16_t>(static_cast<int>(n % 2049) - 1024);
        command.throttle = static_cast<std::int16_t>(window % 24 < 18 ? 1024 - n % 300 : -700);
        command.actions = static_cast<std::uint8_t>((window + i + player) % 5 == 0 ? 1U : 0U);
        requests[i].network = true;
        requests[i].input = controls(command);
    }
}

Digest digest(const RaceDrivers &race) {
    Checkpoint check;
    check.circuit(race);
    return check.digest();
}
Digest digest(const FunDrivers &match) {
    Checkpoint check;
    check.arena(match);
    return check.digest();
}

// `confirmed` runs straight through. `guess` leaves it again and again, for
// up to two seconds, is driven differently, and takes it over afterwards.
template <typename Race> std::uint64_t rollback(Race &confirmed, Race &guess, std::uint32_t ticks) {
    Requests truth{}, other{};
    for (auto *race : {&confirmed, &guess}) {
        for (auto &request : truth)
            request.network = true;
        (void)race->step(truth);
        race->publish_render_anchors();
    }
    REQUIRE(digest(confirmed) == digest(guess));
    Hash all;
    bool wrong = false;
    for (std::uint32_t tick = 0; tick < ticks;) {
        const std::uint32_t away = 4 + tick * 7 % 237;
        for (std::uint32_t n = 0; n < away; ++n) {
            drive(other, tick + n, 1);
            (void)guess.step(other);
        }
        for (std::uint32_t n = 0; n < away; ++n) {
            drive(truth, tick + n, 0);
            const auto contacts = confirmed.step(truth);
            confirmed.publish_render_anchors();
            Checkpoint check;
            if constexpr (std::is_same_v<Race, RaceDrivers>)
                check.circuit(confirmed);
            else
                check.arena(confirmed);
            check.contacts(contacts);
            all.add(check.digest());
        }
        wrong |= digest(confirmed) != digest(guess);
        tick += away;
        guess.resume_from(confirmed);
        REQUIRE(digest(confirmed) == digest(guess));
        // The two are independent and equal: they stay together.
        for (std::uint32_t n = 0; n < 40; ++n, ++tick) {
            drive(truth, tick, 0);
            drive(other, tick, 0);
            (void)confirmed.step(truth);
            (void)guess.step(other);
            confirmed.publish_render_anchors();
            guess.publish_render_anchors();
            REQUIRE(digest(confirmed) == digest(guess));
            all.add(digest(confirmed));
        }
    }
    REQUIRE(wrong); // otherwise the guesses tested nothing
    return all.value();
}

std::uint64_t circuit() {
    const auto setup = grid();
    RaceDrivers confirmed(flat(), setup), guess(flat(), setup);
    return rollback(confirmed, guess, 2400);
}

std::uint64_t arena(FunMode mode) {
    const auto setup = grid();
    const FunObjectiveCandidate near{0, 0, 0, {0, 3, 0}, 0}, far{1, 0, 0, {1.5F, 3.2F, 0}, 0};
    std::optional<FunFlagWorld> flags;
    if (mode != FunMode::deathmatch)
        flags.emplace(std::vector{near, far},
                      mode == FunMode::capture_flag
                          ? std::optional(FunCaptureLine{{2.F, 0.F}, {2.F, 6.F}})
                          : std::nullopt,
                      42);
    const FunModeSessionConfig config{mode, FunLimitKind::minutes, 1, setup.size()};
    FunDrivers confirmed(flat(), setup, config, flags, 42);
    FunDrivers guess(flat(), setup, config, flags, 42);
    return rollback(confirmed, guess, 2400);
}
} // namespace

int main() {
    // LAN races use the shared arithmetic on every processor.
    const dmath::PortableTrigonometry shared;
    Hash all;
    all.add(circuit());
    for (const auto mode : {FunMode::deathmatch, FunMode::capture_flag, FunMode::keep_flag})
        all.add(arena(mode));
    std::printf("shared race digest %016" PRIx64 "\n", all.value());
    // Was 0x1dcbb93fb9b6cfe4 with rules 7. The flat ground has no course lines, so
    // its wrecks recover on their last road face (rules 8).
    REQUIRE(all.value() == 0xc8b48a7dfbbbffdeULL);
}
