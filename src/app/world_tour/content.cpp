#include "mcr/app/world_tour/content.hpp"

#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/core/vehicle_catalog.hpp"
#include "mcr/simulation/championship.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <set>
#include <string_view>
#include <utility>

namespace mcr::app::world_tour {
namespace {

constexpr std::size_t course_count =
    simulation::championship_leagues * simulation::championship_courses_per_league;

// The eight leagues of the original, one world for each of its forty courses.
// docs/decisions/0009-WORLD-TOUR.md explains the numbers, and
// analysis/evidence/MCRE-05-WORLD-TOUR-BALANCE.md how they were measured.
struct LeagueRow {
    std::string_view id, name, label;
    std::uint8_t first_rival; // the league's seven, from the original's list of 64
    std::int32_t completion_reward;
    struct WorldRow {
        std::int32_t budget; // of an opponent on average, for car and equipment
        std::uint8_t places; // to finish in; zero is any place
        std::int32_t reward;
    };
    std::array<WorldRow, simulation::championship_courses_per_league> worlds;
};

constexpr std::array<LeagueRow, simulation::championship_leagues> league_rows{{
    {"league-a", "League A", "A", 56, 2500,
     {{{11500, 0, 2000}, {12000, 6, 2000}, {12500, 5, 2000}, {13500, 5, 2000}, {14500, 4, 2000}}}},
    {"league-b", "League B", "B", 32, 3000,
     {{{17500, 5, 2000}, {19000, 5, 2000}, {20500, 4, 2000}, {22000, 4, 2000}, {24000, 3, 2000}}}},
    {"league-c", "League C", "C", 0, 3500,
     {{{26000, 5, 2200}, {27500, 4, 2200}, {29000, 4, 2200}, {30500, 3, 2200}, {32500, 3, 2200}}}},
    {"league-d", "League D", "D", 24, 4500,
     {{{34000, 4, 2400}, {35500, 4, 2400}, {37000, 4, 2400}, {38500, 3, 2400}, {40500, 3, 2400}}}},
    {"league-e", "League E", "E", 40, 5500,
     {{{42000, 4, 2800}, {43500, 4, 2800}, {45500, 3, 2800}, {47500, 3, 2800}, {49500, 2, 2800}}}},
    {"league-f", "League F", "F", 48, 6500,
     {{{51500, 4, 3200}, {53500, 3, 3200}, {55500, 3, 3200}, {57500, 3, 3200}, {60000, 2, 3200}}}},
    {"league-g", "League G", "G", 16, 8000,
     {{{61000, 3, 3600}, {63000, 3, 3600}, {65000, 3, 3600}, {67000, 2, 3600}, {68000, 1, 3600}}}},
    {"moon", "Moon", "Moon", 8, 10000,
     {{{70500, 3, 4000}, {72500, 3, 4000}, {74500, 2, 4000}, {77000, 2, 4000}, {77500, 1, 4000}}}},
}};

Content build() {
    Content content;
    content.starting_money = 11500; // what the original gives for the Championship
    std::uint8_t course = 0;
    for (const auto &row : league_rows) {
        auto &league = content.leagues.emplace_back();
        league.id = row.id;
        league.name = row.name;
        league.label = row.label;
        league.completion_reward = row.completion_reward;
        league.picture = static_cast<std::uint8_t>(content.leagues.size() - 1U);
        for (const auto &line : row.worlds) {
            auto &world = league.worlds.emplace_back();
            const auto number = std::to_string(league.worlds.size());
            world.id = league.id + "-world-" + number;
            world.name = "World " + number;
            world.course = course;
            // The poorest of them has what the Championship starts with. That
            // buys a car and a weapon.
            const auto least = 100 * content.starting_money;
            const auto spread = std::min(20, 100 - (least + line.budget - 1) / line.budget);
            world.opponents = {row.first_rival, line.budget, static_cast<std::uint8_t>(spread),
                               1000U + course};
            if (line.places != 0) world.objective = {Objective::Kind::place, line.places};
            // A replay is worth a quarter of the first time.
            world.rewards = {line.reward, 25, line.reward / 4};
            ++course;
        }
    }
    return content;
}

} // namespace

const Content &content() {
    static const Content shipped = build();
    return shipped;
}

std::string World::configuration() const {
    return "course " + std::to_string(course) + ", laps " + std::to_string(laps) + ", revision " +
           std::to_string(revision);
}

std::size_t world_count(const Content &content) noexcept {
    std::size_t count = 0;
    for (const auto &league : content.leagues) count += league.worlds.size();
    return count;
}

const World *find(const Content &content, WorldRef ref) noexcept {
    if (ref.league >= content.leagues.size() ||
        ref.world >= content.leagues[ref.league].worlds.size())
        return nullptr;
    return &content.leagues[ref.league].worlds[ref.world];
}

std::string objective_text(const Objective &objective) {
    switch (objective.kind) {
    case Objective::Kind::finish: return "Finish the race";
    case Objective::Kind::place:
        return objective.places == 1 ? std::string("Win the race")
                                     : "Finish in the top " + std::to_string(objective.places);
    }
    return {};
}

std::string objective_label(const Objective &objective) {
    switch (objective.kind) {
    case Objective::Kind::finish: return "Finish";
    case Objective::Kind::place:
        return objective.places == 1 ? std::string("Win") : "Top " + std::to_string(objective.places);
    }
    return {};
}

std::vector<std::string> problems(const Content &content) {
    std::vector<std::string> found;
    std::set<std::string, std::less<>> ids;
    const auto check = [&](bool good, const std::string &where, std::string_view what) {
        if (!good) found.push_back(where + ": " + std::string(what));
    };
    const auto check_id = [&](const std::string &id, const std::string &where) {
        const bool plain = !id.empty() && id.size() <= 64 &&
                           std::all_of(id.begin(), id.end(), [](unsigned char c) {
                               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
                           });
        check(plain, where, "an id has 1 to 64 small letters, digits and hyphens");
        check(ids.insert(id).second, where, "the id is used twice");
    };
    const auto weapon = *std::ranges::min_element(vehicle_catalog::front_prices);
    const auto money = [](std::int32_t amount) { return amount >= 0 && amount <= 1'000'000; };
    check(!content.leagues.empty(), "content", "there is no league");
    check(content.leagues.size() <= league_limit, "content", "too many leagues for the map");
    check(money(content.starting_money) &&
              content.starting_money >= *std::min_element(frontend_vehicle_prices.begin(),
                                                          frontend_vehicle_prices.end()),
          "content", "the starting money does not buy a car");
    for (const auto &league : content.leagues) {
        const auto where = "league \"" + league.id + '"';
        check_id(league.id, where);
        check(!league.name.empty() && !league.label.empty(), where, "a name or label is missing");
        check(!league.worlds.empty(), where, "there is no world");
        check(league.worlds.size() <= world_limit, where, "too many worlds for its picture");
        check(money(league.completion_reward), where, "the reward is out of range");
        for (const auto &world : league.worlds) {
            const auto at = "world \"" + world.id + '"';
            check_id(world.id, at);
            check(!world.name.empty(), at, "the name is missing");
            check(world.course < course_count, at, "there is no such course");
            check(world.laps >= 1 && world.laps <= 8, at, "1 to 8 laps are possible");
            check(world.objective.kind == Objective::Kind::finish ||
                      (world.objective.places >= 1 && world.objective.places <= 8),
                  at, "the place to finish in is out of range");
            check(world.opponents.first_driver < 64, at, "there is no such driver");
            check(world.opponents.spread <= 60, at, "the budgets are too far apart");
            check(money(world.opponents.budget) &&
                      std::int64_t{world.opponents.budget} * (100 - world.opponents.spread) / 100 >=
                          frontend_vehicle_prices[1] + weapon,
                  at, "the budget does not buy every opponent a car and a weapon");
            check(money(world.rewards.first_completion) && money(world.rewards.replay_bonus) &&
                      world.rewards.replay_percent <= 100,
                  at, "a reward is out of range");
        }
    }
    return found;
}

} // namespace mcr::app::world_tour
