#include "mcr/app/frontend_navigation.hpp"

#include "mcr/app/frontend_vehicle_tables.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace mcr::app {
namespace {

constexpr std::uint8_t frontend_course_count = 35U;
constexpr std::uint8_t frontend_courses_per_league = 5U;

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

FrontendTransitionResult result_for(
    FrontendScreen from, const FrontendNavigationState& state,
    FrontendTransitionStatus status,
    FrontendEffect effect = FrontendEffect::none) noexcept {
    return {status, from, state.screen, effect};
}

// The bindings the configuration screen opened with: a new driver starts from
// the defaults.
const std::array<std::uint16_t, 9U>& opening_bindings(
    const FrontendNavigationState& state) noexcept {
    // A driver without a name has no record to load: all "n/a" (observed).
    static constexpr std::array<std::uint16_t, 9U> unbound{};
    if (state.pending_new_driver)
        return state.edited_driver_name.empty() ? unbound
                                                : default_driver_bindings;
    return state.driver_binding_sets[std::min<std::size_t>(
        frontend_active_driver_slot(state),
        state.driver_binding_sets.size() - 1U)];
}

bool bindings_changed(const FrontendNavigationState& state) noexcept {
    return state.driver_bindings != opening_bindings(state);
}

// Microsoft C runtime rand().
std::uint32_t draw_course_random(FrontendNavigationState& state) noexcept {
    state.course_random_state =
        state.course_random_state * 214013U + 2531011U;
    return (state.course_random_state >> 16U) & 0x7fffU;
}

// RVA 0x2c430: Cancel with changed bindings asks "Cancel changes?" first.
FrontendTransitionResult ask_binding_cancel(
    FrontendNavigationState& state) noexcept {
    const auto from = state.screen;
    state.binding_capture_index = 0xffU;
    state.confirmation_return = from;
    state.screen = FrontendScreen::binding_cancel_confirmation;
    return result_for(from, state, FrontendTransitionStatus::transitioned);
}

// Computer opponents fill the eight cars (RVA 0x4d800).
int computer_maximum(const FrontendNavigationState& state) noexcept {
    return 8 - std::clamp<int>(state.local_player_count, 1, 4);
}

// Slider maxima set by the original dialog procedures.
int option_slider_maximum(const FrontendNavigationState& state,
                          FrontendSlider slider) noexcept {
    switch (slider) {
    case FrontendSlider::versus_laps: return 7;
    case FrontendSlider::versus_computer: return computer_maximum(state);
    case FrontendSlider::fun_limit: return 99;
    case FrontendSlider::versus_money:
    case FrontendSlider::fun_money: return 100;
    }
    return 0;
}

// RVA 0x2e377..0x2e45a: the setup screens load each player's stored emblem,
// then players equal to an earlier one are moved on.
void load_emblems(FrontendNavigationState& state, bool single_player) noexcept {
    const auto count = std::min<std::size_t>(state.local_player_count,
                                             frontend_local_player_limit);
    for (std::size_t player = 0U; player < count; ++player) {
        const auto slot = std::min<std::size_t>(
            frontend_player_slot(state, player),
            state.driver_emblems.size() - 1U);
        const auto stored = state.driver_emblems[slot];
        state.player_emblems[player] =
            stored < frontend_emblem_count ? stored : frontend_default_emblem;
    }
    const std::span present{state.player_emblems.data(), count};
    for (std::size_t first = 0U; first < count; ++first) {
        for (std::size_t other = 0U; other < count; ++other) {
            if (other != first &&
                state.player_emblems[other] == state.player_emblems[first]) {
                state.player_emblems[other] = next_frontend_emblem(
                    state.player_emblems[other], present);
            }
        }
    }
    const auto pilot = std::min<std::size_t>(state.selected_driver_slot,
                                             state.driver_emblems.size() - 1U);
    state.emblem_hint = single_player && state.driver_emblems[pilot] == 0xffU;
    // Without a save, Single Player setup opens on New Championship (observed).
    if (single_player)
        state.single_player_choice = SinglePlayerChoice::new_championship;
    // RVA 0x2e571..0x2e5c8: a saved championship supplies the emblem shown on
    // Single Player setup, where Load is also preselected.
    if (single_player && frontend_can_load_championship(state)) {
        state.player_emblems[0] = state.saved_championships[pilot].emblem;
        state.single_player_choice = SinglePlayerChoice::load_championship;
    }
}

// RVA 0x2faac..0x2faf4, reached by going on from the setup, not by Cancel.
void store_emblems(FrontendNavigationState& state) noexcept {
    for (std::size_t player = 0U;
         player < std::min<std::size_t>(state.local_player_count,
                                        frontend_local_player_limit);
         ++player) {
        const auto slot = frontend_player_slot(state, player);
        if (slot < state.driver_emblems.size())
            state.driver_emblems[slot] = state.player_emblems[player];
    }
}

// Only present players hold a value (observed with two players after four).
void cycle_emblem(FrontendNavigationState& state, std::size_t player) noexcept {
    const auto count = std::min<std::size_t>(state.local_player_count,
                                             frontend_local_player_limit);
    if (player >= count) return;
    state.player_emblems[player] = next_frontend_emblem(
        state.player_emblems[player],
        std::span{state.player_emblems.data(), count});
    state.emblem_hint = false;
}

// A game of one player, or none yet.
void leave_local_game(FrontendNavigationState& state) noexcept {
    state.local_player_count = 1U;
    state.local_turn = 0U;
}

// A new championship or local-mode session starts without a car, every player
// with the same money.
void reset_session(FrontendNavigationState& state, std::int32_t money) noexcept {
    state.selected_vehicle = 0U;
    // RVA 0x19339 zeroes the course choice of a new game.
    state.selected_fun_track = 0U;
    state.championship_credits = money;
    state.buy_car_stays_dimmed = false;  // A new game redraws it (observed).
    state.loadout = {};
    state.funds_dialog_open = false;
    state.vehicle_purchase_return = FrontendScreen::championship_menu;
    state.local_turn = 0U;
    state.local_players.fill({false, 0U, money, {}});
}

// RVA 0x1c220: league, difficulty, money and car of the saved championship.
// The race counter is not stored, and no championship race exists natively.
void load_championship(FrontendNavigationState& state) noexcept {
    const auto& save = state.saved_championships.at(state.selected_driver_slot);
    state.local_mode_session = false;
    state.split_championship = false;
    reset_session(state, save.credits);
    state.championship_difficulty = save.difficulty;
    state.championship_league = save.league;
    state.loadout = save.loadout;
    state.selected_vehicle = save.loadout.model;
    state.player_emblems[0] = save.emblem;
    state.garage_line = {};
    state.screen = FrontendScreen::championship_menu;
}

// Start at the game menu of a player who is not the last hands over to the
// next one, who first buys a car.
void next_local_turn(FrontendNavigationState& state) noexcept {
    state.local_players[state.local_turn] = {true, state.selected_vehicle,
                                             state.championship_credits,
                                             state.loadout};
    ++state.local_turn;
    const auto& next = state.local_players[state.local_turn];
    state.selected_vehicle = next.vehicle;
    state.championship_credits = next.credits;
    state.loadout = next.loadout;
    state.funds_dialog_open = false;
    state.garage_line = {};
    state.screen = next.owns_car ? FrontendScreen::championship_menu
                                 : FrontendScreen::vehicle_selector;
}

// 0x67 opens on the stored players (RVA 0x30760..0x3097f); an index past the
// drivers shows <No Player>.
void open_local_players(FrontendNavigationState& state) noexcept {
    const auto count = frontend_driver_count(state);
    for (std::size_t player = 0U; player < frontend_local_player_limit;
         ++player) {
        const auto slot = frontend_player_slot(state, player);
        state.player_combos[player] =
            slot < count ? slot : frontend_no_player;
    }
    state.open_player_combo = frontend_no_player;
    state.multiplayer_error = MultiplayerError::none;
}

// RVA 0x30a40..0x30bb1: close the gaps, then refuse nobody or a driver twice;
// otherwise keep the four slots. Cancel keeps nothing.
bool accept_local_players(FrontendNavigationState& state) noexcept {
    std::array<std::uint8_t, frontend_local_player_limit> players{
        frontend_no_player, frontend_no_player, frontend_no_player,
        frontend_no_player};
    std::size_t count = 0U;
    for (const auto slot : state.player_combos) {
        if (slot != frontend_no_player) players[count++] = slot;
    }
    if (count == 0U) {
        state.multiplayer_error = MultiplayerError::no_driver;
        return false;
    }
    for (std::size_t i = 0U; i < count; ++i) {
        for (std::size_t j = i + 1U; j < count; ++j) {
            if (players[i] == players[j]) {
                state.multiplayer_error = MultiplayerError::duplicate_driver;
                return false;
            }
        }
    }
    state.selected_driver_slot = players[0];
    std::copy(players.begin() + 1, players.end(),
              state.other_player_slots.begin());
    state.local_player_count = static_cast<std::uint8_t>(count);
    state.local_turn = 0U;
    return true;
}

// Replace the car for `credits` left over; the new garage is empty.
void take_car(FrontendNavigationState& state, std::int32_t credits) noexcept {
    state.championship_credits = credits;
    state.loadout = VehicleLoadout{};
    state.loadout.model = state.selected_vehicle;
    state.screen = FrontendScreen::championship_menu;
}

// Picker callback 0x401ea0 wraps its eight rows at either end.
void step_vehicle(FrontendNavigationState& state, FrontendAction action) noexcept {
    state.buy_car_stays_dimmed = false;
    state.selected_vehicle = static_cast<std::uint8_t>(
        (state.selected_vehicle +
         (action == FrontendAction::vehicle_previous ? 7U : 1U)) %
        8U);
}

// Clicks on the garage list, slots and swap buttons.
FrontendTransitionResult apply_garage_part(FrontendNavigationState& state,
                                           FrontendAction action) noexcept {
    const auto from = state.screen;
    const auto offset = [action](FrontendAction first) {
        return static_cast<std::size_t>(static_cast<int>(action) -
                                        static_cast<int>(first));
    };
    const bool sell =
        state.garage_transaction_mode == GarageTransactionMode::sell;
    GarageOutcome outcome;
    if (action >= FrontendAction::garage_list_cell_1 &&
        action <= FrontendAction::garage_list_cell_9) {
        const auto cell = offset(FrontendAction::garage_list_cell_1);
        // A click on a listed item returns to Buy mode and buys (observed).
        // Empty cells were not observed and keep the mode.
        if (cell < garage_item_count(state.garage_category))
            state.garage_transaction_mode = GarageTransactionMode::buy;
        outcome = garage_buy_item(state.loadout, state.championship_credits,
                                  state.garage_category, cell);
    } else if (action >= FrontendAction::garage_slot_front_1 &&
               action <= FrontendAction::garage_slot_tire) {
        const auto slot = static_cast<GarageSlot>(
            offset(FrontendAction::garage_slot_front_1));
        outcome = sell ? garage_sell_slot(state.loadout,
                                          state.championship_credits, slot)
                       : garage_upgrade_slot(state.loadout,
                                             state.championship_credits, slot);
    } else if (action == FrontendAction::garage_swap_1 ||
               action == FrontendAction::garage_swap_2) {
        outcome = garage_swap_front(state.loadout,
                                    offset(FrontendAction::garage_swap_1));
    } else {
        return result_for(from, state, FrontendTransitionStatus::not_modelled);
    }
    if (outcome.line) state.garage_line = *outcome.line;
    if (outcome.not_enough_money) {
        state.funds_dialog_open = true;
        return result_for(from, state, FrontendTransitionStatus::transitioned);
    }
    return result_for(from, state,
                      outcome.line || outcome.changed
                          ? FrontendTransitionStatus::selection_updated
                          : FrontendTransitionStatus::ignored);
}

// Versus and Fun options share Ok (to the car selector) and Cancel.
FrontendTransitionResult apply_mode_options_exit(
    FrontendNavigationState& state, FrontendAction action) noexcept {
    const auto from = state.screen;
    if (action == FrontendAction::confirm_mode_options) {
        const auto money = frontend_mode_money(
            from == FrontendScreen::versus_options ? state.versus_money_step
                                                   : state.fun_money_step);
        // Stored for Versus (observed); for Fun modes inferred.
        store_emblems(state);
        state.local_mode_session = true;
        reset_session(state, money);
        state.screen = FrontendScreen::vehicle_selector;
        return result_for(from, state, FrontendTransitionStatus::transitioned);
    }
    if (action == FrontendAction::close_panel) {
        state.confirmation_return = from;
        state.screen = FrontendScreen::exit_confirmation;
        return result_for(from, state, FrontendTransitionStatus::transitioned);
    }
    return result_for(from, state, FrontendTransitionStatus::not_modelled);
}

}  // namespace

