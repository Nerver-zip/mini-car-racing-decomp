#include "mcr/app/frontend_controls.hpp"

#include "mcr/app/frontend_navigation.hpp"

#include <exception>
#include <iostream>
#include <stdexcept>

namespace {
using namespace mcr::app;

void check(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}

void focus_and_activation() {
    FrontendNavigationState state;
    const auto main = frontend_controls(state);
    check(main.size() == 6 && frontend_default_focus(state, main) == 5, "main menu opens on Quit");
    check(main[0].bounds.contains(156, 124) && !main[0].bounds.contains(157, 124) &&
              !main[0].bounds.contains(156, 125) && frontend_activates_on_release(main[0]),
          "menu hit bounds and push activation");
    state.screen = FrontendScreen::single_player_setup;
    const auto setup = frontend_controls(state);
    check(setup.size() == 6 && frontend_emblem_control(setup[0]) && !setup[2].enabled &&
              step_frontend_control_focus(setup, 1, 1) == 3,
          "skip unavailable saved game in focus order");
    state.screen = FrontendScreen::championship_options;
    const auto difficulty = frontend_controls(state);
    check(difficulty.at(2).activation() == FrontendAction::select_championship_hard,
          "radio button uses its selection action");
    state.screen = FrontendScreen::drivers;
    const auto drivers = frontend_controls(state);
    check(frontend_list_row(state, drivers.at(1)) && !drivers[1].tab_stop &&
              !frontend_activates_on_release(drivers[1]) &&
              step_frontend_control_focus(drivers, 0, 1) == 8,
          "eight driver hit areas share a tab stop");
    const auto widgets = frontend_widgets(state, drivers, 0);
    check(widgets.size() == drivers.size() && widgets[0].label == "Player" && widgets[0].focused &&
              !widgets[1].focused,
          "composition uses the same hit areas and labels");
}

void options() {
    FrontendNavigationState state;
    using Screen = FrontendScreen;
    using Action = FrontendAction;
    for (const auto screen : {Screen::options, Screen::championship_options_menu}) {
        const bool in_game = screen == Screen::championship_options_menu;
        state.screen = screen;
        const auto unknown = apply_frontend_action(state, Action::unresolved_control);
        check(unknown.status == (in_game ? FrontendTransitionStatus::selection_updated
                                         : FrontendTransitionStatus::not_modelled),
              "options menus retain different fallback statuses");
        (void)apply_frontend_action(state, Action::options_toggle_shadow);
        const auto done = apply_frontend_action(state, in_game ? Action::championship_options_done
                                                               : Action::options_done);
        check(done.from == screen &&
                  done.to == (in_game ? Screen::championship_menu : Screen::main_menu) &&
                  state.realistic_car_shadow == !in_game,
              "graphics settings return to the owning menu");
    }
}
} // namespace

int main() try {
    focus_and_activation();
    options();
    return 0;
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}
