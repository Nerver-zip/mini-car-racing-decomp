#include "mcr/app/gamepad_navigation.hpp"

#include "mcr/app/frontend_navigation.hpp"

#include <algorithm>

namespace mcr::app {

std::optional<FrontendAction> gamepad_back_button(const FrontendNavigationState &state) noexcept {
    using S = FrontendScreen;
    using A = FrontendAction;
    if (state.funds_dialog_open)
        return A::dismiss_funds_dialog;
    if (state.multiplayer_error != MultiplayerError::none)
        return A::dismiss_multiplayer_error;
    switch (state.screen) {
    case S::drivers:
    case S::about:
        return A::close_panel;
    case S::championship_garage:
        return A::close_garage;
    case S::exit_confirmation:
    case S::savegame_lost_confirmation:
    case S::binding_cancel_confirmation:
        return A::confirm_prompt_no;
    case S::driver_delete_confirmation:
        return A::confirm_driver_delete_no;
    default:
        return std::nullopt; // use the normal Escape handler
    }
}

std::optional<FrontendAction> gamepad_garage_row(const FrontendNavigationState &state,
                                                 FrontendAction current,
                                                 GamepadAction direction) noexcept {
    using A = FrontendAction;
    const bool up = direction == GamepadAction::menu_up;
    if (state.screen != FrontendScreen::championship_garage || state.funds_dialog_open ||
        (!up && direction != GamepadAction::menu_down))
        return std::nullopt;
    const auto category = state.garage_category == GarageCategory::weapons   ? A::garage_weapons
                          : state.garage_category == GarageCategory::defense ? A::garage_defense
                                                                             : A::garage_special;
    const auto trade = state.garage_transaction_mode == GarageTransactionMode::sell
                           ? A::garage_begin_sell
                           : A::garage_begin_buy;
    // Left and right retain the complete template order. Move vertically
    // between the car's slots, trade buttons, category tabs, shelf and OK.
    if (current == A::close_garage)
        return up ? A::garage_list_cell_1 : current;
    if (current >= A::garage_list_cell_1 && current <= A::garage_list_cell_9)
        return up ? category : A::close_garage;
    if (current >= A::garage_weapons && current <= A::garage_special)
        return up ? trade : A::garage_list_cell_1;
    if (current == A::garage_begin_buy || current == A::garage_begin_sell)
        return up ? A::garage_slot_front_1 : category;
    if (current >= A::garage_slot_front_1 && current <= A::garage_swap_2)
        return up ? current : trade;
    return std::nullopt;
}

std::optional<GamepadNavigation::Press>
GamepadNavigation::sample(const std::array<GamepadSettings, 4> &players,
                          const std::array<const GamepadDeviceSnapshot *, 4> &assigned,
                          Time now) noexcept {
    using namespace std::chrono_literals;
    using A = GamepadAction;
    std::optional<Press> result;
    for (std::size_t i = 0; i < seats_.size(); ++i) {
        auto &seat = seats_[i];
        const auto *device = assigned[i];
        if (!device || !device->connected) {
            seat = {};
            continue;
        }
        const bool changed = seat.instance != device->instance_id;
        if (changed)
            seat = {};
        const auto current =
            interpret_gamepad(*device, players[i], false, false, seat.held).active_actions;
        const auto pressed = current & ~seat.held;
        seat.instance = device->instance_id;
        seat.held = current;
        if (changed)
            continue; // prime on entry or reconnection, suppress held controls

        if (seat.direction && !(current & gamepad_action_bit(*seat.direction)))
            seat.direction.reset();
        // A fresh press wins over a held direction. Consume all edges even
        // when another player already moved the focus on this poll.
        for (const auto action : {A::cancel, A::confirm, A::pause, A::menu_up, A::menu_down,
                                  A::menu_left, A::menu_right}) {
            if (!(pressed & gamepad_action_bit(action)))
                continue;
            if (action >= A::menu_up) {
                seat.direction = action;
                seat.repeat_at = now + 350ms;
            }
            if (!result || result->repeat)
                result = Press{action, false};
            break;
        }
        if (seat.direction && now >= seat.repeat_at) {
            if (!result)
                result = Press{*seat.direction, true};
            seat.repeat_at = now + 85ms;
        }
    }
    return result;
}

GamepadNavigation::Time GamepadNavigation::next_repeat() const noexcept {
    auto next = Time::max();
    for (const auto &seat : seats_)
        if (seat.direction)
            next = std::min(next, seat.repeat_at);
    return next;
}

} // namespace mcr::app