std::uint8_t frontend_player_slot(const FrontendNavigationState& state,
                                  std::size_t player) noexcept {
    if (player == 0U) return state.selected_driver_slot;
    return player <= state.other_player_slots.size()
               ? state.other_player_slots[player - 1U]
               : frontend_no_player;
}

std::uint8_t frontend_active_driver_slot(
    const FrontendNavigationState& state) noexcept {
    // Controls opened from Drivers belong to the highlighted driver.
    if (state.configuration_return == FrontendScreen::drivers &&
        (state.screen == FrontendScreen::driver_configuration ||
         state.screen == FrontendScreen::binding_cancel_confirmation))
        return state.drivers_row;
    return frontend_player_slot(state, state.local_turn);
}

void begin_first_run(FrontendNavigationState& state) {
    state.screen = FrontendScreen::first_run_driver_prompt;
    state.pending_new_driver = true;
    state.startup_driver_prompt = true;
    state.edited_driver_name = "Player";
}

std::size_t frontend_driver_count(
    const FrontendNavigationState& state) noexcept {
    std::size_t count = 0U;
    while (count < state.driver_names.size() &&
           !state.driver_names[count].empty())
        ++count;
    return count;
}

std::uint8_t next_frontend_emblem(
    std::uint8_t current, std::span<const std::uint8_t> used) noexcept {
    auto value = current;
    for (unsigned tries = 0U; tries <= frontend_emblem_count; ++tries) {
        if (value >= frontend_emblem_count) value = 0U;
        if (std::find(used.begin(), used.end(), value) == used.end()) break;
        ++value;
    }
    return value;
}

std::size_t frontend_emblem_art_index(std::uint8_t emblem) noexcept {
    constexpr std::array<std::uint8_t, frontend_emblem_count> art{
        0U, 3U, 2U, 1U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U};
    return art[emblem < art.size() ? emblem : frontend_default_emblem];
}

std::int32_t frontend_mode_money(std::uint8_t step) noexcept {
    const std::int32_t value = step;
    return 10000 + (value > 50 ? 2000 * value - 50000 : 1000 * value);
}

