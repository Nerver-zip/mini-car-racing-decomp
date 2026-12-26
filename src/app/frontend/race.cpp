#include "race.hpp"
#include "screen.hpp"

#include "mcr/app/frontend_state.hpp"
#include "mcr/app/native_race_viewer.hpp"
#include "mcr/simulation/fun_mode_limit.hpp"
#include "mcr/simulation/fun_mode_score.hpp"
#include "mcr/simulation/fun_mode_session.hpp"

#include <SDL3/SDL.h>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace mcr::app::frontend {
namespace {

// Keep environment overrides and diagnostic output out of the portable session.
void set_fun_fixture(simulation::FunModeSessionConfig &game) {
    if (!std::getenv("MCR_QA_FUN_FINISH_FIXTURE")) return;
    game.limit = 1;
    if (game.mode == simulation::FunMode::deathmatch ||
        std::getenv("MCR_QA_FUN_TIMED_FINISH_FIXTURE"))
        game.limit_kind = simulation::FunLimitKind::minutes;
}

void log_standings(const FrontendRaceRecord &record) {
    if (!std::getenv("MCR_QA_FUN_FINISH_FIXTURE") && !std::getenv("MCR_QA_FUN_TELEMETRY")) return;
    for (const auto &standing : record.fun_standings) {
        if (standing.participant == 0)
            std::cout << "fun_qa_result score=" << standing.score
                      << " self_destructions=" << standing.self_destructions << std::endl;
        std::cout << "fun_qa_standing participant=" << standing.participant
                  << " rank=" << standing.rank << " score=" << standing.score
                  << " eliminations=" << standing.eliminations
                  << " self_destructions=" << standing.self_destructions << std::endl;
    }
}

void log_awards(const FrontendNavigationState &state, const VersusSettings &session) {
    if (!std::getenv("MCR_QA_VERSUS_LOG")) return;
    for (const auto &row : state.post_race.rows) {
        const auto credits = row.participant == 0
                                 ? state.championship_credits
                                 : session.roster.computers.at(row.participant - 1).credits;
        std::cout << "versus_result id=" << row.participant << " extras=" << row.extras
                  << " total=" << row.total << " points=" << row.rating_points
                  << " credits=" << credits << std::endl;
    }
}

void log_championship(const FrontendNavigationState &state, const RaceReturn &outcome) {
    if (!outcome.settled_accounts || !std::getenv("MCR_QA_CHAMPIONSHIP_LOG")) return;
    // The next league may already have replaced some of the participants.
    // Sample the accounts that supplied the panel, before its first redraw.
    for (const auto &row : state.post_race.rows) {
        const auto &account = outcome.settled_accounts->at(row.participant);
        std::cout << "championship_result " << row.participant << ',' << row.kills << ','
                  << row.accidents << ',' << row.extras << ',' << row.rank << ',' << row.total
                  << ',' << row.points << ',' << account.credits << ',' << account.points;
        for (const auto field : account.cumulative_fields) std::cout << ',' << field;
        std::cout << '\n';
    }
    std::cout.flush();
}

void log_world(const FrontendNavigationState &state, const RaceReturn &outcome) {
    if (!outcome.world || !std::getenv("MCR_QA_WORLD_TOUR_LOG")) return;
    const auto &settled = *outcome.world;
    const auto &race = settled.outcome;
    std::cout << "world_tour_result league=" << int{settled.world.league}
              << " world=" << int{settled.world.world} << " place=" << int{race.place}
              << " race_ticks=" << race.race_ticks << " best_lap=" << race.best_lap
              << " earnings=" << race.earnings() << " met=" << settled.objective_met
              << " first=" << settled.first_completion << " paid=" << settled.paid()
              << " credits=" << state.championship_credits << std::endl;
}

} // namespace

std::uint32_t versus_seed() {
    if (const auto *text = std::getenv("MCR_QA_VERSUS_SEED")) {
        const auto *end = text + std::char_traits<char>::length(text);
        std::uint32_t seed{};
        const auto parsed = std::from_chars(text, end, seed);
        if (parsed.ec != std::errc{} || parsed.ptr != end)
            throw std::invalid_argument("invalid QA Versus seed");
        return seed;
    }
    return static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

RaceReturn play_race(FrontendNavigationState &state, RaceSession &races, StatsKeeper *stats,
                     const GameFiles &files, const Screen &screen,
                     const RuntimeEnhancements &runtime,
                     mcr::platform::SdlGamepads *gamepads,
                     ReviewSession *review,
                     race::ReviewFrameWriter *review_writer) {
    SDL_Window *window = screen.window();
    auto race = races.prepare(state);
    race.runtime = runtime;
    if (race.fun()) {
        set_fun_fixture(*race.record.fun_session);
        (void)SDL_SetWindowTitle(window, "Asphalt Duell - Fun practice (partial rules)");
    }
    // The statistics know the original's courses only.
    auto watch = stats && stats->collecting() && !race.experimental
                     ? make_race_stats(race, state.selected_driver_slot)
                     : std::nullopt;
    race.record.stats = watch ? &*watch : nullptr;
    const auto exit = run_frontend_race(files, race, window, screen.output(), gamepads,
                                        review, review_writer);
    if (race.fun()) {
        (void)SDL_SetWindowTitle(window, "Asphalt Duell");
        if (exit == RaceExit::finished || exit == RaceExit::cancelled) log_standings(race.record);
    }
    const bool awards = race.record.versus && (exit == RaceExit::finished || exit == RaceExit::cancelled);
    const auto pay = watch ? stat_pay(race, watch->seats(), exit, state.championship_credits)
                           : StatPay{};
    const auto outcome = races.complete(state, std::move(race), exit);
    if (watch)
        stats->raced(state, watch->finish(), pay, state.post_race,
                     outcome.world ? &*outcome.world : nullptr);
    if (awards) log_awards(state, *races.versus());
    log_championship(state, outcome);
    log_world(state, outcome);
    return outcome;
}

} // namespace mcr::app::frontend
