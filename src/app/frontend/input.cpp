#include "navigation.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace mcr::app {
using frontend::result_for;

FrontendTransitionResult set_frontend_sound_volume(FrontendNavigationState &state,
                                                   std::uint8_t volume) noexcept {
    const auto from = state.screen;
    if (state.screen != FrontendScreen::options &&
        state.screen != FrontendScreen::championship_options_menu) {
        return result_for(from, state, FrontendTransitionStatus::not_modelled);
    }
    state.pending_sound_volume = volume;
    return result_for(from, state, FrontendTransitionStatus::selection_updated);
}

void release_frontend_volume_slider(FrontendNavigationState &state,
                                    std::optional<std::uint8_t> release_volume) noexcept {
    state.preview_sound_volume = state.pending_sound_volume;
    if (release_volume) (void)set_frontend_sound_volume(state, *release_volume);
}

std::uint8_t frontend_volume_slider_value(int relative_x, int width) noexcept {
    const int travel = std::max(1, width - 48);
    const int position = std::clamp(relative_x - 23, 0, travel);
    const int master = position * 100 / travel;
    return static_cast<std::uint8_t>((master * 255 + 50) / 100);
}

unsigned frontend_volume_master(std::uint8_t volume) noexcept {
    return (unsigned{volume} * 100U + 127U) / 255U;
}

std::uint8_t frontend_audible_volume(const FrontendNavigationState &state) noexcept {
    return state.screen == FrontendScreen::options ||
                   state.screen == FrontendScreen::championship_options_menu
               ? state.preview_sound_volume
               : state.sound_volume;
}

int frontend_focus_direction(FrontendKey key) noexcept {
    switch (key) {
    case FrontendKey::up:
    case FrontendKey::left: return -1;
    case FrontendKey::down:
    case FrontendKey::right:
    case FrontendKey::tab: return 1;
    default: return 0;
    }
}

int frontend_step_focus(std::span<const std::uint8_t> focusable, int focused,
                        int direction) noexcept {
    const int count = static_cast<int>(focusable.size());
    if (direction == 0) return focused;
    int index = focused >= 0 && focused < count ? focused : (direction > 0 ? -1 : count);
    for (index += direction; index >= 0 && index < count; index += direction) {
        if (focusable[static_cast<std::size_t>(index)] != 0U) return index;
    }
    return focused;
}

void FrontendRaceBox::key_down(FrontendKey key) noexcept {
    if (key == FrontendKey::enter) {
        enter_pressed = focused;
        return;
    }
    focused = std::clamp(focused + frontend_focus_direction(key), 0, std::max(0, count - 1));
}

std::optional<int> FrontendRaceBox::enter_released() noexcept {
    const int pressed = std::exchange(enter_pressed, -1);
    if (pressed < 0 || pressed != focused) return std::nullopt;
    return pressed;
}

void FrontendRaceBox::pointer_moved(int hit) noexcept {
    if (captured >= 0) {
        pressed = hit == captured ? captured : -1;
    } else if (hit >= 0) {
        focused = hit;
    }
}

void FrontendRaceBox::button_down(int hit) noexcept {
    if (hit >= 0) focused = pressed = captured = hit;
}

std::optional<int> FrontendRaceBox::button_up(int hit) noexcept {
    std::optional<int> activated;
    if (pressed >= 0 && hit == pressed) activated = pressed;
    pressed = captured = -1;
    return activated;
}

void FrontendRaceBox::cancel_presses() noexcept {
    enter_pressed = pressed = captured = -1;
}

int FrontendRaceBox::pressed_look() const noexcept {
    return captured >= 0 && pressed == captured ? captured : -1;
}

std::optional<FrontendAction>
frontend_escape_action(const FrontendNavigationState &state) noexcept {
    using S = FrontendScreen;
    using A = FrontendAction;
    // "Not enough money!" and the multiplayer error have only control 1.
    if (state.funds_dialog_open || state.multiplayer_error != MultiplayerError::none)
        return std::nullopt;
    if (state.stats.take_over) return A::stats_take_over_no;
    switch (state.screen) {
    case S::network_race_panel:
    case S::network_status_panel:
        return A::quit_network_panel;
    case S::network_notice:
        return A::dismiss_network_notice;
    case S::main_menu: return A::quit_main_menu;
    case S::driver_picker: return A::cancel_driver_picker;
    case S::single_player_setup: return A::cancel_single_player_setup;
    case S::driver_name_editor: return A::cancel_driver_name;
    case S::course_selector: return A::cancel_course_selector;
    case S::vehicle_selector: return A::cancel_vehicle_selector;
    case S::championship_car_selector: return A::close_championship_car_selector;
    case S::championship_menu:
    case S::tour_map: return A::quit_championship;
    case S::tour_league: return A::tour_open_map;
    case S::tour_result:
    case S::tour_league_completed: return A::tour_continue;
    case S::championship_options: return A::cancel_championship_options;
    case S::options: return A::options_cancel;
    case S::championship_options_menu: return A::championship_options_cancel;
    case S::driver_configuration:
    case S::first_run_driver_configuration: return A::cancel_driver_configuration;
    // No control 2: Drivers, About, the first driver's name (Cancel is
    // disabled), the garage, the result screens and the message boxes.
    case S::drivers:
    case S::about:
    case S::first_run_name_editor:
    case S::championship_garage:
    case S::race_results:
    case S::overall_rating:
    case S::not_qualified:
    case S::new_league:
    case S::exit_confirmation:
    case S::savegame_lost_confirmation:
    case S::binding_cancel_confirmation:
    case S::driver_delete_confirmation:
    case S::first_run_driver_prompt: return std::nullopt;
    default: return A::close_panel;
    }
}

FrontendComboResult frontend_combo_key(FrontendKey key, int rows, int &highlight) noexcept {
    switch (key) {
    case FrontendKey::down:
    case FrontendKey::left:
        if (highlight + 1 < rows) ++highlight;
        return FrontendComboResult::move;
    case FrontendKey::up:
    case FrontendKey::right:
        if (highlight > 0) --highlight;
        return FrontendComboResult::move;
    case FrontendKey::enter: return FrontendComboResult::accept;
    default: return FrontendComboResult::cancel;
    }
}

bool frontend_restores_focus(FrontendScreen parent, FrontendScreen child) noexcept {
    using S = FrontendScreen;
    if (parent == S::main_menu) {
        return child == S::drivers || child == S::options || child == S::about ||
               child == S::multiplayer_entry || child == S::driver_picker ||
               child == S::stats_drivers;
    }
    return parent == S::drivers &&
           (child == S::driver_name_editor || child == S::driver_configuration ||
            child == S::driver_delete_confirmation ||
            // "Yes" to "Cancel changes?" keeps the opening button.
            child == S::binding_cancel_confirmation);
}

bool frontend_restores_box_focus(FrontendScreen box, FrontendScreen screen) noexcept {
    using S = FrontendScreen;
    // "Yes" to the exit box always leads to the main menu.
    if (box == S::exit_confirmation) return screen != S::main_menu;
    return box == S::binding_cancel_confirmation &&
           (screen == S::driver_configuration || screen == S::first_run_driver_configuration);
}

bool frontend_pointer_focus_sounds(bool target_focused, bool target_row, bool from_row) noexcept {
    return !target_focused && !(target_row && from_row);
}

} // namespace mcr::app
