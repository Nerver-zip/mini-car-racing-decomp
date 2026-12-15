#include "mcr/app/race_session.hpp"

#include "mcr/app/frontend_navigation.hpp"
#include "mcr/simulation/fun_mode_limit.hpp"

#include <array>
#include <cstdint>
#include <exception>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>

namespace {
using namespace mcr::app;
using namespace mcr::simulation;

void check(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}

void time_trial() {
    RaceSession session;
    FrontendNavigationState state;
    state.selected_driver_slot = 1;
    state.driver_names[1] = "Pilot";
    state.driver_binding_sets[1] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    state.selected_vehicle = 6;
    state.selected_course = 34;
    state.course_record_ticks[34] = 2350;
    state.player_emblems[0] = 12;
    state.car_graphics_quality = CarGraphicsQuality::excellent;
    state.realistic_car_shadow = true;

    auto race = session.prepare(state);
    check(race.time_trial() && race.course == 34 && race.model == 6 && race.paint == 12,
          "Time Trial selection");
    check(race.master_volume == 100 && race.car_graphics == CarGraphicsQuality::excellent &&
              race.realistic_car_shadow,
          "display and mixer choices");
    const auto &r = race.record;
    check(r.drive_scancodes == std::array<std::uint16_t, 4>{1, 4, 2, 3} &&
              r.fun_front_scancodes == std::array<std::uint16_t, 3>{7, 8, 9} &&
              r.fun_rear_scancode == 6 && r.fun_extra_scancode == 5,
          "pilot binding order");
    check(r.best_ticks == 2350 && !r.fun_loadout && !r.versus, "initial record");

    // The player can beat the record, retry, and cancel the second attempt.
    race.record.improved = true;
    race.record.best_ticks = 2201;
    const auto outcome = session.complete(state, std::move(race), RaceExit::cancelled);
    check(outcome.keep_running && outcome.save_profile &&
              state.screen == FrontendScreen::course_selector &&
              state.course_record_ticks[34] == 2201 && state.course_record_drivers[34] == "Pilot",
          "record survives cancellation");
    for (const auto exit : {RaceExit::finished, RaceExit::failed, RaceExit::window_closed}) {
        const auto next = session.complete(state, session.prepare(state), exit);
        check(next.keep_running == (exit != RaceExit::window_closed) && !next.save_profile,
              "finish versus leaving the application");
        if (exit == RaceExit::failed)
            check(state.screen == FrontendScreen::course_selector, "failed Time Trial retry");
    }
}

void fun_return() {
    RaceSession session;
    FrontendNavigationState state;
    state.local_mode_session = true;
    state.split_screen_mode = SplitScreenMode::fun;
    state.selected_fun_track = 10;
    state.fun_time_limit = true;
    state.fun_limit = 3;
    state.loadout.motor = 2;
    state.loadout.back = {3, 2};
    auto race = session.prepare(state);
    check(race.fun() && race.course == 51 && !race.record.best_ticks &&
              race.record.fun_session->participants == 1 && race.record.fun_loadout &&
              race.record.fun_equipment &&
              race.record.fun_session->limit_kind == FunLimitKind::minutes &&
              race.record.fun_session->limit == 3 && race.record.fun_loadout->motor == 2 &&
              race.record.fun_equipment->rear_remaining == 2,
          "Fun world, limit and equipment");
    race.record.fun_standings = {{1, 9, 4, 2, 1, {-2, 4}}, {0, 2, 3, 1, 2, {3, -1}}};
    const auto result = session.complete(state, std::move(race), RaceExit::finished);
    const auto &report = state.post_race;
    check(result.keep_running && !result.save_profile && report.fun_deathmatch_result &&
              report.fun_result && report.rows.size() == 2 &&
              report.rows[0].name == "Participant 2" && report.rows[1].name == "Player" &&
              report.rows[0].total == 2 && report.rows[0].eliminations_by_rank.at(1) == 4 &&
              report.rows[1].eliminations_by_rank.at(1) == -1 && report.rows[1].total == 2 &&
              report.rows[1].rank == 2 && report.rows[1].points == 2,
          "Fun standings and eliminations");
    (void)apply_frontend_action(state, FrontendAction::championship_results_ok);
    (void)apply_frontend_action(state, FrontendAction::overall_rating_ok);
    check(state.screen == FrontendScreen::course_selector && report.rows.empty(),
          "Fun returns to course selection");
    const auto cancelled = session.complete(state, session.prepare(state), RaceExit::cancelled);
    check(cancelled.keep_running && state.screen == FrontendScreen::course_selector,
          "Fun cancellation without standings");
    const auto failure = session.complete(state, session.prepare(state), RaceExit::failed);
    check(failure.keep_running && !failure.save_profile &&
              state.screen == FrontendScreen::course_selector,
          "failed Fun race returns to the course picker");
}

void versus_rematch() {
    RaceSession session;
    FrontendNavigationState state;
    state.local_mode_session = true;
    state.split_screen_mode = SplitScreenMode::versus;
    state.versus_computer = 7;
    state.versus_difficulty = ChampionshipDifficulty::easy;
    state.versus_money_step = 1;
    state.versus_laps = 3;
    state.player_emblems[0] = 1;
    state.championship_credits = 1200;
    session.begin_versus(state, 10000);
    state.loadout.armor = 4; // bought after the roster was selected
    auto broken = session.prepare(state);
    broken.record.versus->objects_rng = 9;
    const auto credits = broken.record.versus->roster.computers[0].credits;
    ++broken.record.versus->roster.computers[0].credits;
    auto stale = broken;
    const auto failure = session.complete(state, std::move(broken), RaceExit::failed);
    check(failure.keep_running && !failure.save_profile &&
              state.screen == FrontendScreen::course_selector && session.versus() &&
              session.versus()->objects_rng == 383362357U &&
              session.versus()->roster.computers[0].credits == credits,
          "failed Versus launch must preserve the roster and RNG");
    auto race = session.prepare(state);
    try {
        (void)session.complete(state, std::move(stale), RaceExit::cancelled);
        check(false, "accepted a stale launch");
    } catch (const std::logic_error &) {}
    check(race.record.versus && race.record.fun_loadout,
          "the active race owns the working Versus roster and player loadout");
    auto &settings = *race.record.versus;
    check(!race.fun() && !race.time_trial() && settings.money == 11000 &&
              settings.difficulty == CpuDifficulty::easy && settings.laps == 3 &&
              race.record.fun_loadout->armor == 4,
          "Versus launch");
    check(settings.roster.computers.size() == 7 && settings.objects_rng == 383362357U &&
              settings.roster.computers[0].profile_id == 24 &&
              settings.roster.computers[0].paint_variant == 2 &&
              settings.roster.computers[0].vehicle_resource_id == 268,
          "setup stream and CPU paint skip the human emblem");

    // The race settled these fields before returning to the menu.
    settings.objects_rng = 0x12345678;
    settings.starts.slots[1] = 0;
    settings.starts.slots[0] = 1;
    settings.roster.computers[0].credits = 27;
    race.record.circuit_finish = {{1, {0, 0, 0, 1600, 1000}, "CPU 1"},
                                 {0, {2, 1, 300, 1400, 600}, ""}};
    auto duplicate = race;
    const auto result = session.complete(state, std::move(race), RaceExit::finished);
    try {
        (void)session.complete(state, std::move(duplicate), RaceExit::finished);
        check(false, "awarded a completed race twice");
    } catch (const std::logic_error &) {}
    check(result.keep_running && !result.save_profile && state.post_race.race == 1 &&
              state.post_race.versus_result && state.post_race.rows.size() == 2 &&
              state.post_race.rows[0].name == "CPU 1" && state.post_race.rows[0].emblem == 2 &&
              state.post_race.rows[1].accidents == 1 && state.post_race.rows[1].kills == 2 &&
              state.championship_credits == 2900 && session.versus() &&
              session.versus()->roster.computers.at(0).credits == 27,
          "per-participant results, pay player once");
    (void)apply_frontend_action(state, FrontendAction::championship_results_ok);
    (void)apply_frontend_action(state, FrontendAction::overall_rating_ok);
    check(state.screen == FrontendScreen::championship_menu && state.post_race.rows.empty(),
          "Versus ratings return to the game menu");
    auto again = session.prepare(state);
    check(again.record.versus && again.record.versus->points[1] == 1000 &&
              again.record.versus->points[0] == 600 &&
              again.record.versus->objects_rng == 0x12345678 &&
              again.record.versus->starts.slots[0] == 1 && again.record.circuit_finish.empty(),
          "rematch carries grid, scores and object RNG but clears result rows");
    again.record.circuit_finish = {{0, {0, 0, 0, 1600, 1000}, ""},
                                  {1, {0, 0, 0, 1400, 600}, "CPU 1"}};
    (void)session.complete(state, std::move(again), RaceExit::finished);
    (void)apply_frontend_action(state, FrontendAction::championship_results_ok);
    check(state.post_race.race == 2 && state.post_race.rows.size() == 2 &&
              state.post_race.rows[0].participant == 0 && state.post_race.rows[0].points == 1600 &&
              state.post_race.rows[1].points == 1600 && state.championship_credits == 4500,
          "cumulative rating");
    (void)apply_frontend_action(state, FrontendAction::overall_rating_ok);
    auto cancelled = session.prepare(state);
    cancelled.record.circuit_finish = {{1, {0, 0, 0, 1600, 1000}, "CPU 1"},
                                       {0, {0, 0, 0, 1400, 600}, ""}};
    (void)session.complete(state, std::move(cancelled), RaceExit::cancelled);
    check(state.screen == FrontendScreen::race_results && session.versus() &&
              session.versus()->races == 3 && state.championship_credits == 5900 &&
              state.post_race.rows.at(0).participant == 1,
          "cancel awards the cached interrupted order once");
    (void)apply_frontend_action(state, FrontendAction::championship_results_ok);
    (void)apply_frontend_action(state, FrontendAction::overall_rating_ok);
    check(state.screen == FrontendScreen::championship_menu && state.championship_credits == 5900,
          "rating acknowledgement must not award the race twice");

    state.versus_computer = 0;
    state.championship_credits = std::numeric_limits<std::int32_t>::max();
    session.begin_versus(state, 0);
    auto fresh = session.prepare(state);
    check(fresh.record.versus && fresh.record.versus->seed == 0 &&
              fresh.record.versus->races == 0 && fresh.record.versus->roster.computers.empty(),
          "fresh roster with literal zero seed");
    fresh.record.circuit_finish = {{0, {0, 0, 1, 0, 0}, ""}};
    (void)session.complete(state, std::move(fresh), RaceExit::finished);
    check(state.championship_credits == std::numeric_limits<std::int32_t>::min(),
          "32-bit award wrap");
}
} // namespace

int main() try {
    time_trial();
    fun_return();
    versus_rematch();
    return 0;
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}
