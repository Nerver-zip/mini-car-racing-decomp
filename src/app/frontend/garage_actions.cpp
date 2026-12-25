#include "navigation.hpp"

#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/frontend_tour.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace mcr::app::frontend {

namespace {

// Start at the game menu of a player who is not the last hands over to the
// next one, who first buys a car.
void next_local_turn(FrontendNavigationState &state) noexcept {
    state.local_players[state.local_turn] = {true, state.selected_vehicle,
                                             state.championship_credits, state.loadout};
    ++state.local_turn;
    const auto &next = state.local_players[state.local_turn];
    state.selected_vehicle = next.vehicle;
    state.championship_credits = next.credits;
    state.loadout = next.loadout;
    state.funds_dialog_open = false;
    state.garage_line = {};
    state.screen =
        next.owns_car ? FrontendScreen::championship_menu : FrontendScreen::vehicle_selector;
}

// Replace the car for `credits` left over; the new garage is empty.
void take_car(FrontendNavigationState &state, std::int32_t credits) noexcept {
    state.championship_credits = credits;
    state.loadout = VehicleLoadout{};
    state.loadout.model = state.selected_vehicle;
    state.screen = frontend_game_menu(state);
}

// Picker callback 0x401ea0 wraps its eight rows at either end.
void step_vehicle(FrontendNavigationState &state, FrontendAction action) noexcept {
    state.buy_car_stays_dimmed = false;
    state.selected_vehicle = static_cast<std::uint8_t>(
        (state.selected_vehicle + (action == FrontendAction::vehicle_previous ? 7U : 1U)) % 8U);
}

// Clicks on the garage list, slots and swap buttons.
FrontendTransitionResult apply_garage_part(FrontendNavigationState &state,
                                           FrontendAction action) noexcept {
    const auto from = state.screen;
    const auto offset = [action](FrontendAction first) {
        return static_cast<std::size_t>(static_cast<int>(action) - static_cast<int>(first));
    };
    const bool sell = state.garage_transaction_mode == GarageTransactionMode::sell;
    GarageOutcome outcome;
    if (action >= FrontendAction::garage_list_cell_1 &&
        action <= FrontendAction::garage_list_cell_9) {
        const auto cell = offset(FrontendAction::garage_list_cell_1);
        // A click on a listed item returns to Buy mode and buys (observed).
        // Empty cells were not observed and keep the mode.
        if (cell < garage_item_count(state.garage_category))
            state.garage_transaction_mode = GarageTransactionMode::buy;
        outcome =
            garage_buy_item(state.loadout, state.championship_credits, state.garage_category, cell);
    } else if (action >= FrontendAction::garage_slot_front_1 &&
               action <= FrontendAction::garage_slot_tire) {
        const auto slot = static_cast<GarageSlot>(offset(FrontendAction::garage_slot_front_1));
        outcome = sell ? garage_sell_slot(state.loadout, state.championship_credits, slot)
                       : garage_upgrade_slot(state.loadout, state.championship_credits, slot);
    } else if (action == FrontendAction::garage_swap_1 || action == FrontendAction::garage_swap_2) {
        outcome = garage_swap_front(state.loadout, offset(FrontendAction::garage_swap_1));
    } else {
        return result_for(from, state, FrontendTransitionStatus::not_modelled);
    }
    if (outcome.line) state.garage_line = *outcome.line;
    if (outcome.not_enough_money) {
        state.funds_dialog_open = true;
        return result_for(from, state, FrontendTransitionStatus::transitioned);
    }
    return result_for(from, state,
                      outcome.line || outcome.changed ? FrontendTransitionStatus::selection_updated
                                                      : FrontendTransitionStatus::ignored);
}

} // namespace

