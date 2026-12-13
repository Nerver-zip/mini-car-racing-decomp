#include "sections.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace mcr::app::test {

namespace {

void test_driver_create_bind_and_first_run_recovery(NavigationChecks &checks) {
    FrontendNavigationState state;
    (void)checks.apply(state, FrontendAction::open_drivers);
    (void)checks.apply(state, FrontendAction::open_new_driver);
    CHECK(state.screen == FrontendScreen::driver_name_editor);
    state.edited_driver_name = "RacerX";
    (void)checks.apply(state, FrontendAction::save_driver_name);
    CHECK(state.screen == FrontendScreen::driver_configuration);
    (void)checks.apply(state, FrontendAction::restore_driver_defaults);
    CHECK(state.driver_bindings[0] == 0x52U);
    (void)checks.apply(state, FrontendAction::confirm_driver_configuration);
    CHECK(state.screen == FrontendScreen::drivers);
    CHECK(state.selected_driver_slot == 1U);
    CHECK(state.driver_names[1] == "RacerX");

    (void)checks.apply(state, FrontendAction::close_panel);
    auto transition = checks.apply(state, FrontendAction::open_single_player);
    CHECK(transition.to == FrontendScreen::driver_picker);
    (void)checks.apply(state, FrontendAction::select_empty_driver_1);
    transition = checks.apply(state, FrontendAction::confirm_selected_driver);
    CHECK(transition.to == FrontendScreen::single_player_setup);

    // A stored pilot on an empty record stays highlighted and cannot be
    // confirmed (observed with a native-written file).
    FrontendNavigationState emptied;
    emptied.driver_names[0] = "bravo";
    emptied.selected_driver_slot = 1U;
    transition = checks.apply(emptied, FrontendAction::open_single_player);
    CHECK(transition.to == FrontendScreen::driver_picker);
    CHECK(emptied.selected_driver_slot == 1U);
    transition = checks.apply(emptied, FrontendAction::confirm_selected_driver);
    CHECK(transition.to == FrontendScreen::driver_picker);

    // "Buy car" stays dimmed for the next player's selector until an arrow.
    FrontendNavigationState stale;
    stale.screen = FrontendScreen::championship_car_selector;
    stale.selected_vehicle = stale.loadout.model;
    (void)checks.apply(stale, FrontendAction::close_championship_car_selector);
    stale.screen = FrontendScreen::vehicle_selector;
    stale.vehicle_purchase_return = FrontendScreen::championship_menu;
    stale.championship_credits = 11500;
    transition = checks.apply(stale, FrontendAction::buy_selected_vehicle);
    CHECK(transition.to == FrontendScreen::vehicle_selector);
    (void)checks.apply(stale, FrontendAction::vehicle_next);
    CHECK(!stale.buy_car_stays_dimmed);

    FrontendNavigationState first_run;
    (void)checks.apply(first_run, FrontendAction::open_drivers);
    (void)checks.apply(first_run, FrontendAction::open_driver_delete_confirmation);
    (void)checks.apply(first_run, FrontendAction::confirm_driver_delete_yes);
    CHECK(first_run.screen == FrontendScreen::first_run_driver_prompt);
    (void)checks.apply(first_run, FrontendAction::confirm_first_run_driver_prompt);
    first_run.edited_driver_name = "NewPlayer";
    (void)checks.apply(first_run, FrontendAction::complete_first_run_name);
    (void)checks.apply(first_run, FrontendAction::confirm_first_run_driver_configuration);
    CHECK(first_run.screen == FrontendScreen::main_menu);
    CHECK(first_run.driver_names[0] == "NewPlayer");
}

void test_startup_first_run(NavigationChecks &checks) {
    FrontendNavigationState state;
    mcr::app::begin_first_run(state);
    CHECK(state.screen == FrontendScreen::first_run_driver_prompt);
    CHECK(state.startup_driver_prompt && state.pending_new_driver);
    CHECK(state.edited_driver_name == "Player");
    (void)checks.apply(state, FrontendAction::confirm_first_run_driver_prompt);
    CHECK(state.screen == FrontendScreen::first_run_name_editor);
    CHECK(!state.startup_driver_prompt);
}

void test_driver_selection_and_first_run_recovery(NavigationChecks &checks) {
    FrontendNavigationState state;
    (void)checks.apply(state, FrontendAction::open_single_player);
    auto transition = checks.apply(state, FrontendAction::select_empty_driver_3);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_driver_slot == 3U);
    transition = checks.apply(state, FrontendAction::confirm_selected_driver);
    CHECK(transition.status == FrontendTransitionStatus::ignored);
    CHECK(state.screen == FrontendScreen::driver_picker);
    transition = checks.apply(state, FrontendAction::select_existing_driver);
    CHECK(state.selected_driver_slot == 0U);
    transition = checks.apply(state, FrontendAction::confirm_selected_driver);
    CHECK(transition.to == FrontendScreen::single_player_setup);

