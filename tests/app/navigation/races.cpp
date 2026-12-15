#include "sections.hpp"

#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/frontend_navigation.hpp"

#include <array>
#include <optional>

namespace mcr::app::test {

namespace {

void test_observed_single_player_time_trial_entry(NavigationChecks &checks) {
    FrontendNavigationState state;
    CHECK(state.screen == FrontendScreen::main_menu);

    auto transition = checks.apply(state, FrontendAction::open_single_player);
    CHECK(transition.status == FrontendTransitionStatus::transitioned);
    CHECK(transition.to == FrontendScreen::driver_picker);

    transition = checks.apply(state, FrontendAction::confirm_selected_driver);
    CHECK(transition.to == FrontendScreen::single_player_setup);
    CHECK(state.single_player_choice == SinglePlayerChoice::new_championship);

    transition = checks.apply(state, FrontendAction::select_time_trial);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.screen == FrontendScreen::single_player_setup);

    transition = checks.apply(state, FrontendAction::confirm_single_player_setup);
    CHECK(transition.to == FrontendScreen::vehicle_selector);

    transition = checks.apply(state, FrontendAction::buy_selected_vehicle);
    CHECK(transition.to == FrontendScreen::course_selector);

    transition = checks.apply(state, FrontendAction::confirm_selected_course);
    CHECK(transition.to == FrontendScreen::time_trial_race);
    CHECK(transition.effect == FrontendEffect::launch_time_trial);
}

void test_game_menu_routes_of_a_versus_session(NavigationChecks &checks) {
    using A = FrontendAction;
    using S = FrontendScreen;
    FrontendNavigationState state;
    const auto act = [&state, &checks](A action) { return checks.apply(state, action); };
    state.screen = S::versus_options;
    state.versus_money_step = 100U;
    (void)checks.slider(state, mcr::app::FrontendSlider::versus_money, 124, 148);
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
    CHECK(state.garage_transaction_mode == mcr::app::GarageTransactionMode::sell);
    (void)act(A::garage_list_cell_2);
    CHECK(state.garage_transaction_mode == mcr::app::GarageTransactionMode::buy);
    CHECK(state.championship_credits == 132675);
    CHECK(state.loadout.front[1U].level == 1U);
    CHECK(act(A::close_garage).to == S::championship_menu);
    (void)act(A::open_championship_garage);
    CHECK(state.garage_category == mcr::app::GarageCategory::weapons);
    CHECK(state.garage_transaction_mode == mcr::app::GarageTransactionMode::buy);
    CHECK(state.loadout.front[0U].level == 1U);
    (void)act(A::close_garage);

    // Select car: opens on the owned car, Cancel returns without a box.
    CHECK(act(A::open_championship_car_selector).to == S::championship_car_selector);
    CHECK(state.selected_vehicle == 4U);
    CHECK(act(A::buy_selected_vehicle).status == FrontendTransitionStatus::ignored);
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

void test_pause_resume_retry_cancel_and_unresolved_quit(NavigationChecks &checks) {
    FrontendNavigationState state;
    state.screen = FrontendScreen::time_trial_race;

    auto transition = checks.apply(state, FrontendAction::escape_from_time_trial);
    CHECK(transition.to == FrontendScreen::time_trial_pause);

    transition = checks.apply(state, FrontendAction::pause_resume);
    CHECK(transition.to == FrontendScreen::time_trial_race);
    CHECK(transition.effect == FrontendEffect::resume_time_trial);

    (void)checks.apply(state, FrontendAction::escape_from_time_trial);
    transition = checks.apply(state, FrontendAction::pause_start_again);
    CHECK(transition.to == FrontendScreen::time_trial_race);
    CHECK(transition.effect == FrontendEffect::restart_time_trial);

    (void)checks.apply(state, FrontendAction::escape_from_time_trial);
    transition = checks.apply(state, FrontendAction::pause_quit);
    CHECK(transition.status == FrontendTransitionStatus::unresolved);
    CHECK(transition.from == FrontendScreen::time_trial_pause);
    CHECK(transition.to == FrontendScreen::time_trial_pause);

    transition = checks.apply(state, FrontendAction::pause_cancel_race);
    CHECK(transition.to == FrontendScreen::course_selector);
    CHECK(transition.effect == FrontendEffect::abandon_time_trial);
}

void test_versus_and_fun_routes(NavigationChecks &checks) {
    using A = FrontendAction;
    using S = FrontendScreen;
    using mcr::app::FrontendSlider;
    for (const bool versus : {true, false}) {
        FrontendNavigationState state;
        const auto act = [&state, &checks](A action) { return checks.apply(state, action); };
        const auto options = versus ? S::versus_options : S::fun_options;
        (void)act(A::open_multiplayer);
        (void)act(A::confirm_multiplayer_entry);
        (void)act(versus ? A::select_versus_mode : A::select_fun_mode);
        CHECK(act(A::close_panel).to == S::exit_confirmation);
        CHECK(act(A::confirm_prompt_no).to == S::split_screen);
        CHECK(act(A::confirm_split_screen).to == options);
        (void)act(versus ? A::select_championship_hard : A::select_fun_keep_flag);
        const auto money = versus ? FrontendSlider::versus_money : FrontendSlider::fun_money;
        (void)checks.slider(state, money, 147, 148);
        CHECK(act(A::close_panel).to == S::exit_confirmation);
        CHECK(act(A::confirm_prompt_no).to == options);
        CHECK(versus ? state.versus_money_step == 100U : state.fun_money_step == 100U);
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
        CHECK(start.effect ==
              (versus ? FrontendEffect::launch_versus : FrontendEffect::launch_fun_sandbox));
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
    const auto set = [&state, &checks](FrontendSlider slider, int x) {
        (void)checks.slider(state, slider, x, 148);
    };
    CHECK(mcr::app::frontend_option_slider_position(state, FrontendSlider::versus_laps, 148) == 42);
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

void test_post_race_routes(NavigationChecks &checks) {
    using mcr::app::PostRaceOutcome;
    using S = FrontendScreen;
    using A = FrontendAction;
    FrontendNavigationState state;
    state.screen = S::championship_race;
    CHECK(checks.apply(state, A::championship_race_escape).to == S::championship_pause);
    static_cast<void>(checks.apply(state, A::championship_pause_resume));
    CHECK(state.screen == S::championship_race);
    CHECK(checks.apply(state, A::championship_race_escape).to == S::championship_pause);
    CHECK(checks.apply(state, A::championship_pause_cancel_race).to == S::race_results);
    CHECK(checks.apply(state, A::championship_results_ok).to == S::overall_rating);
    const auto after_rating = [&](PostRaceOutcome outcome) {
        state.screen = S::overall_rating;
        state.post_race.outcome = outcome;
        static_cast<void>(checks.apply(state, A::overall_rating_ok));
        return state.screen;
    };
    CHECK(after_rating(PostRaceOutcome::none) == S::championship_menu);
    CHECK(after_rating(PostRaceOutcome::not_qualified) == S::not_qualified);
    static_cast<void>(checks.apply(state, A::not_qualified_ok));
    CHECK(state.screen == S::main_menu);
    CHECK(after_rating(PostRaceOutcome::new_league) == S::new_league);
    static_cast<void>(checks.apply(state, A::new_league_ok));
    CHECK(state.screen == S::championship_menu);
    CHECK(after_rating(PostRaceOutcome::winner) == S::main_menu);
    for (const auto outcome : {PostRaceOutcome::not_qualified, PostRaceOutcome::new_league,
                               PostRaceOutcome::winner}) {
        state.post_race = {};
        state.post_race.eliminated = {"Bravo", "Charlie"};
        CHECK(after_rating(outcome) == S::not_qualified);
        CHECK(state.post_race.failure_index == 0U);
        CHECK(checks.apply(state, A::not_qualified_ok).to == S::not_qualified);
        CHECK(state.post_race.failure_index == 1U);
        const auto destination = outcome == PostRaceOutcome::new_league ? S::new_league : S::main_menu;
        CHECK(checks.apply(state, A::not_qualified_ok).to == destination);
    }
    state.post_race = {};
    state.screen = S::race_results;
    state.post_race.fun_result = true;
    static_cast<void>(checks.apply(state, A::championship_results_ok));
    CHECK(state.screen == S::overall_rating);
    static_cast<void>(checks.apply(state, A::overall_rating_ok));
    CHECK(state.screen == S::course_selector);
    CHECK(!state.post_race.fun_result);
    // A fresh frontend has no report until a race supplies one.
    CHECK(FrontendNavigationState{}.post_race.rows.empty());
}

// Evidence: analysis/evidence/FRONTEND-RACE-BOXES.md.
void test_race_box_input(NavigationChecks &checks) {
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
    CHECK(!box.enter_released());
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

    // Enter and the pointer each need their own press before releasing.
    fresh.key_down(K::enter);
    CHECK(!fresh.button_up(1));
    CHECK(fresh.enter_released() == 1);
    fresh.button_down(1);
    CHECK(!fresh.enter_released());
    CHECK(fresh.button_up(1) == 1);

    // Losing window focus drops both pending presses and the pressed art.
    fresh.key_down(K::enter);
    fresh.button_down(1);
    fresh.cancel_presses();
    CHECK(fresh.focused == 1 && fresh.pressed_look() == -1);
    CHECK(!fresh.enter_released() && !fresh.button_up(1));
    fresh.key_down(K::enter);
    CHECK(fresh.enter_released() == 1);
}

void test_time_trial_return_to_selected_course(NavigationChecks &checks) {
    FrontendNavigationState state;
    state.screen = FrontendScreen::time_trial_race;
    state.selected_course = 7U;
    const auto left = checks.apply(state, FrontendAction::finish_time_trial);
    CHECK(left.status == FrontendTransitionStatus::transitioned);
    CHECK(state.screen == FrontendScreen::course_selector);
    CHECK(state.selected_course == 7U);
}

} // namespace

void check_races(NavigationChecks &checks) {
    test_observed_single_player_time_trial_entry(checks);
    test_game_menu_routes_of_a_versus_session(checks);
    test_pause_resume_retry_cancel_and_unresolved_quit(checks);
    test_versus_and_fun_routes(checks);
    test_post_race_routes(checks);
    test_race_box_input(checks);
    test_time_trial_return_to_selected_course(checks);
}

} // namespace mcr::app::test
