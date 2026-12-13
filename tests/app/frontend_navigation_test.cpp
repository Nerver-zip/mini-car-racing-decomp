#include "mcr/audio/original_volume.hpp"
#include "mcr/app/frontend_navigation.hpp"

#include <array>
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
    CHECK(state.single_player_choice == SinglePlayerChoice::new_championship);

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

void test_first_car_purchase_charges_the_price() {
    FrontendNavigationState state;
    state.screen = FrontendScreen::vehicle_selector;
    state.vehicle_purchase_return = FrontendScreen::championship_menu;
    state.championship_credits = 11500;
    state.selected_vehicle = 2U;

    // 15000 with 11500: the "Not enough money!" box.
    auto transition = mcr::app::apply_frontend_action(
        state, FrontendAction::buy_selected_vehicle);
    CHECK(transition.status == FrontendTransitionStatus::transitioned);
    CHECK(state.funds_dialog_open);
    CHECK(state.championship_credits == 11500);
    (void)mcr::app::apply_frontend_action(state,
                                          FrontendAction::dismiss_funds_dialog);

    state.selected_vehicle = 1U;
    transition = mcr::app::apply_frontend_action(
        state, FrontendAction::buy_selected_vehicle);
    CHECK(transition.to == FrontendScreen::championship_menu);
    CHECK(state.championship_credits == 1500);
    CHECK(state.loadout.model == 1U);
}

void test_split_screen_championship_buys_a_car() {
    FrontendNavigationState state;
    const auto act = [&state](FrontendAction action) {
        return mcr::app::apply_frontend_action(state, action);
    };
    (void)act(FrontendAction::open_multiplayer);
    (void)act(FrontendAction::confirm_multiplayer_entry);
    (void)act(FrontendAction::confirm_split_screen);
    (void)act(FrontendAction::confirm_championship_options);
    CHECK(act(FrontendAction::buy_selected_vehicle).to ==
          FrontendScreen::championship_menu);
    // 11500 less the Micro gives the 1700 of the original game menu.
    CHECK(state.championship_credits == 1700);
}

void test_game_menu_routes_of_a_versus_session() {
    using A = FrontendAction;
    using S = FrontendScreen;
    FrontendNavigationState state;
    const auto act = [&state](A action) {
        return mcr::app::apply_frontend_action(state, action);
    };
    state.screen = S::versus_options;
    state.versus_money_step = 100U;
    (void)mcr::app::set_frontend_option_slider(
        state, mcr::app::FrontendSlider::versus_money, 124, 148);
    (void)act(A::confirm_mode_options);
    CHECK(state.championship_credits == 162000);
    for (int i = 0; i < 4; ++i) (void)act(A::vehicle_next);
    CHECK(act(A::buy_selected_vehicle).to == S::championship_menu);
    CHECK(state.championship_credits == 135000);

    // Garage: Laser, a second click raises it, then the Van's other slots.
    CHECK(act(A::open_championship_garage).to == S::championship_garage);
    (void)act(A::garage_list_cell_1);
    (void)act(A::garage_list_cell_1);
    CHECK(state.championship_credits == 133500);
    CHECK(state.loadout.front[0U].level == 2U);
    CHECK(state.loadout.front[1U].level == 0U);
    (void)act(A::garage_special);
    CHECK(state.garage_line.message == mcr::app::GarageMessage::none);
    (void)act(A::garage_begin_sell);
    (void)act(A::garage_slot_front_1);
    CHECK(state.championship_credits == 133875);
    // A tab keeps Sell mode; a list click returns to Buy and buys.
    (void)act(A::garage_weapons);
    CHECK(state.garage_transaction_mode ==
          mcr::app::GarageTransactionMode::sell);
    (void)act(A::garage_list_cell_2);
    CHECK(state.garage_transaction_mode ==
          mcr::app::GarageTransactionMode::buy);
    CHECK(state.championship_credits == 132675);
    CHECK(state.loadout.front[1U].level == 1U);
    CHECK(act(A::close_garage).to == S::championship_menu);
    (void)act(A::open_championship_garage);
    CHECK(state.garage_category == mcr::app::GarageCategory::weapons);
    CHECK(state.garage_transaction_mode ==
          mcr::app::GarageTransactionMode::buy);
    CHECK(state.loadout.front[0U].level == 1U);
    (void)act(A::close_garage);

    // Select car: opens on the owned car, Cancel returns without a box.
    CHECK(act(A::open_championship_car_selector).to ==
          S::championship_car_selector);
    CHECK(state.selected_vehicle == 4U);
    CHECK(act(A::buy_selected_vehicle).status ==
          FrontendTransitionStatus::ignored);
    (void)act(A::vehicle_next);
    CHECK(act(A::close_championship_car_selector).to == S::championship_menu);
    CHECK(state.selected_vehicle == 4U);
    // Another car trades the old one in and empties the garage.
    (void)act(A::open_championship_car_selector);
    (void)act(A::vehicle_previous);
    CHECK(act(A::buy_selected_vehicle).to == S::championship_menu);
    // The trade-in counts the Laser level and the machinegun.
    CHECK(state.championship_credits == 132675 + 21225 - 20000);
    CHECK(state.loadout.model == 3U);
    CHECK(state.loadout.front[0U].level == 0U);

    CHECK(act(A::open_driver_configuration).to == S::driver_configuration);
    CHECK(act(A::cancel_driver_configuration).to == S::championship_menu);
    (void)act(A::open_driver_configuration);
    CHECK(act(A::confirm_driver_configuration).to == S::championship_menu);
    (void)act(A::quit_championship);
    CHECK(act(A::confirm_prompt_yes).to == S::main_menu);
}

