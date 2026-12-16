#pragma once

#include "check.hpp"
#include "mcr/app/frontend_controls.hpp"
#include "mcr/app/frontend_lan.hpp"

#include <algorithm>

namespace mcr::lan::test {
using namespace mcr::app;
using namespace mcr::lan;
using A = FrontendAction;
using S = FrontendScreen;

// Called only after the model has accepted the command or remote publication.
using Report = void (*)(const FrontendNavigationState &, bool client, std::optional<A> action,
                        std::string_view event, const FrontendNavigationState &);

struct Window {
    Report report;
    bool client;
    Session session;
    LanNavigation menu;
    FrontendNavigationState state;

    Window(bool host, Report on_edge) : report(on_edge), client(!host) {
        state.screen = S::multiplayer_entry;
        state.network_tcp_ip = true;
        state.driver_names[0] = "Echo";
        state.driver_names[1] = "Alpha";
        state.driver_names[2] = "Foxtrot";
        state.player_combos[0] = host ? 1 : 0;
        if (host)
            state.player_combos[2] = 2;
        state.saved_championships[1].present = true;
        state.saved_championships[1].credits = 31560;
        REQUIRE(apply_frontend_action(state, A::confirm_multiplayer_entry).to ==
                S::network_sessions);
        menu.enter(state);
        const auto seats = lan_seats(state);
        if (host) {
            REQUIRE(session.host(72, 351, seats));
            const auto before = state;
            REQUIRE(menu.sync(state, session));
            if (report)
                report(before, client, A::create_network_session, {}, state);
        } else
            REQUIRE(session.join(72, seats));
    }
    void accept(Window &sender) {
        while (auto send = sender.session.poll()) {
            const auto bytes = encode(send->message);
            const auto message = decode(bytes);
            REQUIRE(message && session.receive(sender.session.hosting() ? 1 : 2, *message));
            const auto before = state;
            if (session.phase() == Phase::closed) {
                menu.exit(state, session.reason());
                if (report)
                    report(before, client, {},
                           session.reason() == Reason::kicked ? "kicked" : "host_quit", state);
            } else if (menu.sync(state, session) && report) {
                if (before.screen != state.screen)
                    report(before, client, {},
                           before.screen == S::network_sessions ? "admitted" : "peer_update",
                           state);
                else if (state.screen == S::network_lobby) {
                    if (state.network_panel.rows.size() != before.network_panel.rows.size())
                        report(before, client, {}, "roster", state);
                    else if (state.lan.may_start != before.lan.may_start)
                        report(before, client, {}, "readiness", state);
                }
            }
        }
    }
    bool enabled(A action) const {
        return std::ranges::any_of(frontend_controls(state), [&](const auto &c) {
            return c.enabled && c.activation() == action;
        });
    }
    void click(A action, std::uint32_t target = 0) {
        const auto controls = frontend_controls(state);
        for (const auto &c : controls) {
            if (c.enabled && c.activation() == action && c.network_target == target) {
                const auto before = state;
                const auto result = menu.act(state, session, action, target);
                std::cout << frontend_screen_name(result.from) << ' ' << static_cast<int>(action)
                          << " -> " << frontend_screen_name(result.to) << '\n';
                REQUIRE(result.status != FrontendTransitionStatus::ignored);
                if (report)
                    report(before, client, action, {}, state);
                return;
            }
        }
        std::cerr << "No enabled " << static_cast<int>(action) << " on "
                  << frontend_screen_name(state.screen) << '\n';
        REQUIRE(false);
    }
};

inline void pair(Report report) {
    Window host(true, report), guest(false, report);
    auto sync = [&] {
        host.accept(guest);
        guest.accept(host);
    };
    sync();
    auto &h = host.state;
    auto &g = guest.state;
    REQUIRE(h.screen == S::network_lobby && h.network_panel.rows.size() == 3);
    REQUIRE(h.lan.chat.back() == "Echo has joined the game!");
    REQUIRE(!guest.enabled(A::select_versus_mode) && !host.enabled(A::confirm_split_screen));
    REQUIRE(host.menu.slot(host.session.room().drivers[2]) == frontend_no_player);
    REQUIRE(host.menu.slot(host.session.room().drivers[0]) == 1);
    host.click(A::network_kick, 3);
    REQUIRE(h.lan.kick_name == "Echo" && h.lan.kick_peer == 2);
    host.click(A::confirm_prompt_no);
    REQUIRE(!h.lan.kick_peer);
    guest.click(A::network_chat);
    g.lan.edit = "qw";
    guest.menu.submit_chat(g, guest.session);
    sync();
    REQUIRE(h.lan.chat[1] == "Echo> " && h.lan.chat[2] == "Echo> qw");
    guest.click(A::network_ready);
    sync();
    REQUIRE(host.enabled(A::confirm_split_screen));
    host.click(A::select_versus_mode);
    sync();
    REQUIRE(!host.enabled(A::confirm_split_screen) && guest.enabled(A::network_ready));
    guest.click(A::cycle_emblem, 3);
    sync();
    guest.click(A::network_ready);
    sync();
    host.click(A::confirm_split_screen);
    sync();
    REQUIRE(h.versus_computer == 5 && g.versus_computer == 5 &&
            !guest.enabled(A::confirm_mode_options));
    REQUIRE(!guest.enabled(A::option_slider));
    host.click(A::select_championship_easy);
    (void)set_frontend_option_slider(h, FrontendSlider::versus_money, 68, 148);
    (void)set_frontend_option_slider(h, FrontendSlider::versus_computer, 0, 148);
    REQUIRE(host.menu.options(h, host.session));
    sync();
    REQUIRE(g.versus_money_step == 45 && g.versus_difficulty == ChampionshipDifficulty::easy);
    host.click(A::confirm_mode_options);
    sync();
    REQUIRE(g.championship_credits == 55000 && h.championship_credits == 55000);
    host.click(A::buy_selected_vehicle);
    host.click(A::start_championship);
    REQUIRE(h.local_turn == 1 && frontend_active_driver_slot(h) == 2);
    host.click(A::vehicle_next);
    host.click(A::buy_selected_vehicle);
    host.click(A::open_championship_garage);
    host.click(A::garage_slot_motor);
    host.click(A::close_garage);
    host.click(A::start_championship);
    sync();
    REQUIRE(h.screen == S::network_status_panel && g.screen == S::vehicle_selector);
    REQUIRE(guest.session.room().drivers[1].car->motor == 1);
    guest.click(A::vehicle_next);
    guest.click(A::buy_selected_vehicle);
    guest.click(A::start_championship);
    sync();
    REQUIRE(h.screen == S::course_selector && g.screen == h.screen);
    REQUIRE(!guest.enabled(A::course_random) && !guest.enabled(A::confirm_selected_course));
    REQUIRE(guest.enabled(A::network_chat));
    host.click(A::course_next_stage);
    sync();
    REQUIRE(g.selected_course == 1);
    host.click(A::confirm_selected_course);
    sync();
    REQUIRE(h.screen == S::time_trial_race && g.screen == h.screen);
    REQUIRE(host.session.loaded(700) && guest.session.loaded(700));
    sync();
    const auto racing = h;
    REQUIRE(host.session.act({Op::pause}));
    REQUIRE(host.menu.sync(h, host.session));
    if (report)
        report(racing, false, {}, "key_escape", h);
    sync();
    guest.click(A::network_surrender, 3);
    sync();
    REQUIRE(!guest.enabled(A::network_surrender) && !host.enabled(A::network_resume));
    REQUIRE(g.network_panel.rows.at(2).surrender == false);
    guest.click(A::network_ready);
    sync();
    host.click(A::network_resume);
    sync();
    REQUIRE(host.session.phase() == Phase::racing);
    if (!report) {
        REQUIRE(host.session.act({Op::pause}));
        sync();
        REQUIRE(!g.network_panel.rows.at(2).surrender.has_value());
    }
    host.menu.exit(h, Reason::disconnected);
    REQUIRE(h.screen == S::network_notice && !h.network_session && !h.lan.live);
    REQUIRE(apply_frontend_action(h, A::dismiss_network_notice).to == S::main_menu);
    REQUIRE(h.saved_championships[1].credits == 31560 && h.selected_driver_slot == 1);
}

inline void departure(Report report, bool kick) {
    Window host(true, report), guest(false, report);
    host.accept(guest);
    guest.accept(host);
    host.click(kick ? A::network_kick : A::close_panel, kick ? 3 : 0);
    REQUIRE(host.state.screen == S::exit_confirmation);
    host.click(A::confirm_prompt_yes);
    guest.accept(host);
    REQUIRE(guest.session.reason() == (kick ? Reason::kicked : Reason::host_quit));
    if (kick)
        REQUIRE(host.state.lan.chat.back() == "Echo has left the game!");
    REQUIRE(guest.state.screen == S::network_notice);
    const auto before = guest.state;
    REQUIRE(apply_frontend_action(guest.state, A::dismiss_network_notice).to == S::main_menu);
    if (report)
        report(before, true, A::dismiss_network_notice, {}, guest.state);
}

inline void navigation_checks(Report report = nullptr) {
    const std::string utf8 = "Écho €";
    REQUIRE(lan_text(lan_caption(utf8), 16) == utf8);
    REQUIRE(lan_text(lan_caption(utf8), 7) == "Écho ");
    REQUIRE(lan_text(lan_caption("🏁"), 2) == "?");
    pair(report);
    departure(report, true);
    departure(report, false);
}
} // namespace mcr::lan::test
