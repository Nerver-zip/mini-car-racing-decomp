// Asset-free projections of two original grid captures.
// See MCR-14-CPU.md. The substitute flat road has no navigation gates.
// Compare the observed launch only until the first route-dependent turn.
#include "mcr/simulation/race_driver.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
using namespace mcr::simulation;

struct Launch {
    std::uint32_t seed;
    CpuDifficulty difficulty;
    std::array<std::uint32_t, 7> profiles;
    std::uint32_t draws;
    std::uint32_t state_before_first_pickup;
    std::uint32_t throttle_bits;
};

constexpr Launch easy{10000, CpuDifficulty::easy, {24, 56, 17, 12, 54, 29, 25},
                      210, 383362357, 0x3f63d70a};
constexpr Launch hard{25743, CpuDifficulty::hard, {21, 28, 7, 27, 38, 23, 36},
                      211, 3460941331U, 0x3f800000};

void check(bool ok, const Launch& test, int tick, std::size_t slot, std::string_view what) {
    if (!ok) {
        std::cerr << "seed " << test.seed << ", tick " << tick << ", CPU " << slot
                  << ": " << what << '\n';
        throw std::runtime_error("Versus seed regression");
    }
}

CourseCollisionWorld road() {
    CourseTriangleFace a{}, b{};
    a.vertices = {0, 3, 2};
    a.neighbors = {0, 0, 1};
    b.vertices = {0, 2, 1};
    b.neighbors = {0, 0, 0};
    b.face_id = 1;
    return CourseCollisionWorld::from_triangles(
        {{-8, -8, 0}, {8, -8, 0}, {8, 8, 0}, {-8, 8, 0}}, {a, b}, 8.F);
}

void run(const Launch& test, bool fatal = false) {
    const auto roster = make_versus_roster(7, 11000, test.seed);
    check(roster.computers.size() == 7, test, -2, 0, "roster length");
    std::array<RaceDriverSetup, 8> grid{};
    std::size_t draws = 0;
    for (std::size_t i = 0; i < grid.size(); ++i) {
        auto& d = grid[i];
        if (i) {
            const auto& row = roster.computers[i-1];
            check(row.profile_id == test.profiles[i-1] && row.participant_slot == i,
                  test, -2, i, "profile or participant order");
            draws += row.profile_draws.size() + row.purchase_draws.size();
            d.controller = original_cpu_parameters(row.profile_id, test.difficulty).value();
            d.computer_controlled = true;
            d.model = row.model_index;
            d.front_ids = row.front_ids;
        }
        d.parameters = OriginalVehicleParameters::from_model_index(d.model, 0, 0, 0);
        d.parameters.model_contact_anchors.emplace();
        d.collision = {{-.045F, .045F, -.1F, .1F}, 2.25F};
        d.car.pos_x = -2;
        d.car.pos_y = double(i) - 3.5;
        d.car.forward_x = 1;
        d.car.face_id = 0;
        d.car.car_active = true;
        d.car.current_health = d.car.max_health = d.route.max_health = 60;
        d.route.start_stage = fatal ? 3 : 0;
    }
    check(draws == test.draws && roster.final_rng_state == test.state_before_first_pickup,
          test, -2, 0, "setup RNG consumption");

    // The second case isolates CPU 2's fatal refresh at 492. Prepare the
    // observed health/cause, align tick zero with 492 (both divisible by
    // four and six), and let the actual CPU supply all subsequent inputs.
    if (fatal) {
        grid[2].car.current_health = -20;
        grid[2].car.fun_last_damage_source = 3;
    }
    const auto world = road();
    OpponentCourseNavigation navigation;
    navigation.links.resize(1);
    RaceDrivers race(world, grid, navigation);
    std::array<RaceRequest, 8> inputs{};
    for (int tick = -1; tick <= (fatal ? 120 : 383); ++tick) {
        (void)race.step(inputs);
        for (std::size_t i = 1; i < grid.size(); ++i) {
            const auto& state = race.decision(i);
            const auto& car = race.car(i);
            const int observed = fatal ? tick + 492 : tick;
            const auto throttle = (fatal ? (i != 2 || tick < 4) : tick >= 360)
                ? test.throttle_bits : 0U;
            check(state.refresh_count == (tick < 0 ? 1U : 2U + static_cast<unsigned>(tick) / 4U),
                  test, observed, i, "refresh cadence");
            check(std::bit_cast<std::uint32_t>(state.command.throttle) == throttle &&
                  std::bit_cast<std::uint32_t>(state.command.steering) == 0 && !state.command.buttons,
                  test, observed, i, "CPU command bits");
            check(std::bit_cast<std::uint32_t>(car.ctrl_throttle_target) == throttle &&
                  std::bit_cast<std::uint32_t>(car.ctrl_throttle) == throttle,
                  test, observed, i, "latched throttle");
            if (fatal && i == 2 && tick >= 0) {
                check(car.car_active == (tick == 120) && car.respawn_timer == 120 - tick,
                      test, observed, i, "destruction or respawn tick");
            }
        }
    }
    if (fatal)
        check(race.results().award({3, 0, true}, 0).kills == 1, test, 612, 3, "kill credit");
}
} // namespace

int main() try {
    run(easy);
    run(hard);
    run(hard, true);
    std::cout << "Versus seeded CPU launch, held commands and respawn passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