void test_not_enough_money_boxes_block_other_input() {
    using A = FrontendAction;
    using S = FrontendScreen;
    FrontendNavigationState state;
    const auto act = [&state](A action) {
        return mcr::app::apply_frontend_action(state, action);
    };
    state.screen = S::championship_menu;
    state.championship_credits = 200;
    (void)act(A::open_championship_garage);
    CHECK(act(A::garage_slot_tire).to == S::championship_garage);
    CHECK(state.funds_dialog_open);
    CHECK(act(A::garage_begin_sell).status ==
          FrontendTransitionStatus::ignored);
    (void)act(A::dismiss_funds_dialog);
    CHECK(!state.funds_dialog_open);
    CHECK(state.championship_credits == 200);
    (void)act(A::close_garage);

    (void)act(A::open_championship_car_selector);
    (void)act(A::vehicle_next);
    CHECK(act(A::buy_selected_vehicle).to == S::championship_car_selector);
    CHECK(state.funds_dialog_open);
    CHECK(act(A::close_championship_car_selector).status ==
          FrontendTransitionStatus::ignored);
    (void)act(A::dismiss_funds_dialog);
    CHECK(!state.funds_dialog_open);
    CHECK(state.selected_vehicle == 1U);
}

void test_time_trial_selector_takes_every_car() {
    for (std::uint8_t model = 0U; model < 8U; ++model) {
        FrontendNavigationState state;
        state.screen = FrontendScreen::vehicle_selector;
        state.vehicle_purchase_return = FrontendScreen::course_selector;
        for (std::uint8_t i = 0U; i < model; ++i)
            (void)mcr::app::apply_frontend_action(state,
                                                  FrontendAction::vehicle_next);
        const auto transition = mcr::app::apply_frontend_action(
            state, FrontendAction::buy_selected_vehicle);
        CHECK(transition.to == FrontendScreen::course_selector);
        CHECK(state.selected_vehicle == model);
    }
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
        state, FrontendAction::select_load_championship);
    CHECK(transition.status == FrontendTransitionStatus::ignored);
    CHECK(transition.to == FrontendScreen::single_player_setup);
}

