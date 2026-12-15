#include "mcr/app/frontend_controls.hpp"

#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/frontend_navigation.hpp"

#include <cstdint>

namespace mcr::app {
// The original's emblem takes the pointer's focus (so the previous button loses
// its highlight) but draws no mark; the keys reach and activate it as well.
[[nodiscard]] bool frontend_emblem_control(const FrontendControl &control) noexcept {
    return control.action >= FrontendAction::cycle_emblem &&
           control.action <= FrontendAction::cycle_emblem_4;
}

// Push controls fire when the left button is released over the control it was
// pressed on (RVA 0x277c0, 0x27906; observed on the main menu). Lists,
// sliders, fields and hit areas keep acting on the press.
[[nodiscard]] bool frontend_activates_on_release(const FrontendControl &control) noexcept {
    switch (control.kind) {
    case FrontendWidgetKind::button:
    case FrontendWidgetKind::radio:
    case FrontendWidgetKind::arrow:
    case FrontendWidgetKind::special:
    case FrontendWidgetKind::special_small:
    case FrontendWidgetKind::tab:
        return !control.slider && control.action != FrontendAction::options_volume_set;
    default: return false;
    }
}

// A message box over a screen that stays the same screen.
[[nodiscard]] bool frontend_box_open(const FrontendNavigationState &state) noexcept {
    return state.funds_dialog_open || state.multiplayer_error != MultiplayerError::none;
}

[[nodiscard]] int step_frontend_control_focus(const std::vector<FrontendControl> &controls,
                                              int focused, int direction) {
    std::vector<std::uint8_t> focusable;
    focusable.reserve(controls.size());
    for (const auto &control : controls)
        focusable.push_back(control.enabled && control.tab_stop ? 1U : 0U);
    return frontend_step_focus(focusable, focused, direction);
}

// Control focused when a screen opens, as seen in the original captures.
[[nodiscard]] int frontend_default_focus(const FrontendNavigationState &state,
                                         const std::vector<FrontendControl> &controls) {
    using S = FrontendScreen;
    using A = FrontendAction;
    std::optional<A> wanted;
    switch (state.screen) {
    case S::main_menu: wanted = A::quit_main_menu; break;
    case S::drivers:
    case S::about: wanted = A::close_panel; break;
    case S::driver_picker: wanted = A::confirm_selected_driver; break;
    case S::options: wanted = A::options_done; break;
    case S::championship_options_menu: wanted = A::championship_options_done; break;
    case S::multiplayer_entry:
        wanted = state.multiplayer_error != MultiplayerError::none ? A::dismiss_multiplayer_error
                                                                   : A::confirm_multiplayer_entry;
        break;
    case S::network_sessions: wanted = A::close_panel; break;
    case S::network_notice:
        wanted = A::dismiss_network_notice;
        break;
    case S::split_screen:
    case S::network_lobby:
        wanted = state.lan.live && state.network_panel.client ? A::network_ready
                                                              : A::confirm_split_screen;
        break;
    case S::versus_options:
    case S::fun_options: wanted = A::confirm_mode_options; break;
    case S::single_player_setup: wanted = A::confirm_single_player_setup; break;
    case S::championship_options: wanted = A::confirm_championship_options; break;
    case S::driver_name_editor: wanted = A::save_driver_name; break;
    case S::first_run_name_editor: wanted = A::complete_first_run_name; break;
    case S::course_selector: wanted = A::confirm_selected_course; break;
    case S::driver_configuration: wanted = A::confirm_driver_configuration; break;
    case S::first_run_driver_configuration:
        wanted = A::confirm_first_run_driver_configuration;
        break;
    case S::driver_delete_confirmation: wanted = A::confirm_driver_delete_no; break;
    case S::exit_confirmation:
    case S::savegame_lost_confirmation:
    case S::binding_cancel_confirmation: wanted = A::confirm_prompt_no; break;
    case S::first_run_driver_prompt: wanted = A::confirm_first_run_driver_prompt; break;
    case S::vehicle_selector:
    case S::championship_car_selector:
        wanted = state.funds_dialog_open ? A::dismiss_funds_dialog : A::buy_selected_vehicle;
        break;
    case S::championship_menu: wanted = A::start_championship; break;
    // Template 0x65 opens on control 1 (observed).
    case S::championship_pause: wanted = A::championship_pause_resume; break;
    case S::race_results: wanted = A::championship_results_ok; break;
    case S::overall_rating: wanted = A::overall_rating_ok; break;
    case S::not_qualified: wanted = A::not_qualified_ok; break;
    case S::new_league: wanted = A::new_league_ok; break;
    case S::championship_garage:
        wanted = state.funds_dialog_open ? A::dismiss_funds_dialog : A::close_garage;
        break;
    case S::network_race_panel:
        if (state.lan.live) {
            wanted = state.network_panel.client ? A::network_ready : A::network_resume;
            break;
        }
        // The host's panel opens with Ok focused; Surrender shares its action.
        if (!state.network_panel.client && !state.network_panel.surrendered) {
            for (std::size_t i = 0U; i < controls.size(); ++i)
                if (controls[i].label == "Ok") return static_cast<int>(i);
        }
        break;
    default: break;
    }
    for (std::size_t i = 0U; wanted && i < controls.size(); ++i) {
        if (controls[i].action == *wanted) return static_cast<int>(i);
    }
    return -1;
}

// Pointer motion over driver list rows leaves the focus on Ok/Done; a button
// press on a row gives the list the focus (observed).
[[nodiscard]] bool frontend_list_row(const FrontendNavigationState &state,
                                     const FrontendControl &control) noexcept {
    return (control.kind == FrontendWidgetKind::hidden ||
            control.kind == FrontendWidgetKind::list) &&
           (state.screen == FrontendScreen::drivers ||
            state.screen == FrontendScreen::driver_picker);
}

namespace {
[[nodiscard]] bool frontend_control_selected(const FrontendNavigationState &state,
                                             const FrontendControl &control) noexcept {
    const auto action = control.activation();
    if (state.screen == FrontendScreen::drivers || state.screen == FrontendScreen::driver_picker) {
        const auto row = state.screen == FrontendScreen::drivers ? state.drivers_row
                                                                 : state.selected_driver_slot;
        if (action == FrontendAction::select_existing_driver) {
            return row == 0U;
        }
        switch (action) {
        case FrontendAction::select_empty_driver_1: return row == 1U;
        case FrontendAction::select_empty_driver_2: return row == 2U;
        case FrontendAction::select_empty_driver_3: return row == 3U;
        case FrontendAction::select_empty_driver_4: return row == 4U;
        case FrontendAction::select_empty_driver_5: return row == 5U;
        case FrontendAction::select_empty_driver_6: return row == 6U;
        case FrontendAction::select_empty_driver_7: return row == 7U;
        default: break;
        }
    }
    if (state.screen == FrontendScreen::options ||
        state.screen == FrontendScreen::championship_options_menu) {
        return (state.pending_car_graphics_quality == CarGraphicsQuality::normal &&
                action == FrontendAction::options_normal) ||
               (state.pending_car_graphics_quality == CarGraphicsQuality::good &&
                action == FrontendAction::options_good) ||
               (state.pending_car_graphics_quality == CarGraphicsQuality::excellent &&
                action == FrontendAction::options_excellent) ||
               (state.pending_realistic_car_shadow &&
                action == FrontendAction::options_toggle_shadow);
    }
    if ((state.screen == FrontendScreen::single_player_setup) && control.selection_action) {
        return (state.single_player_choice == SinglePlayerChoice::time_trial &&
                action == FrontendAction::select_time_trial) ||
               (state.single_player_choice == SinglePlayerChoice::new_championship &&
                action == FrontendAction::select_new_championship) ||
               (state.single_player_choice == SinglePlayerChoice::load_championship &&
                action == FrontendAction::select_load_championship);
    }
    if (state.screen == FrontendScreen::championship_options) {
        // Medium is preselected in the original.
        if (state.championship_difficulty == ChampionshipDifficulty::unknown) {
            return action == FrontendAction::select_championship_medium;
        }
        return (state.championship_difficulty == ChampionshipDifficulty::easy &&
                action == FrontendAction::select_championship_easy) ||
               (state.championship_difficulty == ChampionshipDifficulty::medium &&
                action == FrontendAction::select_championship_medium) ||
               (state.championship_difficulty == ChampionshipDifficulty::hard &&
                action == FrontendAction::select_championship_hard);
    }
    if (state.screen == FrontendScreen::split_screen ||
        state.screen == FrontendScreen::network_lobby) {
        return action == (state.split_screen_mode == SplitScreenMode::versus
                              ? FrontendAction::select_versus_mode
                          : state.split_screen_mode == SplitScreenMode::fun
                              ? FrontendAction::select_fun_mode
                              : FrontendAction::select_championship_mode);
    }
    if (state.screen == FrontendScreen::versus_options) {
        return (state.versus_difficulty == ChampionshipDifficulty::easy &&
                action == FrontendAction::select_championship_easy) ||
               (state.versus_difficulty == ChampionshipDifficulty::medium &&
                action == FrontendAction::select_championship_medium) ||
               (state.versus_difficulty == ChampionshipDifficulty::hard &&
                action == FrontendAction::select_championship_hard);
    }
    if (state.screen == FrontendScreen::fun_options) {
        return (state.fun_game == FunGameType::deathmatch &&
                action == FrontendAction::select_fun_deathmatch) ||
               (state.fun_game == FunGameType::capture_the_flag &&
                action == FrontendAction::select_fun_capture_flag) ||
               (state.fun_game == FunGameType::keep_the_flag &&
                action == FrontendAction::select_fun_keep_flag) ||
               action == (state.fun_time_limit ? FrontendAction::select_fun_time_limit
                                               : FrontendAction::select_fun_score_limit);
    }
    if (state.screen == FrontendScreen::championship_garage) {
        // Buy is shown pressed unless the Sell mode is active.
        if (action == FrontendAction::garage_begin_buy)
            return state.garage_transaction_mode == GarageTransactionMode::buy;
        if (action == FrontendAction::garage_begin_sell)
            return state.garage_transaction_mode == GarageTransactionMode::sell;
        return (state.garage_category == GarageCategory::weapons &&
                action == FrontendAction::garage_weapons) ||
               (state.garage_category == GarageCategory::defense &&
                action == FrontendAction::garage_defense) ||
               (state.garage_category == GarageCategory::special &&
                action == FrontendAction::garage_special);
    }
    return false;
}

} // namespace

[[nodiscard]] std::vector<FrontendWidget>
frontend_widgets(const FrontendNavigationState &state, const std::vector<FrontendControl> &controls,
                 int focused, int pressed) {
    std::vector<FrontendWidget> widgets;
    for (std::size_t i = 0U; i < controls.size(); ++i) {
        const auto &control = controls[i];
        widgets.push_back({control.label, control.bounds, control.kind,
                           static_cast<int>(i) == focused, control.enabled,
                           frontend_control_selected(state, control), control.slider,
                           static_cast<int>(i) == pressed});
        // A capturing binding button stays recessed (observed).
        if (control.binding_index && *control.binding_index == state.binding_capture_index)
            widgets.back().pressed = true;
        // The garage mode buttons have no pressed art of their own
        // (observed); only the selected one is recessed.
        if (control.action == FrontendAction::garage_begin_buy ||
            control.action == FrontendAction::garage_begin_sell)
            widgets.back().pressed = false;
    }
    return widgets;
}

} // namespace mcr::app
