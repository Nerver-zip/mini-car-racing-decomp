#include "race.hpp"

#include "mcr/app/lan_drive.hpp"
#include "mcr/app/native_race_viewer.hpp"
#include "network.hpp"

#include <SDL3/SDL.h>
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

void receipt(const lan::Session &session, const PostRaceReport &report, lan::Digest ledger) {
    const char *path = std::getenv("MCR_LAN_JOURNAL");
    if (!path)
        return;
    std::ofstream log(path, std::ios::app);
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
             const std::filesystem::path &font_path, SDL_Window *window,
             const std::function<NativeDrivePauseChoice(std::span<const std::uint16_t>)> &panel) {
    auto &session = network.session;
    const auto abort = [&](Reason reason) {
        if (state.lan.live)
            network.stop(state, session.phase() == Phase::closed ? session.reason() : reason);
        return RaceReturn{true, false};
    };
    try {
        // Prepare and settle on a copy. No participant, currency, CPU queue,
        // next grid or campaign changes until every peer agrees on the vote.
        RaceSession candidate = races;
        auto race = candidate.prepare_network(state, session, network.menu);
        LanDrive link{session, [&] { (void)network.pump(state); }, panel};
        race.record.network->drive = &link;
        network.trace(state, "loading");
        if (closing(network, state, "before_load"))
            return {false, false};
        const auto exit = run_frontend_race(network.data_, font_path, race, window);
        if (exit == RaceExit::window_closed)
            return {false, false};
        if (exit != RaceExit::finished)
            return abort(Reason::load_failed);
        PostRaceReport report;
        auto result = candidate.settle_network(report, std::move(race));
        auto ledger = result.ledger;
        if (closing(network, state, "before_vote"))
            return {false, false};
        if (!session.finish(std::move(result)))
            return abort(Reason::settlement_mismatch);
        network.trace(state, "settlement");
        while (session.phase() == Phase::settling || session.phase() == Phase::paused) {
            SDL_Event event{};
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                    return {false, false};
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
            if (row.participant < drivers.size() &&
                !session.room().connected(drivers[row.participant].peer)) {
                row.name = "Dropped";
                row.emblem = frontend_no_player;
            }
        }
        receipt(session, report, ledger);
        races = std::move(candidate);
        state.post_race = std::move(report);
        (void)network.menu.sync(state, session);
        network.trace(state, "settled");
        return {true, false};
    } catch (const std::exception &error) {
        std::cerr << "LAN race failed: " << error.what() << '\n';
        return abort(Reason::load_failed);
    }
}
} // namespace mcr::app::frontend