int frontend_option_slider_position(const FrontendNavigationState& state,
                                    FrontendSlider slider,
                                    int width) noexcept {
    int value = 0;
    switch (slider) {
    case FrontendSlider::versus_laps: value = state.versus_laps - 1; break;
    case FrontendSlider::versus_computer: value = state.versus_computer; break;
    case FrontendSlider::versus_money: value = state.versus_money_step; break;
    case FrontendSlider::fun_limit: value = state.fun_limit - 1; break;
    case FrontendSlider::fun_money: value = state.fun_money_step; break;
    }
    return (width - 48) * value / option_slider_maximum(state, slider);
}

FrontendTransitionResult set_frontend_option_slider(
    FrontendNavigationState& state, FrontendSlider slider, int relative_x,
    int width) noexcept {
    const auto from = state.screen;
    const bool versus = slider == FrontendSlider::versus_laps ||
                        slider == FrontendSlider::versus_computer ||
                        slider == FrontendSlider::versus_money;
    const int travel = width - 48;
    if (travel <= 0 || from != (versus ? FrontendScreen::versus_options
                                       : FrontendScreen::fun_options)) {
        return result_for(from, state, FrontendTransitionStatus::not_modelled);
    }
    // The upper test is one pixel loose, so the handle can reach travel + 1.
    const int position = relative_x < 23              ? 0
                         : relative_x > width - 24    ? travel
                                                      : relative_x - 23;
    // x87 divide, multiply, truncate.
    const auto value = static_cast<std::uint8_t>(
        static_cast<long double>(position) / travel *
        option_slider_maximum(state, slider));
    switch (slider) {
    case FrontendSlider::versus_laps:
        state.versus_laps = static_cast<std::uint8_t>(value + 1U);
        break;
    case FrontendSlider::versus_computer: state.versus_computer = value; break;
    case FrontendSlider::versus_money: state.versus_money_step = value; break;
    case FrontendSlider::fun_limit:
        state.fun_limit = static_cast<std::uint8_t>(value + 1U);
        break;
    case FrontendSlider::fun_money: state.fun_money_step = value; break;
    }
    return result_for(from, state, FrontendTransitionStatus::selection_updated);
}