// Behaviour observed on the original (FRONTEND-LOCAL-EDGES.md).
void test_observed_local_edges() {
    using A = FrontendAction;
    using S = FrontendScreen;
    FrontendNavigationState state;
    const auto act = [&state](A action) {
        return mcr::app::apply_frontend_action(state, action);
    };

    // Controls and Delete do nothing on an empty driver row.
    (void)act(A::open_drivers);
    (void)act(A::select_empty_driver_2);
    CHECK(act(A::open_driver_configuration).status ==
          FrontendTransitionStatus::ignored);
    CHECK(act(A::open_driver_delete_confirmation).status ==
          FrontendTransitionStatus::ignored);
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
    CHECK(state.driver_binding_sets[0][0] ==
          mcr::app::default_driver_bindings[0]);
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
        (void)mcr::app::apply_frontend_action(full, A::open_drivers);
        CHECK(full.drivers_row == mcr::app::frontend_no_player);
        for (const auto action : {A::open_new_driver, A::open_driver_configuration,
                                  A::open_driver_delete_confirmation}) {
            CHECK(mcr::app::apply_frontend_action(full, action).status ==
                  FrontendTransitionStatus::ignored);
            CHECK(full.screen == S::drivers);
        }
        (void)mcr::app::apply_frontend_action(full, A::select_empty_driver_7);
        CHECK(full.drivers_row == 7U);
        CHECK(mcr::app::apply_frontend_action(full, A::open_new_driver).status ==
              FrontendTransitionStatus::ignored);
        CHECK(mcr::app::apply_frontend_action(full, A::open_driver_configuration).status ==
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
    CHECK(act(A::buy_selected_vehicle).status ==
          FrontendTransitionStatus::transitioned);
    CHECK(state.screen == S::vehicle_selector && state.funds_dialog_open);
    CHECK(!mcr::app::frontend_escape_action(state));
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
    CHECK(state.garage_transaction_mode ==
          mcr::app::GarageTransactionMode::buy);
    CHECK(state.championship_credits == 4250);
}

void test_saved_championship_routes() {
    using mcr::app::ChampionshipDifficulty;
    const auto act = [](FrontendNavigationState& target,
                        FrontendAction action) {
        static_cast<void>(mcr::app::apply_frontend_action(target, action));
    };
    FrontendNavigationState state;
    auto& save = state.saved_championships[0];
    save.present = save.usable = true;
    save.league = 2U;
    save.difficulty = ChampionshipDifficulty::hard;
    save.credits = 1234;
    save.emblem = 5U;
    save.loadout.model = 3U;
    save.loadout.motor = 2U;
    state.driver_emblems[0] = 1U;
    state.screen = FrontendScreen::driver_picker;
    act(state, FrontendAction::confirm_selected_driver);
    // Setup shows the saved emblem with Load preselected.
    CHECK(state.single_player_choice == SinglePlayerChoice::load_championship);
    CHECK(state.player_emblems[0] == 5U);

    // New Championship asks first; No keeps the save.
    act(state, FrontendAction::select_new_championship);
    act(state, FrontendAction::confirm_single_player_setup);
    CHECK(state.screen == FrontendScreen::savegame_lost_confirmation);
    act(state, FrontendAction::confirm_prompt_no);
    CHECK(state.screen == FrontendScreen::single_player_setup);
    CHECK(state.saved_championships[0].usable);
    CHECK(state.single_player_choice == SinglePlayerChoice::new_championship);

    act(state, FrontendAction::select_load_championship);
    act(state, FrontendAction::confirm_single_player_setup);
    CHECK(state.screen == FrontendScreen::championship_menu);
    CHECK(state.championship_credits == 1234);
    CHECK(state.championship_league == 2U);
    CHECK(state.championship_difficulty == ChampionshipDifficulty::hard);
    CHECK(state.loadout.model == 3U && state.loadout.motor == 2U);
    CHECK(state.selected_vehicle == 3U && state.player_emblems[0] == 5U);
    CHECK(!state.split_championship);
    CHECK(state.driver_emblems[0] == 5U);
    // Racing stays unsupported and produces nothing.
    act(state, FrontendAction::start_championship);
    CHECK(state.screen == FrontendScreen::unsupported_mode_notice);
    CHECK(state.saved_championships[0].credits == 1234);

    // Yes loses the save at once, before the options are confirmed.
    state.screen = FrontendScreen::single_player_setup;
    state.single_player_choice = SinglePlayerChoice::new_championship;
    act(state, FrontendAction::confirm_single_player_setup);
    act(state, FrontendAction::confirm_prompt_yes);
    CHECK(state.screen == FrontendScreen::championship_options);
    CHECK(state.saved_championships[0].erase);
    CHECK(!state.saved_championships[0].present);
    CHECK(!mcr::app::frontend_can_load_championship(state));
    act(state, FrontendAction::confirm_championship_options);
    CHECK(state.championship_league == 0U);

    // An undecodable save stays dimmed but still warns (native choice).
    FrontendNavigationState broken;
    broken.screen = FrontendScreen::single_player_setup;
    broken.saved_championships[0].present = true;
    CHECK(mcr::app::apply_frontend_action(
              broken, FrontendAction::select_load_championship)
              .status == FrontendTransitionStatus::ignored);
    act(broken, FrontendAction::select_new_championship);
    act(broken, FrontendAction::confirm_single_player_setup);
    CHECK(broken.screen == FrontendScreen::savegame_lost_confirmation);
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

// Original volume law, slider scale and release order (FRONTEND-AUDIO.md).
void test_original_volume_and_focus_sound_rules() {
    const auto near = [](float value, float expected) {
        return value > expected * 0.999F && value < expected * 1.001F;
    };
    CHECK(near(mcr::audio::original_stream_gain(100U), 1.0F));
    CHECK(near(mcr::audio::original_effect_gain(100U), 1.0F));
    CHECK(near(mcr::audio::original_stream_gain(50U), 0.31441F));   // -10.05 dB
    CHECK(near(mcr::audio::original_effect_gain(50U), 0.098061F));  // -20.17 dB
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
    CHECK(original_race_voice_gain(104U, 50U, true) ==
          mcr::audio::original_table_gain(26U));
    CHECK(original_race_voice_gain(104U, 100U, false) >
          original_race_voice_gain(104U, 100U, true) * 0.999F);

    // Offset 53 (x=60 on the panel) of the 170 px slider is value 24, not 25.
    CHECK(mcr::app::frontend_volume_master(
              mcr::app::frontend_volume_slider_value(53, 170)) == 24U);
    CHECK(mcr::app::frontend_volume_slider_value(0, 170) == 0U);
    CHECK(mcr::app::frontend_volume_slider_value(169, 170) == 255U);

    FrontendNavigationState state;
    (void)mcr::app::apply_frontend_action(state, FrontendAction::open_options);
    mcr::app::release_frontend_volume_slider(state, std::uint8_t{61U});
    CHECK(mcr::app::frontend_audible_volume(state) == 255U);
    CHECK(state.pending_sound_volume == 61U);
    mcr::app::release_frontend_volume_slider(state, std::uint8_t{209U});
    CHECK(mcr::app::frontend_audible_volume(state) == 61U);
    (void)mcr::app::apply_frontend_action(state, FrontendAction::options_done);
    CHECK(mcr::app::frontend_audible_volume(state) == 209U);

    // Returning to a control after the keyboard moved the focus sounds again.
    CHECK(mcr::app::frontend_pointer_focus_sounds(false, false, false));
    CHECK(!mcr::app::frontend_pointer_focus_sounds(true, false, false));
    CHECK(!mcr::app::frontend_pointer_focus_sounds(false, true, true));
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

    // A stored pilot on an empty record stays highlighted and cannot be
    // confirmed (observed with a native-written file).
    FrontendNavigationState emptied;
    emptied.driver_names[0] = "bravo";
    emptied.selected_driver_slot = 1U;
    transition = mcr::app::apply_frontend_action(
        emptied, FrontendAction::open_single_player);
    CHECK(transition.to == FrontendScreen::driver_picker);
    CHECK(emptied.selected_driver_slot == 1U);
    transition = mcr::app::apply_frontend_action(
        emptied, FrontendAction::confirm_selected_driver);
    CHECK(transition.to == FrontendScreen::driver_picker);

    // "Buy car" stays dimmed for the next player's selector until an arrow.
    FrontendNavigationState stale;
    stale.screen = FrontendScreen::championship_car_selector;
    stale.selected_vehicle = stale.loadout.model;
    (void)mcr::app::apply_frontend_action(
        stale, FrontendAction::close_championship_car_selector);
    stale.screen = FrontendScreen::vehicle_selector;
    stale.vehicle_purchase_return = FrontendScreen::championship_menu;
    stale.championship_credits = 11500;
    transition = mcr::app::apply_frontend_action(
        stale, FrontendAction::buy_selected_vehicle);
    CHECK(transition.to == FrontendScreen::vehicle_selector);
    (void)mcr::app::apply_frontend_action(stale, FrontendAction::vehicle_next);
    CHECK(!stale.buy_car_stays_dimmed);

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

// The original never seeds its generator (zero-initialised word 0x470c4c);
// these are the courses eight Random presses gave in a headless run.
void test_course_random_follows_unseeded_original() {
    FrontendNavigationState state;
    state.screen = FrontendScreen::course_selector;
    for (const unsigned course : {28U, 8U, 10U, 5U, 5U, 13U, 7U, 17U}) {
        (void)mcr::app::apply_frontend_action(state,
                                              FrontendAction::course_random);
        CHECK(state.selected_course == course);
    }
}

void test_startup_first_run() {
    FrontendNavigationState state;
    mcr::app::begin_first_run(state);
    CHECK(state.screen == FrontendScreen::first_run_driver_prompt);
    CHECK(state.startup_driver_prompt && state.pending_new_driver);
    CHECK(state.edited_driver_name == "Player");
    (void)mcr::app::apply_frontend_action(
        state, FrontendAction::confirm_first_run_driver_prompt);
    CHECK(state.screen == FrontendScreen::first_run_name_editor);
    CHECK(!state.startup_driver_prompt);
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

// 0x4440d0 distance fading in the turned, 0.6-squashed 16.16 space.
void test_positional_voice_fading() {
    using mcr::audio::original_attenuated_level;
    CHECK(original_attenuated_level(240U, 1.0F, 5.0F, 1.0F, 5.0F) == 240U);
    CHECK(original_attenuated_level(240U, 9.0F, 5.0F, 1.0F, 5.0F) == 0U);
    // One unit along the first turned axis: d = 1 of a 3.5 radius.
    const auto level = original_attenuated_level(
        255U, 0.70710678F, -0.70710678F, 0.0F, 0.0F);
    CHECK(level == 182U);
}

// Observed: an empty name opens an "n/a" configuration and keeps no driver.
void test_empty_driver_name() {
    FrontendNavigationState state;
    state.driver_names = {};
    begin_first_run(state);
    (void)apply_frontend_action(state,
        FrontendAction::confirm_first_run_driver_prompt);
    state.edited_driver_name.clear();
    (void)apply_frontend_action(state, FrontendAction::complete_first_run_name);
    CHECK(state.driver_bindings[0] == 0U);
    const auto back = apply_frontend_action(
        state, FrontendAction::confirm_first_run_driver_configuration);
    CHECK(back.to == FrontendScreen::first_run_driver_prompt);
    CHECK(frontend_driver_count(state) == 0U);
    CHECK(state.blank_driver_record);
    CHECK(state.edited_driver_name == "Player");

    FrontendNavigationState later;
    later.driver_names[0] = "a";
    later.screen = FrontendScreen::drivers;
    (void)apply_frontend_action(later, FrontendAction::open_new_driver);
    later.edited_driver_name.clear();
    (void)apply_frontend_action(later, FrontendAction::save_driver_name);
    CHECK(later.screen == FrontendScreen::driver_configuration);
    CHECK(later.driver_bindings[0] == 0U);
    (void)apply_frontend_action(later,
        FrontendAction::confirm_driver_configuration);
    CHECK(later.screen == FrontendScreen::drivers);
    CHECK(frontend_driver_count(later) == 1U);

    std::string typed;
    mcr::app::for_each_frontend_ansi("a\xc3\xa9\xe2\x82\xac\xe4\xb8\xad",
        [&](unsigned char c) { typed.push_back(static_cast<char>(c)); });
    CHECK(typed == "a\xe9\x80?");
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
        mcr::app::frontend_screen_is_silent(FrontendScreen::main_menu) ||
        !mcr::app::frontend_screen_is_silent(
            FrontendScreen::championship_garage) ||
        mcr::app::frontend_screen_is_silent(
            FrontendScreen::championship_menu) ||
        !slides(FrontendAction::open_championship_options,
                FrontendScreen::championship_menu,
                FrontendScreen::championship_options_menu) ||
        !slides(FrontendAction::confirm_prompt_yes,
                FrontendScreen::exit_confirmation,
                FrontendScreen::main_menu) ||
        mcr::app::frontend_garage_sound(1700, 950) != 194U ||
        mcr::app::frontend_garage_sound(950, 1325) != 195U ||
        mcr::app::frontend_garage_sound(950, 950) != 0U) {
        ++g_failures;
        std::cerr << "menu sound rules\n";
    }
}

void test_fun_course_selector() {
    using A = FrontendAction;
    using S = FrontendScreen;
    using mcr::app::FrontendTransitionStatus;
    for (std::size_t track = 0U; track < 11U; ++track) {
        CHECK(mcr::app::frontend_fun_world_resource(track) == track + 41U);
    }
    CHECK(!mcr::app::frontend_fun_world_resource(11U));
    for (const auto game : {A::select_fun_deathmatch,
                            A::select_fun_capture_flag,
                            A::select_fun_keep_flag}) {
        FrontendNavigationState state;
        const auto act = [&state](A action) {
            return mcr::app::apply_frontend_action(state, action);
        };
        (void)act(A::open_multiplayer);
        (void)act(A::confirm_multiplayer_entry);
        (void)act(A::select_fun_mode);
        (void)act(A::confirm_split_screen);
        (void)act(game);
        state.selected_course = 17U;
        state.selected_fun_track = 9U;
        (void)act(A::confirm_mode_options);
        (void)act(A::buy_selected_vehicle);
        CHECK(act(A::start_championship).to == S::course_selector);
        CHECK(state.selected_fun_track == 0U);

        // The ends stop without restarting the preview.
        const auto restarts = state.course_preview_restarts;
        CHECK(act(A::course_previous_stage).status ==
              FrontendTransitionStatus::ignored);
        CHECK(act(A::course_previous_league).status ==
              FrontendTransitionStatus::ignored);
        CHECK(act(A::course_next_league).status ==
              FrontendTransitionStatus::ignored);
        CHECK(state.course_preview_restarts == restarts);
        for (unsigned track = 1U; track <= 10U; ++track) {
            (void)act(A::course_next_stage);
            CHECK(state.selected_fun_track == track);
        }
        CHECK(act(A::course_next_stage).status ==
              FrontendTransitionStatus::ignored);
        CHECK(state.course_preview_restarts == restarts + 10U);
        (void)act(A::course_previous_stage);
        CHECK(state.selected_fun_track == 9U);

        // One rand() per press, modulo 11.
        state.course_random_state = 1U;
        (void)act(A::course_random);
        CHECK(state.selected_fun_track == 41U % 11U);
        (void)act(A::course_random);
        CHECK(state.selected_fun_track == 18467U % 11U);
        CHECK(state.selected_course == 17U);

        CHECK(act(A::cancel_course_selector).to == S::exit_confirmation);
        CHECK(act(A::confirm_prompt_no).to == S::course_selector);
        const auto ok = act(A::confirm_selected_course);
        CHECK(ok.to == S::time_trial_race);
        CHECK(ok.effect == FrontendEffect::launch_fun_sandbox);
        CHECK(act(A::escape_from_time_trial).to == S::time_trial_pause);
        CHECK(act(A::pause_cancel_race).to == S::course_selector);
        (void)act(A::cancel_course_selector);
        CHECK(act(A::confirm_prompt_yes).to == S::main_menu);
    }
}

void test_versus_and_fun_routes() {
    using A = FrontendAction;
    using S = FrontendScreen;
    using mcr::app::FrontendSlider;
    for (const bool versus : {true, false}) {
        FrontendNavigationState state;
        const auto act = [&state](A action) {
            return mcr::app::apply_frontend_action(state, action);
        };
        const auto options = versus ? S::versus_options : S::fun_options;
        (void)act(A::open_multiplayer);
        (void)act(A::confirm_multiplayer_entry);
        (void)act(versus ? A::select_versus_mode : A::select_fun_mode);
        CHECK(act(A::close_panel).to == S::exit_confirmation);
        CHECK(act(A::confirm_prompt_no).to == S::split_screen);
        CHECK(act(A::confirm_split_screen).to == options);
        (void)act(versus ? A::select_championship_hard
                         : A::select_fun_keep_flag);
        const auto money = versus ? FrontendSlider::versus_money
                                  : FrontendSlider::fun_money;
        (void)mcr::app::set_frontend_option_slider(state, money, 147, 148);
        CHECK(act(A::close_panel).to == S::exit_confirmation);
        CHECK(act(A::confirm_prompt_no).to == options);
        CHECK(versus ? state.versus_money_step == 100U
                     : state.fun_money_step == 100U);
        (void)act(A::close_panel);
        CHECK(act(A::confirm_prompt_yes).to == S::main_menu);

        (void)act(A::open_multiplayer);
        (void)act(A::confirm_multiplayer_entry);
        (void)act(versus ? A::select_versus_mode : A::select_fun_mode);
        (void)act(A::confirm_split_screen);
        CHECK(act(A::confirm_mode_options).to == S::vehicle_selector);
        CHECK(state.championship_credits == 10000);
        CHECK(act(A::cancel_vehicle_selector).to == S::exit_confirmation);
        CHECK(act(A::confirm_prompt_no).to == S::vehicle_selector);
        CHECK(act(A::buy_selected_vehicle).to == S::championship_menu);
        CHECK(state.championship_credits == 200);
        CHECK(act(A::open_championship_garage).to == S::championship_garage);
        CHECK(act(A::close_garage).to == S::championship_menu);
        (void)act(A::quit_championship);
        CHECK(act(A::confirm_prompt_no).to == S::championship_menu);
        // Both launch a one-local-player race after choosing a course.
        auto start = act(A::start_championship);
        CHECK(start.to == S::course_selector);
        CHECK(mcr::app::frontend_fun_course_selector(state) != versus);
        start = act(A::confirm_selected_course);
        CHECK(start.to == S::time_trial_race);
        CHECK(start.effect == (versus ? FrontendEffect::launch_versus
                                      : FrontendEffect::launch_fun_sandbox));
        if (versus) {
            state.post_race.versus_result = true;
            state.screen = S::race_results;
            state.post_race.rows.resize(3);
            state.post_race.rows[0].participant = 1;
            state.post_race.rows[1].participant = 0;
            state.post_race.rows[2].participant = 2;
            state.post_race.rows[2].rating_points = 1600;
            CHECK(act(A::championship_results_ok).to == S::overall_rating);
            CHECK(state.post_race.rows[0].points == 1600);
            CHECK(state.post_race.rows[1].participant == 0);
            CHECK(act(A::overall_rating_ok).to == S::championship_menu);
            CHECK(!state.post_race.versus_result);
            CHECK(act(A::start_championship).to == S::course_selector);
            CHECK(act(A::confirm_selected_course).effect == FrontendEffect::launch_versus);
            CHECK(act(A::escape_from_time_trial).to == S::time_trial_pause);
            CHECK(act(A::pause_cancel_race).to == S::course_selector);
        }
    }

    // Original click points relative to the 148-pixel sliders.
    FrontendNavigationState state;
    state.screen = S::versus_options;
    const auto set = [&state](FrontendSlider slider, int x) {
        (void)mcr::app::set_frontend_option_slider(state, slider, x, 148);
    };
    CHECK(mcr::app::frontend_option_slider_position(
              state, FrontendSlider::versus_laps, 148) == 42);
    set(FrontendSlider::versus_laps, 386 - 362);
    CHECK(state.versus_laps == 1U);
    set(FrontendSlider::versus_laps, 486 - 362);
    CHECK(state.versus_laps == 8U);
    set(FrontendSlider::versus_computer, 386 - 362);
    CHECK(state.versus_computer == 0U);
    set(FrontendSlider::versus_money, 386 - 362);
    CHECK(mcr::app::frontend_mode_money(state.versus_money_step) == 11000);
    set(FrontendSlider::versus_money, 486 - 362);
    CHECK(mcr::app::frontend_mode_money(state.versus_money_step) == 162000);
    state.screen = S::fun_options;
    set(FrontendSlider::fun_limit, 555 - 429);
    CHECK(state.fun_limit == 100U);
    set(FrontendSlider::fun_money, 555 - 429);
    CHECK(mcr::app::frontend_mode_money(state.fun_money_step) == 160000);
}

void test_post_race_routes() {
    using mcr::app::PostRaceOutcome;
    using S = FrontendScreen;
    using A = FrontendAction;
    FrontendNavigationState state;
    state.screen = S::championship_pause;
    static_cast<void>(apply_frontend_action(state, A::championship_pause_resume));
    CHECK(state.screen == S::championship_race);
    const auto after_rating = [&](PostRaceOutcome outcome) {
        state.screen = S::overall_rating;
        state.post_race.outcome = outcome;
        static_cast<void>(apply_frontend_action(state, A::overall_rating_ok));
        return state.screen;
    };
    CHECK(after_rating(PostRaceOutcome::none) == S::championship_menu);
    CHECK(after_rating(PostRaceOutcome::not_qualified) == S::not_qualified);
    static_cast<void>(apply_frontend_action(state, A::not_qualified_ok));
    CHECK(state.screen == S::main_menu);
    CHECK(after_rating(PostRaceOutcome::new_league) == S::new_league);
    static_cast<void>(apply_frontend_action(state, A::new_league_ok));
    CHECK(state.screen == S::championship_menu);
    state.screen = S::race_results;
    state.post_race.fun_result = true;
    static_cast<void>(apply_frontend_action(state, A::championship_results_ok));
    CHECK(state.screen == S::overall_rating);
    static_cast<void>(apply_frontend_action(state, A::overall_rating_ok));
    CHECK(state.screen == S::course_selector);
    CHECK(!state.post_race.fun_result);
    // A fresh frontend has no report until a race supplies one.
    CHECK(FrontendNavigationState{}.post_race.rows.empty());
}

void test_garage_hover_line() {
    using A = FrontendAction;
    FrontendNavigationState state;
    CHECK(!mcr::app::hover_frontend_garage(state, A::garage_slot_motor));
    state.screen = FrontendScreen::championship_garage;
    const auto text = [&] { return mcr::app::garage_line_text(state.garage_line); };
    CHECK(mcr::app::hover_frontend_garage(state, A::garage_list_cell_1));
    CHECK(text().find("Laser") == 0U);
    CHECK(mcr::app::hover_frontend_garage(state, A::garage_slot_motor));
    CHECK(text() == "Upgrade engine! (5000 Credits)");
    CHECK(mcr::app::hover_frontend_garage(state, A::close_garage));
    CHECK(text().empty());
    CHECK(mcr::app::hover_frontend_garage(state, A::garage_swap_1));
    CHECK(text() == "Swap weapons!");
    CHECK(mcr::app::hover_frontend_garage(state, std::nullopt));
    CHECK(text().empty());
    CHECK(state.championship_credits == 11500);
}

void test_network_routes() {
    using A = FrontendAction;
    using S = FrontendScreen;
    FrontendNavigationState state;
    const auto act = [&state](A action) {
        return apply_frontend_action(state, action);
    };
    (void)act(A::open_multiplayer);
    (void)act(A::toggle_network_combo);
    CHECK(state.network_combo_open);
    (void)act(A::select_tcp_ip);
    CHECK(state.network_tcp_ip);
    CHECK(!state.network_combo_open);
    (void)act(A::confirm_multiplayer_entry);
    CHECK(state.screen == S::network_sessions);
    // Nothing is discovered, so Join leads nowhere.
    CHECK(act(A::join_network_session).status ==
          FrontendTransitionStatus::ignored);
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

// WM_CHAR handler RVA 0x290c0; the widths are those of CGSYSTEMFONT8.
void test_driver_name_editing() {
    const auto width = [](const std::string& name) {
        int total = 0;
        for (const char c : name) total += c == 'w' ? 13 : c == 'i' ? 3 : 8;
        return total;
    };
    const auto type = [&](std::string& name, unsigned char c, int times) {
        for (int i = 0; i < times; ++i)
            (void)mcr::app::edit_frontend_driver_name(name, c, width);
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

void test_binding_cancel_asks_only_after_a_change() {
    using A = FrontendAction;
    using S = FrontendScreen;
    for (const auto screen : {S::driver_configuration,
                              S::first_run_driver_configuration}) {
        const bool first_run = screen == S::first_run_driver_configuration;
        const auto left = first_run ? S::main_menu : S::drivers;
        FrontendNavigationState state;
        state.screen = screen;
        if (first_run) {
            state.driver_names = {};
            state.pending_new_driver = true;
        }
        auto unchanged = state;
        CHECK(apply_frontend_action(unchanged, A::cancel_driver_configuration)
                  .to == left);
        CHECK(unchanged.driver_names[0] == "Player");

        state.driver_bindings[0] = 0x14U;
        CHECK(apply_frontend_action(state, A::cancel_driver_configuration).to ==
              S::binding_cancel_confirmation);
        CHECK(apply_frontend_action(state, A::confirm_prompt_no).to == screen);
        CHECK(state.driver_bindings[0] == 0x14U);
        (void)apply_frontend_action(state, A::cancel_driver_configuration);
        CHECK(apply_frontend_action(state, A::confirm_prompt_yes).to == left);
        CHECK(state.driver_names[0] == "Player");
        CHECK(state.driver_binding_sets[0] ==
              mcr::app::default_driver_bindings);
        CHECK(state.driver_bindings == mcr::app::default_driver_bindings);
    }
}

void test_multiplayer_championship_cancel_and_split_screen_exit() {
    using A = FrontendAction;
    using S = FrontendScreen;
    FrontendNavigationState state;
    const auto act = [&state](A action) {
        return apply_frontend_action(state, action);
    };
    (void)act(A::open_multiplayer);
    (void)act(A::confirm_multiplayer_entry);
    (void)act(A::confirm_split_screen);
    CHECK(state.screen == S::championship_options);
    (void)act(A::select_championship_hard);
    CHECK(act(A::cancel_championship_options).to == S::exit_confirmation);
    CHECK(act(A::confirm_prompt_no).to == S::championship_options);
    CHECK(state.championship_difficulty ==
          mcr::app::ChampionshipDifficulty::hard);
    (void)act(A::cancel_championship_options);
    CHECK(act(A::confirm_prompt_yes).to == S::main_menu);
    (void)act(A::open_multiplayer);
    (void)act(A::confirm_multiplayer_entry);
    (void)act(A::close_panel);
    CHECK(act(A::confirm_prompt_yes).to == S::main_menu);
}

void test_network_panels_stay_bounded() {
    using A = FrontendAction;
    using S = FrontendScreen;
    for (const auto panel : {S::network_race_panel, S::network_status_panel}) {
        FrontendNavigationState state;
        state.screen = panel;
        CHECK(apply_frontend_action(state, A::network_panel_unsupported)
                  .status == FrontendTransitionStatus::unresolved);
        CHECK(state.screen == panel);
        (void)apply_frontend_action(state, A::quit_network_panel);
        CHECK(state.screen == S::exit_confirmation);
        (void)apply_frontend_action(state, A::confirm_prompt_no);
        CHECK(state.screen == panel);
    }
}

void test_driver_emblem() {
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
        (void)apply_frontend_action(state,
                                    FrontendAction::confirm_selected_driver);
    };
    open_setup();
    CHECK(state.player_emblems[0] == 8U && state.emblem_hint);
    (void)apply_frontend_action(state, FrontendAction::cycle_emblem);
    CHECK(state.player_emblems[0] == 9U && !state.emblem_hint);

    // Cancel discards the choice; No keeps it on the screen.
    (void)apply_frontend_action(state,
                                FrontendAction::cancel_single_player_setup);
    (void)apply_frontend_action(state, FrontendAction::confirm_prompt_no);
    CHECK(state.player_emblems[0] == 9U);
    (void)apply_frontend_action(state,
                                FrontendAction::cancel_single_player_setup);
    (void)apply_frontend_action(state, FrontendAction::confirm_prompt_yes);
    open_setup();
    CHECK(state.player_emblems[0] == 8U && state.emblem_hint);
    CHECK(state.driver_emblems[0] == 0xffU);

    // Going on stores it.
    (void)apply_frontend_action(state, FrontendAction::cycle_emblem);
    (void)apply_frontend_action(state, FrontendAction::select_time_trial);
    (void)apply_frontend_action(state,
                                FrontendAction::confirm_single_player_setup);
    CHECK(state.driver_emblems[0] == 9U);
    open_setup();
    CHECK(state.player_emblems[0] == 9U && !state.emblem_hint);

    // Split screen shows no hint and stores at the mode options' Ok.
    state.screen = FrontendScreen::multiplayer_entry;
    (void)apply_frontend_action(state,
                                FrontendAction::confirm_multiplayer_entry);
    CHECK(state.screen == FrontendScreen::split_screen && !state.emblem_hint);
    (void)apply_frontend_action(state, FrontendAction::cycle_emblem);
    (void)apply_frontend_action(state, FrontendAction::confirm_split_screen);
    CHECK(state.driver_emblems[0] == 9U);
    (void)apply_frontend_action(state,
                                FrontendAction::confirm_championship_options);
    CHECK(state.driver_emblems[0] == 10U);

    // Leaving an options box by Cancel and Yes stores them too; No does not.
    state.screen = FrontendScreen::split_screen;
    (void)apply_frontend_action(state, FrontendAction::confirm_split_screen);
    state.player_emblems[0] = 4U;
    (void)apply_frontend_action(state,
                                FrontendAction::cancel_championship_options);
    (void)apply_frontend_action(state, FrontendAction::confirm_prompt_no);
    CHECK(state.driver_emblems[0] == 10U);
    (void)apply_frontend_action(state,
                                FrontendAction::cancel_championship_options);
    (void)apply_frontend_action(state, FrontendAction::confirm_prompt_yes);
    CHECK(state.driver_emblems[0] == 4U);
    for (const auto options :
         {FrontendScreen::versus_options, FrontendScreen::fun_options}) {
        state.screen = options;
        state.player_emblems[0] = options == FrontendScreen::fun_options ? 6U : 5U;
        (void)apply_frontend_action(state, FrontendAction::close_panel);
        (void)apply_frontend_action(state, FrontendAction::confirm_prompt_yes);
        CHECK(state.driver_emblems[0] == state.player_emblems[0]);
    }
    CHECK(mcr::app::frontend_screen_stinger(FrontendScreen::not_qualified) ==
          196U);
    CHECK(mcr::app::frontend_screen_stinger(FrontendScreen::new_league) == 197U);
    CHECK(mcr::app::frontend_screen_stinger(FrontendScreen::race_results) == 0U);

    // Records move with their drivers.
    state.driver_names[1] = "Other";
    state.driver_emblems[1] = 2U;
    state.deleted_driver_slot = 0U;
    state.screen = FrontendScreen::driver_delete_confirmation;
    (void)apply_frontend_action(state,
                                FrontendAction::confirm_driver_delete_yes);
    CHECK(state.driver_emblems[0] == 2U && state.driver_emblems[1] == 0xffU);
}

// Up to four local players (analysis/evidence/FRONTEND-LOCAL-PLAYERS.md).
void test_local_players() {
    using A = FrontendAction;
    using S = FrontendScreen;
    using mcr::app::MultiplayerError;
    using mcr::app::frontend_no_player;
    using mcr::app::frontend_active_driver_slot;
    FrontendNavigationState state;
    state.driver_names = {"A", "B", "C", "D"};
    state.driver_emblems = {0xffU, 0xffU, 3U, 3U,
                            0xffU, 0xffU, 0xffU, 0xffU};
    const auto act = [&](A action) {
        return mcr::app::apply_frontend_action(state, action);
    };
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
    CHECK(state.other_player_slots[0] == 3U &&
          state.other_player_slots[1] == frontend_no_player);
    CHECK(act(A::cycle_emblem_3).status ==
          FrontendTransitionStatus::selection_updated);
    CHECK(state.player_emblems[2] == 8U);  // Absent players do not change.
    (void)act(A::close_panel);
    (void)act(A::confirm_prompt_yes);
    (void)act(A::open_multiplayer);
    CHECK(state.player_combos[0] == 1U && state.player_combos[1] == 3U);
    pick(A::toggle_player_combo_1, A::select_player_row_1);
    (void)act(A::close_panel);
    (void)act(A::open_multiplayer);
    CHECK(state.player_combos[0] == 1U);

    // Four players: equal emblems move on, computers fill eight cars.
    for (const auto& [combo, row] :
         {std::pair{A::toggle_player_combo_1, A::select_player_row_1},
          std::pair{A::toggle_player_combo_2, A::select_player_row_2},
          std::pair{A::toggle_player_combo_3, A::select_player_row_3},
          std::pair{A::toggle_player_combo_4, A::select_player_row_4}})
        pick(combo, row);
    (void)act(A::confirm_multiplayer_entry);
    CHECK((state.player_emblems ==
           std::array<std::uint8_t, 4U>{8U, 9U, 3U, 4U}));
    (void)act(A::cycle_emblem);
    (void)act(A::cycle_emblem_2);
    (void)act(A::cycle_emblem_3);
    (void)act(A::cycle_emblem_4);
    CHECK((state.player_emblems ==
           std::array<std::uint8_t, 4U>{10U, 11U, 5U, 6U}));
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
            CHECK(state.driver_binding_sets[0][0] ==
                  mcr::app::default_driver_bindings[0]);
        }
        (void)act(A::start_championship);
    }
    CHECK(state.local_players[1].owns_car);
    CHECK(state.selected_driver_slot == 0U);  // The pilot is unchanged.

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

// Evidence: analysis/evidence/FRONTEND-RACE-BOXES.md.
void test_race_box_input() {
    using K = mcr::app::FrontendKey;
    mcr::app::FrontendRaceBox box{3, 2};
    // Escape and Space (K::other) do nothing; movement does not wrap.
    for (const K key : {K::escape, K::other, K::down, K::right, K::tab}) {
        box.key_down(key);
        CHECK(box.focused == 2 && !box.enter_released());
    }
    box.key_down(K::up);
    box.key_down(K::left);
    box.key_down(K::up);
    CHECK(box.focused == 0);
    box.key_down(K::tab);
    CHECK(box.focused == 1);
    // Enter activates on release, without a pressed look, and only if the
    // focus is still the pressed button.
    box.key_down(K::enter);
    CHECK(box.pressed_look() == -1 && box.enter_released() == 1);
    box.key_down(K::down);
    CHECK(!box.enter_released());
    // A release without a press (key held when the box opened) is ignored.
    mcr::app::FrontendRaceBox fresh{2, 1};
    CHECK(!fresh.enter_released() && !fresh.button_up(0));

    // Mouse: hover focuses, activation on release over the pressed button.
    fresh.pointer_moved(0);
    CHECK(fresh.focused == 0);
    fresh.pointer_moved(-1);
    CHECK(fresh.focused == 0);
    fresh.button_down(1);
    CHECK(fresh.focused == 1 && fresh.pressed_look() == 1);
    fresh.pointer_moved(0);
    CHECK(fresh.focused == 1 && fresh.pressed_look() == -1);
    fresh.pointer_moved(1);
    CHECK(fresh.pressed_look() == 1);
    CHECK(fresh.button_up(1) == 1);
    fresh.button_down(1);
    CHECK(!fresh.button_up(0));
    fresh.button_down(1);
    CHECK(!fresh.button_up(-1));
    fresh.button_down(-1);
    CHECK(!fresh.button_up(0) && fresh.pressed_look() == -1);
}

// Evidence: analysis/evidence/FRONTEND-KEYBOARD.md.
void test_keyboard_rules() {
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
    CHECK(frontend_escape_action(state) == A::quit_main_menu);
    state.screen = S::options;
    CHECK(frontend_escape_action(state) == A::options_cancel);
    state.screen = S::course_selector;
    CHECK(frontend_escape_action(state) == A::cancel_course_selector);
    for (const S screen : {S::drivers, S::about, S::exit_confirmation,
                           S::driver_delete_confirmation,
                           S::first_run_name_editor, S::championship_garage}) {
        state.screen = screen;
        CHECK(!frontend_escape_action(state));
    }
    state.screen = S::multiplayer_entry;
    CHECK(frontend_escape_action(state) == A::close_panel);
    state.multiplayer_error = MultiplayerError::no_driver;
    CHECK(!frontend_escape_action(state));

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
    CHECK(frontend_restores_box_focus(S::exit_confirmation,
                                      S::championship_options));
    CHECK(!frontend_restores_box_focus(S::exit_confirmation, S::main_menu));
    CHECK(frontend_restores_box_focus(S::binding_cancel_confirmation,
                                      S::driver_configuration));
    CHECK(!frontend_restores_box_focus(S::binding_cancel_confirmation,
                                       S::drivers));
    CHECK(!frontend_restores_focus(S::drivers, S::main_menu));
}

int main() {
    test_network_routes();
    test_network_panels_stay_bounded();
    test_first_car_purchase_charges_the_price();
    test_split_screen_championship_buys_a_car();
    test_driver_name_editing();
    test_binding_cancel_asks_only_after_a_change();
    test_multiplayer_championship_cancel_and_split_screen_exit();
    test_game_menu_routes_of_a_versus_session();
    test_not_enough_money_boxes_block_other_input();
    test_time_trial_selector_takes_every_car();
    test_versus_and_fun_routes();
    test_fun_course_selector();
    test_main_menu_routes();
    test_observed_single_player_time_trial_entry();
    test_course_cancel_dialog_destinations();
    test_setup_cancel_dialog_destinations();
    test_pause_resume_retry_cancel_and_unresolved_quit();
    test_unverified_default_and_disabled_route_are_not_guessed();
    test_observed_local_edges();
    test_saved_championship_routes();
    test_course_selector_controls_and_resource_bounds();
    test_driver_selection_and_first_run_recovery();
    test_startup_first_run();
    test_course_random_follows_unseeded_original();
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
    test_original_volume_and_focus_sound_rules();
    test_driver_create_bind_and_first_run_recovery();
    test_vehicle_selection_bounds_and_default_mapping();
    test_menu_sound_rules();
    test_post_race_routes();
    test_garage_hover_line();
    test_driver_emblem();
    test_local_players();
    test_keyboard_rules();
    test_race_box_input();
    test_empty_driver_name();
    test_positional_voice_fading();
    if (g_failures != 0) {
        std::cerr << g_failures << " frontend navigation checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "frontend navigation checks passed\n";
    return EXIT_SUCCESS;
}
