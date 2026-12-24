// Statistics of simulated races: they agree with the simulation's own tables,
// they change nothing in it, and a tick allocates nothing. No assets needed.
#include "../fun/combat_test_model.hpp"
#include "../lan/check.hpp"
#include "mcr/app/race_stats.hpp"
#include "mcr/lan/checkpoint.hpp"
#include "mcr/lan/protocol.hpp"
#include "mcr/simulation/fun_drivers.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <optional>
#include <vector>

namespace {
std::atomic<std::uint64_t> allocations{};
}
// The whole program counts, in the simulation and in the statistics.
void *operator new(std::size_t size) {
    ++allocations;
    if (void *memory = std::malloc(size ? size : 1)) return memory;
    throw std::bad_alloc();
}
void operator delete(void *memory) noexcept { std::free(memory); }
void operator delete(void *memory, std::size_t) noexcept { std::free(memory); }

namespace {
using namespace mcr::simulation;
using namespace mcr::app;

constexpr std::size_t drivers = 8;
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

// Two rows, close together, everyone armed at the front and the rear.
std::array<RaceDriverSetup, drivers> grid() {
    std::array<RaceDriverSetup, drivers> grid{};
    std::array<std::byte, 64> encoded{};
    const auto mesh = combat_test::make_combat_test_model(encoded);
    for (std::size_t i = 0; i < grid.size(); ++i) {
        auto &d = grid[i];
        d.car.pos_x = -.6 + .4 * static_cast<double>(i % 4);
        d.car.pos_y = 3.0 + .3 * static_cast<double>(i / 4) + .05 * static_cast<double>(i);
        d.car.forward_x = 1;
        d.car.forward_y = 0;
        d.car.face_id = 0;
        d.parameters = OriginalVehicleParameters::from_model_index(static_cast<std::uint32_t>(i));
        REQUIRE(apply_original_model_collision_ellipse(d.parameters, mesh));
        d.collision = {{-.045F, .045F, -.1F, .1F}, 2.25F};
        d.route.probe_half_extent = .09F;
        d.route.laps = 4;
        d.car.current_health = d.car.max_health = 15; // quickly destroyed
        d.front_ids[0] = 0;
        d.rear_id = static_cast<decltype(d.rear_id)>(i % 5);
        d.inventory.front[0] = {1, 60, 60};
    }
    return grid;
}

void drive(Requests &requests, std::uint32_t tick) {
    const auto window = tick / mcr::lan::ticks_per_input;
    for (std::size_t i = 0; i < requests.size(); ++i) {
        const auto n = window * 37 + 611 * static_cast<std::uint32_t>(i);
        mcr::lan::Command command;
        command.steering = static_cast<std::int16_t>(static_cast<int>(n % 2049) - 1024);
        command.throttle = static_cast<std::int16_t>(window % 24 < 18 ? 1024 - n % 300 : -700);
        command.actions = static_cast<std::uint8_t>((window + i) % 5 == 0 ? 3U : 0U);
        requests[i].network = true;
        requests[i].input = mcr::lan::controls(command);
    }
}

mcr::lan::Digest digest(const RaceDrivers &race) {
    mcr::lan::Checkpoint check;
    check.circuit(race);
    return check.digest();
}
mcr::lan::Digest digest(const FunDrivers &match) {
    mcr::lan::Checkpoint check;
    check.arena(match);
    return check.digest();
}
std::int32_t destroyed(const RaceDrivers &race, std::size_t by, std::size_t whom) {
    return race.results().destructions()[by][whom];
}
std::int32_t destroyed(const FunDrivers &match, std::size_t by, std::size_t whom) {
    return match.session().combat_result(by, whom);
}

std::vector<RaceStats::Seat> everyone() {
    std::vector<RaceStats::Seat> seats;
    for (std::size_t i = 0; i < drivers; ++i) seats.push_back({i, i});
    return seats;
}

double seconds_stats{}, seconds_race{};
std::uint64_t ticks_timed{};
StatValue all_kills{}, all_uses{}, all_hits{};

template <typename Race> void compare(Race &with, Race &without, StatRace what, std::uint32_t ticks) {
    RaceStats stats(what, everyone(), 0, [] { return std::uint64_t{1'798'070'400}; });
    Requests truth{};
    std::array<std::int32_t, drivers> kills{}, losses{};
    for (std::uint32_t tick = 0; tick < ticks; ++tick) {
        drive(truth, tick);
        const auto begin = std::chrono::steady_clock::now();
        const auto contacts = with.step(truth);
        const auto stepped = std::chrono::steady_clock::now();
        const auto before = allocations.load();
        stats.step(with, contacts);
        REQUIRE(allocations.load() == before);
        const auto end = std::chrono::steady_clock::now();
        seconds_race += std::chrono::duration<double>(stepped - begin).count();
        seconds_stats += std::chrono::duration<double>(end - stepped).count();
        ++ticks_timed;
        (void)without.step(truth);
        with.publish_render_anchors();
        without.publish_render_anchors();
        if (tick % 20 == 0 || tick + 1 == ticks) REQUIRE(digest(with) == digest(without));
    }
    for (std::size_t i = 0; i < drivers; ++i)
        for (std::size_t j = 0; j < drivers; ++j) {
            if (i != j) kills[i] += destroyed(with, i, j);
            losses[j] += destroyed(with, i, j);
        }
    const auto results = stats.finish();
    REQUIRE(results.size() == drivers);
    for (const auto &[row, driver, own] : results) {
        const auto sum = stat_sum(own);
        REQUIRE(driver == row && sum.play_ticks > 0 && sum.distance > 0);
        REQUIRE(sum.kills == static_cast<StatValue>(kills[row]));
        REQUIRE(sum.deaths >= static_cast<StatValue>(losses[row]));
        StatValue weapon_kills = 0, damage = 0;
        for (const auto &weapon : own.weapons) {
            weapon_kills += weapon.kills;
            damage += weapon.damage;
            all_uses += weapon.uses;
            all_hits += weapon.hits;
        }
        REQUIRE(weapon_kills <= sum.kills && damage == own.totals.damage_dealt);
        // The same race under every heading.
        REQUIRE(own.vehicles[with.model(row)] == sum);
        REQUIRE((info(what.mode).race ? own.courses[what.place] : own.arenas[what.place]) == sum);
        all_kills += sum.kills;
    }
}

void circuits() {
    const auto setup = grid();
    RaceDrivers with(flat(), setup), without(flat(), setup);
    compare(with, without, {StatMode::versus, 12, 4, drivers, {}}, 2000);
}
void arenas(FunMode mode, StatMode shown) {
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
    FunDrivers with(flat(), setup, config, flags, 42), without(flat(), setup, config, flags, 42);
    compare(with, without, {shown, 3, 0, drivers, {}}, 2000);
}
} // namespace

int main() {
    circuits();
    arenas(FunMode::deathmatch, StatMode::lan_deathmatch);
    arenas(FunMode::capture_flag, StatMode::lan_capture_flag);
    arenas(FunMode::keep_flag, StatMode::lan_keep_flag);
    std::printf("%llu destroyed, %llu shots, %llu hits\n",
                static_cast<unsigned long long>(all_kills), static_cast<unsigned long long>(all_uses),
                static_cast<unsigned long long>(all_hits));
    // Otherwise the comparisons above compared nothing.
    REQUIRE(all_kills > 0 && all_uses > 0 && all_hits > 0);
    const auto ticks = static_cast<double>(ticks_timed);
    std::printf("tick of 8 cars %.2f us, statistics of all 8 drivers %.3f us\n",
                seconds_race / ticks * 1e6, seconds_stats / ticks * 1e6);
}
