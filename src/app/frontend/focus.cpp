#include "mcr/app/frontend_controls.hpp"

#include "mcr/app/frontend_tour.hpp"
#include "mcr/app/stats_view.hpp"

#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/mode_menu.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>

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
    case FrontendWidgetKind::sign:
        return !control.slider && control.action != FrontendAction::options_volume_set;
    default: return false;
    }
}

// A message box over a screen that stays the same screen.
[[nodiscard]] bool frontend_box_open(const FrontendNavigationState &state) noexcept {
    return state.funds_dialog_open || state.multiplayer_error != MultiplayerError::none ||
           state.stats.take_over;
}

[[nodiscard]] int step_frontend_control_focus(const std::vector<FrontendControl> &controls,
                                              int focused, int direction) {
    std::vector<std::uint8_t> focusable;
    focusable.reserve(controls.size());
    for (const auto &control : controls)
        focusable.push_back(control.enabled && control.tab_stop ? 1U : 0U);
    return frontend_step_focus(focusable, focused, direction);
}

int step_frontend_road_focus(const FrontendNavigationState &state,
                             const std::vector<FrontendControl> &controls, int focused,
                             FrontendKey key) noexcept {
    if (focused < 0 || static_cast<std::size_t>(focused) >= controls.size()) return focused;
    const auto middle = [](const FrontendControl &control) {
        return std::pair{2 * control.bounds.x + control.bounds.width,
                         2 * control.bounds.y + control.bounds.height};
    };
    // The signs, and the row of buttons.
    const auto group = [](const FrontendControl &control) {
        return control.kind == FrontendWidgetKind::sign ? 0 : 1;
    };
    const auto &from = controls[static_cast<std::size_t>(focused)];
    const auto [x, y] = middle(from);
    const bool sideways = key == FrontendKey::left || key == FrontendKey::right;
    int best = focused, least = 0;
    for (std::size_t i = 0; i < controls.size(); ++i) {
        if (!controls[i].enabled || !controls[i].tab_stop) continue;
        // Only up and down lead from one group to another.
        if (sideways && group(controls[i]) != group(from)) continue;
        const auto [to_x, to_y] = middle(controls[i]);
        const int dx = to_x - x, dy = to_y - y;
        const int ahead = key == FrontendKey::left   ? -dx
                          : key == FrontendKey::right ? dx
                          : key == FrontendKey::up    ? -dy
                                                      : dy;
        if (ahead <= 16) continue;
        // Nearest first; one step to the side counts as three ahead.
        const int cost = ahead + 3 * std::abs(sideways ? dy : dx);
        if (best == focused || cost < least) best = static_cast<int>(i), least = cost;
    }
    if (group(controls[static_cast<std::size_t>(best)]) == group(from)) return best;
    // Down to the button that goes on, and up to the sign that is chosen.
    const auto chosen =
        state.screen == FrontendScreen::tour_map ? state.tour.world.league : state.tour.world.world;
    const auto wanted = std::find_if(controls.begin(), controls.end(), [&](const auto &control) {
        return control.enabled && group(control) != group(from) &&
               (group(control) == 1 || tour_sign(control.action) == chosen);
    });
    return wanted == controls.end() ? best : static_cast<int>(wanted - controls.begin());
}

FocusStep step_frontend_stats(const FrontendNavigationState &state,
                              const std::vector<FrontendControl> &controls, int focused,
                              FrontendKey key) {
    using A = FrontendAction;
    constexpr int pages = static_cast<int>(StatsPage::count);
    const int back = pages; // follows the pages in the list
    if (focused < 0 || focused >= static_cast<int>(controls.size())) focused = 0;
    const auto next = [&](int from, int by) {
        for (int i = from + by; i > back && i < static_cast<int>(controls.size()); i += by)
            if (controls[static_cast<std::size_t>(i)].tab_stop) return i;
        return -1;
    };
    if (focused <= back) {
        if (key == FrontendKey::right) {
            const int first = next(back, 1);
            return {first < 0 ? focused : first, {}};
        }
        if (key != FrontendKey::up && key != FrontendKey::down) return {focused, {}};
        const int to = (focused + (key == FrontendKey::up ? back : 1)) % (back + 1);
        // A page opens as soon as it is reached.
        return {to, to < pages ? std::optional(controls[static_cast<std::size_t>(to)].action)
                               : std::nullopt};
    }
    const bool list = controls[static_cast<std::size_t>(focused)].kind == FrontendWidgetKind::list;
    if (key == FrontendKey::left) {
        const int before = next(focused, -1);
        return {before < 0 ? static_cast<int>(state.stats.page) : before, {}};
    }
    if (key == FrontendKey::right) {
        const int after = next(focused, 1);
        return {after < 0 ? focused : after, {}};
    }
    if (list) {
        // Above the first row are the buttons of the list.
        const auto rows = stats_rows(state.stats);
        if (key == FrontendKey::up && !rows.empty() && rows.front() == stats_row_chosen(state.stats)) {
            const int button = next(focused, 1);
            return {button < 0 ? focused : button, {}};
        }
        return {focused, key == FrontendKey::up ? A::stats_previous : A::stats_next};
    }
    const int first = next(back, 1);
    if (key == FrontendKey::down && first >= 0 &&
        controls[static_cast<std::size_t>(first)].kind == FrontendWidgetKind::list)
        return {first, {}};
    return {focused, {}};
}

