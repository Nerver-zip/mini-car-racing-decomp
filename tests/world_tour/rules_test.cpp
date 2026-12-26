// The rules of the World Tour without menus, files or a race: what is open,
// what a result is worth, and what stays.
#include "check.hpp"
#include "extra_league.hpp"
#include "mcr/app/lap_clock.hpp"
#include "mcr/app/world_tour/campaign.hpp"
#include "mcr/app/world_tour/opponents.hpp"
#include "mcr/simulation/versus_roster.hpp"

#include <algorithm>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace {
using namespace mcr::app;
using namespace mcr::app::world_tour;
using mcr::simulation::CpuDifficulty;

RaceOutcome race(unsigned place, std::uint32_t ticks = 12000, std::uint32_t lap = 2900) {
    RaceOutcome outcome;
    outcome.finished = true;
    outcome.place = static_cast<std::uint8_t>(place);
    outcome.race_ticks = ticks;
    outcome.best_lap = lap;
    outcome.place_money = 200 * (9 - static_cast<int>(place));
    outcome.extra_money = 301;
    outcome.vehicle = 3;
    outcome.date = 1'800'000'000;
    return outcome;
}

Campaign start(const Content &content) {
    return begin(content, CpuDifficulty::medium, VehicleLoadout{}, 4, 1500);
}

// The worst place that reaches the objective.
unsigned enough(const World &world) {
    return world.objective.kind == Objective::Kind::finish ? 8U : world.objective.places;
}

std::vector<WorldRef> all(const Content &content) {
    std::vector<WorldRef> refs;
    for (std::uint8_t i = 0; i < content.leagues.size(); ++i)
        for (std::uint8_t j = 0; j < content.leagues[i].worlds.size(); ++j) refs.push_back({i, j});
    return refs;
}

void shipped_content() {
    const auto &shipped = content();
    CHECK(problems(shipped).empty());
    CHECK(shipped.leagues.size() == 8 && world_count(shipped) == 40);
    CHECK(problems(with_extra_league()).empty());
    // Every course once, in the order of the original's leagues.
    std::uint8_t course = 0;
    for (const auto &league : shipped.leagues) {
        CHECK(league.worlds.size() == 5);
        for (const auto &world : league.worlds) CHECK(world.course == course++);
    }
    // The test league is not in the game.
    for (const auto &league : shipped.leagues) CHECK(!league.id.starts_with("test"));
}

// Every mistake in a definition is found, and named after the entry it is in.
void bad_content() {
    const std::vector<std::pair<std::string, std::function<void(Content &)>>> edits{
        {"content", [](Content &c) { c.leagues.clear(); }},
        {"content", [](Content &c) { c.starting_money = 100; }},
        {"content", [](Content &c) {
             while (c.leagues.size() <= league_limit) {
                 auto league = c.leagues.back();
                 league.id += "x";
                 for (auto &world : league.worlds) world.id += "x";
                 c.leagues.push_back(league);
             }
         }},
        {"league \"league-b\"", [](Content &c) { c.leagues[1].worlds.clear(); }},
        {"league \"league-b\"", [](Content &c) { c.leagues[1].completion_reward = -1; }},
        {"league \"league-a\"", [](Content &c) { c.leagues[1].id = "league-a"; }},
        {"league \"\"", [](Content &c) { c.leagues[1].id.clear(); }},
        {"league \"League B\"", [](Content &c) { c.leagues[1].id = "League B"; }},
        {"world \"league-a-world-1\"",
         [](Content &c) { c.leagues[1].worlds[0].id = "league-a-world-1"; }},
        {"world \"league-c-world-3\"", [](Content &c) { c.leagues[2].worlds[2].course = 40; }},
        {"world \"league-c-world-3\"", [](Content &c) { c.leagues[2].worlds[2].laps = 0; }},
        {"world \"league-c-world-3\"",
         [](Content &c) { c.leagues[2].worlds[2].objective = {Objective::Kind::place, 0}; }},
        {"world \"league-c-world-3\"",
         [](Content &c) { c.leagues[2].worlds[2].objective = {Objective::Kind::place, 9}; }},
        {"world \"league-c-world-3\"",
         [](Content &c) { c.leagues[2].worlds[2].rewards.replay_percent = 101; }},
        {"world \"league-c-world-3\"",
         [](Content &c) { c.leagues[2].worlds[2].opponents.budget = 900; }},
        {"world \"league-c-world-3\"",
         [](Content &c) { c.leagues[2].worlds[2].opponents.first_driver = 64; }},
    };
    for (std::size_t i = 0; i < edits.size(); ++i) {
        auto edited = content();
        edits[i].second(edited);
        const auto found = problems(edited);
        if (found.empty() || !found.front().starts_with(edits[i].first))
            throw std::runtime_error("edit " + std::to_string(i) + ": " +
                                     (found.empty() ? "accepted" : found.front()));
    }
}

