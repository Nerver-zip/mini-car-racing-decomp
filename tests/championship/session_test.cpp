#include "mcr/app/championship_session.hpp"
#include "mcr/app/frontend_profile.hpp"

#include <array>
#include <iostream>
#include <stdexcept>

#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

int main() try {
    using namespace mcr::app;
    using namespace mcr::simulation;
    FrontendNavigationState state;
    state.driver_names = {"Alpha", "Bravo", "Charlie", "Delta"};
    state.other_player_slots = {1, 2, 3};
    state.player_emblems = {2, 3, 4, 5};
    for (unsigned difficulty = 0; difficulty < 3; ++difficulty) {
        state.championship_difficulty = static_cast<ChampionshipDifficulty>(difficulty + 1);
        for (unsigned players = 1; players <= 4; ++players) {
            state.local_player_count = static_cast<std::uint8_t>(players);
            state.split_championship = players > 1;
            auto game = ChampionshipSession::create(state, 10000);
            CHECK(game.course() == 0);
            game.prepare_cpus();
            CHECK(game.progress.next_profile == difficulty * 11 + 8 - players);
            std::array<bool, 13> used{};
            for (unsigned i = 0; i < 8; ++i) {
                const auto& p = game.participants[i];
                CHECK(!used.at(p.paint));
                used[p.paint] = true;
                CHECK(game.progress.human[i] == (i < players));
                if (i < players) {
                    CHECK(p.driver_slot == i && !p.cpu);
                    CHECK(game.progress.ledger[i].credits == 11500);
                } else {
                    CHECK(p.cpu && p.cpu->participant_slot == i);
                    CHECK(p.cpu->profile_id == difficulty * 11 + i - players);
                    CHECK(p.cpu->profile_draws.empty() && !p.cpu->purchase_draws.empty());
                    CHECK(p.cpu->credits == game.progress.ledger[i].credits);
                }
            }
            for (unsigned race = 0; race < 9; ++race) {
                CHECK(game.advance().outcome == ChampionshipOutcome::next_race);
                CHECK(game.course() == (race + 1) % 5);
            }
            game.progress.ledger[0].points = 3000;
            game.progress.ledger[0].credits = 12345;
            for (unsigned i = 1; i < 8; ++i)
                game.progress.ledger[i].points = 10 * int(i);
            const auto prior_cursor = game.paint_cursor;
            auto result = game.advance();
            CHECK(game.paint_cursor != prior_cursor);
            used.fill(false);
            for (const auto& p : game.participants) {
                CHECK(!used.at(p.paint));
                used[p.paint] = true;
            }
            CHECK(result.outcome == ChampionshipOutcome::promotion && game.course() == 5);
            CHECK(result.save == (players == 1));
            CHECK(game.progress.ledger[0].credits == 12345 && !game.participants[0].cpu);
            CHECK(game.participants[1].cpu && game.participants[1].cpu->participant_slot == 1);
            if (players != 1) {
                CHECK(result.eliminated_humans[1]);
                continue;
            }
            auto snapshot = game.snapshot();
            CHECK(snapshot.valid() && snapshot.money[0] == 12345 && snapshot.league == 1);
            CHECK(snapshot.driver_ids[1] == result.replacement_profiles[1]);
            CHECK(snapshot.driver_ids[7] == int(difficulty * 11 + 6));
            CHECK(stage_championship_promotion(state, snapshot));
            auto file = mcr::formats::AsphaltDuellSaveFile::defaults(0);
            store_frontend_profile(state, file);
            CHECK(file.championship(0) == snapshot);
        }
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
