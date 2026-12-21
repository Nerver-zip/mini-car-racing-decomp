#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/gamepad_navigation.hpp"

#include <array>
#include <cassert>
#include <chrono>
#include <utility>

int main() {
    using namespace mcr::app;
    using namespace std::chrono_literals;
    using A = GamepadAction;
    const auto button = [](GamepadButton value) { return 1U << static_cast<unsigned>(value); };
    const auto confirm = button(GamepadButton::south);
    const auto up = button(GamepadButton::dpad_up);
    std::array<GamepadSettings, 4> players;
    std::swap(players[1].bindings[static_cast<unsigned>(A::confirm)],
              players[1].bindings[static_cast<unsigned>(A::cancel)]);
    GamepadDeviceSnapshot one;
    one.instance_id = 3;
    one.available_buttons = (1U << gamepad_button_count) - 1U;
    one.available_axes = (1U << gamepad_axis_count) - 1U;
    auto two = one;
    two.instance_id = 4;
    std::array<const GamepadDeviceSnapshot *, 4> assigned{&one, &two};
    GamepadNavigation navigation;
    const auto sample = [&](int ms) {
        return navigation.sample(players, assigned,
                                 GamepadNavigation::Time{} + std::chrono::milliseconds(ms));
    };

    // P1 is still holding the accelerator and Start when the pause box
    // opens. P2 can use the box with their own bindings right away.
    one.axes[5] = 1.0F;
    one.buttons = button(GamepadButton::start);
    assert(!sample(0));
    two.buttons = confirm;
    assert(sample(5)->action == A::cancel);
    assert(!sample(10));
    one.buttons = up;
    const auto move = sample(15);
    assert(move && move->action == A::menu_up && !move->repeat);
    assert(navigation.next_repeat() == GamepadNavigation::Time{} + 365ms);
    assert(!sample(364));
    assert(sample(365)->repeat);
    assert(!sample(449));

    // A fresh confirmation takes priority over a simultaneous held repeat.
    two.buttons = button(GamepadButton::east);
    assert(sample(450)->action == A::confirm);
    navigation.reset();
    assert(!sample(451) && !sample(1020));
    assert(navigation.next_repeat() == GamepadNavigation::Time::max());
    one.buttons = two.buttons = 0;
    assert(!sample(1030));
    one.buttons = two.buttons = confirm;
    assert(sample(1040)->action == A::confirm);
    assert(!sample(1050));

    // Reusing a persistent ID with a different live instance is a new
    // connection. Neither reconnection nor a lost focus can submit a click.
    one.buttons = 0;
    assert(!sample(1060));
    one.instance_id = 7;
    one.buttons = confirm;
    assert(!sample(1070));
    assigned[0] = nullptr;
    assert(!sample(1080));
    assigned[0] = &one;
    assert(!sample(1090));
    one.buttons = 0;
    assert(!sample(1100));
    one.buttons = confirm;
    assert(sample(1110)->action == A::confirm);

    // One left/right press is one step, even on a 100-pixel track with
    // only seven intervals. Respect the maximum of eight cars in Versus.
    FrontendNavigationState state;
    using F = FrontendAction;
    state.screen = FrontendScreen::championship_garage;
    state.garage_category = GarageCategory::defense;
    state.garage_transaction_mode = GarageTransactionMode::sell;
    assert(!frontend_escape_action(state));
    assert(gamepad_back_button(state) == F::close_garage);
    assert(gamepad_garage_row(state, F::close_garage, A::menu_up) == F::garage_list_cell_1);
    assert(gamepad_garage_row(state, F::garage_list_cell_6, A::menu_up) == F::garage_defense);
    assert(gamepad_garage_row(state, F::garage_defense, A::menu_up) == F::garage_begin_sell);
    assert(gamepad_garage_row(state, F::garage_slot_back, A::menu_down) == F::garage_begin_sell);
    assert(!gamepad_garage_row(state, F::garage_defense, A::menu_right));
    state.funds_dialog_open = true;
    assert(gamepad_back_button(state) == F::dismiss_funds_dialog);
    assert(!gamepad_garage_row(state, F::close_garage, A::menu_up));
    state.funds_dialog_open = false;
    state.screen = FrontendScreen::exit_confirmation;
    assert(gamepad_back_button(state) == F::confirm_prompt_no);
    assert(!frontend_escape_action(state));
    state.screen = FrontendScreen::versus_options;
    state.local_player_count = 3;
    state.versus_computer = 0;
    state.versus_laps = 1;
    for (int i = 1; i <= 8; ++i) {
        step_frontend_option_slider(state, FrontendSlider::versus_laps, 1);
        step_frontend_option_slider(state, FrontendSlider::versus_computer, 1);
        assert(state.versus_laps == (i == 8 ? 8 : i + 1));
        assert(state.versus_computer == (i > 5 ? 5 : i));
    }
    state.screen = FrontendScreen::fun_options;
    step_frontend_option_slider(state, FrontendSlider::versus_laps, -1);
    assert(state.versus_laps == 8);
    state.fun_limit = 1;
    state.fun_money_step = 0;
    for (int i = 0; i <= 100; ++i) {
        assert(state.fun_limit == (i == 100 ? 100 : i + 1));
        assert(state.fun_money_step == i);
        step_frontend_option_slider(state, FrontendSlider::fun_limit, 1);
        step_frontend_option_slider(state, FrontendSlider::fun_money, 1);
    }
    for (int i = 100; i >= 0; --i) {
        assert(state.fun_money_step == i);
        step_frontend_option_slider(state, FrontendSlider::fun_money, -1);
    }
    assert(state.fun_money_step == 0);
}