void objectives() {
    CHECK(objective_text({Objective::Kind::finish, 0}) == "Finish the race");
    CHECK(objective_text({Objective::Kind::place, 3}) == "Finish in the top 3");
    CHECK(objective_label({Objective::Kind::finish, 0}) == "Finish" &&
          objective_label({Objective::Kind::place, 3}) == "Top 3" &&
          objective_label({Objective::Kind::place, 1}) == "Win");
    CHECK(objective_text({Objective::Kind::place, 1}) == "Win the race");
    for (unsigned place = 1; place <= 8; ++place) {
        CHECK(met({Objective::Kind::finish, 0}, race(place)));
        CHECK(met({Objective::Kind::place, 3}, race(place)) == (place <= 3));
        CHECK(met({Objective::Kind::place, 1}, race(place)) == (place == 1));
    }
    auto left = race(1);
    left.finished = false;
    CHECK(!met({Objective::Kind::finish, 0}, left));
}

// The whole campaign, with the worst result that is still enough, for any
// content: worlds open one after the other, money only comes once, and what
// has been reached stays.
void whole_campaign(const Content &content) {
    auto campaign = start(content);
    const auto refs = all(content);
    std::int64_t credits = campaign.credits;
    std::size_t done = 0;
    for (const auto ref : refs) {
        const auto &world = *find(content, ref);
        const auto &league = content.leagues[ref.league];
        CHECK(next(content, campaign) == ref && completed_worlds(content, campaign) == done);
        for (std::size_t i = 0; i < refs.size(); ++i)
            CHECK(state(content, campaign, refs[i]) == (i < done    ? WorldState::completed
                                                        : i == done ? WorldState::unlocked
                                                                    : WorldState::locked));
        // Not enough: remembered, but nothing opens and nothing is paid.
        if (enough(world) < 8) {
            const auto before = campaign;
            const auto lost = settle(content, campaign, ref, race(enough(world) + 1));
            CHECK(!lost.objective_met && !lost.first_completion && !lost.opened &&
                  lost.paid() == 0 && lost.credits == campaign.credits);
            CHECK(campaign.credits == before.credits && campaign.car == before.car &&
                  campaign.leagues == before.leagues && next(content, campaign) == ref);
            CHECK(campaign.record(world)->races == 1 &&
                  campaign.record(world)->best_place == enough(world) + 1);
        }
        const bool last = ref.world + 1U == league.worlds.size();
        const auto won = settle(content, campaign, ref, race(enough(world)));
        ++done;
        CHECK(won.objective_met && won.first_completion && won.race_money == won.outcome.earnings());
        CHECK(won.completion_reward == world.rewards.first_completion && won.replay_bonus == 0);
        CHECK(won.league_completed == last &&
              won.league_reward == (last ? league.completion_reward : 0));
        CHECK(won.campaign_completed == (done == refs.size()));
        CHECK(done == refs.size() ? !won.opened : won.opened == refs[done]);
        CHECK(completed(content, campaign, ref.league) == last);
        credits += won.paid();
        CHECK(campaign.credits == credits && won.credits == credits);
        CHECK(std::ranges::count(campaign.leagues, league.id) == (last ? 1 : 0));

        // Again: a share of the money, and never a reward.
        const auto again = settle(content, campaign, ref, race(1));
        CHECK(again.objective_met && !again.first_completion && !again.league_completed &&
              !again.campaign_completed && !again.opened);
        CHECK(again.completion_reward == 0 && again.league_reward == 0);
        CHECK(again.race_money == again.outcome.earnings() * world.rewards.replay_percent / 100);
        CHECK(again.replay_bonus == world.rewards.replay_bonus);
        CHECK(again.paid() < won.paid());
        credits += again.paid();
        // And again without the goal: nothing is paid, nothing is lost.
        if (enough(world) < 8) {
            const auto missed = settle(content, campaign, ref, race(8));
            CHECK(!missed.objective_met && missed.paid() == 0 &&
                  state(content, campaign, ref) == WorldState::completed);
        }
        CHECK(campaign.credits == credits);
    }
    CHECK(!next(content, campaign) && completed_worlds(content, campaign) == refs.size());
    CHECK(campaign.leagues.size() == content.leagues.size());
    // Everything stays open after the end.
    for (const auto ref : refs) CHECK(settle(content, campaign, ref, race(1)).paid() > 0);
}

