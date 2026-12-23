#include "network.hpp"

#include "navigation.hpp"
#include "race.hpp"

#include "mcr/app/frontend_controls.hpp"
#include "mcr/core/version.hpp"
#include "mcr/lan/digest.hpp"
#include "mcr/simulation/deterministic_math.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>

namespace mcr::app::frontend {
namespace {
using State = FrontendNavigationState;
using S = FrontendScreen;
using A = FrontendAction;
using lan::Phase;
using lan::Reason;

std::optional<lan::Digest> fingerprint(const std::filesystem::path &file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream)
        return {};
    lan::Hash hash;
    std::array<char, 65536> buffer;
    do {
        stream.read(buffer.data(), buffer.size());
        const auto count = stream.gcount();
        for (std::streamsize i = 0; i < count; ++i)
            hash.add(static_cast<std::uint8_t>(buffer[static_cast<std::size_t>(i)]));
    } while (stream);
    if (!stream.eof() || stream.bad())
        return {};
    return hash.value();
}

std::string details(const lan::Game &game, std::size_t local) {
    // Name the other build's network protocol so the player can tell an
    // older or newer game from damaged data. Listings carry no release.
    if (game.info.version != lan::protocol_version)
        return game.info.version < lan::protocol_version
                   ? "Older game version (network " + std::to_string(game.info.version) + ")"
                   : "Newer game version (network " + std::to_string(game.info.version) + ")";
    if (game.problem != Reason::none)
        return std::string(describe(game.problem));
    if (game.info.humans + local > lan::max_drivers)
        return std::string(describe(Reason::full));
    static constexpr std::array names{"Championship", "Versus", "Deathmatch", "Capture the Flag",
                                      "Keep the Flag"};
    return std::string(names.at(static_cast<std::size_t>(game.info.mode))) + "  " +
           std::to_string(game.info.humans) + "/8  " + game.address;
}
} // namespace

NetworkGame::~NetworkGame() {
    if (active_)
        endpoint.stop();
}

void NetworkGame::trace(const State &state, std::string_view event) const {
    const auto *path = std::getenv("MCR_LAN_TRACE");
    if (!path || !*path)
        return;
    const auto stats = endpoint.stats();
    const auto &room = session.room();
    const auto &s = room.settings;
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now().time_since_epoch())
                  .count();
    std::ofstream out(path, std::ios::app);
    out << "lan1 " << ms << ' ' << event << ' ' << frontend_screen_name(state.screen) << ' '
        << describe(session.phase()) << ' ' << session.generation() << ' ' << session.id() << ' '
        << session.round() << ' ' << room.revision << ' ' << room.drivers.size() << ' '
        << state.lan.games.size() << ' ' << state.lan.ready << ' ' << state.lan.may_start << ' '
        << static_cast<int>(s.mode) << ' ' << +s.difficulty << ' ' << +s.computers << ' ' << +s.laps
        << ' ' << +s.money << ' ' << +s.limit << ' ' << s.minutes << ' ' << +room.course << ' '
        << +state.local_turn << ' ' << state.championship_credits << ' ' << +state.loadout.model
        << ' ' << state.lan.chat.size() << ' ' << stats.sent << ' ' << stats.received << ' '
        << stats.backlog << ' ' << stats.sockets << ' ' << static_cast<int>(session.reason()) << ' '
        << room.seed;
    for (const auto &d : room.drivers)
        out << ' ' << d.id << ',' << d.peer << ',' << +d.seat << ',' << +d.identity.emblem << ','
            << d.active << ',' << d.surrendered << ',' << d.credits << ',' << d.points << ','
            << (d.car ? d.car->model : -1);
    lan::Hash chat;
    for (const auto &line : room.chat)
        chat.add(line);
    out << ' ' << chat.value() << '\n';
}

void NetworkGame::stop(State &state, Reason reason) {
    endpoint.stop(reason);
    active_ = false;
    menu.exit(state, reason);
    trace(state, "stop");
}

void NetworkGame::choose(State &state) {
    const auto &interface = interfaces_[interface_];
    if (!endpoint.browse(interface)) {
        stop(state, Reason::unavailable);
        return;
    }
    state.lan = {};
    state.lan.live = true;
    state.lan.interface = interface.name + "  " + interface.address;
    active_ = true;
}

