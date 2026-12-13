#include "sections.hpp"

#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/audio/original_volume.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace mcr::app::test {

namespace {

void test_main_menu_routes(NavigationChecks &checks) {
    for (const auto [action, destination] :
         {std::pair{FrontendAction::open_drivers, FrontendScreen::drivers},
          std::pair{FrontendAction::open_options, FrontendScreen::options},
          std::pair{FrontendAction::open_about, FrontendScreen::about},
          std::pair{FrontendAction::open_multiplayer, FrontendScreen::multiplayer_entry}}) {
        FrontendNavigationState state;
        const auto transition = checks.apply(state, action);
        CHECK(transition.status == FrontendTransitionStatus::transitioned);
        CHECK(transition.to == destination);
        const auto returned = checks.apply(state, FrontendAction::close_panel);
        CHECK(returned.to == FrontendScreen::main_menu);
    }
    FrontendNavigationState state;
    const auto quit = checks.apply(state, FrontendAction::quit_main_menu);
    CHECK(quit.effect == FrontendEffect::quit_application);
    CHECK(state.screen == FrontendScreen::main_menu);
}

void test_unverified_default_and_disabled_route_are_not_guessed(NavigationChecks &checks) {
    FrontendNavigationState state;
    state.screen = FrontendScreen::single_player_setup;

    auto transition = checks.apply(state, FrontendAction::confirm_single_player_setup);
    CHECK(transition.status == FrontendTransitionStatus::unresolved);
    CHECK(transition.to == FrontendScreen::single_player_setup);

    transition = checks.apply(state, FrontendAction::select_load_championship);
    CHECK(transition.status == FrontendTransitionStatus::ignored);
    CHECK(transition.to == FrontendScreen::single_player_setup);
}

// Behaviour observed on the original (FRONTEND-LOCAL-EDGES.md).
void test_observed_local_edges(NavigationChecks &checks) {
    using A = FrontendAction;
    using S = FrontendScreen;
    FrontendNavigationState state;
    const auto act = [&state, &checks](A action) { return checks.apply(state, action); };

    // Controls and Delete do nothing on an empty driver row.
    (void)act(A::open_drivers);
    (void)act(A::select_empty_driver_2);
    CHECK(act(A::open_driver_configuration).status == FrontendTransitionStatus::ignored);
    CHECK(act(A::open_driver_delete_confirmation).status == FrontendTransitionStatus::ignored);
    CHECK(state.screen == S::drivers);

    // The Drivers highlight opens on the last driver and is not the pilot.
    (void)act(A::close_panel);
    state.driver_names[1] = "Bravo";
    state.driver_names[2] = "Carol";
    (void)act(A::open_drivers);
    CHECK(state.drivers_row == 2U && state.selected_driver_slot == 0U);
    (void)act(A::select_empty_driver_1);
    CHECK(state.drivers_row == 1U && state.selected_driver_slot == 0U);
    (void)act(A::open_driver_configuration);
    state.driver_bindings[0] = 4U;
    (void)act(A::confirm_driver_configuration);
    CHECK(state.driver_binding_sets[1][0] == 4U);
    CHECK(state.driver_binding_sets[0][0] == mcr::app::default_driver_bindings[0]);
    (void)act(A::open_driver_delete_confirmation);
    (void)act(A::confirm_driver_delete_yes);
    CHECK(state.drivers_row == 1U && state.driver_names[1] == "Carol");
    CHECK(state.selected_driver_slot == 0U);
    state.driver_names[1].clear();
    state.driver_names[2].clear();

    {
        FrontendNavigationState full;
        for (std::size_t i = 0; i < full.driver_names.size(); ++i)
            full.driver_names[i] = "Driver" + std::to_string(i);
        (void)checks.apply(full, A::open_drivers);
        CHECK(full.drivers_row == mcr::app::frontend_no_player);
        for (const auto action : {A::open_new_driver, A::open_driver_configuration,
                                  A::open_driver_delete_confirmation}) {
            CHECK(checks.apply(full, action).status == FrontendTransitionStatus::ignored);
            CHECK(full.screen == S::drivers);
        }
        (void)checks.apply(full, A::select_empty_driver_7);
        CHECK(full.drivers_row == 7U);
        CHECK(checks.apply(full, A::open_new_driver).status == FrontendTransitionStatus::ignored);
        CHECK(checks.apply(full, A::open_driver_configuration).status ==
              FrontendTransitionStatus::transitioned);
    }

    // Without a save the setup opens on New Championship.
    (void)act(A::select_existing_driver);
    (void)act(A::close_panel);
    (void)act(A::open_single_player);
    (void)act(A::confirm_selected_driver);
    CHECK(state.single_player_choice == SinglePlayerChoice::new_championship);

    // An unaffordable first car shows the box over the selector.
    (void)act(A::confirm_single_player_setup);
    (void)act(A::confirm_championship_options);
    (void)act(A::vehicle_next);
    (void)act(A::vehicle_next);
    CHECK(act(A::buy_selected_vehicle).status == FrontendTransitionStatus::transitioned);
    CHECK(state.screen == S::vehicle_selector && state.funds_dialog_open);
    CHECK(!checks.escape(state));
    CHECK(act(A::vehicle_next).status == FrontendTransitionStatus::ignored);
    (void)act(A::dismiss_funds_dialog);
    CHECK(!state.funds_dialog_open && state.selected_vehicle == 2U);
    CHECK(state.championship_credits == 11500);

    // A list click in Sell mode returns to Buy and buys.
    state.screen = S::championship_garage;
    state.loadout = {};
    state.loadout.model = 1U;
    state.championship_credits = 5000;
    state.garage_category = mcr::app::GarageCategory::weapons;
    (void)act(A::garage_begin_sell);
    (void)act(A::garage_list_cell_1);
    CHECK(state.garage_transaction_mode == mcr::app::GarageTransactionMode::buy);
    CHECK(state.championship_credits == 4250);
}

void test_options_preview_cancel_and_commit(NavigationChecks &checks) {
    FrontendNavigationState state;
    CHECK(state.car_graphics_quality == CarGraphicsQuality::good);
    CHECK(!state.realistic_car_shadow);
    CHECK(state.sound_volume == 255U);

    auto transition = checks.apply(state, FrontendAction::open_options);
    CHECK(transition.to == FrontendScreen::options);
    (void)checks.apply(state, FrontendAction::options_normal);
    (void)checks.apply(state, FrontendAction::options_toggle_shadow);
    (void)checks.volume(state, 32U);
    transition = checks.apply(state, FrontendAction::options_cancel);
    CHECK(transition.to == FrontendScreen::main_menu);
    CHECK(state.car_graphics_quality == CarGraphicsQuality::good);
    CHECK(!state.realistic_car_shadow);
    CHECK(state.sound_volume == 255U);

    (void)checks.apply(state, FrontendAction::open_options);
    (void)checks.apply(state, FrontendAction::options_excellent);
    (void)checks.apply(state, FrontendAction::options_toggle_shadow);
    (void)checks.volume(state, 64U);
    transition = checks.apply(state, FrontendAction::options_done);
    CHECK(transition.to == FrontendScreen::main_menu);
    CHECK(state.car_graphics_quality == CarGraphicsQuality::excellent);
    CHECK(state.realistic_car_shadow);
    CHECK(state.sound_volume == 64U);

    (void)checks.apply(state, FrontendAction::open_options);
    CHECK(state.pending_car_graphics_quality == CarGraphicsQuality::excellent);
    CHECK(state.pending_realistic_car_shadow);
    CHECK(state.pending_sound_volume == 64U);
}

// Original volume law, slider scale and release order (FRONTEND-AUDIO.md).
void test_original_volume_and_focus_sound_rules(NavigationChecks &checks) {
    const auto near = [](float value, float expected) {
        return value > expected * 0.999F && value < expected * 1.001F;
    };
    CHECK(near(mcr::audio::original_stream_gain(100U), 1.0F));
    CHECK(near(mcr::audio::original_effect_gain(100U), 1.0F));
    CHECK(near(mcr::audio::original_stream_gain(50U), 0.31441F));  // -10.05 dB
    CHECK(near(mcr::audio::original_effect_gain(50U), 0.098061F)); // -20.17 dB
    CHECK(near(mcr::audio::original_effect_gain(0U), 0.00001F));
    // Race: queued one-shots take the master twice, loops once.
    using mcr::audio::original_queued_level;
    using mcr::audio::original_race_voice_gain;
    // Countdown (no coordinates) and an idle engine loop byte of 104; the
    // original recording measured 1.00 and 0.2247 at master 100.
    CHECK(near(original_race_voice_gain(original_queued_level(100U), 100U, false), 1.0F));
    CHECK(near(original_race_voice_gain(104U, 100U, true), 0.22568F));
    CHECK(near(original_race_voice_gain(original_queued_level(50U), 50U, false), 0.098061F));
    // At master 50 a positional loop is scaled twice before the table: 26.
    CHECK(original_race_voice_gain(104U, 50U, true) == mcr::audio::original_table_gain(26U));
    CHECK(original_race_voice_gain(104U, 100U, false) >
          original_race_voice_gain(104U, 100U, true) * 0.999F);

    // Offset 53 (x=60 on the panel) of the 170 px slider is value 24, not 25.
    CHECK(mcr::app::frontend_volume_master(mcr::app::frontend_volume_slider_value(53, 170)) == 24U);
    CHECK(mcr::app::frontend_volume_slider_value(0, 170) == 0U);
    CHECK(mcr::app::frontend_volume_slider_value(169, 170) == 255U);

    FrontendNavigationState state;
    (void)checks.apply(state, FrontendAction::open_options);
    mcr::app::release_frontend_volume_slider(state, std::uint8_t{61U});
    CHECK(mcr::app::frontend_audible_volume(state) == 255U);
    CHECK(state.pending_sound_volume == 61U);
    mcr::app::release_frontend_volume_slider(state, std::uint8_t{209U});
    CHECK(mcr::app::frontend_audible_volume(state) == 61U);
    (void)checks.apply(state, FrontendAction::options_done);
    CHECK(mcr::app::frontend_audible_volume(state) == 209U);

    // Returning to a control after the keyboard moved the focus sounds again.
    CHECK(mcr::app::frontend_pointer_focus_sounds(false, false, false));
    CHECK(!mcr::app::frontend_pointer_focus_sounds(true, false, false));
    CHECK(!mcr::app::frontend_pointer_focus_sounds(false, true, true));
}

// 0x4440d0 distance fading in the turned, 0.6-squashed 16.16 space.
void test_positional_voice_fading(NavigationChecks &checks) {
    using mcr::audio::original_attenuated_level;
    CHECK(original_attenuated_level(240U, 1.0F, 5.0F, 1.0F, 5.0F) == 240U);
    CHECK(original_attenuated_level(240U, 9.0F, 5.0F, 1.0F, 5.0F) == 0U);
    // One unit along the first turned axis: d = 1 of a 3.5 radius.
    const auto level = original_attenuated_level(255U, 0.70710678F, -0.70710678F, 0.0F, 0.0F);
    CHECK(level == 182U);
}

void test_menu_sound_rules(NavigationChecks &checks) {
    using mcr::app::frontend_panel_slides_in;
    using mcr::app::FrontendAction;
    using mcr::app::FrontendScreen;
    const auto slides = [](FrontendAction action, FrontendScreen from, FrontendScreen to) {
        return frontend_panel_slides_in(action, from, to);
    };
    if (!slides(FrontendAction::open_drivers, FrontendScreen::main_menu, FrontendScreen::drivers) ||
        !slides(FrontendAction::save_driver_name, FrontendScreen::driver_name_editor,
                FrontendScreen::driver_configuration) ||
        // Closing a panel and appearing screens outside the list are silent.
        slides(FrontendAction::close_panel, FrontendScreen::drivers, FrontendScreen::main_menu) ||
        slides(FrontendAction::open_about, FrontendScreen::main_menu, FrontendScreen::about) ||
        !mcr::app::frontend_screen_is_silent(FrontendScreen::exit_confirmation) ||
        mcr::app::frontend_screen_is_silent(FrontendScreen::main_menu) ||
        !mcr::app::frontend_screen_is_silent(FrontendScreen::championship_garage) ||
        mcr::app::frontend_screen_is_silent(FrontendScreen::championship_menu) ||
        !slides(FrontendAction::open_championship_options, FrontendScreen::championship_menu,
                FrontendScreen::championship_options_menu) ||
        !slides(FrontendAction::confirm_prompt_yes, FrontendScreen::exit_confirmation,
                FrontendScreen::main_menu) ||
        mcr::app::frontend_garage_sound(1700, 950) != 194U ||
        mcr::app::frontend_garage_sound(950, 1325) != 195U ||
        mcr::app::frontend_garage_sound(950, 950) != 0U) {
        ++checks.failures;
        std::cerr << "menu sound rules\n";
    }
}

// Evidence: analysis/evidence/FRONTEND-KEYBOARD.md.
void test_keyboard_rules(NavigationChecks &checks) {
    using namespace mcr::app;
    using K = FrontendKey;
    using S = FrontendScreen;
    using A = FrontendAction;
    CHECK(frontend_focus_direction(K::up) == -1);
    CHECK(frontend_focus_direction(K::left) == -1);
    CHECK(frontend_focus_direction(K::down) == 1);
    CHECK(frontend_focus_direction(K::right) == 1);
    CHECK(frontend_focus_direction(K::tab) == 1);
    CHECK(frontend_focus_direction(K::enter) == 0);
    CHECK(frontend_focus_direction(K::other) == 0);
    // No wrap; disabled controls and extra hit areas are skipped.
    constexpr std::array<std::uint8_t, 5U> focusable{1U, 0U, 1U, 1U, 0U};
    CHECK(frontend_step_focus(focusable, 0, 1) == 2);
    CHECK(frontend_step_focus(focusable, 2, -1) == 0);
    CHECK(frontend_step_focus(focusable, 0, -1) == 0);
    CHECK(frontend_step_focus(focusable, 3, 1) == 3);
    CHECK(frontend_step_focus(focusable, -1, 1) == 0);
    CHECK(frontend_step_focus(focusable, -1, -1) == 3);
    CHECK(frontend_step_focus({}, -1, 1) == -1);

    FrontendNavigationState state;
    CHECK(checks.escape(state) == A::quit_main_menu);
    state.screen = S::options;
    CHECK(checks.escape(state) == A::options_cancel);
    state.screen = S::course_selector;
    CHECK(checks.escape(state) == A::cancel_course_selector);
    for (const S screen :
         {S::drivers, S::about, S::exit_confirmation, S::driver_delete_confirmation,
          S::first_run_name_editor, S::championship_garage}) {
        state.screen = screen;
        CHECK(!checks.escape(state));
    }
    state.screen = S::multiplayer_entry;
    CHECK(checks.escape(state) == A::close_panel);
    state.multiplayer_error = MultiplayerError::no_driver;
    CHECK(!checks.escape(state));

    int row = 0;
    CHECK(frontend_combo_key(K::up, 2, row) == FrontendComboResult::move);
    CHECK(row == 0);
    CHECK(frontend_combo_key(K::down, 2, row) == FrontendComboResult::move);
    CHECK(frontend_combo_key(K::down, 2, row) == FrontendComboResult::move);
    CHECK(row == 1);
    (void)frontend_combo_key(K::right, 2, row);
    CHECK(row == 0);
    (void)frontend_combo_key(K::left, 2, row);
    CHECK(row == 1);
    CHECK(frontend_combo_key(K::enter, 2, row) == FrontendComboResult::accept);
    CHECK(frontend_combo_key(K::escape, 2, row) == FrontendComboResult::cancel);
    CHECK(frontend_combo_key(K::tab, 2, row) == FrontendComboResult::cancel);

    CHECK(frontend_restores_focus(S::main_menu, S::about));
    CHECK(frontend_restores_focus(S::drivers, S::driver_name_editor));
    CHECK(frontend_restores_focus(S::drivers, S::binding_cancel_confirmation));
    CHECK(frontend_restores_box_focus(S::exit_confirmation, S::championship_options));
    CHECK(!frontend_restores_box_focus(S::exit_confirmation, S::main_menu));
    CHECK(frontend_restores_box_focus(S::binding_cancel_confirmation, S::driver_configuration));
    CHECK(!frontend_restores_box_focus(S::binding_cancel_confirmation, S::drivers));
    CHECK(!frontend_restores_focus(S::drivers, S::main_menu));
}

} // namespace

void check_menu(NavigationChecks &checks) {
    test_main_menu_routes(checks);
    test_unverified_default_and_disabled_route_are_not_guessed(checks);
    test_observed_local_edges(checks);
    test_options_preview_cancel_and_commit(checks);
    test_original_volume_and_focus_sound_rules(checks);
    test_positional_voice_fading(checks);
    test_menu_sound_rules(checks);
    test_keyboard_rules(checks);
}

} // namespace mcr::app::test
