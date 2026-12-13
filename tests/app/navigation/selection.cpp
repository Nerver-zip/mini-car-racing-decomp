#include "sections.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace mcr::app::test {

namespace {

void test_vehicle_selection_bounds_and_default_mapping(NavigationChecks &checks) {
    FrontendNavigationState state;
    state.screen = FrontendScreen::vehicle_selector;
    state.vehicle_purchase_return = FrontendScreen::championship_menu;
    CHECK(state.selected_vehicle == 0U);
    auto transition = checks.apply(state, FrontendAction::vehicle_previous);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_vehicle == 7U);
    transition = checks.apply(state, FrontendAction::vehicle_next);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_vehicle == 0U);
    state.selected_vehicle = 7U;
    transition = checks.apply(state, FrontendAction::vehicle_next);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_vehicle == 0U);

    state.vehicle_purchase_return = FrontendScreen::course_selector;
    state.selected_vehicle = 0U;
    transition = checks.apply(state, FrontendAction::vehicle_next);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_vehicle == 1U);
    transition = checks.apply(state, FrontendAction::vehicle_next);
    CHECK(state.selected_vehicle == 2U);
    transition = checks.apply(state, FrontendAction::vehicle_previous);
    CHECK(state.selected_vehicle == 1U);
    transition = checks.apply(state, FrontendAction::cancel_vehicle_selector);
    CHECK(transition.to == FrontendScreen::exit_confirmation);
    CHECK(state.confirmation_return == FrontendScreen::vehicle_selector);
    transition = checks.apply(state, FrontendAction::confirm_prompt_no);
    CHECK(transition.to == FrontendScreen::vehicle_selector);
    CHECK(state.selected_vehicle == 1U);
}

void test_time_trial_selector_takes_every_car(NavigationChecks &checks) {
    for (std::uint8_t model = 0U; model < 8U; ++model) {
        FrontendNavigationState state;
        state.screen = FrontendScreen::vehicle_selector;
        state.vehicle_purchase_return = FrontendScreen::course_selector;
        for (std::uint8_t i = 0U; i < model; ++i)
            (void)checks.apply(state, FrontendAction::vehicle_next);
        const auto transition = checks.apply(state, FrontendAction::buy_selected_vehicle);
        CHECK(transition.to == FrontendScreen::course_selector);
        CHECK(state.selected_vehicle == model);
    }
}

void test_course_cancel_dialog_destinations(NavigationChecks &checks) {
    FrontendNavigationState state;
    state.screen = FrontendScreen::course_selector;

    auto transition = checks.apply(state, FrontendAction::cancel_course_selector);
    CHECK(transition.to == FrontendScreen::exit_confirmation);

    transition = checks.apply(state, FrontendAction::confirm_prompt_no);
    CHECK(transition.to == FrontendScreen::course_selector);

    (void)checks.apply(state, FrontendAction::cancel_course_selector);
    transition = checks.apply(state, FrontendAction::confirm_prompt_yes);
    CHECK(transition.to == FrontendScreen::main_menu);
    CHECK(state.screen == FrontendScreen::main_menu);
}

void test_setup_cancel_dialog_destinations(NavigationChecks &checks) {
    FrontendNavigationState state;
    state.screen = FrontendScreen::single_player_setup;
    state.single_player_choice = SinglePlayerChoice::time_trial;

    auto transition = checks.apply(state, FrontendAction::cancel_single_player_setup);
    CHECK(transition.to == FrontendScreen::exit_confirmation);

    transition = checks.apply(state, FrontendAction::confirm_prompt_no);
    CHECK(transition.to == FrontendScreen::single_player_setup);
    CHECK(state.single_player_choice == SinglePlayerChoice::time_trial);

    (void)checks.apply(state, FrontendAction::cancel_single_player_setup);
    transition = checks.apply(state, FrontendAction::confirm_prompt_yes);
    CHECK(transition.to == FrontendScreen::main_menu);
}