    state.screen = FrontendScreen::driver_delete_confirmation;
    transition = checks.apply(state, FrontendAction::confirm_driver_delete_yes);
    CHECK(transition.to == FrontendScreen::first_run_driver_prompt);
    transition = checks.apply(state, FrontendAction::confirm_first_run_driver_prompt);
    CHECK(transition.to == FrontendScreen::first_run_name_editor);
    transition = checks.apply(state, FrontendAction::complete_first_run_name);
    CHECK(transition.to == FrontendScreen::first_run_driver_configuration);
    transition = checks.apply(state, FrontendAction::confirm_first_run_driver_configuration);
    CHECK(transition.to == FrontendScreen::main_menu);
}

// Observed: an empty name opens an "n/a" configuration and keeps no driver.
void test_empty_driver_name(NavigationChecks &checks) {
    FrontendNavigationState state;
    state.driver_names = {};
    begin_first_run(state);
    (void)checks.apply(state, FrontendAction::confirm_first_run_driver_prompt);
    state.edited_driver_name.clear();
    (void)checks.apply(state, FrontendAction::complete_first_run_name);
    CHECK(state.driver_bindings[0] == 0U);
    const auto back = checks.apply(state, FrontendAction::confirm_first_run_driver_configuration);
    CHECK(back.to == FrontendScreen::first_run_driver_prompt);
    CHECK(frontend_driver_count(state) == 0U);
    CHECK(state.blank_driver_record);
    CHECK(state.edited_driver_name == "Player");

    FrontendNavigationState later;
    later.driver_names[0] = "a";
    later.screen = FrontendScreen::drivers;
    (void)checks.apply(later, FrontendAction::open_new_driver);
    later.edited_driver_name.clear();
    (void)checks.apply(later, FrontendAction::save_driver_name);
    CHECK(later.screen == FrontendScreen::driver_configuration);
    CHECK(later.driver_bindings[0] == 0U);
    (void)checks.apply(later, FrontendAction::confirm_driver_configuration);
    CHECK(later.screen == FrontendScreen::drivers);
    CHECK(frontend_driver_count(later) == 1U);

    std::string typed;
    mcr::app::for_each_frontend_ansi("a\xc3\xa9\xe2\x82\xac\xe4\xb8\xad", [&](unsigned char c) {
        typed.push_back(static_cast<char>(c));
    });
    CHECK(typed == "a\xe9\x80?");
}

// WM_CHAR handler RVA 0x290c0; the widths are those of CGSYSTEMFONT8.
void test_driver_name_editing(NavigationChecks &checks) {
    const auto width = [](const std::string &name) {
        int total = 0;
        for (const char c : name) total += c == 'w' ? 13 : c == 'i' ? 3 : 8;
        return total;
    };
    const auto type = [&](std::string &name, unsigned char c, int times) {
        for (int i = 0; i < times; ++i) (void)mcr::app::edit_frontend_driver_name(name, c, width);
    };
    std::string name;
    type(name, 8U, 1);
    CHECK(name.empty());
    // Observed: nine w (117 px), a tenth is refused.
    type(name, 'w', 11);
    CHECK(name == "wwwwwwwww");
    type(name, 8U, 1);
    type(name, 'i', 7);
    CHECK(name == "wwwwwwwwiiiii");
    // Observed: sixteen narrow characters fill the buffer.
    name.clear();
    type(name, 'i', 18);
    CHECK(name.size() == mcr::app::frontend_name_capacity);
    type(name, 8U, 1);
    CHECK(name.size() == 15U);
    type(name, 13U, 1);
    CHECK(name.size() == 15U);
}

void test_binding_cancel_asks_only_after_a_change(NavigationChecks &checks) {
    using A = FrontendAction;
    using S = FrontendScreen;
    for (const auto screen : {S::driver_configuration, S::first_run_driver_configuration}) {
        const bool first_run = screen == S::first_run_driver_configuration;
        const auto left = first_run ? S::main_menu : S::drivers;
        FrontendNavigationState state;
        state.screen = screen;
        if (first_run) {
            state.driver_names = {};
            state.pending_new_driver = true;
        }
        auto unchanged = state;
        CHECK(checks.apply(unchanged, A::cancel_driver_configuration).to == left);
        CHECK(unchanged.driver_names[0] == "Player");

        state.driver_bindings[0] = 0x14U;
        CHECK(checks.apply(state, A::cancel_driver_configuration).to ==
              S::binding_cancel_confirmation);
        CHECK(checks.apply(state, A::confirm_prompt_no).to == screen);
        CHECK(state.driver_bindings[0] == 0x14U);
        (void)checks.apply(state, A::cancel_driver_configuration);
        CHECK(checks.apply(state, A::confirm_prompt_yes).to == left);
        CHECK(state.driver_names[0] == "Player");
        CHECK(state.driver_binding_sets[0] == mcr::app::default_driver_bindings);
        CHECK(state.driver_bindings == mcr::app::default_driver_bindings);
    }
}