// Someone who has finished the game, and then a version with another league.
void a_league_is_added() {
    const auto &before = content();
    auto campaign = start(before);
    for (const auto ref : all(before)) (void)settle(before, campaign, ref, race(1));
    CHECK(!next(before, campaign));
    const auto old = campaign;

    const auto after = with_extra_league();
    CHECK(next(after, campaign) == (WorldRef{8, 0}) && open(after, campaign, 8));
    CHECK(completed_worlds(after, campaign) == 40 && world_count(after) == 43);
    CHECK(state(after, campaign, {8, 1}) == WorldState::locked);
    CHECK(!settle(after, campaign, {8, 0}, race(8)).campaign_completed);
    CHECK(!settle(after, campaign, {8, 1}, race(4)).objective_met);
    CHECK(settle(after, campaign, {8, 1}, race(3)).opened == (WorldRef{8, 2}));
    const auto last = settle(after, campaign, {8, 2}, race(1));
    CHECK(last.league_completed && last.campaign_completed && last.league_reward == 11000);
    // The older entries did not change, and the older version still reads them.
    for (const auto &progress : old.worlds) CHECK(*campaign.progress(progress.id) == progress);
    CHECK(completed_worlds(before, campaign) == 40 && !next(before, campaign));
}

// A world more in a league that had been completed: it is open, and the
// league pays its reward no second time.
void a_world_is_added() {
    auto content = with_extra_league();
    auto campaign = start(content);
    for (std::uint8_t world = 0; world < 5; ++world)
        (void)settle(content, campaign, {0, world}, race(1));
    (void)settle(content, campaign, {1, 0}, race(1));
    auto extra = content.leagues[0].worlds[0];
    extra.id = "league-a-world-6";
    content.leagues[0].worlds.push_back(extra);
    CHECK(state(content, campaign, {0, 5}) == WorldState::unlocked);
    CHECK(next(content, campaign) == (WorldRef{0, 5}));
    CHECK(state(content, campaign, {1, 0}) == WorldState::completed); // nothing closes again
    CHECK(state(content, campaign, {1, 1}) == WorldState::unlocked);
    const auto result = settle(content, campaign, {0, 5}, race(1));
    CHECK(result.first_completion && result.league_reward == 0 && !result.league_completed);
}

