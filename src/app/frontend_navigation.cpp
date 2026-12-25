#include "mcr/app/frontend_navigation.hpp"

#include "frontend/navigation.hpp"
#include "mcr/app/frontend_tour.hpp"

namespace mcr::app {

FrontendTransitionResult apply_frontend_action(FrontendNavigationState &state,
                                               FrontendAction action) {
    const auto transition = frontend::Navigation{state, action}.dispatch();
    store_frontend_campaign_garage(state);
    return transition;
}

FrontendTransitionResult frontend::Navigation::dispatch() {
    switch (from) {
    case FrontendScreen::main_menu: return main_menu();
    case FrontendScreen::drivers: return drivers();
    case FrontendScreen::options: return options();
    case FrontendScreen::about: return about();
    case FrontendScreen::multiplayer_entry: return multiplayer_entry();
    case FrontendScreen::network_notice:
        if (action == FrontendAction::dismiss_network_notice) {
            state.screen = state.notice_return;
            state.lan.error.clear();
            return changed();
        }
        return result(FrontendTransitionStatus::ignored);
    case FrontendScreen::network_sessions: return network_sessions();
    case FrontendScreen::network_race_panel:
    case FrontendScreen::network_status_panel: return network_race_panel();
    case FrontendScreen::network_lobby:
    case FrontendScreen::split_screen: return network_lobby();
    case FrontendScreen::versus_options: return versus_options();
    case FrontendScreen::fun_options: return fun_options();
    case FrontendScreen::driver_picker: return driver_picker();
    case FrontendScreen::single_player_setup: return single_player_setup();
    case FrontendScreen::championship_options: return championship_options();
    case FrontendScreen::vehicle_selector: return vehicle_selector();
    case FrontendScreen::course_selector: return course_selector();
    case FrontendScreen::savegame_lost_confirmation: return savegame_lost_confirmation();
    case FrontendScreen::exit_confirmation: return exit_confirmation();
    case FrontendScreen::championship_menu: return championship_menu();
    case FrontendScreen::championship_garage: return championship_garage();
    case FrontendScreen::championship_car_selector: return championship_car_selector();
    case FrontendScreen::championship_options_menu: return options();
    case FrontendScreen::driver_name_editor: return driver_name_editor();
    case FrontendScreen::driver_configuration: return driver_configuration();
    case FrontendScreen::driver_delete_confirmation: return driver_delete_confirmation();
    case FrontendScreen::binding_cancel_confirmation: return binding_cancel_confirmation();
    case FrontendScreen::first_run_driver_prompt: return first_run_driver_prompt();
    case FrontendScreen::first_run_name_editor: return first_run_name_editor();
    case FrontendScreen::first_run_driver_configuration: return first_run_driver_configuration();
    case FrontendScreen::unsupported_mode_notice: return unsupported_mode_notice();
    case FrontendScreen::championship_race: return championship_race();
    case FrontendScreen::championship_pause: return championship_pause();
    case FrontendScreen::race_results: return race_results();
    case FrontendScreen::overall_rating: return overall_rating();
    case FrontendScreen::not_qualified: return not_qualified();
    case FrontendScreen::new_league: return new_league();
    case FrontendScreen::time_trial_race: return time_trial_race();
    case FrontendScreen::time_trial_pause: return time_trial_pause();
    case FrontendScreen::tour_map: return tour_map();
    case FrontendScreen::tour_league: return tour_league();
    case FrontendScreen::tour_race: break; // the race itself has no controls
    case FrontendScreen::tour_result: return tour_result();
    case FrontendScreen::tour_league_completed: return tour_league_completed();
    case FrontendScreen::stats_drivers: return stats_drivers();
    case FrontendScreen::stats: return stats();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

} // namespace mcr::app