void test_course_selector_controls_and_resource_bounds(NavigationChecks &checks) {
    FrontendNavigationState state;
    state.screen = FrontendScreen::course_selector;

    auto transition = checks.apply(state, FrontendAction::course_previous_stage);
    CHECK(transition.status == FrontendTransitionStatus::ignored);
    CHECK(state.selected_course == 0U);

    transition = checks.apply(state, FrontendAction::course_next_stage);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_course == 1U);

    transition = checks.apply(state, FrontendAction::course_next_league);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_course == 5U);

    state.selected_course = 6U;
    transition = checks.apply(state, FrontendAction::course_previous_league);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_course == 0U);

    state.selected_course = 34U;
    transition = checks.apply(state, FrontendAction::course_next_league);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_course == 30U);
    state.selected_course = 34U;
    transition = checks.apply(state, FrontendAction::course_next_stage);
    CHECK(transition.status == FrontendTransitionStatus::ignored);
    CHECK(state.selected_course == 34U);
    state.selected_course = 1U;
    transition = checks.apply(state, FrontendAction::course_previous_league);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_course == 0U);
    // C runtime generator from seed 1: 41, 18467 -> stage 1, league 1.
    state.course_random_state = 1U;
    const auto restarts = state.course_preview_restarts;
    transition = checks.apply(state, FrontendAction::course_random);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.selected_course == 1U + 5U * (18467U % 7U));
    CHECK(state.course_preview_restarts == restarts + 1U);
    state.selected_course = 0U;
    transition = checks.apply(state, FrontendAction::course_previous_league);
    CHECK(transition.status == FrontendTransitionStatus::selection_updated);
    CHECK(state.course_preview_restarts == restarts + 2U);
}

// The original never seeds its generator (zero-initialised word 0x470c4c);
// these are the courses eight Random presses gave in a headless run.
void test_course_random_follows_unseeded_original(NavigationChecks &checks) {
    FrontendNavigationState state;
    state.screen = FrontendScreen::course_selector;
    for (const unsigned course : {28U, 8U, 10U, 5U, 5U, 13U, 7U, 17U}) {
        (void)checks.apply(state, FrontendAction::course_random);
        CHECK(state.selected_course == course);
    }
}

void test_fun_course_selector(NavigationChecks &checks) {
    using A = FrontendAction;
    using S = FrontendScreen;
    using mcr::app::FrontendTransitionStatus;
    for (std::size_t track = 0U; track < 11U; ++track) {
        CHECK(mcr::app::frontend_fun_world_resource(track) == track + 41U);
    }
    CHECK(!mcr::app::frontend_fun_world_resource(11U));
    for (const auto game :
         {A::select_fun_deathmatch, A::select_fun_capture_flag, A::select_fun_keep_flag}) {
        FrontendNavigationState state;
        const auto act = [&state, &checks](A action) { return checks.apply(state, action); };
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
        CHECK(act(A::course_previous_stage).status == FrontendTransitionStatus::ignored);
        CHECK(act(A::course_previous_league).status == FrontendTransitionStatus::ignored);
        CHECK(act(A::course_next_league).status == FrontendTransitionStatus::ignored);
        CHECK(state.course_preview_restarts == restarts);
        for (unsigned track = 1U; track <= 10U; ++track) {
            (void)act(A::course_next_stage);
            CHECK(state.selected_fun_track == track);
        }
        CHECK(act(A::course_next_stage).status == FrontendTransitionStatus::ignored);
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

} // namespace

void check_selection(NavigationChecks &checks) {
    test_vehicle_selection_bounds_and_default_mapping(checks);
    test_time_trial_selector_takes_every_car(checks);
    test_course_cancel_dialog_destinations(checks);
    test_setup_cancel_dialog_destinations(checks);
    test_course_selector_controls_and_resource_bounds(checks);
    test_course_random_follows_unseeded_original(checks);
    test_fun_course_selector(checks);
}

} // namespace mcr::app::test
