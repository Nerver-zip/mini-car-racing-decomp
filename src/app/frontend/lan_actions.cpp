#include "mcr/app/frontend_lan.hpp"

#include "navigation.hpp"
#include "mcr/simulation/championship_progress.hpp"

#include <algorithm>
#include <utility>

namespace mcr::app {

namespace {
using S = FrontendScreen;
using A = FrontendAction;
using State = FrontendNavigationState;
using lan::Mode;
using lan::Op;
using lan::Phase;
using lan::Session;

std::uint8_t offset(A action, A first) {
    return static_cast<std::uint8_t>(static_cast<int>(action) - static_cast<int>(first));
}

void reflect_settings(State &state, const lan::Room &room) {
    const auto &s = room.settings;
    const auto level = static_cast<ChampionshipDifficulty>(s.difficulty + 1U);
    if (s.mode == Mode::championship) {
        state.split_screen_mode = SplitScreenMode::championship;
        state.championship_difficulty = level;
    } else if (s.mode == Mode::versus) {
        state.split_screen_mode = SplitScreenMode::versus;
        state.versus_difficulty = level;
        state.versus_computer = s.computers;
        state.versus_money_step = s.money;
        state.versus_laps = s.laps;
    } else {
        state.split_screen_mode = SplitScreenMode::fun;
        state.fun_game =
            static_cast<FunGameType>(static_cast<int>(s.mode) - static_cast<int>(Mode::deathmatch));
        state.fun_limit = s.limit;
        state.fun_time_limit = s.minutes;
        state.fun_money_step = s.money;
    }
}

std::string status(const lan::Driver &d, const lan::Peer &p) {
    if (!p.connected)
        return {};
    if (!d.active)
        return "Eliminated";
    if (p.phase == Phase::results || p.phase == Phase::rating)
        return "Statistics";
    if (p.ready || (p.id == lan::host_id && (p.phase == Phase::lobby || p.phase == Phase::paused)))
        return "Ready";
    return "Chatting";
}

void project(State &state, const Session &session) {
    const auto &room = session.room();
    auto &panel = state.network_panel;
    auto previous = std::move(panel.rows);
    panel = {};
    panel.client = !session.hosting();
    for (const auto &d : room.drivers) {
        const bool local = d.peer == session.id();
        const auto &p = *room.peer(d.peer);
        if (local && session.phase() == Phase::lobby)
            state.player_emblems[d.seat] = d.identity.emblem;
        std::optional<bool> surrender;
        if (local && d.active && session.phase() == Phase::paused) {
            const auto index = panel.rows.size();
            if (!d.surrendered || (index < previous.size() && previous[index].driver == d.id &&
                                   previous[index].surrender.has_value()))
                surrender = !d.surrendered;
        }
        // A seat that failed to qualify shows its replacement CPU
        // (RaceSession::network_opponents) without an interactive button.
        panel.rows.push_back({p.connected ? lan_caption(d.identity.name) : "Dropped",
                              status(d, p), d.id, d.peer,
                              p.connected ? d.identity.emblem : frontend_no_player, local,
                              !local && p.connected && session.hosting() && d.active,
                              surrender});
    }
    auto &view = state.lan;
    view.connecting = false;
    view.games.clear();
    view.ready = room.peer(session.id())->ready;
    view.may_start = room.ready();
    view.chat.clear();
    for (const auto &line : room.chat)
        view.chat.push_back(lan_caption(line));
    reflect_settings(state, room);
    if (session.phase() == Phase::course || session.phase() == Phase::loading) {
        auto &selected =
            lan::fun(room.settings.mode) ? state.selected_fun_track : state.selected_course;
        if (selected != room.course)
            ++state.course_preview_restarts;
        selected = room.course;
    }
}

// Local menu operations run the usual purchase and affordability rules.
// Publish only a successful transaction. The host replays its operands.
std::optional<lan::Action> purchase(const State &state, A action, lan::DriverId id,
                                    GarageTransactionMode mode) {
    if (action == A::buy_selected_vehicle && state.screen == S::championship_menu)
        return lan::Action{Op::buy_car, id, state.loadout.model};
    if (action >= A::garage_list_cell_1 && action <= A::garage_list_cell_9)
        return lan::Action{Op::buy_item, id, offset(action, A::garage_list_cell_1),
                           static_cast<std::uint8_t>(state.garage_category)};
    if (action >= A::garage_slot_front_1 && action <= A::garage_slot_tire)
        return lan::Action{mode == GarageTransactionMode::sell ? Op::sell : Op::upgrade, id,
                           offset(action, A::garage_slot_front_1)};
    if (action == A::garage_swap_1 || action == A::garage_swap_2)
        return lan::Action{Op::swap, id, offset(action, A::garage_swap_1)};
    return {};
}
} // namespace

std::string lan_caption(std::string_view utf8) {
    std::string result;
    for_each_frontend_ansi(utf8, [&](unsigned char c) { result.push_back(static_cast<char>(c)); });
    return result;
}

std::string lan_text(std::string_view ansi, std::size_t bytes) {
    std::string result;
    for (const unsigned char c : ansi) {
        unsigned code = c;
        if (c < 0x20 || c == 0x7f)
            continue;
        if (c >= 0x80 && c < 0xa0) {
            code = frontend_ansi_high[c - 0x80];
            if (!code)
                code = '?';
        }
        if (result.size() + (code < 128 ? 1 : code < 2048 ? 2 : 3) > bytes)
            break;
        auto emit = [&](unsigned b) { result.push_back(static_cast<char>(b)); };
        if (code < 128)
            emit(code);
        else {
            if (code >= 2048) {
                emit(0xe0 | (code >> 12));
                emit(0x80 | ((code >> 6) & 0x3f));
            } else
                emit(0xc0 | (code >> 6));
            emit(0x80 | (code & 0x3f));
        }
    }
    return result;
}

std::vector<lan::Seat> lan_seats(const State &state) {
    std::vector<lan::Seat> result;
    for (std::size_t i = 0; i < state.local_player_count && i < lan::max_seats; ++i) {
        const auto slot = frontend_player_slot(state, i);
        if (slot >= state.driver_names.size())
            return {};
        auto name = lan_text(state.driver_names[slot], lan::max_name);
        if (name.find_first_not_of(' ') == std::string::npos)
            name = "Player";
        result.push_back({std::move(name), state.player_emblems[i]});
    }
    return result;
}

void LanNavigation::enter(const State &state) {
    *this = {};
    for (std::size_t i = 0; i < slots_.size(); ++i)
        slots_[i] = frontend_player_slot(state, i);
}

void LanNavigation::exit(State &state, lan::Reason reason) {
    // A session that ends under an ending Game Over leaves that screen up,
    // with no notice; its OK then returns to Main offline (see act()).
    const bool game_over = state.screen == S::not_qualified && phase_ == lan::Phase::ending;
    frontend::leave_local_game(state);
    state.network_session = state.local_mode_session = state.split_championship = false;
    state.binding_capture_index = frontend_no_player;
    state.network_panel = {};
    state.lan = {};
    state.funds_dialog_open = false;
    state.single_player_choice = SinglePlayerChoice::unknown;
    state.selected_course = 0;
    state.screen = S::main_menu;
    state.confirmation_return = S::main_menu;
    if (game_over)
        state.screen = S::not_qualified;
    else if (reason != lan::Reason::left && reason != lan::Reason::none &&
             reason != lan::Reason::eliminated) {
        state.lan.error = describe(reason);
        state.notice_return = S::main_menu;
        state.screen = S::network_notice;
    }
    *this = {};
}

std::uint8_t LanNavigation::slot(const lan::Driver &driver) const noexcept {
    return driver.peer == self_ && driver.seat < slots_.size() ? slots_[driver.seat]
                                                               : frontend_no_player;
}

void LanNavigation::garage(State &state, const lan::Room &room, bool first) {
    if (first) {
        frontend::reset_session(state, 0);
        state.championship_league = state.championship_race = 0;
    }
    state.split_championship = room.settings.mode == Mode::championship;
    state.local_mode_session = !state.split_championship;
    state.local_turn = state.local_player_count = 0;
    state.championship_slots.fill(frontend_no_player);
    for (const auto &d : room.drivers) {
        if (d.peer != self_ || !d.active)
            continue;
        const auto i = state.local_player_count++;
        const auto car = d.car.value_or(VehicleLoadout{});
        local_[i] = d.id;
        state.championship_slots[i] = slot(d);
        state.local_players[i] = {d.car.has_value(), car.model, d.credits, car};
        state.player_emblems[i] = d.identity.emblem;
        state.championship_points[i] = d.points;
    }
    if (state.split_championship) {
        // Moon shows participant zero's rank, as offline (0x41c64b, D-47).
        // The same branch serves network play; no network Moon capture
        // exists. After promotion all points are cleared.
        std::array<std::int32_t, 8> points{};
        if (!first && state.championship_race != 0)
            for (const auto &row : state.post_race.rows)
                points.at(row.participant) = row.rating_points;
        state.championship_menu_rank =
            static_cast<std::uint8_t>(simulation::championship_rank(points, 0U));
        ++state.course_preview_restarts;
    }
    const auto &player = state.local_players[0];
    state.selected_vehicle = player.vehicle;
    state.championship_credits = player.credits;
    state.loadout = player.loadout;
    state.funds_dialog_open = false;
    state.garage_line = {};
    state.buy_car_stays_dimmed = false;
    state.screen = player.owns_car ? S::championship_menu : S::vehicle_selector;
}

bool LanNavigation::sync(State &state, const Session &session) {
    const auto phase = session.phase();
    if (phase == Phase::browsing || phase == Phase::connecting || phase == Phase::closed)
        return false;
    if (phase == phase_ && updates_ == session.updates())
        return false;
    self_ = session.id();
    updates_ = session.updates();
    state.lan.live = state.network_session = true;
    project(state, session);
    if (phase == phase_) {
        if (state.lan.kick_peer && !session.room().connected(state.lan.kick_peer)) {
            state.lan.kick_peer = 0;
            state.screen = state.confirmation_return;
        }
        return true;
    }
    pending_ = false;
    state.lan.edit.clear();
    state.lan.typing = false;
    state.lan.kick_peer = 0;
    const auto &room = session.room();
    switch (phase) {
    case Phase::lobby:
        state.screen = S::network_lobby;
        break;
    case Phase::options:
        state.screen = room.settings.mode == Mode::championship ? S::championship_options
                       : room.settings.mode == Mode::versus     ? S::versus_options
                                                                : S::fun_options;
        break;
    case Phase::garage:
        garage(state, room, session.round() == 0);
        break;
    case Phase::waiting:
        state.screen = S::network_status_panel;
        break;
    case Phase::course:
        state.screen = S::course_selector;
        break;
    case Phase::loading:
    case Phase::racing:
        state.screen =
            room.settings.mode == Mode::championship ? S::championship_race : S::time_trial_race;
        break;
    case Phase::paused:
        state.screen = S::network_race_panel;
        break;
    case Phase::results:
        if (room.settings.mode == Mode::championship && !session.terminal()) {
            state.championship_league = static_cast<std::uint8_t>(
                session.round() / simulation::championship_races_per_league);
            state.championship_race = static_cast<std::uint8_t>(
                session.round() % simulation::championship_races_per_league);
        }
        state.screen = S::race_results;
        break;
    case Phase::rating:
        (void)apply_frontend_action(state, A::championship_results_ok);
        break;
    case Phase::ending:
        if (session.terminal()) {
            state.screen = S::main_menu;
            break;
        }
        // The eliminated host shows its own Game Over. Every other peer
        // shows one naming the host's drivers that the settlement removed,
        // as the original guest's dialog would after barrier 3 (D-51).
        if (!session.hosting()) {
            auto &report = state.post_race;
            report.promotion.reset();
            report.eliminated = lan_host_disqualified(session);
            report.failure_index = 0;
            report.outcome = PostRaceOutcome::not_qualified;
            state.screen = S::not_qualified;
        }
        break;
    default:
        break;
    }
    phase_ = phase;
    return true;
}

bool LanNavigation::options(State &state, Session &session) {
    if (session.phase() != Phase::options || !session.hosting())
        return false;
    auto s = session.room().settings;
    if (s.mode == Mode::versus) {
        s.laps = state.versus_laps;
        s.computers = state.versus_computer;
        s.money = state.versus_money_step;
        s.difficulty =
            static_cast<std::uint8_t>(static_cast<unsigned>(state.versus_difficulty) - 1);
    } else if (s.mode == Mode::championship)
        s.difficulty =
            static_cast<std::uint8_t>(static_cast<unsigned>(state.championship_difficulty) - 1);
    else {
        s.mode = static_cast<Mode>(static_cast<int>(Mode::deathmatch) +
                                   static_cast<int>(state.fun_game));
        s.minutes = state.fun_time_limit;
        s.limit = state.fun_limit;
        s.money = state.fun_money_step;
    }
    return session.room().settings == s || session.configure(s);
}

void LanNavigation::submit_chat(State &state, Session &session) {
    auto &view = state.lan;
    const auto author = session.phase() == Phase::garage ? local_[state.local_turn] : 0;
    if (session.act({Op::chat, author, 0, 0, lan_text(view.edit, lan::max_text)}))
        view.edit.clear();
    view.typing = true;
}

bool LanNavigation::command(State &state, Session &session, A action, std::uint32_t target) {
    auto &view = state.lan;
    if (action != A::network_chat)
        view.typing = false;
    if (state.screen == S::exit_confirmation) {
        if (action != A::confirm_prompt_no && action != A::confirm_prompt_yes)
            return false;
        const auto kick = view.kick_peer;
        view.kick_peer = 0;
        state.screen = state.confirmation_return;
        if (action == A::confirm_prompt_no)
            return true;
        if (kick)
            return session.kick(kick);
        session.leave();
        exit(state, lan::Reason::left);
        return true;
    }
    if (action == A::network_chat) {
        submit_chat(state, session);
        return true;
    }
    if (action == A::network_kick) {
        const auto it =
            std::ranges::find(state.network_panel.rows, target, &NetworkPanelRow::driver);
        if (it == state.network_panel.rows.end() || !it->kick)
            return false;
        view.kick_peer = it->owner;
        view.kick_name = it->name;
        state.confirmation_return = state.screen;
        state.screen = S::exit_confirmation;
        return true;
    }
    if (action == A::network_surrender)
        return session.act({Op::surrender, target});
    if (action == A::network_ready)
        return session.act({Op::ready});
    if (action == A::network_resume)
        return session.resume();
    if (action == A::quit_network_panel || action == A::close_panel ||
        action == A::cancel_championship_options || action == A::cancel_course_selector ||
        action == A::cancel_vehicle_selector || action == A::quit_championship) {
        state.confirmation_return = state.screen;
        state.screen = S::exit_confirmation;
        return true;
    }

    switch (session.phase()) {
    case Phase::lobby:
        if (action >= A::cycle_emblem && action <= A::cycle_emblem_4)
            return session.act({Op::emblem, target});
        if (action == A::confirm_split_screen)
            return session.options();
        if (action == A::select_championship_mode)
            return session.choose(Mode::championship);
        if (action == A::select_versus_mode)
            return session.choose(Mode::versus);
        if (action == A::select_fun_mode)
            return session.choose(Mode::deathmatch);
        return false;
    case Phase::options:
        if (!session.hosting())
            return false;
        if (action == A::confirm_mode_options || action == A::confirm_championship_options)
            return session.shop();
        (void)apply_frontend_action(state, action);
        return options(state, session);
    case Phase::course:
        if (!session.hosting())
            return false;
        if (action == A::confirm_selected_course)
            return session.launch();
        (void)apply_frontend_action(state, action);
        return session.course(frontend_fun_course_selector(state) ? state.selected_fun_track
                                                                  : state.selected_course);
    case Phase::garage: {
        if (pending_)
            return false;
        if (action == A::start_championship && state.local_turn + 1 >= state.local_player_count) {
            pending_ = session.act({Op::start});
            return pending_;
        }
        const auto old = state.loadout;
        const auto money = state.championship_credits;
        const auto mode = state.garage_transaction_mode;
        const auto result = apply_frontend_action(state, action);
        if (old != state.loadout || money != state.championship_credits) {
            if (auto op = purchase(state, action, local_[state.local_turn], mode);
                op && !session.act(*op)) {
                session.leave(lan::Reason::setup_mismatch);
                return false;
            }
        }
        return result.status == FrontendTransitionStatus::transitioned ||
               result.status == FrontendTransitionStatus::selection_updated;
    }
    case Phase::results:
        if (pending_ || action != A::championship_results_ok)
            return false;
        pending_ = session.act({Op::advance});
        return pending_;
    case Phase::rating:
        if (pending_)
            return false;
        // Personal notices are local. Keep this peer on Statistics until
        // its final acknowledgement.
        if (state.post_race.outcome == PostRaceOutcome::new_league) {
            if ((state.screen == S::overall_rating && action == A::overall_rating_ok) ||
                (state.screen == S::not_qualified && action == A::not_qualified_ok)) {
                (void)apply_frontend_action(state, action);
                return true;
            }
            if (state.screen != S::new_league || action != A::new_league_ok)
                return false;
        } else if (action != A::overall_rating_ok)
            return false;
        pending_ = session.act({Op::advance});
        return pending_;
    default:
        return false;
    }
}

FrontendTransitionResult LanNavigation::act(State &state, Session &session, A action,
                                            std::uint32_t target) {
    const auto from = state.screen;
    if (from == S::overall_rating && action == A::overall_rating_ok && lan_host_eliminated(session)) {
        // A host with no qualifying seat (0x419d97). Its Rating OK moves
        // every peer to its Game Over: a native choice (D-51), because the
        // original host closes before Results and strands a qualified guest
        // in barrier 3 (0x433df0).
        if (pending_ || !session.act({lan::Op::advance}))
            return frontend::result_for(from, state, FrontendTransitionStatus::ignored);
        phase_ = session.phase();
        updates_ = session.updates();
        return apply_frontend_action(state, action);
    }
    if (from == S::not_qualified && action == A::not_qualified_ok &&
        session.phase() == Phase::ending && !session.terminal()) {
        // The eliminated original host closes its DirectPlay session at the
        // end of race 10 (0x419dca), before any Results, so every Game Over
        // after it is local: each peer's own OK returns it to Main.
        auto result = apply_frontend_action(state, action);
        if (state.screen == S::main_menu) {
            const auto reason = session.hosting() ? lan::Reason::eliminated : lan::Reason::left;
            session.leave(reason);
            exit(state, reason);
        }
        return result;
    }
    const bool changed = command(state, session, action, target);
    (void)sync(state, session);
    return frontend::result_for(from, state,
                                from != state.screen ? FrontendTransitionStatus::transitioned
                                : changed            ? FrontendTransitionStatus::selection_updated
                                                     : FrontendTransitionStatus::ignored);
}

namespace {
bool keeps_no_seat(const lan::Session &session) noexcept {
    const auto &room = session.room();
    return room.settings.mode == lan::Mode::championship &&
           std::ranges::none_of(room.drivers, [&](const lan::Driver &d) {
               return d.active && d.peer == session.id();
           });
}
} // namespace

bool lan_leaves_after_settlement(const lan::Session &session) noexcept {
    if (session.phase() != lan::Phase::results)
        return false;
    if (session.terminal())
        return true;
    return !session.hosting() && keeps_no_seat(session);
}

bool lan_host_eliminated(const lan::Session &session) noexcept {
    const auto phase = session.phase();
    return session.hosting() && !session.terminal() &&
           (phase == lan::Phase::results || phase == lan::Phase::rating) && keeps_no_seat(session);
}

std::vector<std::string> lan_host_disqualified(const lan::Session &session) {
    std::vector<std::string> names;
    const auto &drivers = session.room().drivers;
    for (const auto row : session.disqualified())
        if (row < drivers.size() && drivers[row].peer == lan::host_id)
            names.push_back(lan_caption(drivers[row].identity.name));
    return names;
}

} // namespace mcr::app
