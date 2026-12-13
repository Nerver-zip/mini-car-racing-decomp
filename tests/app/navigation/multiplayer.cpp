#include "sections.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace mcr::app::test {

namespace {

void test_network_routes(NavigationChecks &checks) {
    using A = FrontendAction;
    using S = FrontendScreen;
    FrontendNavigationState state;
    const auto act = [&state, &checks](A action) { return checks.apply(state, action); };
    (void)act(A::open_multiplayer);
    (void)act(A::toggle_network_combo);
    CHECK(state.network_combo_open);
    (void)act(A::select_tcp_ip);
    CHECK(state.network_tcp_ip);
    CHECK(!state.network_combo_open);
    (void)act(A::confirm_multiplayer_entry);
    CHECK(state.screen == S::network_sessions);
    // Nothing is discovered, so Join leads nowhere.
    CHECK(act(A::join_network_session).status == FrontendTransitionStatus::ignored);
    CHECK(state.screen == S::network_sessions);
    (void)act(A::close_panel);
    CHECK(state.screen == S::multiplayer_entry);
    CHECK(state.network_tcp_ip);
    (void)act(A::confirm_multiplayer_entry);
    (void)act(A::create_network_session);
    CHECK(state.screen == S::network_lobby);
    CHECK(state.network_session);
    (void)act(A::select_versus_mode);
    (void)act(A::close_panel);
    CHECK(state.screen == S::exit_confirmation);
    (void)act(A::confirm_prompt_no);
    CHECK(state.screen == S::network_lobby);
    (void)act(A::confirm_split_screen);
    CHECK(state.screen == S::versus_options);
    (void)act(A::close_panel);
    (void)act(A::confirm_prompt_yes);
    CHECK(state.screen == S::main_menu);
    (void)act(A::open_multiplayer);
    CHECK(!state.network_tcp_ip);
    CHECK(!state.network_session);
    (void)act(A::confirm_multiplayer_entry);
    CHECK(state.screen == S::split_screen);
}

void test_multiplayer_championship_cancel_and_split_screen_exit(NavigationChecks &checks) {
    using A = FrontendAction;
    using S = FrontendScreen;
    FrontendNavigationState state;
    const auto act = [&state, &checks](A action) { return checks.apply(state, action); };
    (void)act(A::open_multiplayer);
    (void)act(A::confirm_multiplayer_entry);
    (void)act(A::confirm_split_screen);
    CHECK(state.screen == S::championship_options);
    (void)act(A::select_championship_hard);
    CHECK(act(A::cancel_championship_options).to == S::exit_confirmation);
    CHECK(act(A::confirm_prompt_no).to == S::championship_options);
    CHECK(state.championship_difficulty == mcr::app::ChampionshipDifficulty::hard);
    (void)act(A::cancel_championship_options);
    CHECK(act(A::confirm_prompt_yes).to == S::main_menu);
    (void)act(A::open_multiplayer);
    (void)act(A::confirm_multiplayer_entry);
    (void)act(A::close_panel);
    CHECK(act(A::confirm_prompt_yes).to == S::main_menu);
}

void test_network_panels_stay_bounded(NavigationChecks &checks) {
    using A = FrontendAction;
    using S = FrontendScreen;
    for (const auto panel : {S::network_race_panel, S::network_status_panel}) {
        FrontendNavigationState state;
        state.screen = panel;
        CHECK(checks.apply(state, A::network_panel_unsupported).status ==
              FrontendTransitionStatus::unresolved);
        CHECK(state.screen == panel);
        (void)checks.apply(state, A::quit_network_panel);
        CHECK(state.screen == S::exit_confirmation);
        (void)checks.apply(state, A::confirm_prompt_no);
        CHECK(state.screen == panel);
    }
}

// Up to four local players (analysis/evidence/FRONTEND-LOCAL-PLAYERS.md).
void test_local_players(NavigationChecks &checks) {
    using A = FrontendAction;
    using S = FrontendScreen;
    using mcr::app::frontend_active_driver_slot;
    using mcr::app::frontend_no_player;
    using mcr::app::MultiplayerError;
    FrontendNavigationState state;
    state.driver_names = {"A", "B", "C", "D"};
    state.driver_emblems = {0xffU, 0xffU, 3U, 3U, 0xffU, 0xffU, 0xffU, 0xffU};
    const auto act = [&](A action) { return checks.apply(state, action); };
    const auto pick = [&](A combo, A row) {
        (void)act(combo);
        (void)act(row);
    };

    // Nobody and a driver twice are refused; the box blocks other input.
    (void)act(A::open_multiplayer);
    pick(A::toggle_player_combo_1, A::select_player_row_5);
    (void)act(A::confirm_multiplayer_entry);
    CHECK(state.multiplayer_error == MultiplayerError::no_driver);
    CHECK(act(A::close_panel).status == FrontendTransitionStatus::ignored);
    (void)act(A::dismiss_multiplayer_error);
    CHECK(state.screen == S::multiplayer_entry);
    pick(A::toggle_player_combo_1, A::select_player_row_2);
    pick(A::toggle_player_combo_2, A::select_player_row_2);
    (void)act(A::confirm_multiplayer_entry);
    CHECK(state.multiplayer_error == MultiplayerError::duplicate_driver);
    CHECK(mcr::app::frontend_keys_are_silent(state));
    (void)act(A::dismiss_multiplayer_error);

    // Gaps close; Cancel on 0x67 keeps nothing, Ok keeps the slots.
    pick(A::toggle_player_combo_1, A::select_player_row_5);
    pick(A::toggle_player_combo_4, A::select_player_row_4);
    (void)act(A::confirm_multiplayer_entry);
    CHECK(state.screen == S::split_screen && state.local_player_count == 2U);
    CHECK(state.selected_driver_slot == 1U);
    CHECK(state.other_player_slots[0] == 3U && state.other_player_slots[1] == frontend_no_player);
    CHECK(act(A::cycle_emblem_3).status == FrontendTransitionStatus::selection_updated);
    CHECK(state.player_emblems[2] == 8U); // Absent players do not change.
    (void)act(A::close_panel);
    (void)act(A::confirm_prompt_yes);
    (void)act(A::open_multiplayer);
    CHECK(state.player_combos[0] == 1U && state.player_combos[1] == 3U);
    pick(A::toggle_player_combo_1, A::select_player_row_1);
    (void)act(A::close_panel);
    (void)act(A::open_multiplayer);
    CHECK(state.player_combos[0] == 1U);

    // Four players: equal emblems move on, computers fill eight cars.
    for (const auto &[combo, row] : {std::pair{A::toggle_player_combo_1, A::select_player_row_1},
                                     std::pair{A::toggle_player_combo_2, A::select_player_row_2},
                                     std::pair{A::toggle_player_combo_3, A::select_player_row_3},
                                     std::pair{A::toggle_player_combo_4, A::select_player_row_4}})
        pick(combo, row);
    (void)act(A::confirm_multiplayer_entry);
    CHECK((state.player_emblems == std::array<std::uint8_t, 4U>{8U, 9U, 3U, 4U}));
    (void)act(A::cycle_emblem);
    (void)act(A::cycle_emblem_2);
    (void)act(A::cycle_emblem_3);
    (void)act(A::cycle_emblem_4);
    CHECK((state.player_emblems == std::array<std::uint8_t, 4U>{10U, 11U, 5U, 6U}));
    (void)act(A::select_versus_mode);
    (void)act(A::confirm_split_screen);
    CHECK(state.versus_computer == 4U);
    CHECK(mcr::app::frontend_option_slider_position(
              state, mcr::app::FrontendSlider::versus_computer, 148) == 100);
    (void)act(A::confirm_mode_options);
    CHECK(state.driver_emblems[0] == 10U && state.driver_emblems[3] == 6U);

    // Each player buys a car in turn with the full money.
    for (std::uint8_t player = 0U; player < 4U; ++player) {
        CHECK(state.screen == S::vehicle_selector);
        CHECK(state.local_turn == player);
        CHECK(frontend_active_driver_slot(state) == player);
        CHECK(state.selected_vehicle == 0U);
        CHECK(state.championship_credits == 10000);
        (void)act(A::buy_selected_vehicle);
        CHECK(state.screen == S::championship_menu);
        CHECK(state.championship_credits == 200);
        if (player == 1U) {
            // Controls edit the player at the menu.
            (void)act(A::open_driver_configuration);
            state.driver_bindings[0] = 4U;
            (void)act(A::confirm_driver_configuration);
            CHECK(state.driver_binding_sets[1][0] == 4U);
            CHECK(state.driver_binding_sets[0][0] == mcr::app::default_driver_bindings[0]);
        }
        (void)act(A::start_championship);
    }
    CHECK(state.local_players[1].owns_car);
    CHECK(state.selected_driver_slot == 0U); // The pilot is unchanged.

    // Versus asks for a course; Ok stops at the boundary and returns to it.
    CHECK(state.screen == S::course_selector);
    const auto start = act(A::confirm_selected_course);
    CHECK(start.effect == FrontendEffect::launch_unsupported_championship);
    CHECK(state.screen == S::unsupported_mode_notice);
    (void)act(A::confirm_unsupported_boundary);
    CHECK(state.screen == S::course_selector);
    (void)act(A::cancel_course_selector);
    (void)act(A::confirm_prompt_yes);
    CHECK(state.screen == S::main_menu);

    // The main menu ends the local game.
    (void)act(A::open_drivers);
    CHECK(state.local_turn == 0U && state.local_player_count == 1U);
    (void)act(A::close_panel);

    // Split-screen Championship starts from the last player's menu.
    (void)act(A::open_multiplayer);
    pick(A::toggle_player_combo_3, A::select_player_row_5);
    pick(A::toggle_player_combo_4, A::select_player_row_5);
    (void)act(A::confirm_multiplayer_entry);
    (void)act(A::confirm_split_screen);
    (void)act(A::confirm_championship_options);
    (void)act(A::buy_selected_vehicle);
    (void)act(A::start_championship);
    CHECK(state.screen == S::vehicle_selector && state.local_turn == 1U);
    CHECK(state.championship_credits == 11500);
    (void)act(A::buy_selected_vehicle);
    (void)act(A::start_championship);
    CHECK(state.screen == S::unsupported_mode_notice);
    (void)act(A::confirm_unsupported_boundary);
    CHECK(state.screen == S::championship_menu && state.local_turn == 1U);
}

} // namespace

void check_multiplayer(NavigationChecks &checks) {
    test_network_routes(checks);
    test_multiplayer_championship_cancel_and_split_screen_exit(checks);
    test_network_panels_stay_bounded(checks);
    test_local_players(checks);
}

} // namespace mcr::app::test
