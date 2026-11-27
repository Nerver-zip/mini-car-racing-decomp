#include "mcr/app/frontend_navigation.hpp"

#include <cstdlib>
#include <iostream>
#include <utility>

namespace {

int g_failures = 0;

#define CHECK(condition)                                                      \
    do {                                                                       \
        if (!(condition)) {                                                    \
            std::cerr << __FILE__ << ':' << __LINE__                           \
                      << " CHECK failed: " #condition << '\n';                 \
            ++g_failures;                                                      \
        }                                                                      \
    } while (false)

using mcr::app::FrontendAction;
using mcr::app::FrontendEffect;
using mcr::app::FrontendNavigationState;
using mcr::app::FrontendScreen;
using mcr::app::FrontendTransitionStatus;
using mcr::app::CarGraphicsQuality;
using mcr::app::SinglePlayerChoice;

void test_main_menu_routes() {
    for (const auto [action, destination] : {
             std::pair{FrontendAction::open_drivers, FrontendScreen::drivers},
             std::pair{FrontendAction::open_options, FrontendScreen::options},
             std::pair{FrontendAction::open_about, FrontendScreen::about},
             std::pair{FrontendAction::open_multiplayer,
                       FrontendScreen::multiplayer_entry}}) {
        FrontendNavigationState state;
        const auto transition = mcr::app::apply_frontend_action(state, action);
        CHECK(transition.status == FrontendTransitionStatus::transitioned);
        CHECK(transition.to == destination);
        const auto returned = mcr::app::apply_frontend_action(
            state, FrontendAction::close_panel);
        CHECK(returned.to == FrontendScreen::main_menu);
    }
    FrontendNavigationState state;
    const auto quit = mcr::app::apply_frontend_action(
        state, FrontendAction::quit_main_menu);
    CHECK(quit.effect == FrontendEffect::quit_application);
    CHECK(state.screen == FrontendScreen::main_menu);
}

void test_observed_single_player_time_trial_entry() {
    FrontendNavigationState state;
    CHECK(state.screen == FrontendScreen::main_menu);

    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::open_single_player);
    CHECK(transition.status == FrontendTransitionStatus::transitioned);
    CHECK(transition.to == FrontendScreen::driver_picker);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_selected_driver);
    CHECK(transition.to == FrontendScreen::single_player_setup);
    CHECK(state.single_player_choice == SinglePlayerChoice::unknown);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::select_time_trial);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.screen == FrontendScreen::single_player_setup);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_single_player_setup);
    CHECK(transition.to == FrontendScreen::vehicle_selector);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::buy_selected_vehicle);
    CHECK(transition.to == FrontendScreen::course_selector);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_selected_course);
    CHECK(transition.to == FrontendScreen::time_trial_race);
    CHECK(transition.effect == FrontendEffect::launch_time_trial);
}

void test_vehicle_selection_bounds_and_default_mapping() {
    FrontendNavigationState state;
    state.screen = FrontendScreen::vehicle_selector;
    state.vehicle_purchase_return = FrontendScreen::championship_menu;
    CHECK(state.selected_vehicle == 0U);
    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::vehicle_previous);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_vehicle == 7U);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::vehicle_next);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_vehicle == 0U);
    state.selected_vehicle = 7U;
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::vehicle_next);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_vehicle == 0U);

    state.vehicle_purchase_return = FrontendScreen::course_selector;
    state.selected_vehicle = 0U;
    transition = mcr::app::apply_frontend_action(state, FrontendAction::vehicle_next);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_vehicle == 1U);
    transition = mcr::app::apply_frontend_action(state, FrontendAction::vehicle_next);
    CHECK(state.selected_vehicle == 2U);
    transition = mcr::app::apply_frontend_action(state, FrontendAction::vehicle_previous);
    CHECK(state.selected_vehicle == 1U);
    transition = mcr::app::apply_frontend_action(state, FrontendAction::cancel_vehicle_selector);
    CHECK(transition.to == FrontendScreen::exit_confirmation);
    CHECK(state.confirmation_return == FrontendScreen::vehicle_selector);
    transition = mcr::app::apply_frontend_action(state, FrontendAction::confirm_prompt_no);
    CHECK(transition.to == FrontendScreen::vehicle_selector);
    CHECK(state.selected_vehicle == 1U);
}

