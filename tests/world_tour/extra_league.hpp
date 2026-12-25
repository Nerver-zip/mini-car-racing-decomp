#pragma once

#include "mcr/app/world_tour/content.hpp"

#include <utility>

// The campaign of the game with one more league behind it, made from courses
// that are already there. It shows that a league is only a definition: nothing
// else in the program knows about this one. It is not part of a release. The
// tests use it, and so does a game that was built with
// -DMCR_WORLD_TOUR_TEST_LEAGUE=ON.
namespace mcr::app::world_tour {

inline Content with_extra_league() {
    Content result = content();
    League league;
    league.id = "test-league-h";
    league.name = "League H (test)";
    league.label = "H";
    league.completion_reward = 11000;
    league.picture = 2;
    league.sign = MapPoint{560, 330};
    const auto add = [&](std::string id, std::uint8_t course, std::uint8_t laps,
                         Objective objective, MapPoint sign) {
        World world;
        world.id = std::move(id);
        world.name = "World " + std::to_string(league.worlds.size() + 1U);
        world.course = course;
        world.laps = laps;
        world.opponents = {static_cast<std::uint8_t>(course), 110000, 20, 5000U + course};
        world.objective = objective;
        world.rewards = {4000, 25, 100};
        world.sign = sign;
        league.worlds.push_back(std::move(world));
    };
    using Kind = Objective::Kind;
    add("test-league-h-world-1", 3, 2, {Kind::finish, 0}, {110, 300});
    add("test-league-h-world-2", 17, 3, {Kind::place, 3}, {260, 330});
    add("test-league-h-world-3", 28, 2, {Kind::place, 1}, {420, 300});
    result.leagues.push_back(std::move(league));
    return result;
}

} // namespace mcr::app::world_tour