FocusStep step_frontend_modes(const FrontendNavigationState &state,
                              const std::vector<FrontendControl> &controls, int focused,
                              FrontendKey key) {
    // The emblem, the modes, Cancel, and then the buttons of the mode.
    constexpr int modes = static_cast<int>(SinglePlayerMode::count);
    constexpr int cancel = modes + 1, start = cancel + 1;
    const int last = static_cast<int>(controls.size()) - 1;
    const int mode = 1 + static_cast<int>(frontend_mode(state));
    if (focused < 0 || focused > last) focused = start;
    if (key == FrontendKey::left)
        return {focused < start ? focused : focused == start ? mode : focused - 1, {}};
    if (key == FrontendKey::right)
        return {focused < start ? start : std::min(focused + 1, last), {}};
    if (key != FrontendKey::up && key != FrontendKey::down) return {focused, {}};
    const int by = key == FrontendKey::up ? -1 : 1;
    const bool buttons = focused >= start;
    const int to = buttons ? std::clamp(mode + by, 1, modes) : std::clamp(focused + by, 0, cancel);
    const auto action = to < 1 || to > modes || to == mode
                            ? std::nullopt
                            : std::optional(controls[static_cast<std::size_t>(to)].action);
    return {buttons ? start : to, action};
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
    case S::stats_drivers: wanted = A::stats_open; break;
    case S::stats:
        wanted = state.stats.take_over
                     ? A::stats_take_over_no
                     : static_cast<A>(static_cast<int>(A::stats_page_1) +
                                      static_cast<int>(state.stats.page));
        break;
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
    case S::single_player_setup:
        wanted = frontend_mode_menu(state) ? frontend_mode_start(state)
                                           : A::confirm_single_player_setup;
        break;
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
    case S::tour_league: wanted = A::tour_start; break;
    case S::tour_map:
    case S::tour_league_completed: wanted = A::tour_continue; break;
    case S::tour_result:
        // On after a goal, and another try without one.
        wanted = !state.tour.result || state.tour.result->objective_met ? A::tour_continue
                                                                        : A::tour_start;
        break;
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
            state.screen == FrontendScreen::driver_picker ||
            state.screen == FrontendScreen::stats_drivers ||
            state.screen == FrontendScreen::stats ||
            state.screen == FrontendScreen::course_selector);
}

namespace {
[[nodiscard]] bool frontend_control_selected(const FrontendNavigationState &state,
                                             const FrontendControl &control) noexcept {
    const auto action = control.activation();
    if (state.screen == FrontendScreen::stats)
        return static_cast<int>(action) == static_cast<int>(FrontendAction::stats_page_1) +
                                               static_cast<int>(state.stats.page);
    if (state.screen == FrontendScreen::drivers || state.screen == FrontendScreen::driver_picker ||
        state.screen == FrontendScreen::stats_drivers) {
        const auto row = state.screen == FrontendScreen::drivers         ? state.drivers_row
                         : state.screen == FrontendScreen::stats_drivers ? state.stats.driver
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
    if (state.screen == FrontendScreen::single_player_setup && frontend_mode_menu(state))
        return action == frontend_mode_choice(state, frontend_mode(state));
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
    // The world that Start would start.
    if (state.screen == FrontendScreen::tour_league) return tour_sign(action) == state.tour.world.world;
    return false;
}

[[nodiscard]] FrontendLamp sign_lamp(const FrontendNavigationState &state,
                                     FrontendAction action) {
    const auto *campaign = frontend_campaign(state);
    const auto sign = tour_sign(action);
    if (!campaign || !sign) return FrontendLamp::dark;
    const auto &content = *state.tour.content;
    const bool map = state.screen == FrontendScreen::tour_map;
    const bool done = map ? world_tour::completed(content, *campaign, *sign)
                          : frontend_world_state(state, {state.tour.world.league, *sign}) ==
                                world_tour::WorldState::completed;
    if (done) return FrontendLamp::lit;
    const auto next = world_tour::next(content, *campaign);
    const bool here = next && (map ? next->league == *sign
                                   : *next == world_tour::WorldRef{state.tour.world.league, *sign});
    return here ? FrontendLamp::next : FrontendLamp::dark;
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
        if (control.kind == FrontendWidgetKind::sign)
            widgets.back().lamp = sign_lamp(state, control.action);
    }
    return widgets;
}

} // namespace mcr::app