void test_championship_car_purchase_uses_only_observed_prices() {
    FrontendNavigationState state;
    state.screen = FrontendScreen::vehicle_selector;
    state.vehicle_purchase_return = FrontendScreen::championship_menu;
    state.championship_credits = 11500;
    state.selected_vehicle = 1U;

    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::buy_selected_vehicle);
    CHECK(transition.to == FrontendScreen::championship_menu);
    CHECK(state.championship_credits == 1500);

    state.screen = FrontendScreen::vehicle_selector;
    state.selected_vehicle = 2U;
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::buy_selected_vehicle);
    CHECK(transition.status == FrontendTransitionStatus::ignored);
    CHECK(state.screen == FrontendScreen::vehicle_selector);
    CHECK(state.championship_credits == 1500);
}

void test_observed_garage_tabs_funds_dialog_and_laser_transaction() {
    FrontendNavigationState state;
    state.screen = FrontendScreen::championship_garage;
    state.championship_credits = 1700;

    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::garage_defense);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.garage_category == mcr::app::GarageCategory::defense);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::garage_special);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.garage_category == mcr::app::GarageCategory::special);
    (void)mcr::app::apply_frontend_action(state, FrontendAction::garage_weapons);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::garage_select_tire);
    CHECK(transition.status == FrontendTransitionStatus::transitioned);
    CHECK(state.garage_funds_dialog_open);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::garage_begin_buy);
    CHECK(transition.status == FrontendTransitionStatus::ignored);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::garage_dismiss_funds_dialog);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(!state.garage_funds_dialog_open);

    (void)mcr::app::apply_frontend_action(state, FrontendAction::garage_begin_buy);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::garage_select_laser);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.championship_credits == 950);
    CHECK(state.garage_laser_installed);

    (void)mcr::app::apply_frontend_action(state, FrontendAction::garage_begin_sell);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::garage_select_installed_laser);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.championship_credits == 1325);
    CHECK(!state.garage_laser_installed);
    CHECK(state.garage_transaction_mode == mcr::app::GarageTransactionMode::browse);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::close_garage);
    CHECK(transition.to == FrontendScreen::championship_menu);
}

void test_game_menu_car_selector_keeps_unobserved_controls_explicit() {
    FrontendNavigationState state;
    state.screen = FrontendScreen::championship_car_selector;
    state.selected_vehicle = 0U;

    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::vehicle_next);
    CHECK(transition.status == FrontendTransitionStatus::unresolved);
    CHECK(state.selected_vehicle == 0U);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::buy_selected_vehicle);
    CHECK(transition.status == FrontendTransitionStatus::unresolved);
    CHECK(state.screen == FrontendScreen::championship_car_selector);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::close_championship_car_selector);
    CHECK(transition.status == FrontendTransitionStatus::transitioned);
    CHECK(state.screen == FrontendScreen::championship_menu);
}

void test_time_trial_vehicle_selector_only_confirms_observed_micro() {
    FrontendNavigationState state;
    state.screen = FrontendScreen::vehicle_selector;
    state.vehicle_purchase_return = FrontendScreen::course_selector;

    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::vehicle_next);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_vehicle == 1U);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::buy_selected_vehicle);
    CHECK(transition.status == FrontendTransitionStatus::unresolved);
    CHECK(state.screen == FrontendScreen::vehicle_selector);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::vehicle_previous);
    CHECK(state.selected_vehicle == 0U);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::buy_selected_vehicle);
    CHECK(transition.status == FrontendTransitionStatus::transitioned);
    CHECK(state.screen == FrontendScreen::course_selector);

    state.screen = FrontendScreen::vehicle_selector;
    state.selected_vehicle = 2U;
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::buy_selected_vehicle);
    CHECK(transition.status == FrontendTransitionStatus::transitioned);
    CHECK(state.screen == FrontendScreen::course_selector);
    CHECK(state.selected_vehicle == 2U);
}

