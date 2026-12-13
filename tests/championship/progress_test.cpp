#include "mcr/simulation/championship_progress.hpp"

#include <array>
#include <iostream>
#include <stdexcept>

using namespace mcr::simulation;

#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

int main() try {
    constexpr std::array<std::int32_t, 8> scores{0, 3, 4, 3, 0, -1, 0, 3};
    static_assert(championship_rank(scores, 0) == 5 && championship_rank(scores, 3) == 3);
    // Each ten-race cycle returns to index zero. A winning tie advances
    // every participant and therefore consumes no new profile IDs.
    ChampionshipProgress single;
    single.next_profile = 63;
    single.starting_money = 11500;
    for (unsigned race = 0; race < 80; ++race) {
        CHECK(single.league == race / 10 && single.race == race % 10);
        for (auto& row : single.ledger) {
            row.credits += 500;
            row.points += 600;
            row.cumulative_fields[3] += 600;
        }
        auto transition = advance_championship(single, {});
        const bool promotion = race % 10 == 9 && race < 79;
        CHECK(transition.save == promotion);
        CHECK(transition.outcome == (race == 79 ? ChampionshipOutcome::winner :
              promotion ? ChampionshipOutcome::promotion : ChampionshipOutcome::next_race));
        CHECK(single.next_profile == 63 && single.ledger[0].credits == int(race + 1) * 500);
        CHECK(single.ledger[0].points == (promotion ? 0 : int(race % 10 + 1) * 600));
        CHECK(single.ledger[0].cumulative_fields[3] == single.ledger[0].points);
    }
    bool rejected = false;
    try { (void)advance_championship(single, {}); }
    catch (const std::invalid_argument&) { rejected = true; }
    CHECK(rejected);

    ChampionshipProgress local;
    local.mode = ChampionshipMode::local;
    local.difficulty = CpuDifficulty::medium;
    local.next_profile = 63;
    local.starting_money = 11500;
    local.race = 9;
    local.human[1] = true;
    local.ledger[0].points = 1799;
    local.ledger[1].points = 1800;
    local.ledger[1].credits = 20001;
    local.ledger[3].points = 2000;
    local.ledger[3].credits = 20002;
    const auto partial = advance_championship(local, {0, 10000, 0, 30000});
    CHECK(partial.outcome == ChampionshipOutcome::promotion && !partial.save);
    CHECK(partial.eliminated_humans[0] && !partial.eliminated_humans[1]);
    CHECK(!local.human[0] && local.human[1] && local.ledger[1].credits == 20001);
    CHECK(partial.replacement_profiles[0] == 63 && partial.replacement_profiles[1] == -1);
    CHECK(partial.replacement_profiles[2] == 0 && local.next_profile == 5);
    CHECK(partial.replacement_budget == 26000 && local.ledger[0].credits == 26000);
    local.race = 9;
    const auto loss = advance_championship(local, {});
    CHECK(loss.outcome == ChampionshipOutcome::eliminated && !loss.save);
    CHECK(loss.replacement_budget == 11500 && loss.eliminated_humans[1]);

    ChampionshipProgress moon;
    moon.mode = ChampionshipMode::local;
    moon.league = 7;
    moon.race = 9;
    moon.human[3] = true;
    moon.ledger[0].points = 700;
    moon.ledger[1].points = moon.ledger[3].points = 800;
    auto final = advance_championship(moon, {});
    CHECK(final.outcome == ChampionshipOutcome::winner && !final.save);
    CHECK(final.qualified[3] && final.eliminated_humans[0] && moon.next_profile == 0);
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