FrontendTransitionResult apply_frontend_action(
    FrontendNavigationState& state, FrontendAction action) {
    const auto from = state.screen;

    switch (state.screen) {
    case FrontendScreen::main_menu:
        state.network_session = false;
        leave_local_game(state);
        if (action == FrontendAction::open_drivers) {
            // A full list opens without a selected row; otherwise the last
            // occupied driver is selected (both observed).
            const auto count = frontend_driver_count(state);
            state.drivers_row = count == state.driver_names.size()
                                    ? frontend_no_player
                                    : static_cast<std::uint8_t>(
                                          count == 0U ? 0U : count - 1U);
            state.screen = FrontendScreen::drivers;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::open_options) {
            state.pending_car_graphics_quality = state.car_graphics_quality;
            state.pending_realistic_car_shadow = state.realistic_car_shadow;
            state.pending_sound_volume = state.sound_volume;
            state.preview_sound_volume = state.sound_volume;
            state.screen = FrontendScreen::options;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::open_about) {
            state.screen = FrontendScreen::about;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::open_multiplayer) {
            // The original starts again from "No network" (observed).
            state.network_tcp_ip = false;
            state.network_combo_open = false;
            open_local_players(state);
            state.screen = FrontendScreen::multiplayer_entry;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::quit_main_menu) {
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned,
                              FrontendEffect::quit_application);
        }
        if (action == FrontendAction::open_single_player) {
            // The picker opens on the stored pilot (profile byte +0xb), also
            // when that record is empty; Ok then does nothing (observed).
            state.screen = FrontendScreen::driver_picker;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::drivers:
        if (action == FrontendAction::select_existing_driver) {
            state.drivers_row = 0U;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (const auto slot = empty_driver_slot(action); slot != 0U) {
            state.drivers_row = slot;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::open_new_driver) {
            if (frontend_driver_count(state) == state.driver_names.size())
                return result_for(from, state, FrontendTransitionStatus::ignored);
            state.pending_new_driver = true;
            state.edited_driver_name = "Player";
            state.screen = FrontendScreen::driver_name_editor;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        // Controls and Delete do nothing on an empty row (observed).
        if ((action == FrontendAction::open_driver_configuration ||
             action == FrontendAction::open_driver_delete_confirmation) &&
            (state.drivers_row >= state.driver_names.size() ||
             state.driver_names[state.drivers_row].empty())) {
            return result_for(from, state, FrontendTransitionStatus::ignored);
        }
        if (action == FrontendAction::open_driver_configuration) {
            state.configuration_return = FrontendScreen::drivers;
            state.driver_bindings =
                state.driver_binding_sets.at(state.drivers_row);
            state.screen = FrontendScreen::driver_configuration;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::open_driver_delete_confirmation) {
            state.deleted_driver_slot = state.drivers_row;
            state.screen = FrontendScreen::driver_delete_confirmation;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::close_panel) {
            state.screen = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::options:
        if (action == FrontendAction::options_normal) {
            state.pending_car_graphics_quality = CarGraphicsQuality::normal;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_good) {
            state.pending_car_graphics_quality = CarGraphicsQuality::good;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_excellent) {
            state.pending_car_graphics_quality = CarGraphicsQuality::excellent;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_toggle_shadow) {
            state.pending_realistic_car_shadow =
                !state.pending_realistic_car_shadow;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_volume_lower) {
            state.pending_sound_volume = state.pending_sound_volume > 16U
                                             ? static_cast<std::uint8_t>(
                                                   state.pending_sound_volume - 16U)
                                             : 0U;
            state.preview_sound_volume = state.pending_sound_volume;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_volume_raise) {
            state.pending_sound_volume = state.pending_sound_volume < 240U
                                             ? static_cast<std::uint8_t>(
                                                   state.pending_sound_volume + 16U)
                                             : 255U;
            state.preview_sound_volume = state.pending_sound_volume;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_volume_set) {
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_cancel ||
            action == FrontendAction::close_panel) {
            state.pending_car_graphics_quality = state.car_graphics_quality;
            state.pending_realistic_car_shadow = state.realistic_car_shadow;
            state.pending_sound_volume = state.sound_volume;
            state.screen = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::options_done) {
            state.car_graphics_quality = state.pending_car_graphics_quality;
            state.realistic_car_shadow = state.pending_realistic_car_shadow;
            state.sound_volume = state.pending_sound_volume;
            state.screen = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::about:
        if (action == FrontendAction::close_panel) {
            state.screen = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::multiplayer_entry: {
        if (state.multiplayer_error != MultiplayerError::none) {
            if (action != FrontendAction::dismiss_multiplayer_error)
                return result_for(from, state,
                                  FrontendTransitionStatus::ignored);
            state.multiplayer_error = MultiplayerError::none;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        const auto index = [action](FrontendAction first) {
            return static_cast<std::size_t>(static_cast<int>(action) -
                                            static_cast<int>(first));
        };
        if (action >= FrontendAction::toggle_player_combo_1 &&
            action <= FrontendAction::toggle_player_combo_4) {
            const auto player = static_cast<std::uint8_t>(
                index(FrontendAction::toggle_player_combo_1));
            state.open_player_combo = state.open_player_combo == player
                                          ? frontend_no_player
                                          : player;
            state.network_combo_open = false;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action >= FrontendAction::select_player_row_1 &&
            action <= FrontendAction::select_player_row_9) {
            const auto row = index(FrontendAction::select_player_row_1);
            const auto count = frontend_driver_count(state);
            if (state.open_player_combo >= frontend_local_player_limit ||
                row > count)
                return result_for(from, state,
                                  FrontendTransitionStatus::ignored);
            state.player_combos[state.open_player_combo] =
                row < count ? static_cast<std::uint8_t>(row)
                            : frontend_no_player;
            state.open_player_combo = frontend_no_player;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        state.open_player_combo = frontend_no_player;
        if (action == FrontendAction::toggle_network_combo) {
            state.network_combo_open = !state.network_combo_open;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::select_no_network ||
            action == FrontendAction::select_tcp_ip) {
            state.network_tcp_ip = action == FrontendAction::select_tcp_ip;
            state.network_combo_open = false;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        state.network_combo_open = false;
        if (action == FrontendAction::confirm_multiplayer_entry) {
            if (!accept_local_players(state))
                return result_for(from, state,
                                  FrontendTransitionStatus::selection_updated);
            state.split_screen_mode = SplitScreenMode::championship;
            // TCP/IP goes straight to the session list: the original never
            // shows its address dialog 0x6B on this path (observed).
            state.screen = state.network_tcp_ip
                               ? FrontendScreen::network_sessions
                               : FrontendScreen::split_screen;
            load_emblems(state, false);
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::close_panel) {
            state.screen = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);
    }

    case FrontendScreen::network_sessions:
        // No discovery: the list stays empty and Join stays dimmed.
        if (action == FrontendAction::join_network_session) {
            return result_for(from, state, FrontendTransitionStatus::ignored);
        }
        if (action == FrontendAction::create_network_session) {
            state.network_session = true;
            state.split_screen_mode = SplitScreenMode::championship;
            state.screen = FrontendScreen::network_lobby;
            // Only the host's own player is modelled in a network lobby.
            leave_local_game(state);
            load_emblems(state, false);
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::close_panel) {
            // The slots kept by 0x67 Ok, gaps closed.
            open_local_players(state);
            state.screen = FrontendScreen::multiplayer_entry;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::network_race_panel:
    case FrontendScreen::network_status_panel:
        // Only Quit Game / Leave Game is modelled (its box was observed).
        if (action == FrontendAction::quit_network_panel) {
            state.confirmation_return = from;
            state.screen = FrontendScreen::exit_confirmation;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::unresolved);

    case FrontendScreen::network_lobby:
    case FrontendScreen::split_screen:
        if (action >= FrontendAction::cycle_emblem &&
            action <= FrontendAction::cycle_emblem_4) {
            cycle_emblem(state, static_cast<std::size_t>(
                                    static_cast<int>(action) -
                                    static_cast<int>(
                                        FrontendAction::cycle_emblem)));
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::select_championship_mode ||
            action == FrontendAction::select_versus_mode ||
            action == FrontendAction::select_fun_mode) {
            state.split_screen_mode =
                action == FrontendAction::select_championship_mode
                    ? SplitScreenMode::championship
                : action == FrontendAction::select_versus_mode
                    ? SplitScreenMode::versus
                    : SplitScreenMode::fun;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::confirm_split_screen) {
            // Opening an options dialog resets the values its original
            // procedure writes (RVA 0x4d800, 0x180e0). The Fun limit and its
            // kind are only read there, so they are kept (inferred).
            if (state.split_screen_mode == SplitScreenMode::versus) {
                state.versus_difficulty = ChampionshipDifficulty::medium;
                state.versus_laps = 4U;
                state.versus_computer =
                    static_cast<std::uint8_t>(computer_maximum(state));
                state.versus_money_step = 0U;
                state.screen = FrontendScreen::versus_options;
            } else if (state.split_screen_mode == SplitScreenMode::fun) {
                state.fun_game = FunGameType::deathmatch;
                state.fun_money_step = 0U;
                state.screen = FrontendScreen::fun_options;
            } else {
                state.split_championship = true;
                state.screen = FrontendScreen::championship_options;
            }
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::close_panel) {
            state.confirmation_return = from;
            state.screen = FrontendScreen::exit_confirmation;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::versus_options:
        if (action == FrontendAction::select_championship_easy ||
            action == FrontendAction::select_championship_medium ||
            action == FrontendAction::select_championship_hard) {
            state.versus_difficulty =
                action == FrontendAction::select_championship_easy
                    ? ChampionshipDifficulty::easy
                : action == FrontendAction::select_championship_medium
                    ? ChampionshipDifficulty::medium
                    : ChampionshipDifficulty::hard;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        return apply_mode_options_exit(state, action);

    case FrontendScreen::fun_options:
        if (action == FrontendAction::select_fun_deathmatch ||
            action == FrontendAction::select_fun_capture_flag ||
            action == FrontendAction::select_fun_keep_flag) {
            state.fun_game =
                action == FrontendAction::select_fun_deathmatch
                    ? FunGameType::deathmatch
                : action == FrontendAction::select_fun_capture_flag
                    ? FunGameType::capture_the_flag
                    : FunGameType::keep_the_flag;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::select_fun_score_limit ||
            action == FrontendAction::select_fun_time_limit) {
            state.fun_time_limit =
                action == FrontendAction::select_fun_time_limit;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        return apply_mode_options_exit(state, action);

    case FrontendScreen::driver_picker:
        if (action == FrontendAction::select_existing_driver) {
            state.selected_driver_slot = 0U;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (const auto slot = empty_driver_slot(action); slot != 0U) {
            state.selected_driver_slot = slot;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::confirm_selected_driver) {
            if (state.selected_driver_slot >= state.driver_names.size() ||
                state.driver_names[state.selected_driver_slot].empty()) {
                return result_for(from, state,
                                  FrontendTransitionStatus::ignored);
            }
            state.screen = FrontendScreen::single_player_setup;
            state.single_player_choice = SinglePlayerChoice::unknown;
            leave_local_game(state);
            load_emblems(state, true);
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::cancel_driver_picker) {
            state.screen = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::single_player_setup:
        if (action == FrontendAction::cycle_emblem) {
            cycle_emblem(state, 0U);
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::select_time_trial) {
            state.single_player_choice = SinglePlayerChoice::time_trial;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::select_new_championship) {
            state.single_player_choice =
                SinglePlayerChoice::new_championship;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::select_load_championship) {
            if (!frontend_can_load_championship(state))
                return result_for(from, state,
                                  FrontendTransitionStatus::ignored);
            state.single_player_choice = SinglePlayerChoice::load_championship;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::confirm_single_player_setup) {
            if (state.single_player_choice == SinglePlayerChoice::time_trial) {
                store_emblems(state);
                state.vehicle_purchase_return = FrontendScreen::course_selector;
                state.local_mode_session = false;
                // Observed to open on the Micro after a Championship; after an
                // earlier Time Trial this is assumed, not observed.
                state.selected_vehicle = 0U;
                state.screen = FrontendScreen::vehicle_selector;
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            if (state.single_player_choice ==
                SinglePlayerChoice::new_championship) {
                // RVA 0x2f8e6..0x2f9ad: starting over a save asks first.
                state.split_championship = false;
                state.championship_difficulty =
                    ChampionshipDifficulty::medium;
                state.screen =
                    state.saved_championships.at(state.selected_driver_slot)
                            .present
                        ? FrontendScreen::savegame_lost_confirmation
                        : FrontendScreen::championship_options;
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            if (state.single_player_choice ==
                    SinglePlayerChoice::load_championship &&
                frontend_can_load_championship(state)) {
                // The setup emblem is stored first; the load then restores the
                // saved one (RVA 0x2faac, 0x1c220).
                store_emblems(state);
                load_championship(state);
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            return result_for(from, state,
                              FrontendTransitionStatus::unresolved);
        }
        if (action == FrontendAction::cancel_single_player_setup) {
            state.confirmation_return = FrontendScreen::single_player_setup;
            state.screen = FrontendScreen::exit_confirmation;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::championship_options:
        if (action == FrontendAction::select_championship_easy) {
            state.championship_difficulty = ChampionshipDifficulty::easy;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::select_championship_medium) {
            state.championship_difficulty = ChampionshipDifficulty::medium;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::select_championship_hard) {
            state.championship_difficulty = ChampionshipDifficulty::hard;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::confirm_championship_options) {
            store_emblems(state);
            state.local_mode_session = false;
            reset_session(state, 11500);
            // A new game starts in the first league (RVA 0x19339).
            state.championship_league = 0U;
            state.screen = FrontendScreen::vehicle_selector;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::cancel_championship_options) {
            // Observed from Single Player and split screen; the network case
            // is inferred from them.
            state.confirmation_return = FrontendScreen::championship_options;
            state.screen = FrontendScreen::exit_confirmation;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::vehicle_selector:
        if (state.funds_dialog_open) {
            if (action != FrontendAction::dismiss_funds_dialog)
                return result_for(from, state,
                                  FrontendTransitionStatus::ignored);
            state.funds_dialog_open = false;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::vehicle_previous ||
            action == FrontendAction::vehicle_next) {
            step_vehicle(state, action);
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::buy_selected_vehicle) {
            if (state.vehicle_purchase_return !=
                    FrontendScreen::course_selector &&
                state.buy_car_stays_dimmed)
                return result_for(from, state,
                                  FrontendTransitionStatus::ignored);
            if (state.vehicle_purchase_return ==
                FrontendScreen::course_selector) {
                // Time Trial takes any car without money.
                state.screen = FrontendScreen::course_selector;
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            // Championship (single or split screen), Versus and Fun. An
            // unaffordable first car opens "Not enough money!" (observed).
            const auto price = frontend_vehicle_prices.at(state.selected_vehicle);
            if (state.championship_credits < price) {
                state.funds_dialog_open = true;
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            take_car(state, state.championship_credits - price);
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::cancel_vehicle_selector) {
            // Observed for single-player Championship, Time Trial and Versus;
            // inferred for Fun and split-screen Championship.
            state.confirmation_return = FrontendScreen::vehicle_selector;
            state.screen = FrontendScreen::exit_confirmation;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::course_selector:
        if (frontend_fun_course_selector(state)) {
            // RVA 0x4fdd..0x4505c, 0x51c7..0x5247: "<" and ">" stop at the
            // ends without restarting the preview. The league arrows are
            // disabled. RVA 0x5267..0x52bc: Random draws the track only.
            auto next = state.selected_fun_track;
            if (action == FrontendAction::course_previous_stage ||
                action == FrontendAction::course_next_stage) {
                if (action == FrontendAction::course_previous_stage && next > 0U)
                    --next;
                else if (action == FrontendAction::course_next_stage &&
                         next + 1U < frontend_fun_track_count)
                    ++next;
                else
                    return result_for(from, state,
                                      FrontendTransitionStatus::ignored);
            } else if (action == FrontendAction::course_random) {
                next = static_cast<std::uint8_t>(draw_course_random(state) %
                                                 frontend_fun_track_count);
            } else if (action == FrontendAction::course_previous_league ||
                       action == FrontendAction::course_next_league) {
                return result_for(from, state,
                                  FrontendTransitionStatus::ignored);
            }
            if (action == FrontendAction::course_previous_stage ||
                action == FrontendAction::course_next_stage ||
                action == FrontendAction::course_random) {
                state.selected_fun_track = next;
                ++state.course_preview_restarts;
                return result_for(from, state,
                                  FrontendTransitionStatus::selection_updated);
            }
        }
        if (action == FrontendAction::course_previous_stage ||
            action == FrontendAction::course_next_stage ||
            action == FrontendAction::course_previous_league ||
            action == FrontendAction::course_next_league) {
            const auto current = state.selected_course;
            const auto league = static_cast<std::uint8_t>(
                current / frontend_courses_per_league);
            const auto stage = static_cast<std::uint8_t>(
                current % frontend_courses_per_league);
            auto next = current;
            if (action == FrontendAction::course_previous_stage && stage > 0U) {
                --next;
            } else if (action == FrontendAction::course_next_stage &&
                       stage + 1U < frontend_courses_per_league &&
                       current + 1U < frontend_course_count) {
                ++next;
            } else if (action == FrontendAction::course_previous_league) {
                // The stage resets even when the league is already clamped.
                // Original: 0x405066..0x40508a.
                next = static_cast<std::uint8_t>(
                    (league > 0U ? league - 1U : 0U) * frontend_courses_per_league);
            } else if (action == FrontendAction::course_next_league) {
                // Original: 0x40510b..0x405156. Normal seven-league mode.
                const auto last_league = frontend_course_count /
                                         frontend_courses_per_league - 1U;
                next = static_cast<std::uint8_t>(
                    (league < last_league ? league + 1U : last_league) *
                    frontend_courses_per_league);
            }
            // The league buttons restart the preview even when clamped.
            const bool league_button =
                action == FrontendAction::course_previous_league ||
                action == FrontendAction::course_next_league;
            if (next == current && !league_button) {
                return result_for(from, state, FrontendTransitionStatus::ignored);
            }
            state.selected_course = next;
            ++state.course_preview_restarts;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::course_random) {
            // Stage first, then league, as in the original; a repeat of the
            // current course is possible (see FRONTEND-PREVIEW-TIMING.md).
            const auto stage =
                draw_course_random(state) % frontend_courses_per_league;
            const auto league =
                draw_course_random(state) %
                (frontend_course_count / frontend_courses_per_league);
            state.selected_course = static_cast<std::uint8_t>(
                league * frontend_courses_per_league + stage);
            ++state.course_preview_restarts;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::confirm_selected_course) {
            if (frontend_fun_course_selector(state) && !state.network_session &&
                state.local_player_count == 1U &&
                frontend_fun_world_resource(state.selected_fun_track)) {
                // Start an offline local Fun session; the native race loop owns its rules.
                state.screen = FrontendScreen::time_trial_race;
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned,
                                  FrontendEffect::launch_fun_sandbox);
            }
            if (state.local_mode_session && !state.network_session &&
                state.split_screen_mode == SplitScreenMode::versus &&
                state.local_player_count == 1U) {
                state.screen = FrontendScreen::time_trial_race;
                return result_for(from, state, FrontendTransitionStatus::transitioned,
                                  FrontendEffect::launch_versus);
            }
            if (state.local_mode_session) {
                // Other local rosters and network play remain unsupported.
                state.notice_return = FrontendScreen::course_selector;
                state.screen = FrontendScreen::unsupported_mode_notice;
                return result_for(
                    from, state, FrontendTransitionStatus::transitioned,
                    FrontendEffect::launch_unsupported_championship);
            }
            state.screen = FrontendScreen::time_trial_race;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned,
                              FrontendEffect::launch_time_trial);
        }
        if (action == FrontendAction::cancel_course_selector) {
            state.confirmation_return = FrontendScreen::course_selector;
            state.screen = FrontendScreen::exit_confirmation;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::savegame_lost_confirmation:
        if (action == FrontendAction::confirm_prompt_no) {
            state.screen = FrontendScreen::single_player_setup;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::confirm_prompt_yes) {
            // Lost at once, even if the options are then cancelled.
            auto& save =
                state.saved_championships.at(state.selected_driver_slot);
            save = {};
            save.erase = true;
            state.screen = FrontendScreen::championship_options;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::exit_confirmation:
        if (action == FrontendAction::confirm_prompt_no) {
            state.screen = state.confirmation_return;
            state.confirmation_return = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::confirm_prompt_yes) {
            // In the observed Single Player and course-selector contexts,
            // Yes returned to Main while leaving the process active.
            // Leaving an options box this way still stores the emblems
            // (static: RVA 0x2fa08 jumps to the store loop on any result).
            const auto left = state.confirmation_return;
            if (left == FrontendScreen::championship_options ||
                left == FrontendScreen::versus_options ||
                left == FrontendScreen::fun_options)
                store_emblems(state);
            state.screen = FrontendScreen::main_menu;
            state.confirmation_return = FrontendScreen::main_menu;
            state.single_player_choice = SinglePlayerChoice::unknown;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::championship_menu:
        if (action == FrontendAction::start_championship) {
            if (state.local_turn + 1U < state.local_player_count) {
                next_local_turn(state);
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            if (state.local_mode_session && !state.network_session &&
                state.split_screen_mode != SplitScreenMode::championship) {
                state.screen = FrontendScreen::course_selector;
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            state.notice_return = FrontendScreen::championship_menu;
            state.screen = FrontendScreen::unsupported_mode_notice;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned,
                              FrontendEffect::launch_unsupported_championship);
        }
        if (action == FrontendAction::open_championship_garage) {
            // The garage reopens on Weapons in Buy mode with an empty line.
            state.garage_category = GarageCategory::weapons;
            state.garage_transaction_mode = GarageTransactionMode::buy;
            state.garage_line = {};
            state.funds_dialog_open = false;
            state.screen = FrontendScreen::championship_garage;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned,
                              FrontendEffect::open_garage);
        }
        if (action == FrontendAction::open_championship_car_selector) {
            state.selected_vehicle = state.loadout.model;
            state.funds_dialog_open = false;
            state.screen = FrontendScreen::championship_car_selector;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::open_championship_options) {
            state.pending_car_graphics_quality = state.car_graphics_quality;
            state.pending_realistic_car_shadow = state.realistic_car_shadow;
            state.pending_sound_volume = state.sound_volume;
            state.preview_sound_volume = state.sound_volume;
            state.screen = FrontendScreen::championship_options_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::open_driver_configuration) {
            state.configuration_return = FrontendScreen::championship_menu;
            state.driver_bindings = state.driver_binding_sets.at(
                frontend_active_driver_slot(state));
            state.screen = FrontendScreen::driver_configuration;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::quit_championship) {
            state.confirmation_return = FrontendScreen::championship_menu;
            state.screen = FrontendScreen::exit_confirmation;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::championship_garage:
        if (state.funds_dialog_open) {
            if (action != FrontendAction::dismiss_funds_dialog)
                return result_for(from, state,
                                  FrontendTransitionStatus::ignored);
            state.funds_dialog_open = false;
            state.garage_line = {};
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::close_garage) {
            state.screen = FrontendScreen::championship_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::garage_weapons ||
            action == FrontendAction::garage_defense ||
            action == FrontendAction::garage_special ||
            action == FrontendAction::garage_begin_buy ||
            action == FrontendAction::garage_begin_sell) {
            if (action == FrontendAction::garage_weapons)
                state.garage_category = GarageCategory::weapons;
            else if (action == FrontendAction::garage_defense)
                state.garage_category = GarageCategory::defense;
            else if (action == FrontendAction::garage_special)
                state.garage_category = GarageCategory::special;
            else
                state.garage_transaction_mode =
                    action == FrontendAction::garage_begin_sell
                        ? GarageTransactionMode::sell
                        : GarageTransactionMode::buy;
            state.garage_line = {};
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        return apply_garage_part(state, action);

    case FrontendScreen::championship_car_selector:
        if (state.funds_dialog_open) {
            if (action != FrontendAction::dismiss_funds_dialog)
                return result_for(from, state,
                                  FrontendTransitionStatus::ignored);
            state.funds_dialog_open = false;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::vehicle_previous ||
            action == FrontendAction::vehicle_next) {
            step_vehicle(state, action);
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::buy_selected_vehicle) {
            // Buy is dimmed for the owned car.
            if (state.selected_vehicle == state.loadout.model)
                return result_for(from, state,
                                  FrontendTransitionStatus::ignored);
            const auto total = state.championship_credits +
                               garage_trade_in_value(state.loadout);
            const auto price = frontend_vehicle_prices.at(state.selected_vehicle);
            if (total < price) {
                state.funds_dialog_open = true;
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            state.buy_car_stays_dimmed = false;
            take_car(state, total - price);
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::close_championship_car_selector) {
            state.buy_car_stays_dimmed =
                state.selected_vehicle == state.loadout.model;
            state.selected_vehicle = state.loadout.model;
            state.screen = FrontendScreen::championship_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::championship_options_menu:
        if (action == FrontendAction::options_normal) {
            state.pending_car_graphics_quality = CarGraphicsQuality::normal;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_good) {
            state.pending_car_graphics_quality = CarGraphicsQuality::good;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_excellent) {
            state.pending_car_graphics_quality = CarGraphicsQuality::excellent;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_toggle_shadow) {
            state.pending_realistic_car_shadow =
                !state.pending_realistic_car_shadow;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_volume_lower) {
            state.pending_sound_volume = state.pending_sound_volume > 16U
                                             ? static_cast<std::uint8_t>(
                                                   state.pending_sound_volume - 16U)
                                             : 0U;
            state.preview_sound_volume = state.pending_sound_volume;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_volume_raise) {
            state.pending_sound_volume = state.pending_sound_volume < 240U
                                             ? static_cast<std::uint8_t>(
                                                   state.pending_sound_volume + 16U)
                                             : 255U;
            state.preview_sound_volume = state.pending_sound_volume;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::championship_options_cancel ||
            action == FrontendAction::close_championship_options) {
            state.pending_car_graphics_quality = state.car_graphics_quality;
            state.pending_realistic_car_shadow = state.realistic_car_shadow;
            state.pending_sound_volume = state.sound_volume;
            state.screen = FrontendScreen::championship_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::championship_options_done) {
            state.car_graphics_quality = state.pending_car_graphics_quality;
            state.realistic_car_shadow = state.pending_realistic_car_shadow;
            state.sound_volume = state.pending_sound_volume;
            state.screen = FrontendScreen::championship_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::options_volume_set) {
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        return result_for(from, state,
                          FrontendTransitionStatus::selection_updated);

    case FrontendScreen::driver_name_editor:
        if (action == FrontendAction::save_driver_name) {
            state.configuration_return = FrontendScreen::drivers;
            state.driver_bindings = opening_bindings(state);
            state.screen = FrontendScreen::driver_configuration;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::cancel_driver_name) {
            state.pending_new_driver = false;
            state.screen = FrontendScreen::drivers;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::driver_configuration:
        if (action == FrontendAction::cancel_driver_configuration &&
            bindings_changed(state)) {
            return ask_binding_cancel(state);
        }
        if (action == FrontendAction::restore_driver_defaults) {
            state.driver_bindings = default_driver_bindings;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::capture_driver_binding) {
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::confirm_driver_configuration ||
            action == FrontendAction::cancel_driver_configuration) {
            if (state.pending_new_driver && state.edited_driver_name.empty()) {
                // The record is written but stays unused (observed).
                state.blank_driver_record = true;
                state.pending_new_driver = false;
            } else if (state.pending_new_driver) {
                const auto empty = std::find(state.driver_names.begin(),
                                             state.driver_names.end(), "");
                if (empty != state.driver_names.end()) {
                    *empty = state.edited_driver_name;
                    state.selected_driver_slot = static_cast<std::uint8_t>(
                        std::distance(state.driver_names.begin(), empty));
                    state.driver_emblems[state.selected_driver_slot] = 0xffU;
                    state.saved_championships[state.selected_driver_slot] = {};
                    state.drivers_row = state.selected_driver_slot;
                    // A new driver is kept even after Cancel (observed), with
                    // the default controls in that case.
                    state.driver_binding_sets[state.selected_driver_slot] =
                        action == FrontendAction::confirm_driver_configuration
                            ? state.driver_bindings
                            : default_driver_bindings;
                }
                state.pending_new_driver = false;
            } else if (action ==
                       FrontendAction::confirm_driver_configuration) {
                state.driver_binding_sets.at(
                    frontend_active_driver_slot(state)) = state.driver_bindings;
            }
            state.driver_bindings = state.driver_binding_sets.at(
                frontend_active_driver_slot(state));
            state.binding_capture_index = 0xffU;
            state.screen = state.configuration_return;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state,
                          FrontendTransitionStatus::selection_updated);

    case FrontendScreen::driver_delete_confirmation:
        if (action == FrontendAction::confirm_driver_delete_no) {
            state.screen = FrontendScreen::drivers;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::confirm_driver_delete_yes) {
            const auto slot = std::min<std::size_t>(state.deleted_driver_slot,
                                                    state.driver_names.size() - 1U);
            // Later records move down (original RVA 0x40230).
            for (std::size_t i = slot; i + 1U < state.driver_names.size(); ++i) {
                state.driver_names[i] = std::move(state.driver_names[i + 1U]);
                state.driver_binding_sets[i] =
                    state.driver_binding_sets[i + 1U];
                state.driver_emblems[i] = state.driver_emblems[i + 1U];
                state.saved_championships[i] =
                    state.saved_championships[i + 1U];
            }
            state.saved_championships.back() = {};
            state.driver_names.back().clear();
            state.driver_binding_sets.back() = default_driver_bindings;
            state.driver_emblems.back() = 0xffU;
            const bool any_driver = std::any_of(
                state.driver_names.begin(), state.driver_names.end(),
                [](const std::string& name) { return !name.empty(); });
            if (any_driver) {
                // The last driver is highlighted (observed). The stored pilot
                // is not adjusted, even onto an empty record (observed); the
                // driver picker falls back to the first when it opens.
                state.drivers_row = static_cast<std::uint8_t>(
                    frontend_driver_count(state) - 1U);
                state.screen = FrontendScreen::drivers;
            } else {
                state.pending_new_driver = true;
                state.edited_driver_name = "Player";
                state.driver_bindings = default_driver_bindings;
                state.screen = FrontendScreen::first_run_driver_prompt;
            }
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::binding_cancel_confirmation:
        if (action == FrontendAction::confirm_prompt_no) {
            state.screen = state.confirmation_return;
            state.confirmation_return = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::confirm_prompt_yes) {
            // Yes restores the bindings and leaves as an unchanged Cancel.
            state.driver_bindings = opening_bindings(state);
            state.screen = state.confirmation_return;
            state.confirmation_return = FrontendScreen::main_menu;
            auto transition = apply_frontend_action(
                state, FrontendAction::cancel_driver_configuration);
            transition.from = from;
            return transition;
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::first_run_driver_prompt:
        if (action == FrontendAction::confirm_first_run_driver_prompt) {
            state.startup_driver_prompt = false;
            state.screen = FrontendScreen::first_run_name_editor;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::first_run_name_editor:
        if (action == FrontendAction::complete_first_run_name) {
            state.driver_bindings = opening_bindings(state);
            state.screen = FrontendScreen::first_run_driver_configuration;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::first_run_driver_configuration:
        if (action == FrontendAction::cancel_driver_configuration &&
            bindings_changed(state)) {
            return ask_binding_cancel(state);
        }
        if (action == FrontendAction::restore_driver_defaults) {
            state.driver_bindings = default_driver_bindings;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::capture_driver_binding) {
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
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
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            const auto empty = std::find(state.driver_names.begin(),
                                         state.driver_names.end(), "");
            if (empty != state.driver_names.end()) {
                *empty = state.edited_driver_name;
                state.selected_driver_slot = static_cast<std::uint8_t>(
                    std::distance(state.driver_names.begin(), empty));
                state.driver_binding_sets[state.selected_driver_slot] =
                    state.driver_bindings;
                state.driver_emblems[state.selected_driver_slot] = 0xffU;
                state.saved_championships[state.selected_driver_slot] = {};
            }
            state.pending_new_driver = false;
            state.screen = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::unresolved);

    case FrontendScreen::unsupported_mode_notice:
        if (action == FrontendAction::confirm_unsupported_boundary) {
            state.screen = state.notice_return;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::championship_race:
        if (action == FrontendAction::championship_race_escape) {
            state.screen = FrontendScreen::championship_pause;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::championship_pause:
        if (action == FrontendAction::championship_pause_cancel_race) {
            state.screen = FrontendScreen::race_results;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::championship_pause_resume) {
            state.screen = FrontendScreen::championship_race;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::unresolved);

    case FrontendScreen::race_results:
        if (action == FrontendAction::championship_results_ok) {
            if (state.post_race.versus_result) {
                // 0x43736e..95 starts in participant order and only swaps
                // strictly smaller cumulative scores.
                auto& rows = state.post_race.rows;
                for (auto& row : rows) row.points = row.rating_points;
                std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) {
                    if (a.points != b.points) return a.points > b.points;
                    return a.participant < b.participant;
                });
            }
            state.screen = FrontendScreen::overall_rating;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::overall_rating:
        if (action == FrontendAction::overall_rating_ok) {
            if (state.post_race.versus_result) {
                state.post_race = {};
                state.screen = FrontendScreen::championship_menu;
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            if (state.post_race.fun_result) {
                state.post_race = {};
                state.screen = FrontendScreen::course_selector;
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            state.screen =
                state.post_race.outcome == PostRaceOutcome::not_qualified
                    ? FrontendScreen::not_qualified
                : state.post_race.outcome == PostRaceOutcome::new_league
                    ? FrontendScreen::new_league
                    : FrontendScreen::championship_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::not_qualified:
        // The lost championship returns to the main menu (observed).
        if (action == FrontendAction::not_qualified_ok) {
            state.screen = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::new_league:
        // The original opens the next league's game menu; native has no
        // progress to advance.
        if (action == FrontendAction::new_league_ok) {
            state.screen = FrontendScreen::championship_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::time_trial_race:
        if (action == FrontendAction::escape_from_time_trial) {
            state.screen = FrontendScreen::time_trial_pause;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::finish_time_trial) {
            state.screen = FrontendScreen::course_selector;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::time_trial_pause:
        if (action == FrontendAction::pause_resume) {
            state.screen = FrontendScreen::time_trial_race;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned,
                              FrontendEffect::resume_time_trial);
        }
        if (action == FrontendAction::pause_start_again) {
            state.screen = FrontendScreen::time_trial_race;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned,
                              FrontendEffect::restart_time_trial);
        }
        if (action == FrontendAction::pause_cancel_race) {
            // The later reference sample shows the course selector. The
            // intermediate transition interval has not been captured.
            state.screen = FrontendScreen::course_selector;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned,
                              FrontendEffect::abandon_time_trial);
        }
        if (action == FrontendAction::pause_quit) {
            // No separate Quit control was visible in the sampled English
            // Pause menu, so this objective-required route stays unresolved.
            return result_for(from, state,
                              FrontendTransitionStatus::unresolved);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);
    }

    return result_for(from, state, FrontendTransitionStatus::not_modelled);
}

bool frontend_panel_slides_in(FrontendAction action, FrontendScreen from,
                              FrontendScreen to) noexcept {
    if (from == to) return false;
    // Leaving a game creates the main menu again, which slides in.
    if (action == FrontendAction::confirm_prompt_yes)
        return from == FrontendScreen::exit_confirmation &&
               to == FrontendScreen::main_menu;
    switch (action) {
    case FrontendAction::open_championship_options:
        return to == FrontendScreen::championship_options_menu;
    case FrontendAction::open_single_player:
    case FrontendAction::open_multiplayer:
    case FrontendAction::open_drivers:
    case FrontendAction::open_options:
    case FrontendAction::open_new_driver:
    case FrontendAction::open_driver_configuration:
    case FrontendAction::save_driver_name:
    case FrontendAction::confirm_first_run_driver_prompt:
    case FrontendAction::complete_first_run_name:
        break;
    default:
        return false;
    }
    switch (to) {
    case FrontendScreen::driver_picker:
    case FrontendScreen::multiplayer_entry:
    case FrontendScreen::drivers:
    case FrontendScreen::options:
    case FrontendScreen::driver_name_editor:
    case FrontendScreen::driver_configuration:
    case FrontendScreen::first_run_name_editor:
    case FrontendScreen::first_run_driver_configuration:
        return true;
    default:
        return false;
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

bool frontend_keys_are_silent(const FrontendNavigationState& state) noexcept {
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

bool frontend_can_load_championship(
    const FrontendNavigationState& state) noexcept {
    const auto slot = std::size_t{state.selected_driver_slot};
    return slot < state.saved_championships.size() &&
           state.saved_championships[slot].usable;
}

FrontendTransitionResult set_frontend_sound_volume(
    FrontendNavigationState& state, std::uint8_t volume) noexcept {
    const auto from = state.screen;
    if (state.screen != FrontendScreen::options &&
        state.screen != FrontendScreen::championship_options_menu) {
        return result_for(from, state, FrontendTransitionStatus::not_modelled);
    }
    state.pending_sound_volume = volume;
    return result_for(from, state, FrontendTransitionStatus::selection_updated);
}

void release_frontend_volume_slider(
    FrontendNavigationState& state,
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

std::uint8_t frontend_audible_volume(
    const FrontendNavigationState& state) noexcept {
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
    int index = focused >= 0 && focused < count
                    ? focused
                    : (direction > 0 ? -1 : count);
    for (index += direction; index >= 0 && index < count; index += direction) {
        if (focusable[static_cast<std::size_t>(index)] != 0U) return index;
    }
    return focused;
}

void FrontendRaceBox::key_down(FrontendKey key) noexcept {
    if (key == FrontendKey::enter) {
        pressed = focused;
        return;
    }
    focused = std::clamp(focused + frontend_focus_direction(key), 0,
                         std::max(0, count - 1));
}

std::optional<int> FrontendRaceBox::enter_released() const noexcept {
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

int FrontendRaceBox::pressed_look() const noexcept {
    return captured >= 0 && pressed == captured ? captured : -1;
}

std::optional<FrontendAction> frontend_escape_action(
    const FrontendNavigationState& state) noexcept {
    using S = FrontendScreen;
    using A = FrontendAction;
    // "Not enough money!" and the multiplayer error have only control 1.
    if (state.funds_dialog_open ||
        state.multiplayer_error != MultiplayerError::none)
        return std::nullopt;
    switch (state.screen) {
    case S::main_menu: return A::quit_main_menu;
    case S::driver_picker: return A::cancel_driver_picker;
    case S::single_player_setup: return A::cancel_single_player_setup;
    case S::driver_name_editor: return A::cancel_driver_name;
    case S::course_selector: return A::cancel_course_selector;
    case S::vehicle_selector: return A::cancel_vehicle_selector;
    case S::championship_car_selector:
        return A::close_championship_car_selector;
    case S::championship_menu: return A::quit_championship;
    case S::championship_options: return A::cancel_championship_options;
    case S::options: return A::options_cancel;
    case S::championship_options_menu: return A::championship_options_cancel;
    case S::driver_configuration:
    case S::first_run_driver_configuration:
        return A::cancel_driver_configuration;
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

FrontendComboResult frontend_combo_key(FrontendKey key, int rows,
                                       int& highlight) noexcept {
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

bool frontend_restores_focus(FrontendScreen parent,
                             FrontendScreen child) noexcept {
    using S = FrontendScreen;
    if (parent == S::main_menu) {
        return child == S::drivers || child == S::options ||
               child == S::about || child == S::multiplayer_entry ||
               child == S::driver_picker;
    }
    return parent == S::drivers &&
           (child == S::driver_name_editor ||
            child == S::driver_configuration ||
            child == S::driver_delete_confirmation ||
            // "Yes" to "Cancel changes?" keeps the opening button.
            child == S::binding_cancel_confirmation);
}

bool frontend_restores_box_focus(FrontendScreen box,
                                 FrontendScreen screen) noexcept {
    using S = FrontendScreen;
    // "Yes" to the exit box always leads to the main menu.
    if (box == S::exit_confirmation) return screen != S::main_menu;
    return box == S::binding_cancel_confirmation &&
           (screen == S::driver_configuration ||
            screen == S::first_run_driver_configuration);
}

bool frontend_pointer_focus_sounds(bool target_focused, bool target_row,
                                   bool from_row) noexcept {
    return !target_focused && !(target_row && from_row);
}

bool hover_frontend_garage(FrontendNavigationState& state,
                           std::optional<FrontendAction> action) noexcept {
    if (state.screen != FrontendScreen::championship_garage ||
        state.funds_dialog_open)
        return false;
    const auto offset = [&action](FrontendAction first) {
        return static_cast<std::size_t>(static_cast<int>(*action) -
                                        static_cast<int>(first));
    };
    GarageLine line{};
    if (action && *action >= FrontendAction::garage_list_cell_1 &&
        *action <= FrontendAction::garage_list_cell_9) {
        // The same text in Buy and Sell mode: a purchase on a copy without
        // money describes the cell.
        auto copy = state.loadout;
        std::int32_t money = 0;
        const auto outcome = garage_buy_item(
            copy, money, state.garage_category,
            offset(FrontendAction::garage_list_cell_1));
        if (outcome.line) line = *outcome.line;
    } else if (action && *action >= FrontendAction::garage_slot_front_1 &&
               *action <= FrontendAction::garage_slot_tire) {
        line = garage_hover_slot(
            state.loadout,
            static_cast<GarageSlot>(offset(FrontendAction::garage_slot_front_1)),
            state.garage_transaction_mode == GarageTransactionMode::sell);
    } else if (action && (*action == FrontendAction::garage_swap_1 ||
                          *action == FrontendAction::garage_swap_2)) {
        line.message = GarageMessage::swap;
    }
    const bool changed =
        garage_line_text(line) != garage_line_text(state.garage_line);
    state.garage_line = line;
    return changed;
}

}  // namespace mcr::app
