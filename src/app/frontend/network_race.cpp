#include "race.hpp"
#include "screen.hpp"

#include "mcr/app/lan_drive.hpp"
#include "mcr/app/native_race_viewer.hpp"
#include "mcr/simulation/deterministic_math.hpp"
#include "network.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string_view>

namespace mcr::app::frontend {
namespace {
using lan::Phase;
using lan::Reason;

// Leave an observable interval for the isolated application tests to
// close, suspend or terminate one process before it declares itself loaded
// or votes on a result. This changes scheduling only and is opt-in.
bool closing(NetworkGame &network, const FrontendNavigationState &state, const char *stage) {
    if (const auto *delay = std::getenv("MCR_LAN_QA_DELAY");
        delay && std::getenv("MCR_LAN_TRACE") && std::string_view(delay) == stage) {
        network.trace(state, stage);
        const auto until = SDL_GetTicks() + 3000;
        while (SDL_GetTicks() < until && network.session.phase() != Phase::closed) {
            network.endpoint.pump();
            SDL_PumpEvents();
            if (SDL_HasEvent(SDL_EVENT_QUIT) || SDL_HasEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED))
                return true;
            SDL_Delay(8);
        }
    }
    SDL_PumpEvents();
    return SDL_HasEvent(SDL_EVENT_QUIT) || SDL_HasEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED);
}

void receipt(const lan::Session &session, const PostRaceReport &report, lan::Digest ledger,
             const RaceReturn &accounting) {
    const char *path = std::getenv("MCR_LAN_JOURNAL");
    if (!path)
        return;
    std::ofstream log(path, std::ios::app);
    if (accounting.settled_accounts) {
        for (std::size_t i = 0; i < accounting.settled_accounts->size(); ++i) {
            const auto &account = accounting.settled_accounts->at(i);
            log << "Z " << i << ' ' << account.credits << ' ' << account.points;
            for (auto field : account.cumulative_fields)
                log << ' ' << field;
            log << '\n';
        }
    }
    for (const auto &row : report.rows)
        log << "A " << row.participant << ' ' << +row.emblem << ' ' << row.kills << ' '
            << row.accidents << ' ' << row.extras << ' ' << row.rank << ' ' << row.total << ' '
            << row.points << ' ' << row.rating_points << '\n';
    log << "L " << session.round() << ' ' << session.stats().consumed << ' ' << ledger << ' '
        << session.stats().peak_windows << ' ' << session.stats().peak_output << '\n';
}
} // namespace