void NetworkGame::browse(State &state) {
    menu.enter(state);
    // A port runs the arithmetic, replay and transport tests before it offers
    // LAN here. Enabled: Linux and Windows on x86-64. ARM64 passes those tests
    // under emulation only (LAN-PORTABILITY.md). The arithmetic fingerprint
    // still refuses a peer that would compute another race.
#if !(defined(__linux__) || defined(_WIN32)) || !defined(__x86_64__) || defined(__FAST_MATH__)
    stop(state, Reason::capabilities);
    state.lan.error = "LAN simulation unverified for this build.";
    return;
#endif
    if (!fingerprint_)
        fingerprint_ = fingerprint(data_);
    interfaces_ = platform::lan_interfaces();
    if (interfaces_.empty() || !fingerprint_) {
        stop(state, Reason::unavailable);
        return;
    }
    session = lan::Session({lan::rules_version, lan::lockstep, *fingerprint_,
                            simulation::dmath::arithmetic_fingerprint(),
                            std::string(game_version())});
    if (interface_ >= interfaces_.size())
        interface_ = 0;
    choose(state);
}

bool NetworkGame::listings(State &state) const {
    auto &view = state.lan;
    std::vector<NetworkListing> games;
    for (const auto &g : endpoint.directory().games())
        games.push_back({g.generation, lan_caption(g.info.name) + "'s game",
                         details(g, state.local_player_count),
                         g.problem == Reason::none &&
                             g.info.humans + state.local_player_count <= lan::max_drivers});
    if (games == view.games)
        return false;
    view.games = std::move(games);
    if (!endpoint.directory().game(view.selected))
        view.selected = view.games.empty() ? 0 : view.games.front().generation;
    return true;
}

bool NetworkGame::pump(State &state) {
    if (!active_)
        return false;
    endpoint.pump();
    bool redraw = false;
    switch (session.phase()) {
    case Phase::closed:
        if (state.lan.connecting) {
            const auto reason = session.reason();
            choose(state);
            state.lan.error = describe(reason);
        } else
            stop(state, session.reason());
        return true;
    case Phase::browsing:
        redraw = listings(state);
        break;
    case Phase::connecting:
        break;
    default:
        redraw = menu.sync(state, session);
        break;
    }
    if (redraw)
        trace(state, "sync");
    return redraw;
}

FrontendTransitionResult NetworkGame::activate(State &state, A action, std::uint32_t target) {
    const auto from = state.screen;
    if (from == S::multiplayer_entry) {
        auto result = apply_frontend_action(state, action);
        if (state.screen != S::network_sessions)
            return result;
        browse(state);
    } else if (from == S::network_sessions) {
        auto &view = state.lan;
        view.error.clear();
        if (action == A::close_panel) {
            endpoint.stop();
            active_ = false;
            view = {};
            (void)apply_frontend_action(state, action);
        } else if (!view.connecting) {
            if (action == A::select_session && target < view.games.size())
                view.selected = view.games[target].generation;
            if (action == A::cycle_interface && !interfaces_.empty()) {
                interface_ = (interface_ + 1) % interfaces_.size();
                choose(state);
            }
            if (action == A::create_network_session) {
                if (!endpoint.create(platform::new_lan_generation(), versus_seed(),
                                     lan_seats(state)))
                    view.error = describe(endpoint.problem());
                else
                    (void)menu.sync(state, session);
            }
            if (action == A::join_network_session) {
                view.connecting = endpoint.join(view.selected, lan_seats(state));
                if (!view.connecting)
                    view.error = describe(endpoint.problem());
            }
        }
    } else {
        auto result = menu.act(state, session, action, target);
        if (!state.lan.live) {
            endpoint.stop();
            active_ = false;
        }
        trace(state, "action");
        return result;
    }
    trace(state, "browser");
    return result_for(from, state,
                      state.screen == from ? FrontendTransitionStatus::selection_updated
                                           : FrontendTransitionStatus::transitioned);
}
} // namespace mcr::app::frontend