void records() {
    const auto &shipped = content();
    auto campaign = start(shipped);
    const auto &world = *find(shipped, {0, 1});
    CHECK(!campaign.record(world));
    (void)settle(shipped, campaign, {0, 0}, race(1));
    auto result = settle(shipped, campaign, {0, 1}, race(8, 13000, 3000));
    CHECK(!result.new_place && !result.new_time && !result.new_lap); // nothing to beat yet
    auto slower = race(4, 13500, 2950);
    slower.vehicle = 6;
    slower.date += 60;
    result = settle(shipped, campaign, {0, 1}, slower);
    CHECK(result.new_place && !result.new_time && result.new_lap);
    const auto *record = campaign.record(world);
    CHECK(record->races == 2 && record->best_place == 4);
    CHECK(record->race.ticks == 13000 && record->race.vehicle == 3);
    CHECK(record->lap.ticks == 2950 && record->lap.vehicle == 6 &&
          record->lap.date == 1'800'000'060);
    // A race without a full lap between two crossings has no lap time.
    result = settle(shipped, campaign, {0, 1}, race(4, 12999, 0));
    CHECK(result.new_time && !result.new_lap && campaign.record(world)->lap.ticks == 2950);

    // Another race on the same course: the earlier record stays, apart.
    auto changed = shipped;
    changed.leagues[0].worlds[1].laps = 2;
    CHECK(!campaign.record(changed.leagues[0].worlds[1]));
    CHECK(state(changed, campaign, {0, 1}) == WorldState::completed);
    (void)settle(changed, campaign, {0, 1}, race(7, 6000, 2990));
    CHECK(campaign.progress(world.id)->records.size() == 2);
    CHECK(campaign.record(changed.leagues[0].worlds[1])->race.ticks == 6000);
    CHECK(campaign.record(world)->race.ticks == 12999 && campaign.record(world)->races == 3);
}

void refused() {
    const auto &shipped = content();
    auto campaign = start(shipped);
    const auto before = campaign;
    CHECK(throws([&] { (void)settle(shipped, campaign, {0, 1}, race(1)); }));
    CHECK(throws([&] { (void)settle(shipped, campaign, {9, 0}, race(1)); }));
    auto left = race(1);
    left.finished = false;
    CHECK(throws([&] { (void)settle(shipped, campaign, {0, 0}, left); }));
    CHECK(campaign == before);
    // Money has an end.
    campaign.credits = credit_limit - 10;
    CHECK(settle(shipped, campaign, {0, 0}, race(1)).credits == credit_limit);
}

// The same world has the same opponents, whatever has happened before and
// whatever the player drives. Only their paint makes room for the player's.
void opponents() {
    std::int64_t before = 0;
    for (const auto ref : all(content())) {
        const auto &world = *find(content(), ref);
        const auto one = make_opponents(world.opponents, 0), two = make_opponents(world.opponents, 5);
        CHECK(one.size() == 7 && two.size() == 7);
        std::set<std::uint32_t> paints, names;
        std::int64_t cars = 0;
        for (std::size_t i = 0; i < one.size(); ++i) {
            CHECK(one[i].participant_slot == i + 1U && one[i].model_index == two[i].model_index);
            CHECK(one[i].profile_id == two[i].profile_id && one[i].front_ids == two[i].front_ids);
            CHECK(one[i].motor == two[i].motor);
            // Everybody can shoot, as nearly everybody in the Championship.
            CHECK(one[i].front_ids[0] >= 0 && one[i].front_levels[0] >= 1);
            CHECK(one[i].initial_money >= static_cast<std::uint32_t>(content().starting_money));
            paints.insert(one[i].paint_variant);
            names.insert(one[i].profile_id);
            cars += static_cast<std::int64_t>(one[i].model_index);
            CHECK(two[i].paint_variant != 5U);
        }
        CHECK(paints.size() == 7 && !paints.contains(0) && names.size() == 7);
        // From league to league they get stronger.
        CHECK(world.opponents.budget >= before);
        before = world.opponents.budget;
        if (ref == WorldRef{7, 4}) CHECK(cars >= 7 * 5);
    }
}

void lap_clock() {
    LapClock clock;
    const auto until = [&](int laps, int from, int to) {
        for (int tick = from; tick <= to; ++tick) clock.step(laps, tick);
    };
    until(-1, 0, 100); // up to the line
    CHECK(clock.best() == 0);
    until(0, 101, 3000);
    until(1, 3001, 5800);
    CHECK(clock.best() == 2900);
    until(2, 5801, 9000);
    CHECK(clock.best() == 2800);
    until(2, 9001, 9500);
    until(3, 9501, 9501);
    CHECK(clock.best() == 2800);
    // Only a lap that the race has counted is a lap.
    until(2, 9502, 9510);
    until(3, 9511, 9511);
    CHECK(clock.best() == 2800);
    clock.restart();
    CHECK(clock.best() == 0);
}

} // namespace

int main() {
    return run_checks([] {
        shipped_content();
        bad_content();
        objectives();
        whole_campaign(content());
        whole_campaign(with_extra_league());
        a_league_is_added();
        a_world_is_added();
        records();
        refused();
        opponents();
        lap_clock();
    });
}
