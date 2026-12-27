#pragma once

#include "mcr/app/frontend_navigation.hpp"

#include <cstddef>
#include <cstdint>

namespace mcr::app::frontend {

inline FrontendTransitionResult result_for(FrontendScreen from,
                                           const FrontendNavigationState &state,
                                           FrontendTransitionStatus status,
                                           FrontendEffect effect = FrontendEffect::none) noexcept {
    return {status, from, state.screen, effect};
}

// One action captures its origin before any screen or modal state changes.
// Only dispatch() is exposed. Each handler owns one screen or a pair of
// screens with identical controls.
class Navigation {
  public:
    Navigation(FrontendNavigationState &state, FrontendAction action)
        : state(state), action(action), from(state.screen) {}
    FrontendTransitionResult dispatch();

  private:
    FrontendTransitionResult experimental_league(const ExperimentalLeague &league);
    FrontendNavigationState &state;
    const FrontendAction action;
    const FrontendScreen from;

    FrontendTransitionResult result(FrontendTransitionStatus status) const {
        return result_for(from, state, status);
    }
    FrontendTransitionResult changed(FrontendEffect effect = FrontendEffect::none) const {
        return result_for(from, state, FrontendTransitionStatus::transitioned, effect);
    }

    // menu_actions.cpp
    FrontendTransitionResult main_menu();
    FrontendTransitionResult options();
    FrontendTransitionResult about();
    FrontendTransitionResult exit_confirmation();

    // driver_actions.cpp
    FrontendTransitionResult drivers();
    FrontendTransitionResult driver_picker();
    FrontendTransitionResult driver_name_editor();
    FrontendTransitionResult driver_configuration();
    FrontendTransitionResult driver_delete_confirmation();
    FrontendTransitionResult binding_cancel_confirmation();
    FrontendTransitionResult first_run_driver_prompt();
    FrontendTransitionResult first_run_name_editor();
    FrontendTransitionResult first_run_driver_configuration();

    // multiplayer_actions.cpp
    FrontendTransitionResult multiplayer_entry();
    FrontendTransitionResult network_sessions();
    FrontendTransitionResult network_race_panel();
    FrontendTransitionResult network_lobby();
    FrontendTransitionResult versus_options();
    FrontendTransitionResult fun_options();

    // setup_actions.cpp
    FrontendTransitionResult single_player_setup();
    FrontendTransitionResult begin_single_player();
    FrontendTransitionResult championship_options();
    FrontendTransitionResult savegame_lost_confirmation();

    // garage_actions.cpp
    FrontendTransitionResult vehicle_selector();
    FrontendTransitionResult championship_menu();
    FrontendTransitionResult championship_garage();
    FrontendTransitionResult championship_car_selector();

    // tour_actions.cpp
    FrontendTransitionResult tour_map();
    FrontendTransitionResult tour_league();
    FrontendTransitionResult tour_result();
    FrontendTransitionResult tour_league_completed();
    FrontendTransitionResult tour_menu();
    FrontendTransitionResult open_league(std::uint8_t league);
    FrontendTransitionResult start_world();

    // stats_actions.cpp
    FrontendTransitionResult stats_drivers();
    FrontendTransitionResult stats();

    // race_actions.cpp
    FrontendTransitionResult course_selector();
    FrontendTransitionResult unsupported_mode_notice();
    FrontendTransitionResult championship_race();
    FrontendTransitionResult championship_pause();
    FrontendTransitionResult race_results();
    FrontendTransitionResult overall_rating();
    FrontendTransitionResult not_qualified();
    FrontendTransitionResult new_league();
    FrontendTransitionResult time_trial_race();
    FrontendTransitionResult time_trial_pause();
};

void leave_local_game(FrontendNavigationState &state) noexcept;
void open_local_players(FrontendNavigationState &state) noexcept;
void load_emblems(FrontendNavigationState &state, bool single_player) noexcept;
void store_emblems(FrontendNavigationState &state) noexcept;
void cycle_emblem(FrontendNavigationState &state, std::size_t player) noexcept;
void reset_session(FrontendNavigationState &state, std::int32_t money) noexcept;

} // namespace mcr::app::frontend