void test_new_championship_selector_tracks_observed_purchase_summary() {
    FrontendNavigationState state;
    state.screen = FrontendScreen::vehicle_selector;
    state.vehicle_purchase_return = FrontendScreen::championship_menu;
    state.championship_credits = 11500;

    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::vehicle_next);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_vehicle == 1U);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::buy_selected_vehicle);
    CHECK(transition.status == FrontendTransitionStatus::transitioned);
    CHECK(state.championship_credits == 1500);
    CHECK(state.championship_old_car_value == 7500);
    CHECK(state.championship_total_money == 9000);
}

void test_course_cancel_dialog_destinations() {
    FrontendNavigationState state;
    state.screen = FrontendScreen::course_selector;

    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::cancel_course_selector);
    CHECK(transition.to == FrontendScreen::exit_confirmation);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_prompt_no);
    CHECK(transition.to == FrontendScreen::course_selector);

    (void)mcr::app::apply_frontend_action(
        state, FrontendAction::cancel_course_selector);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_prompt_yes);
    CHECK(transition.to == FrontendScreen::main_menu);
    CHECK(state.screen == FrontendScreen::main_menu);
}

void test_setup_cancel_dialog_destinations() {
    FrontendNavigationState state;
    state.screen = FrontendScreen::single_player_setup;
    state.single_player_choice = SinglePlayerChoice::time_trial;

    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::cancel_single_player_setup);
    CHECK(transition.to == FrontendScreen::exit_confirmation);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_prompt_no);
    CHECK(transition.to == FrontendScreen::single_player_setup);
    CHECK(state.single_player_choice == SinglePlayerChoice::time_trial);

    (void)mcr::app::apply_frontend_action(
        state, FrontendAction::cancel_single_player_setup);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_prompt_yes);
    CHECK(transition.to == FrontendScreen::main_menu);
}

void test_pause_resume_retry_cancel_and_unresolved_quit() {
    FrontendNavigationState state;
    state.screen = FrontendScreen::time_trial_race;

    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::escape_from_time_trial);
    CHECK(transition.to == FrontendScreen::time_trial_pause);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::pause_resume);
    CHECK(transition.to == FrontendScreen::time_trial_race);
    CHECK(transition.effect == FrontendEffect::resume_time_trial);

    (void)mcr::app::apply_frontend_action(
        state, FrontendAction::escape_from_time_trial);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::pause_start_again);
    CHECK(transition.to == FrontendScreen::time_trial_race);
    CHECK(transition.effect == FrontendEffect::restart_time_trial);

    (void)mcr::app::apply_frontend_action(
        state, FrontendAction::escape_from_time_trial);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::pause_quit);
    CHECK(transition.status == FrontendTransitionStatus::unresolved);
    CHECK(transition.from == FrontendScreen::time_trial_pause);
    CHECK(transition.to == FrontendScreen::time_trial_pause);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::pause_cancel_race);
    CHECK(transition.to == FrontendScreen::course_selector);
    CHECK(transition.effect == FrontendEffect::abandon_time_trial);
}

void test_unverified_default_and_disabled_route_are_not_guessed() {
    FrontendNavigationState state;
    state.screen = FrontendScreen::single_player_setup;

    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_single_player_setup);
    CHECK(transition.status == FrontendTransitionStatus::unresolved);
    CHECK(transition.to == FrontendScreen::single_player_setup);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::select_disabled_load_championship);
    CHECK(transition.status == FrontendTransitionStatus::ignored);
    CHECK(transition.to == FrontendScreen::single_player_setup);
}

void test_course_selector_controls_and_resource_bounds() {
    FrontendNavigationState state;
    state.screen = FrontendScreen::course_selector;

    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::course_previous_stage);
    CHECK(transition.status == FrontendTransitionStatus::ignored);
    CHECK(state.selected_course == 0U);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::course_next_stage);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_course == 1U);

    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::course_next_league);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_course == 5U);

    state.selected_course = 6U;
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::course_previous_league);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_course == 0U);

    state.selected_course = 34U;
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::course_next_league);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_course == 30U);
    state.selected_course = 34U;
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::course_next_stage);
    CHECK(transition.status == FrontendTransitionStatus::ignored);
    CHECK(state.selected_course == 34U);
    state.selected_course = 1U;
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::course_previous_league);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_course == 0U);
    // C runtime generator from seed 1: 41, 18467 -> stage 1, league 1.
    state.course_random_state = 1U;
    const auto restarts = state.course_preview_restarts;
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::course_random);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_course == 1U + 5U * (18467U % 7U));
    CHECK(state.course_preview_restarts == restarts + 1U);
    state.selected_course = 0U;
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::course_previous_league);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.course_preview_restarts == restarts + 2U);
}