FrontendTransitionResult Navigation::vehicle_selector() {
    if (state.funds_dialog_open) {
        if (action != FrontendAction::dismiss_funds_dialog)
            return result(FrontendTransitionStatus::ignored);
        state.funds_dialog_open = false;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::vehicle_previous || action == FrontendAction::vehicle_next) {
        step_vehicle(state, action);
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::buy_selected_vehicle) {
        if (state.vehicle_purchase_return != FrontendScreen::course_selector &&
            state.buy_car_stays_dimmed)
            return result(FrontendTransitionStatus::ignored);
        if (state.vehicle_purchase_return == FrontendScreen::course_selector) {
            // Time Trial takes any car without money.
            state.screen = FrontendScreen::course_selector;
            return changed();
        }
        // Championship (single or split screen), Versus and Fun. An
        // unaffordable first car opens "Not enough money!" (observed).
        const auto price = frontend_vehicle_prices.at(state.selected_vehicle);
        if (state.championship_credits < price) {
            state.funds_dialog_open = true;
            return changed();
        }
        take_car(state, state.championship_credits - price);
        return changed(state.tour.session == TourSession::buying_car ? FrontendEffect::begin_tour
                                                                     : FrontendEffect::none);
    }
    if (action == FrontendAction::cancel_vehicle_selector) {
        // Observed for single-player Championship, Time Trial and Versus;
        // inferred for Fun and split-screen Championship.
        state.confirmation_return = FrontendScreen::vehicle_selector;
        state.screen = FrontendScreen::exit_confirmation;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::championship_menu() {
    if (action == FrontendAction::start_championship) {
        if (state.local_turn + 1U < state.local_player_count) {
            next_local_turn(state);
            return changed();
        }
        if (state.local_mode_session && !state.network_session &&
            state.split_screen_mode != SplitScreenMode::championship) {
            state.screen = FrontendScreen::course_selector;
            return changed();
        }
        if (!state.network_session && !state.local_mode_session) {
            state.screen = FrontendScreen::championship_race;
            return changed(FrontendEffect::launch_championship);
        }
        state.notice_return = FrontendScreen::championship_menu;
        state.screen = FrontendScreen::unsupported_mode_notice;
        return changed(FrontendEffect::launch_unsupported_championship);
    }
    if (action == FrontendAction::open_championship_garage) {
        // The garage reopens on Weapons in Buy mode with an empty line.
        state.garage_category = GarageCategory::weapons;
        state.garage_transaction_mode = GarageTransactionMode::buy;
        state.garage_line = {};
        state.funds_dialog_open = false;
        state.screen = FrontendScreen::championship_garage;
        return changed(FrontendEffect::open_garage);
    }
    if (action == FrontendAction::open_championship_car_selector) {
        state.selected_vehicle = state.loadout.model;
        state.funds_dialog_open = false;
        state.screen = FrontendScreen::championship_car_selector;
        return changed();
    }
    if (action == FrontendAction::open_championship_options) {
        state.pending_car_graphics_quality = state.car_graphics_quality;
        state.pending_realistic_car_shadow = state.realistic_car_shadow;
        state.pending_sound_volume = state.sound_volume;
        state.preview_sound_volume = state.sound_volume;
        state.screen = FrontendScreen::championship_options_menu;
        return changed();
    }
    if (action == FrontendAction::open_driver_configuration) {
        state.configuration_return = from;
        state.driver_bindings = state.driver_binding_sets.at(frontend_active_driver_slot(state));
        state.screen = FrontendScreen::driver_configuration;
        return changed();
    }
    if (action == FrontendAction::quit_championship) {
        state.confirmation_return = from;
        state.screen = FrontendScreen::exit_confirmation;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::championship_garage() {
    if (state.funds_dialog_open) {
        if (action != FrontendAction::dismiss_funds_dialog)
            return result(FrontendTransitionStatus::ignored);
        state.funds_dialog_open = false;
        state.garage_line = {};
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::close_garage) {
        state.screen = frontend_game_menu(state);
        return changed();
    }
    if (action == FrontendAction::garage_weapons || action == FrontendAction::garage_defense ||
        action == FrontendAction::garage_special || action == FrontendAction::garage_begin_buy ||
        action == FrontendAction::garage_begin_sell) {
        if (action == FrontendAction::garage_weapons)
            state.garage_category = GarageCategory::weapons;
        else if (action == FrontendAction::garage_defense)
            state.garage_category = GarageCategory::defense;
        else if (action == FrontendAction::garage_special)
            state.garage_category = GarageCategory::special;
        else
            state.garage_transaction_mode = action == FrontendAction::garage_begin_sell
                                                ? GarageTransactionMode::sell
                                                : GarageTransactionMode::buy;
        state.garage_line = {};
        return result(FrontendTransitionStatus::selection_updated);
    }
    return apply_garage_part(state, action);
}

FrontendTransitionResult Navigation::championship_car_selector() {
    if (state.funds_dialog_open) {
        if (action != FrontendAction::dismiss_funds_dialog)
            return result(FrontendTransitionStatus::ignored);
        state.funds_dialog_open = false;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::vehicle_previous || action == FrontendAction::vehicle_next) {
        step_vehicle(state, action);
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::buy_selected_vehicle) {
        // Buy is dimmed for the owned car.
        if (state.selected_vehicle == state.loadout.model)
            return result(FrontendTransitionStatus::ignored);
        const auto total = state.championship_credits + garage_trade_in_value(state.loadout);
        const auto price = frontend_vehicle_prices.at(state.selected_vehicle);
        if (total < price) {
            state.funds_dialog_open = true;
            return changed();
        }
        state.buy_car_stays_dimmed = false;
        take_car(state, total - price);
        return changed();
    }
    if (action == FrontendAction::close_championship_car_selector) {
        state.buy_car_stays_dimmed = state.selected_vehicle == state.loadout.model;
        state.selected_vehicle = state.loadout.model;
        state.screen = frontend_game_menu(state);
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

} // namespace mcr::app::frontend

namespace mcr::app {

bool hover_frontend_garage(FrontendNavigationState &state,
                           std::optional<FrontendAction> action) noexcept {
    if (state.screen != FrontendScreen::championship_garage || state.funds_dialog_open)
        return false;
    const auto offset = [&action](FrontendAction first) {
        return static_cast<std::size_t>(static_cast<int>(*action) - static_cast<int>(first));
    };
    GarageLine line{};
    if (action && *action >= FrontendAction::garage_list_cell_1 &&
        *action <= FrontendAction::garage_list_cell_9) {
        // The same text in Buy and Sell mode: a purchase on a copy without
        // money describes the cell.
        auto copy = state.loadout;
        std::int32_t money = 0;
        const auto outcome = garage_buy_item(copy, money, state.garage_category,
                                             offset(FrontendAction::garage_list_cell_1));
        if (outcome.line) line = *outcome.line;
    } else if (action && *action >= FrontendAction::garage_slot_front_1 &&
               *action <= FrontendAction::garage_slot_tire) {
        line = garage_hover_slot(
            state.loadout, static_cast<GarageSlot>(offset(FrontendAction::garage_slot_front_1)),
            state.garage_transaction_mode == GarageTransactionMode::sell);
    } else if (action && (*action == FrontendAction::garage_swap_1 ||
                          *action == FrontendAction::garage_swap_2)) {
        line.message = GarageMessage::swap;
    }
    const bool changed = garage_line_text(line) != garage_line_text(state.garage_line);
    state.garage_line = line;
    return changed;
}

} // namespace mcr::app
