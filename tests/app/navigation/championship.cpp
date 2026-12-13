#include "sections.hpp"

#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/frontend_navigation.hpp"

#include <array>
#include <optional>
#include <string>

namespace mcr::app::test {

namespace {

void test_first_car_purchase_charges_the_price(NavigationChecks &checks) {
    FrontendNavigationState state;
    state.screen = FrontendScreen::vehicle_selector;
    state.vehicle_purchase_return = FrontendScreen::championship_menu;
    state.championship_credits = 11500;
    state.selected_vehicle = 2U;

    // 15000 with 11500: the "Not enough money!" box.
    auto transition = checks.apply(state, FrontendAction::buy_selected_vehicle);
    CHECK(transition.status == FrontendTransitionStatus::transitioned);
    CHECK(state.funds_dialog_open);
    CHECK(state.championship_credits == 11500);
    (void)checks.apply(state, FrontendAction::dismiss_funds_dialog);

    state.selected_vehicle = 1U;
    transition = checks.apply(state, FrontendAction::buy_selected_vehicle);
    CHECK(transition.to == FrontendScreen::championship_menu);
    CHECK(state.championship_credits == 1500);
    CHECK(state.loadout.model == 1U);
}

void test_split_screen_championship_buys_a_car(NavigationChecks &checks) {
    FrontendNavigationState state;
    const auto act = [&state, &checks](FrontendAction action) {
        return checks.apply(state, action);
    };
    (void)act(FrontendAction::open_multiplayer);
    (void)act(FrontendAction::confirm_multiplayer_entry);
    (void)act(FrontendAction::confirm_split_screen);
    (void)act(FrontendAction::confirm_championship_options);
    CHECK(act(FrontendAction::buy_selected_vehicle).to == FrontendScreen::championship_menu);
    // 11500 less the Micro gives the 1700 of the original game menu.
    CHECK(state.championship_credits == 1700);
}

void test_not_enough_money_boxes_block_other_input(NavigationChecks &checks) {
    using A = FrontendAction;
    using S = FrontendScreen;
    FrontendNavigationState state;
    const auto act = [&state, &checks](A action) { return checks.apply(state, action); };
    state.screen = S::championship_menu;
    state.championship_credits = 200;
    (void)act(A::open_championship_garage);
    CHECK(act(A::garage_slot_tire).to == S::championship_garage);
    CHECK(state.funds_dialog_open);
    CHECK(act(A::garage_begin_sell).status == FrontendTransitionStatus::ignored);
    (void)act(A::dismiss_funds_dialog);
    CHECK(!state.funds_dialog_open);
    CHECK(state.championship_credits == 200);
    (void)act(A::close_garage);

    (void)act(A::open_championship_car_selector);
    (void)act(A::vehicle_next);
    CHECK(act(A::buy_selected_vehicle).to == S::championship_car_selector);
    CHECK(state.funds_dialog_open);
    CHECK(act(A::close_championship_car_selector).status == FrontendTransitionStatus::ignored);
    (void)act(A::dismiss_funds_dialog);
    CHECK(!state.funds_dialog_open);
    CHECK(state.selected_vehicle == 1U);
}

void test_saved_championship_routes(NavigationChecks &checks) {
    using mcr::app::ChampionshipDifficulty;
    const auto act = [&checks](FrontendNavigationState &target, FrontendAction action) {
        static_cast<void>(checks.apply(target, action));
    };
    FrontendNavigationState state;
    auto &save = state.saved_championships[0];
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
    // Starting a loaded race leaves the saved checkpoint untouched.
    act(state, FrontendAction::start_championship);
    CHECK(state.screen == FrontendScreen::championship_race);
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
    CHECK(checks.apply(broken, FrontendAction::select_load_championship).status ==
          FrontendTransitionStatus::ignored);
    act(broken, FrontendAction::select_new_championship);
    act(broken, FrontendAction::confirm_single_player_setup);
    CHECK(broken.screen == FrontendScreen::savegame_lost_confirmation);
}

void test_garage_hover_line(NavigationChecks &checks) {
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

} // namespace

void check_championship(NavigationChecks &checks) {
    test_first_car_purchase_charges_the_price(checks);
    test_split_screen_championship_buys_a_car(checks);
    test_not_enough_money_boxes_block_other_input(checks);
    test_saved_championship_routes(checks);
    test_garage_hover_line(checks);
}

} // namespace mcr::app::test