RaceReturn
play_network(FrontendNavigationState &state, RaceSession &races, NetworkGame &network,
             StatsKeeper *stats, const GameFiles &files, const Screen &screen,
             const std::function<NativeDrivePauseChoice(const render::FrontendBackdrop &)> &panel,
             const RuntimeEnhancements &runtime,
             mcr::platform::SdlGamepads *gamepads) {
    auto &session = network.session;
    std::optional<RaceStats> watch;
    // The race ends without a result that everyone agreed on.
    const auto unsettled = [&](RaceReturn outcome) {
        if (watch) stats->raced(state, watch->finish(false), {}, {});
        watch.reset();
        return outcome;
    };
    const auto abort = [&](Reason reason) {
        if (state.lan.live)
            network.stop(state, session.phase() == Phase::closed ? session.reason() : reason);
        return unsettled({true, false});
    };
    // Loading, racing and settling compute the same on every processor.
    const simulation::dmath::PortableTrigonometry shared;
    try {
        // Prepare and settle on a copy. No participant, currency, CPU queue,
        // next grid or campaign changes until every peer agrees on the vote.
        RaceSession candidate = races;
        auto race = candidate.prepare_network(state, session, network.menu);
        race.runtime = runtime;
        LanDrive link{session, [&] { (void)network.pump(state); },
                      [&] { network.endpoint.pump(); }, panel};
        race.record.network->drive = &link;
        if (stats && stats->collecting())
            watch = make_race_stats(race, state.selected_driver_slot);
        race.record.stats = watch ? &*watch : nullptr;
        network.trace(state, "loading");
        if (closing(network, state, "before_load"))
            return unsettled({false, false});
        const auto exit = run_frontend_race(files, race, screen.window(), screen.output(), gamepads);
        if (exit == RaceExit::window_closed)
            return unsettled({false, false});
        if (exit != RaceExit::finished)
            return abort(Reason::load_failed);
        PostRaceReport report;
        // After settlement a formerly human row can be a CPU. Capture
        // the owner mask before Session::finish advances the standings.
        std::array<bool, lan::max_drivers> human{};
        const auto &participants = session.room().drivers;
        for (std::size_t i = 0; i < participants.size(); ++i)
            human[i] = participants[i].active;
        const auto pay = watch ? stat_pay(race, watch->seats(), exit, 0) : StatPay{};
        RaceReturn accounting{};
        auto result = candidate.settle_network(report, std::move(race), &accounting);
        auto ledger = result.ledger;
        if (closing(network, state, "before_vote"))
            return unsettled({false, false});
        if (!session.finish(std::move(result)))
            return abort(Reason::settlement_mismatch);
        network.trace(state, "settlement");
        while (session.phase() == Phase::settling || session.phase() == Phase::paused) {
            SDL_Event event{};
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                    return unsettled({false, false});
            }
            network.endpoint.pump();
            SDL_Delay(1);
        }
        if (session.phase() != Phase::results)
            return abort(Reason::settlement_mismatch);
        // Keep the account ID and award even when its owner left during
        // the race. The original replaces the caption and hides the icon.
        const auto &drivers = session.room().drivers;
        for (auto &row : report.rows) {
            if (row.participant < drivers.size() && human[row.participant] &&
                !session.room().connected(drivers[row.participant].peer)) {
                row.name = "Dropped";
                row.emblem = frontend_no_player;
            }
        }
        receipt(session, report, ledger, accounting);
        races = std::move(candidate);
        state.post_race = std::move(report);
        if (watch) stats->raced(state, watch->finish(), pay, state.post_race);
        watch.reset();
        (void)network.menu.sync(state, session);
        network.trace(state, "settled");
        // 0x419d97: a guest whose local seats all failed to qualify closes
        // its session after the post-race body. A host in that position
        // stays until its Overall Rating, then moves everyone to Game Over
        // (D-51). The others have already replaced those seats.
        const bool terminal = session.terminal();
        // Its own Game Over follows the rating, then Main.
        if (lan_host_eliminated(session))
            state.post_race.outcome = PostRaceOutcome::not_qualified;
        if (lan_leaves_after_settlement(session)) {
            // A guest closes on receiving the last ledger. Keep the host
            // pumping until the guests have consumed that message or the
            // transport deadline elapses. Personal loss and ending screens
            // can then take any length of time without making a peer time
            // out during playback. A departing host instead flushes its
            // results before the guests receive its Bye.
            const auto until = SDL_GetTicks() + (terminal ? lan::Session::timeout_ms : 250U);
            while (session.hosting() && SDL_GetTicks() < until &&
                   std::ranges::any_of(session.room().peers, [](const auto &p) {
                       return p.connected && p.id != lan::host_id;
                   })) {
                network.endpoint.pump();
                SDL_PumpEvents();
                if (SDL_HasEvent(SDL_EVENT_QUIT) || SDL_HasEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED))
                    return {false, false};
                SDL_Delay(1);
            }
            network.stop(state, Reason::left);
            state.screen = FrontendScreen::race_results;
            // Results, rating and Game Over stay local, then Main.
            if (!terminal)
                state.post_race.outcome = PostRaceOutcome::not_qualified;
        }
        return {true, false};
    } catch (const std::exception &error) {
        std::cerr << "LAN race failed: " << error.what() << '\n';
        return abort(Reason::load_failed);
    }
}
} // namespace mcr::app::frontend