void test_driver_emblem(NavigationChecks &checks) {
    using mcr::app::next_frontend_emblem;
    // A click always moves on, wraps after twelve and skips taken values.
    const std::array<std::uint8_t, 1U> own{12U};
    CHECK(next_frontend_emblem(12U, own) == 0U);
    const std::array<std::uint8_t, 4U> players{8U, 9U, 3U, 4U};
    CHECK(next_frontend_emblem(8U, players) == 10U);
    CHECK(next_frontend_emblem(3U, players) == 5U);
    CHECK(mcr::app::frontend_emblem_art_index(1U) == 3U);
    CHECK(mcr::app::frontend_emblem_art_index(3U) == 1U);
    CHECK(mcr::app::frontend_emblem_art_index(8U) == 8U);

    FrontendNavigationState state;
    state.driver_names[0] = "Player";
    state.screen = FrontendScreen::driver_picker;
    const auto open_setup = [&] {
        state.screen = FrontendScreen::driver_picker;
        (void)checks.apply(state, FrontendAction::confirm_selected_driver);
    };
    open_setup();
    CHECK(state.player_emblems[0] == 8U && state.emblem_hint);
    (void)checks.apply(state, FrontendAction::cycle_emblem);
    CHECK(state.player_emblems[0] == 9U && !state.emblem_hint);

    // Cancel discards the choice; No keeps it on the screen.
    (void)checks.apply(state, FrontendAction::cancel_single_player_setup);
    (void)checks.apply(state, FrontendAction::confirm_prompt_no);
    CHECK(state.player_emblems[0] == 9U);
    (void)checks.apply(state, FrontendAction::cancel_single_player_setup);
    (void)checks.apply(state, FrontendAction::confirm_prompt_yes);
    open_setup();
    CHECK(state.player_emblems[0] == 8U && state.emblem_hint);
    CHECK(state.driver_emblems[0] == 0xffU);

    // Going on stores it.
    (void)checks.apply(state, FrontendAction::cycle_emblem);
    (void)checks.apply(state, FrontendAction::select_time_trial);
    (void)checks.apply(state, FrontendAction::confirm_single_player_setup);
    CHECK(state.driver_emblems[0] == 9U);
    open_setup();
    CHECK(state.player_emblems[0] == 9U && !state.emblem_hint);

    // Split screen shows no hint and stores at the mode options' Ok.
    state.screen = FrontendScreen::multiplayer_entry;
    (void)checks.apply(state, FrontendAction::confirm_multiplayer_entry);
    CHECK(state.screen == FrontendScreen::split_screen && !state.emblem_hint);
    (void)checks.apply(state, FrontendAction::cycle_emblem);
    (void)checks.apply(state, FrontendAction::confirm_split_screen);
    CHECK(state.driver_emblems[0] == 9U);
    (void)checks.apply(state, FrontendAction::confirm_championship_options);
    CHECK(state.driver_emblems[0] == 10U);

    // Leaving an options box by Cancel and Yes stores them too; No does not.
    state.screen = FrontendScreen::split_screen;
    (void)checks.apply(state, FrontendAction::confirm_split_screen);
    state.player_emblems[0] = 4U;
    (void)checks.apply(state, FrontendAction::cancel_championship_options);
    (void)checks.apply(state, FrontendAction::confirm_prompt_no);
    CHECK(state.driver_emblems[0] == 10U);
    (void)checks.apply(state, FrontendAction::cancel_championship_options);
    (void)checks.apply(state, FrontendAction::confirm_prompt_yes);
    CHECK(state.driver_emblems[0] == 4U);
    for (const auto options : {FrontendScreen::versus_options, FrontendScreen::fun_options}) {
        state.screen = options;
        state.player_emblems[0] = options == FrontendScreen::fun_options ? 6U : 5U;
        (void)checks.apply(state, FrontendAction::close_panel);
        (void)checks.apply(state, FrontendAction::confirm_prompt_yes);
        CHECK(state.driver_emblems[0] == state.player_emblems[0]);
    }
    CHECK(mcr::app::frontend_screen_stinger(FrontendScreen::not_qualified) == 196U);
    CHECK(mcr::app::frontend_screen_stinger(FrontendScreen::new_league) == 197U);
    CHECK(mcr::app::frontend_screen_stinger(FrontendScreen::race_results) == 0U);

    // Records move with their drivers.
    state.driver_names[1] = "Other";
    state.driver_emblems[1] = 2U;
    state.deleted_driver_slot = 0U;
    state.screen = FrontendScreen::driver_delete_confirmation;
    (void)checks.apply(state, FrontendAction::confirm_driver_delete_yes);
    CHECK(state.driver_emblems[0] == 2U && state.driver_emblems[1] == 0xffU);
}

} // namespace

void check_drivers(NavigationChecks &checks) {
    test_driver_create_bind_and_first_run_recovery(checks);
    test_startup_first_run(checks);
    test_driver_selection_and_first_run_recovery(checks);
    test_empty_driver_name(checks);
    test_driver_name_editing(checks);
    test_binding_cancel_asks_only_after_a_change(checks);
    test_driver_emblem(checks);
}

} // namespace mcr::app::test
