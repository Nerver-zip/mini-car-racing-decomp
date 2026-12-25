#include "navigation.hpp"

#include "mcr/app/frontend_tour.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace mcr::app::frontend {

// A game of one player, or none yet.
void leave_local_game(FrontendNavigationState &state) noexcept {
    state.championship_slots.fill(frontend_no_player);
    state.local_player_count = 1U;
    state.local_turn = 0U;
    state.tour.session = TourSession::none;
}

FrontendTransitionResult Navigation::main_menu() {
    state.network_session = false;
    leave_local_game(state);
    if (action == FrontendAction::open_drivers) {
        // A full list opens without a selected row; otherwise the last
        // occupied driver is selected (both observed).
        const auto count = frontend_driver_count(state);
        state.drivers_row = count == state.driver_names.size()
                                ? frontend_no_player
                                : static_cast<std::uint8_t>(count == 0U ? 0U : count - 1U);
        state.screen = FrontendScreen::drivers;
        return changed();
    }
    if (action == FrontendAction::open_options) {
        state.pending_car_graphics_quality = state.car_graphics_quality;
        state.pending_realistic_car_shadow = state.realistic_car_shadow;
        state.pending_sound_volume = state.sound_volume;
        state.preview_sound_volume = state.sound_volume;
        state.screen = FrontendScreen::options;
        return changed();
    }
    if (action == FrontendAction::open_statistics) {
        if (!state.stats.enabled) return result(FrontendTransitionStatus::ignored);
        // Opens on the present pilot, or on the first driver without one.
        const auto pilot = state.selected_driver_slot;
        state.stats.driver =
            pilot < state.driver_names.size() && !state.driver_names[pilot].empty() ? pilot : 0U;
        state.stats.page = StatsPage::overview;
        state.screen = FrontendScreen::stats_drivers;
        return changed();
    }
    if (action == FrontendAction::open_about) {
        state.screen = FrontendScreen::about;
        return changed();
    }
    if (action == FrontendAction::open_multiplayer) {
        // The original starts again from "No network" (observed).
        state.network_tcp_ip = false;
        state.network_combo_open = false;
        open_local_players(state);
        state.screen = FrontendScreen::multiplayer_entry;
        return changed();
    }
    if (action == FrontendAction::quit_main_menu) {
        return changed(FrontendEffect::quit_application);
    }
    if (action == FrontendAction::open_single_player) {
        // The picker opens on the stored pilot (profile byte +0xb), also
        // when that record is empty; Ok then does nothing (observed).
        state.screen = FrontendScreen::driver_picker;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::options() {
    const bool in_game = from == FrontendScreen::championship_options_menu;
    const auto parent = in_game ? frontend_game_menu(state) : FrontendScreen::main_menu;
    if (action == FrontendAction::options_normal) {
        state.pending_car_graphics_quality = CarGraphicsQuality::normal;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::options_good) {
        state.pending_car_graphics_quality = CarGraphicsQuality::good;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::options_excellent) {
        state.pending_car_graphics_quality = CarGraphicsQuality::excellent;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::options_toggle_shadow) {
        state.pending_realistic_car_shadow = !state.pending_realistic_car_shadow;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::options_volume_lower) {
        state.pending_sound_volume =
            state.pending_sound_volume > 16U
                ? static_cast<std::uint8_t>(state.pending_sound_volume - 16U)
                : 0U;
        state.preview_sound_volume = state.pending_sound_volume;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::options_volume_raise) {
        state.pending_sound_volume =
            state.pending_sound_volume < 240U
                ? static_cast<std::uint8_t>(state.pending_sound_volume + 16U)
                : 255U;
        state.preview_sound_volume = state.pending_sound_volume;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::options_volume_set) {
        return result(FrontendTransitionStatus::selection_updated);
    }
    const bool cancel =
        in_game ? action == FrontendAction::championship_options_cancel ||
                      action == FrontendAction::close_championship_options
                : action == FrontendAction::options_cancel || action == FrontendAction::close_panel;
    if (cancel) {
        state.pending_car_graphics_quality = state.car_graphics_quality;
        state.pending_realistic_car_shadow = state.realistic_car_shadow;
        state.pending_sound_volume = state.sound_volume;
        state.screen = parent;
        return changed();
    }
    if (action ==
        (in_game ? FrontendAction::championship_options_done : FrontendAction::options_done)) {
        state.car_graphics_quality = state.pending_car_graphics_quality;
        state.realistic_car_shadow = state.pending_realistic_car_shadow;
        state.sound_volume = state.pending_sound_volume;
        state.screen = parent;
        return changed();
    }
    // The two menus historically report different fallback statuses.
    return result(in_game ? FrontendTransitionStatus::selection_updated
                          : FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::about() {
    if (action == FrontendAction::close_panel) {
        state.screen = FrontendScreen::main_menu;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::exit_confirmation() {
    if (action == FrontendAction::confirm_prompt_no) {
        state.screen = state.confirmation_return;
        state.confirmation_return = FrontendScreen::main_menu;
        return changed();
    }
    if (action == FrontendAction::confirm_prompt_yes) {
        // In the observed Single Player and course-selector contexts,
        // Yes returned to Main while leaving the process active.
        // Leaving an options box this way still stores the emblems
        // (static: RVA 0x2fa08 jumps to the store loop on any result).
        const auto left = state.confirmation_return;
        if (left == FrontendScreen::championship_options ||
            left == FrontendScreen::versus_options || left == FrontendScreen::fun_options)
            store_emblems(state);
        state.screen = FrontendScreen::main_menu;
        state.confirmation_return = FrontendScreen::main_menu;
        state.single_player_choice = SinglePlayerChoice::unknown;
        state.tour.session = TourSession::none;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

} // namespace mcr::app::frontend

namespace mcr::app {

bool frontend_panel_slides_in(FrontendAction action, FrontendScreen from,
                              FrontendScreen to) noexcept {
    if (from == to) return false;
    // Leaving a game creates the main menu again, which slides in.
    if (action == FrontendAction::confirm_prompt_yes)
        return from == FrontendScreen::exit_confirmation && to == FrontendScreen::main_menu;
    switch (action) {
    case FrontendAction::open_championship_options:
        return to == FrontendScreen::championship_options_menu;
    case FrontendAction::open_single_player:
    case FrontendAction::open_multiplayer:
    case FrontendAction::open_drivers:
    case FrontendAction::open_options:
    case FrontendAction::open_statistics:
    case FrontendAction::open_new_driver:
    case FrontendAction::open_driver_configuration:
    case FrontendAction::save_driver_name:
    case FrontendAction::confirm_first_run_driver_prompt:
    case FrontendAction::complete_first_run_name: break;
    default: return false;
    }
    switch (to) {
    case FrontendScreen::driver_picker:
    case FrontendScreen::stats_drivers:
    case FrontendScreen::multiplayer_entry:
    case FrontendScreen::drivers:
    case FrontendScreen::options:
    case FrontendScreen::driver_name_editor:
    case FrontendScreen::driver_configuration:
    case FrontendScreen::first_run_name_editor:
    case FrontendScreen::first_run_driver_configuration: return true;
    default: return false;
    }
}

bool frontend_screen_is_silent(FrontendScreen screen) noexcept {
    // The binding box uses the same 0xD1 template; its silence is inferred.
    return screen == FrontendScreen::championship_garage ||
           screen == FrontendScreen::exit_confirmation ||
           screen == FrontendScreen::savegame_lost_confirmation ||
           screen == FrontendScreen::driver_delete_confirmation ||
           screen == FrontendScreen::binding_cancel_confirmation;
}

bool frontend_keys_are_silent(const FrontendNavigationState &state) noexcept {
    return frontend_screen_is_silent(state.screen) ||
           state.multiplayer_error == MultiplayerError::duplicate_driver;
}

std::uint16_t frontend_screen_stinger(FrontendScreen screen) noexcept {
    if (screen == FrontendScreen::not_qualified) return 196U;
    return screen == FrontendScreen::new_league ? 197U : 0U;
}

std::uint16_t frontend_garage_sound(std::int32_t credits_before,
                                    std::int32_t credits_after) noexcept {
    if (credits_after < credits_before) return 194U;
    return credits_after > credits_before ? 195U : 0U;
}

bool frontend_can_load_championship(const FrontendNavigationState &state) noexcept {
    const auto slot = std::size_t{state.selected_driver_slot};
    return slot < state.saved_championships.size() && state.saved_championships[slot].usable;
}

} // namespace mcr::app
