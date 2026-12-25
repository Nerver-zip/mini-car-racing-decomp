#include "navigation.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <utility>

namespace mcr::app::frontend {

namespace {

std::uint8_t empty_driver_slot(FrontendAction action) noexcept {
    switch (action) {
    case FrontendAction::select_empty_driver_1: return 1U;
    case FrontendAction::select_empty_driver_2: return 2U;
    case FrontendAction::select_empty_driver_3: return 3U;
    case FrontendAction::select_empty_driver_4: return 4U;
    case FrontendAction::select_empty_driver_5: return 5U;
    case FrontendAction::select_empty_driver_6: return 6U;
    case FrontendAction::select_empty_driver_7: return 7U;
    default: return 0U;
    }
}

// The bindings the configuration screen opened with: a new driver starts from
// the defaults.
const std::array<std::uint16_t, 9U> &
opening_bindings(const FrontendNavigationState &state) noexcept {
    // A driver without a name has no record to load: all "n/a" (observed).
    static constexpr std::array<std::uint16_t, 9U> unbound{};
    if (state.pending_new_driver)
        return state.edited_driver_name.empty() ? unbound : default_driver_bindings;
    return state.driver_binding_sets[std::min<std::size_t>(frontend_active_driver_slot(state),
                                                           state.driver_binding_sets.size() - 1U)];
}

bool bindings_changed(const FrontendNavigationState &state) noexcept {
    return state.driver_bindings != opening_bindings(state);
}

// RVA 0x2c430: Cancel with changed bindings asks "Cancel changes?" first.
FrontendTransitionResult ask_binding_cancel(FrontendNavigationState &state) noexcept {
    const auto from = state.screen;
    state.binding_capture_index = 0xffU;
    state.confirmation_return = from;
    state.screen = FrontendScreen::binding_cancel_confirmation;
    return result_for(from, state, FrontendTransitionStatus::transitioned);
}

} // namespace

FrontendTransitionResult Navigation::drivers() {
    if (action == FrontendAction::select_existing_driver) {
        state.drivers_row = 0U;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (const auto slot = empty_driver_slot(action); slot != 0U) {
        state.drivers_row = slot;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::open_new_driver) {
        if (frontend_driver_count(state) == state.driver_names.size())
            return result(FrontendTransitionStatus::ignored);
        state.pending_new_driver = true;
        state.edited_driver_name = "Player";
        state.screen = FrontendScreen::driver_name_editor;
        return changed();
    }
    // Controls and Delete do nothing on an empty row (observed).
    if ((action == FrontendAction::open_driver_configuration ||
         action == FrontendAction::open_driver_delete_confirmation) &&
        (state.drivers_row >= state.driver_names.size() ||
         state.driver_names[state.drivers_row].empty())) {
        return result(FrontendTransitionStatus::ignored);
    }
    if (action == FrontendAction::open_driver_configuration) {
        state.configuration_return = FrontendScreen::drivers;
        state.driver_bindings = state.driver_binding_sets.at(state.drivers_row);
        state.screen = FrontendScreen::driver_configuration;
        return changed();
    }
    if (action == FrontendAction::open_driver_delete_confirmation) {
        state.deleted_driver_slot = state.drivers_row;
        state.screen = FrontendScreen::driver_delete_confirmation;
        return changed();
    }
    if (action == FrontendAction::close_panel) {
        state.screen = FrontendScreen::main_menu;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::driver_picker() {
    if (action == FrontendAction::select_existing_driver) {
        state.selected_driver_slot = 0U;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (const auto slot = empty_driver_slot(action); slot != 0U) {
        state.selected_driver_slot = slot;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::confirm_selected_driver) {
        if (state.selected_driver_slot >= state.driver_names.size() ||
            state.driver_names[state.selected_driver_slot].empty()) {
            return result(FrontendTransitionStatus::ignored);
        }
        state.screen = FrontendScreen::single_player_setup;
        state.single_player_choice = SinglePlayerChoice::unknown;
        leave_local_game(state);
        load_emblems(state, true);
        return changed();
    }
    if (action == FrontendAction::cancel_driver_picker) {
        state.screen = FrontendScreen::main_menu;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::driver_name_editor() {
    if (action == FrontendAction::save_driver_name) {
        state.configuration_return = FrontendScreen::drivers;
        state.driver_bindings = opening_bindings(state);
        state.screen = FrontendScreen::driver_configuration;
        return changed();
    }
    if (action == FrontendAction::cancel_driver_name) {
        state.pending_new_driver = false;
        state.screen = FrontendScreen::drivers;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::driver_configuration() {
    if (action == FrontendAction::cancel_driver_configuration && bindings_changed(state)) {
        return ask_binding_cancel(state);
    }
    if (action == FrontendAction::restore_driver_defaults) {
        state.driver_bindings = default_driver_bindings;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::capture_driver_binding) {
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::confirm_driver_configuration ||
        action == FrontendAction::cancel_driver_configuration) {
        if (state.pending_new_driver && state.edited_driver_name.empty()) {
            // The record is written but stays unused (observed).
            state.blank_driver_record = true;
            state.pending_new_driver = false;
        } else if (state.pending_new_driver) {
            const auto empty = std::find(state.driver_names.begin(), state.driver_names.end(), "");
            if (empty != state.driver_names.end()) {
                *empty = state.edited_driver_name;
                state.selected_driver_slot =
                    static_cast<std::uint8_t>(std::distance(state.driver_names.begin(), empty));
                state.driver_emblems[state.selected_driver_slot] = 0xffU;
                state.saved_championships[state.selected_driver_slot] = {};
                state.tour.campaigns[state.selected_driver_slot].reset();
                state.stats.drivers[state.selected_driver_slot].reset();
                state.drivers_row = state.selected_driver_slot;
                // A new driver is kept even after Cancel (observed), with
                // the default controls in that case.
                state.driver_binding_sets[state.selected_driver_slot] =
                    action == FrontendAction::confirm_driver_configuration
                        ? state.driver_bindings
                        : default_driver_bindings;
            }
            state.pending_new_driver = false;
        } else if (action == FrontendAction::confirm_driver_configuration) {
            state.driver_binding_sets.at(frontend_active_driver_slot(state)) =
                state.driver_bindings;
        }
        state.driver_bindings = state.driver_binding_sets.at(frontend_active_driver_slot(state));
        state.binding_capture_index = 0xffU;
        state.screen = state.configuration_return;
        return changed();
    }
    return result(FrontendTransitionStatus::selection_updated);
}

FrontendTransitionResult Navigation::driver_delete_confirmation() {
    if (action == FrontendAction::confirm_driver_delete_no) {
        state.screen = FrontendScreen::drivers;
        return changed();
    }
    if (action == FrontendAction::confirm_driver_delete_yes) {
        const auto slot =
            std::min<std::size_t>(state.deleted_driver_slot, state.driver_names.size() - 1U);
        // Later records move down (original RVA 0x40230).
        for (std::size_t i = slot; i + 1U < state.driver_names.size(); ++i) {
            state.driver_names[i] = std::move(state.driver_names[i + 1U]);
            state.driver_binding_sets[i] = state.driver_binding_sets[i + 1U];
            state.driver_emblems[i] = state.driver_emblems[i + 1U];
            state.saved_championships[i] = state.saved_championships[i + 1U];
            state.tour.campaigns[i] = std::move(state.tour.campaigns[i + 1U]);
            state.stats.drivers[i] = std::move(state.stats.drivers[i + 1U]);
        }
        state.saved_championships.back() = {};
        state.tour.campaigns.back().reset();
        state.stats.drivers.back().reset();
        state.driver_names.back().clear();
        state.driver_binding_sets.back() = default_driver_bindings;
        state.driver_emblems.back() = 0xffU;
        const bool any_driver = std::any_of(state.driver_names.begin(), state.driver_names.end(),
                                            [](const std::string &name) { return !name.empty(); });
        if (any_driver) {
            // The last driver is highlighted (observed). The stored pilot
            // is not adjusted, even onto an empty record (observed); the
            // driver picker falls back to the first when it opens.
            state.drivers_row = static_cast<std::uint8_t>(frontend_driver_count(state) - 1U);
            state.screen = FrontendScreen::drivers;
        } else {
            state.pending_new_driver = true;
            state.edited_driver_name = "Player";
            state.driver_bindings = default_driver_bindings;
            state.screen = FrontendScreen::first_run_driver_prompt;
        }
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::binding_cancel_confirmation() {
    if (action == FrontendAction::confirm_prompt_no) {
        state.screen = state.confirmation_return;
        state.confirmation_return = FrontendScreen::main_menu;
        return changed();
    }
    if (action == FrontendAction::confirm_prompt_yes) {
        // Yes restores the bindings and leaves as an unchanged Cancel.
        state.driver_bindings = opening_bindings(state);
        state.screen = state.confirmation_return;
        state.confirmation_return = FrontendScreen::main_menu;
        auto transition = apply_frontend_action(state, FrontendAction::cancel_driver_configuration);
        transition.from = from;
        return transition;
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::first_run_driver_prompt() {
    if (action == FrontendAction::confirm_first_run_driver_prompt) {
        state.startup_driver_prompt = false;
        state.screen = FrontendScreen::first_run_name_editor;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::first_run_name_editor() {
    if (action == FrontendAction::complete_first_run_name) {
        state.driver_bindings = opening_bindings(state);
        state.screen = FrontendScreen::first_run_driver_configuration;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::first_run_driver_configuration() {
    if (action == FrontendAction::cancel_driver_configuration && bindings_changed(state)) {
        return ask_binding_cancel(state);
    }
    if (action == FrontendAction::restore_driver_defaults) {
        state.driver_bindings = default_driver_bindings;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::capture_driver_binding) {
        return result(FrontendTransitionStatus::selection_updated);
    }
    // An unchanged Cancel leaves like Ok and keeps the driver (observed).
    if (action == FrontendAction::confirm_first_run_driver_configuration ||
        action == FrontendAction::cancel_driver_configuration) {
        if (state.edited_driver_name.empty()) {
            // No driver exists, so the first-driver box returns over the
            // Drivers list (observed).
            state.blank_driver_record = true;
            state.startup_driver_prompt = false;
            state.edited_driver_name = "Player";
            state.driver_bindings = default_driver_bindings;
            state.screen = FrontendScreen::first_run_driver_prompt;
            return changed();
        }
        const auto empty = std::find(state.driver_names.begin(), state.driver_names.end(), "");
        if (empty != state.driver_names.end()) {
            *empty = state.edited_driver_name;
            state.selected_driver_slot =
                static_cast<std::uint8_t>(std::distance(state.driver_names.begin(), empty));
            state.driver_binding_sets[state.selected_driver_slot] = state.driver_bindings;
            state.driver_emblems[state.selected_driver_slot] = 0xffU;
            state.saved_championships[state.selected_driver_slot] = {};
            state.tour.campaigns[state.selected_driver_slot].reset();
            state.stats.drivers[state.selected_driver_slot].reset();
        }
        state.pending_new_driver = false;
        state.screen = FrontendScreen::main_menu;
        return changed();
    }
    return result(FrontendTransitionStatus::unresolved);
}

} // namespace mcr::app::frontend

namespace mcr::app {

std::uint8_t frontend_player_slot(const FrontendNavigationState &state,
                                  std::size_t player) noexcept {
    if (player < state.local_player_count && player < state.championship_slots.size() &&
        state.championship_slots[player] != frontend_no_player)
        return state.championship_slots[player];
    if (player == 0U) return state.selected_driver_slot;
    return player <= state.other_player_slots.size() ? state.other_player_slots[player - 1U]
                                                     : frontend_no_player;
}

std::uint8_t frontend_active_driver_slot(const FrontendNavigationState &state) noexcept {
    // Controls opened from Drivers belong to the highlighted driver.
    if (state.configuration_return == FrontendScreen::drivers &&
        (state.screen == FrontendScreen::driver_configuration ||
         state.screen == FrontendScreen::binding_cancel_confirmation))
        return state.drivers_row;
    return frontend_player_slot(state, state.local_turn);
}

void begin_first_run(FrontendNavigationState &state) {
    state.screen = FrontendScreen::first_run_driver_prompt;
    state.pending_new_driver = true;
    state.startup_driver_prompt = true;
    state.edited_driver_name = "Player";
}

std::size_t frontend_driver_count(const FrontendNavigationState &state) noexcept {
    std::size_t count = 0U;
    while (count < state.driver_names.size() && !state.driver_names[count].empty()) ++count;
    return count;
}

std::uint8_t next_frontend_emblem(std::uint8_t current,
                                  std::span<const std::uint8_t> used) noexcept {
    auto value = current;
    for (unsigned tries = 0U; tries <= frontend_emblem_count; ++tries) {
        if (value >= frontend_emblem_count) value = 0U;
        if (std::find(used.begin(), used.end(), value) == used.end()) break;
        ++value;
    }
    return value;
}

std::size_t frontend_emblem_art_index(std::uint8_t emblem) noexcept {
    constexpr std::array<std::uint8_t, frontend_emblem_count> art{0U, 3U, 2U, 1U,  4U,  5U, 6U,
                                                                  7U, 8U, 9U, 10U, 11U, 12U};
    return art[emblem < art.size() ? emblem : frontend_default_emblem];
}

} // namespace mcr::app