void test_options_preview_cancel_and_commit() {
    FrontendNavigationState state;
    CHECK(state.car_graphics_quality == CarGraphicsQuality::good);
    CHECK(!state.realistic_car_shadow);
    CHECK(state.sound_volume == 255U);

    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::open_options);
    CHECK(transition.to == FrontendScreen::options);
    (void)mcr::app::apply_frontend_action(state, FrontendAction::options_normal);
    (void)mcr::app::apply_frontend_action(state,
                                          FrontendAction::options_toggle_shadow);
    (void)mcr::app::set_frontend_sound_volume(state, 32U);
    transition = mcr::app::apply_frontend_action(state,
                                                 FrontendAction::options_cancel);
    CHECK(transition.to == FrontendScreen::main_menu);
    CHECK(state.car_graphics_quality == CarGraphicsQuality::good);
    CHECK(!state.realistic_car_shadow);
    CHECK(state.sound_volume == 255U);

    (void)mcr::app::apply_frontend_action(state, FrontendAction::open_options);
    (void)mcr::app::apply_frontend_action(state,
                                          FrontendAction::options_excellent);
    (void)mcr::app::apply_frontend_action(state,
                                          FrontendAction::options_toggle_shadow);
    (void)mcr::app::set_frontend_sound_volume(state, 64U);
    transition = mcr::app::apply_frontend_action(state,
                                                 FrontendAction::options_done);
    CHECK(transition.to == FrontendScreen::main_menu);
    CHECK(state.car_graphics_quality == CarGraphicsQuality::excellent);
    CHECK(state.realistic_car_shadow);
    CHECK(state.sound_volume == 64U);

    (void)mcr::app::apply_frontend_action(state, FrontendAction::open_options);
    CHECK(state.pending_car_graphics_quality == CarGraphicsQuality::excellent);
    CHECK(state.pending_realistic_car_shadow);
    CHECK(state.pending_sound_volume == 64U);
}

void test_driver_create_bind_and_first_run_recovery() {
    FrontendNavigationState state;
    (void)mcr::app::apply_frontend_action(state, FrontendAction::open_drivers);
    (void)mcr::app::apply_frontend_action(state, FrontendAction::open_new_driver);
    CHECK(state.screen == FrontendScreen::driver_name_editor);
    state.edited_driver_name = "RacerX";
    (void)mcr::app::apply_frontend_action(state, FrontendAction::save_driver_name);
    CHECK(state.screen == FrontendScreen::driver_configuration);
    (void)mcr::app::apply_frontend_action(state,
                                          FrontendAction::restore_driver_defaults);
    CHECK(state.driver_bindings[0] == 0x52U);
    (void)mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_driver_configuration);
    CHECK(state.screen == FrontendScreen::drivers);
    CHECK(state.selected_driver_slot == 1U);
    CHECK(state.driver_names[1] == "RacerX");

    (void)mcr::app::apply_frontend_action(state, FrontendAction::close_panel);
    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::open_single_player);
    CHECK(transition.to == FrontendScreen::driver_picker);
    (void)mcr::app::apply_frontend_action(
        state, FrontendAction::select_empty_driver_1);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_selected_driver);
    CHECK(transition.to == FrontendScreen::single_player_setup);

    FrontendNavigationState first_run;
    (void)mcr::app::apply_frontend_action(first_run, FrontendAction::open_drivers);
    (void)mcr::app::apply_frontend_action(
        first_run, FrontendAction::open_driver_delete_confirmation);
    (void)mcr::app::apply_frontend_action(
        first_run, FrontendAction::confirm_driver_delete_yes);
    CHECK(first_run.screen == FrontendScreen::first_run_driver_prompt);
    (void)mcr::app::apply_frontend_action(
        first_run, FrontendAction::confirm_first_run_driver_prompt);
    first_run.edited_driver_name = "NewPlayer";
    (void)mcr::app::apply_frontend_action(
        first_run, FrontendAction::complete_first_run_name);
    (void)mcr::app::apply_frontend_action(
        first_run, FrontendAction::confirm_first_run_driver_configuration);
    CHECK(first_run.screen == FrontendScreen::main_menu);
    CHECK(first_run.driver_names[0] == "NewPlayer");
}

