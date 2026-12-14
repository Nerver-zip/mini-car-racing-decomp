#include "mcr/app/championship_viewports.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/frontend_profile.hpp"
#include "mcr/app/race_session.hpp"

#include <array>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <string_view>

namespace {
using namespace mcr::app;
using namespace mcr::simulation;
using A = FrontendAction;
using S = FrontendScreen;

#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

// Prepared finishing order. All subsequent results, menus and promotions use
// production code. This test does not drive the cars or simulate original input.
void finish(RaceSession& session, FrontendNavigationState& state, std::size_t first) {
    auto launch = session.prepare(state);
    CHECK(launch.record.championship && !launch.time_trial() && !launch.fun());
    if (state.split_championship && state.championship_league > 0) {
        CHECK(launch.record.local_inputs[0].race_row == 1);
        CHECK(launch.record.local_inputs[0].profile_slot == 1);
        CHECK(launch.record.local_inputs[1].race_row == championship_no_driver);
        const auto views = championship_viewports(launch.record.local_inputs);
        CHECK(views && views->count == 1 && views->players[0].race_row == 1);
        CHECK(views->players[0].target.world_height == 460);
        CHECK(launch.record.championship->participants[0].cpu.has_value());
        CHECK(!launch.record.championship->participants[1].cpu.has_value());
    }
    CHECK(launch.course == championship_course(state.championship_league, state.championship_race));
    auto& game = *launch.record.championship;
    std::array<bool, 8> cpu{};
    for (std::size_t i = 0; i < 8; ++i) cpu[i] = !game.progress.human[i];
    VersusResults results(cpu);
    for (std::size_t place = 0; place < 8; ++place) {
        const auto id = (place + first) % 8;
        game.starts.slots[id] = place;
        const auto award = results.award({id, place, cpu[id]}, id == first ? 2 : 0);
        launch.record.circuit_finish.push_back({id, award, "CPU"});
    }
    auto outcome = session.complete(state, std::move(launch), RaceExit::finished);
    CHECK(outcome.keep_running && !outcome.save_profile && state.screen == S::race_results);
    CHECK(outcome.settled_accounts && outcome.settled_accounts->at(first).points ==
          int(state.post_race.race * 1000));
    CHECK(state.post_race.rows.size() == 8 && state.post_race.rows[0].total == 1800);
    CHECK(state.post_race.rows[0].participant == first);
    if (state.split_championship && state.post_race.league > 0)
        CHECK(state.post_race.rows.back().participant == 0 && state.post_race.rows.back().name == "CPU");
    (void)apply_frontend_action(state, A::championship_results_ok);
    CHECK(state.screen == S::overall_rating);
    CHECK(state.post_race.rows[0].points == int(state.post_race.race * 1000));
}

// Branch from the same on-disk promotion as the ordinary Load route.
void check_overwrite(FrontendNavigationState setup, mcr::formats::AsphaltDuellSaveFile file) {
    const auto act = [&](A action) { return apply_frontend_action(setup, action); };
    auto expected = file.bytes();
    (void)act(A::select_new_championship);
    (void)act(A::confirm_single_player_setup);
    CHECK(setup.screen == S::savegame_lost_confirmation);
    (void)act(A::confirm_prompt_no);
    CHECK(setup.screen == S::single_player_setup);
    store_frontend_profile(setup, file);
    CHECK(file.bytes() == expected);
    (void)act(A::confirm_single_player_setup);
    (void)act(A::confirm_prompt_yes);
    CHECK(setup.screen == S::championship_options);
    store_frontend_profile(setup, file);
    expected[mcr::formats::asphalt_duell_profile_record_offset + 0x7e] = std::byte{};
    CHECK(file.bytes() == expected && !file.has_championship(0));
}

void check_loss(FrontendNavigationState loaded, mcr::formats::AsphaltDuellSaveFile file) {
    const auto before = file.bytes();
    RaceSession session;
    session.begin_championship(loaded, 10000);
    for (int race = 0; race < 10; ++race) {
        (void)apply_frontend_action(loaded, A::start_championship);
        finish(session, loaded, 1); // Participant 0 places last.
        CHECK(!loaded.post_race.promotion);
        (void)apply_frontend_action(loaded, A::overall_rating_ok);
        CHECK(loaded.screen == (race == 9 ? S::not_qualified : S::championship_menu));
        store_frontend_profile(loaded, file);
        CHECK(file.bytes() == before);
    }
    (void)apply_frontend_action(loaded, A::not_qualified_ok);
    CHECK(loaded.screen == S::main_menu && !loaded.post_race.ending_playbacks);
    store_frontend_profile(loaded, file);
    CHECK(file.bytes() == before);
}

void run(bool local, int emit_league = 0) {
    FrontendNavigationState state;
    state.driver_names = {"Alpha", "Bravo"};
    state.selected_driver_slot = 0;
    state.other_player_slots[0] = 1;
    state.player_emblems = {0, 1, 2, 3};
    state.local_player_count = local ? 2 : 1;
    state.split_championship = local;
    state.screen = S::championship_options;
    const auto act = [&](A action) { return apply_frontend_action(state, action); };
    (void)act(A::select_championship_easy);
    (void)act(A::confirm_championship_options);
    RaceSession session;
    session.begin_championship(state, 10000);
    for (unsigned index = 0; index < 80; ++index) {
        for (unsigned seat = 0; seat < state.local_player_count; ++seat) {
            if (index == 0) (void)act(A::buy_selected_vehicle);
            CHECK(state.screen == S::championship_menu && state.local_turn == seat);
            CHECK(state.championship_race == index % 10 && state.championship_league == index / 10);
            const auto transition = act(A::start_championship);
            if (seat + 1 == state.local_player_count)
                CHECK(transition.effect == FrontendEffect::launch_championship);
        }
        CHECK(state.screen == S::championship_race);
        if (index == 0 || index == 10) {
            const auto before = session.championship()->objects_rng;
            const auto cpu_before = session.championship()->progress.ledger[7].credits;
            const auto turn = state.local_turn;
            const auto credits = state.championship_credits;
            auto failed = session.prepare(state);
            auto& game = *failed.record.championship;
            ++game.objects_rng;
            game.progress.ledger[7].credits = -1;
            const auto outcome = session.complete(state, std::move(failed), RaceExit::failed);
            CHECK(outcome.keep_running && !outcome.save_profile && !outcome.settled_accounts);
            CHECK(state.screen == S::championship_menu && state.local_turn == turn);
            CHECK(state.championship_credits == credits && state.championship_race == 0);
            CHECK(session.championship()->objects_rng == before);
            CHECK(session.championship()->progress.ledger[7].credits == cpu_before);
            CHECK(act(A::start_championship).effect == FrontendEffect::launch_championship);
        }
        finish(session, state, local ? 1 : 0);
        CHECK(state.post_race.rows[0].name == (local ? "Bravo" : "Alpha"));
        CHECK(state.post_race.league == index / 10);
        const bool promote = index % 10 == 9 && index < 79;
        CHECK(state.post_race.promotion.has_value() == (promote && !local));
        (void)act(A::overall_rating_ok);
        if (index == 9 && local) {
            CHECK(state.screen == S::not_qualified && state.post_race.eliminated.front() == "Alpha");
            (void)act(A::not_qualified_ok);
            CHECK(state.local_player_count == 1 && frontend_active_driver_slot(state) == 1);
            CHECK(state.selected_driver_slot == 0);
        }
        if (promote) {
            CHECK(state.screen == S::new_league);
            if (!local) {
                const auto& saved = state.saved_championships[0];
                CHECK(saved.promoted && saved.roster && saved.roster->order[0] == 0);
                CHECK(saved.league == index / 10 + 1);
                auto file = mcr::formats::AsphaltDuellSaveFile::defaults(0);
                store_frontend_profile(state, file);
                CHECK(file.championship(0) == saved.roster);
                FrontendNavigationState loaded;
                load_frontend_profile(file, loaded);
                loaded.screen = S::main_menu;
                (void)apply_frontend_action(loaded, A::open_single_player);
                (void)apply_frontend_action(loaded, A::confirm_selected_driver);
                CHECK(loaded.screen == S::single_player_setup);
                CHECK(loaded.single_player_choice == SinglePlayerChoice::load_championship);
                CHECK(loaded.player_emblems[0] == saved.emblem);
                check_overwrite(loaded, file);
                (void)apply_frontend_action(loaded, A::confirm_single_player_setup);
                CHECK(loaded.screen == S::championship_menu);
                check_loss(loaded, file);
                const auto restored = ChampionshipSession::restore(loaded, 10000);
                CHECK(restored.snapshot() == *saved.roster);
                RaceSession resumed;
                resumed.begin_championship(loaded, 10000);
                (void)apply_frontend_action(loaded, A::start_championship);
                auto launch = resumed.prepare(loaded);
                CHECK(launch.course == saved.league * 5U);
                CHECK(launch.record.championship->progress.ledger[0].credits == saved.credits);
                for (std::size_t i = 1; i < 8; ++i) {
                    const auto& cpu = launch.record.championship->participants[i].cpu;
                    CHECK(cpu && cpu->profile_id == unsigned(saved.roster->driver_ids[i]));
                }
                const auto before = file.bytes();
                (void)resumed.complete(loaded, std::move(launch), RaceExit::window_closed);
                store_frontend_profile(loaded, file);
                CHECK(file.bytes() == before);
                if (emit_league == saved.league) {
                    const auto& bytes = file.bytes();
                    std::cout.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
                    return;
                }
            }
            (void)act(A::new_league_ok);
        }
        if (local) CHECK(!state.saved_championships[0].present);
        if (index == 79) {
            CHECK(state.screen == S::main_menu && state.post_race.ending_playbacks == 1);
            if (!local) CHECK(state.saved_championships[0].league == 7);
        } else {
            CHECK(state.screen == S::championship_menu && state.local_turn == 0);
            if (!local || index >= 9) {
                CHECK(state.championship_credits == 1700 + int(index + 1) * 1800);
                CHECK(state.championship_points[0] == int((index + 1) % 10) * 1000);
            }
        }
    }
}
} // namespace

int main(int argc, char** argv) try {
    if (argc != 1) {
        CHECK(argc == 3 && std::string_view(argv[1]) == "--snapshot");
        const auto league = std::stoi(argv[2]);
        CHECK(league > 0 && league < 8);
        run(false, league);
        return 0;
    }
    run(false);
    run(true);
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