void test_driver_selection_and_first_run_recovery() {
    FrontendNavigationState state;
    (void)mcr::app::apply_frontend_action(state,
                                          FrontendAction::open_single_player);
    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::select_empty_driver_3);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_driver_slot == 3U);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_selected_driver);
    CHECK(transition.status == FrontendTransitionStatus::ignored);
    CHECK(state.screen == FrontendScreen::driver_picker);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::select_existing_driver);
    CHECK(state.selected_driver_slot == 0U);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_selected_driver);
    CHECK(transition.to == FrontendScreen::single_player_setup);

    state.screen = FrontendScreen::driver_delete_confirmation;
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_driver_delete_yes);
    CHECK(transition.to == FrontendScreen::first_run_driver_prompt);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_first_run_driver_prompt);
    CHECK(transition.to == FrontendScreen::first_run_name_editor);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::complete_first_run_name);
    CHECK(transition.to == FrontendScreen::first_run_driver_configuration);
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_first_run_driver_configuration);
    CHECK(transition.to == FrontendScreen::main_menu);
}

}  // namespace

void test_menu_sound_rules() {
    using mcr::app::FrontendAction;
    using mcr::app::FrontendScreen;
    using mcr::app::frontend_panel_slides_in;
    const auto slides = [](FrontendAction action, FrontendScreen from,
                           FrontendScreen to) {
        return frontend_panel_slides_in(action, from, to);
    };
    if (!slides(FrontendAction::open_drivers, FrontendScreen::main_menu,
                FrontendScreen::drivers) ||
        !slides(FrontendAction::save_driver_name,
                FrontendScreen::driver_name_editor,
                FrontendScreen::driver_configuration) ||
        // Closing a panel and appearing screens outside the list are silent.
        slides(FrontendAction::close_panel, FrontendScreen::drivers,
               FrontendScreen::main_menu) ||
        slides(FrontendAction::open_about, FrontendScreen::main_menu,
               FrontendScreen::about) ||
        !mcr::app::frontend_screen_is_silent(
            FrontendScreen::exit_confirmation) ||
        mcr::app::frontend_screen_is_silent(FrontendScreen::main_menu)) {
        ++g_failures;
        std::cerr << "menu sound rules\n";
    }
}

int main() {
    test_main_menu_routes();
    test_observed_single_player_time_trial_entry();
    test_course_cancel_dialog_destinations();
    test_setup_cancel_dialog_destinations();
    test_pause_resume_retry_cancel_and_unresolved_quit();
    test_unverified_default_and_disabled_route_are_not_guessed();
    test_course_selector_controls_and_resource_bounds();
    test_driver_selection_and_first_run_recovery();
    {
        FrontendNavigationState state;
        state.screen = FrontendScreen::time_trial_race;
        state.selected_course = 7U;
        const auto left = apply_frontend_action(
            state, FrontendAction::finish_time_trial);
        CHECK(left.status == FrontendTransitionStatus::transitioned);
        CHECK(state.screen == FrontendScreen::course_selector);
        CHECK(state.selected_course == 7U);
    }
    test_options_preview_cancel_and_commit();
    test_driver_create_bind_and_first_run_recovery();
    test_vehicle_selection_bounds_and_default_mapping();
    test_championship_car_purchase_uses_only_observed_prices();
    test_observed_garage_tabs_funds_dialog_and_laser_transaction();
    test_game_menu_car_selector_keeps_unobserved_controls_explicit();
    test_time_trial_vehicle_selector_only_confirms_observed_micro();
    test_new_championship_selector_tracks_observed_purchase_summary();
    test_menu_sound_rules();
    if (g_failures != 0) {
        std::cerr << g_failures << " frontend navigation checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "frontend navigation checks passed\n";
    return EXIT_SUCCESS;
}
