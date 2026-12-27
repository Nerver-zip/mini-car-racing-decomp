#include "menu.hpp"
#include "ending.hpp"
#include "race.hpp"

#include "mcr/app/frontend_compose.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/mode_menu.hpp"
#include "mcr/render/frontend_canvas.hpp"
#include "mcr/platform/sdl_gamepads.hpp"

#include <algorithm>
#include <utility>

namespace mcr::app::frontend {

namespace {

// SDL treats the right and bottom edges as inside on these floating-point
// tests. Ordinary menu hit testing below keeps its half-open bounds.
bool pointer_in_control(SDL_FPoint point, render::FrontendRect rect) noexcept {
    const SDL_FRect bounds{static_cast<float>(rect.x), static_cast<float>(rect.y),
                           static_cast<float>(rect.width), static_cast<float>(rect.height)};
    return SDL_PointInRectFloat(&point, &bounds);
}

[[nodiscard]] FrontendKey frontend_key(SDL_Keycode key) noexcept {
    switch (key) {
    case SDLK_UP: return FrontendKey::up;
    case SDLK_DOWN: return FrontendKey::down;
    case SDLK_LEFT: return FrontendKey::left;
    case SDLK_RIGHT: return FrontendKey::right;
    case SDLK_TAB: return FrontendKey::tab;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return FrontendKey::enter;
    case SDLK_ESCAPE: return FrontendKey::escape;
    default: return FrontendKey::other;
    }
}

} // namespace

bool Menu::controller_move(GamepadAction action, bool repeat) {
    if (state.binding_capture_index < state.driver_bindings.size()) return false;
    const auto controls = frontend_controls(state);
    const bool driver_list = state.screen == FrontendScreen::drivers ||
                             state.screen == FrontendScreen::driver_picker ||
                             state.screen == FrontendScreen::stats_drivers;
    const bool on_list = driver_list && focused >= 0 &&
        static_cast<std::size_t>(focused) < controls.size() &&
        frontend_list_row(state, controls[static_cast<std::size_t>(focused)]);
    if (on_list && (action == GamepadAction::menu_up || action == GamepadAction::menu_down)) {
        // The original list has a single tab stop. Use its existing row
        // actions to move the visible highlight, keeping the list in focus.
        const int row = state.screen == FrontendScreen::drivers         ? state.drivers_row
                        : state.screen == FrontendScreen::stats_drivers ? state.stats.driver
                                                                        : state.selected_driver_slot;
        const int next = row + (action == GamepadAction::menu_up ? -1 : 1);
        if (next >= 0 && next < static_cast<int>(state.driver_names.size())) {
            activate_control(controls.at(static_cast<std::size_t>(next)), std::nullopt);
            focused = 0;
            return true;
        }
    }

    if (focused >= 0 && static_cast<std::size_t>(focused) < controls.size()) {
        const auto &control = controls[static_cast<std::size_t>(focused)];
        const bool toward_left = action == GamepadAction::menu_left;
        const bool toward_right = action == GamepadAction::menu_right;
        if ((toward_left || toward_right) && control.slider) {
            step_frontend_option_slider(state, *control.slider, toward_left ? -1 : 1);
            if (state.lan.live) (void)network.menu.options(state, network.session);
            return true;
        }
        if ((toward_left || toward_right) &&
            control.action == FrontendAction::options_volume_set) {
            const int delta = toward_left ? -16 : 16;
            const auto next = static_cast<std::uint8_t>(std::clamp<int>(
                static_cast<int>(state.pending_sound_volume) + delta, 0, 255));
            (void)set_frontend_sound_volume(state, next);
            state.preview_sound_volume = next;
            return true;
        }
    }

    const auto row = focused >= 0 && static_cast<std::size_t>(focused) < controls.size()
        ? gamepad_garage_row(state, controls[static_cast<std::size_t>(focused)].action, action)
        : std::nullopt;
    SDL_KeyboardEvent event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.repeat = repeat;
    switch (action) {
    case GamepadAction::menu_up: event.key = SDLK_UP; event.scancode = SDL_SCANCODE_UP; break;
    case GamepadAction::menu_down: event.key = SDLK_DOWN; event.scancode = SDL_SCANCODE_DOWN; break;
    case GamepadAction::menu_left: event.key = SDLK_LEFT; event.scancode = SDL_SCANCODE_LEFT; break;
    case GamepadAction::menu_right: event.key = SDLK_RIGHT; event.scancode = SDL_SCANCODE_RIGHT; break;
    default: return false;
    }
    if (row) {
        const auto target = std::ranges::find(controls, *row, &FrontendControl::action);
        if (target != controls.end()) {
            focused = static_cast<int>(target - controls.begin());
            play_sound(media.focus_sound);
        }
    } else {
        key_down(event);
    }
    // Hit areas such as garage shelves have no focused button art. Use the
    // existing in-game pointer and price line to show which item will act.
    mouse.reset();
    controller_pointer = false;
    if (focused >= 0 && static_cast<std::size_t>(focused) < controls.size()) {
        const auto &target = controls[static_cast<std::size_t>(focused)];
        if (target.kind == FrontendWidgetKind::hidden || target.slider ||
            target.action == FrontendAction::options_volume_set) {
            const auto &r = target.bounds;
            mouse = std::pair{r.x + r.width / 2, r.y + r.height / 2};
            controller_pointer = true;
        }
        if (state.screen == FrontendScreen::championship_garage && !state.funds_dialog_open) {
            garage_hover = focused;
            (void)hover_frontend_garage(state, target.action);
        }
    }
    return true;
}

bool Menu::controller_activate(bool cancel) {
    if (cancel && state.binding_capture_index < state.driver_bindings.size()) {
        state.binding_capture_index = 0xffU;
        cancel_presses();
        return true;
    }
    if (state.binding_capture_index < state.driver_bindings.size()) return false;
    if (cancel) {
        if (const auto action = gamepad_back_button(state)) {
            const auto controls = frontend_controls(state);
            const auto target = std::ranges::find(controls, *action, &FrontendControl::action);
            if (target != controls.end()) {
                activate_control(*target, std::nullopt);
                return true;
            }
        }
        SDL_KeyboardEvent event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key = SDLK_ESCAPE;
        event.scancode = SDL_SCANCODE_ESCAPE;
        key_down(event);
        return true;
    }

    const auto controls = frontend_controls(state);
    if (focused >= 0 && static_cast<std::size_t>(focused) < controls.size()) {
        const auto &control = controls[static_cast<std::size_t>(focused)];
        if (frontend_list_row(state, control)) {
            if (state.screen == FrontendScreen::stats) return true;
            focused = state.screen == FrontendScreen::course_selector ||
                              state.screen == FrontendScreen::driver_picker ||
                              state.screen == FrontendScreen::stats_drivers
                          ? frontend_default_focus(state, controls)
                          : step_frontend_control_focus(controls, focused, 1);
            return true;
        }
        // Enter sends a click at the slider minimum in the original. A
        // controller has already set the value with left/right.
        if (control.slider || control.action == FrontendAction::options_volume_set) {
            focused = step_frontend_control_focus(controls, focused, 1);
            mouse.reset();
            return true;
        }
    }
    SDL_KeyboardEvent down{};
    down.type = SDL_EVENT_KEY_DOWN;
    down.key = SDLK_RETURN;
    down.scancode = SDL_SCANCODE_RETURN;
    key_down(down);
    (void)release_enter();
    return true;
}

bool Menu::poll_gamepad_navigation() {
    if (!runtime.effective[Feature::gamepad] || !gamepads || !gamepad_focused) return false;
    const auto press = navigation.sample(runtime.players, gamepads->poll(runtime.players),
                                         std::chrono::steady_clock::now());
    if (!press) return false;
    switch (press->action) {
    case GamepadAction::confirm: return controller_activate(false);
    case GamepadAction::cancel: return controller_activate(true);
    case GamepadAction::pause: return false;
    default: return controller_move(press->action, press->repeat);
    }
}

void Menu::activate_control(const FrontendControl &control, std::optional<float> pointer_x) {
    if (!control.enabled) return;
    // A click in the name field only focuses it.
    if (control.kind == FrontendWidgetKind::edit && pointer_x &&
        control.action != FrontendAction::network_chat)
        return;
    if (control.slider) {
        if (pointer_x) {
            (void)set_frontend_option_slider(state, *control.slider,
                                             static_cast<int>(*pointer_x - control.bounds.x),
                                             control.bounds.width);
            if (state.lan.live)
                (void)network.menu.options(state, network.session);
        }
        return;
    }
    // The volume slider moves on drag and on release only.
    if (control.action == FrontendAction::options_volume_set) return;
    if (control.action == FrontendAction::capture_driver_binding && control.binding_index &&
        *control.binding_index < state.driver_bindings.size()) {
        state.binding_capture_index = static_cast<std::uint8_t>(*control.binding_index);
    }
    if (state.screen == FrontendScreen::championship_menu ||
        state.screen == FrontendScreen::tour_map || state.screen == FrontendScreen::tour_league)
        menu_focus = control.action;
    if (control.action == FrontendAction::garage_swap_1 ||
        control.action == FrontendAction::garage_swap_2)
        garage_animation.swap_front(control.action == FrontendAction::garage_swap_2 ? 1U : 0U);
    const bool in_garage = state.screen == FrontendScreen::championship_garage;
    const auto credits_before = state.championship_credits;
    const auto before = StatsKeeper::before(state);
    FrontendTransitionResult transition;
    if (state.lan.live ||
        (state.screen == FrontendScreen::multiplayer_entry &&
         control.action == FrontendAction::confirm_multiplayer_entry && state.network_tcp_ip)) {
        transition = network.activate(state, control.activation(), control.network_target);
        if (transition.to == FrontendScreen::main_menu)
            cancel_presses();
    } else if (control.selection_action) {
        transition = apply_frontend_action(state, *control.selection_action);
    } else {
        transition = apply_frontend_action(state, control.action);
        launch_race = transition.effect == FrontendEffect::launch_time_trial ||
                      transition.effect == FrontendEffect::launch_fun_sandbox ||
                      transition.effect == FrontendEffect::launch_versus ||
                      transition.effect == FrontendEffect::launch_championship ||
                      transition.effect == FrontendEffect::launch_tour;
        quit_process = transition.effect == FrontendEffect::quit_application;
    }
    if (transition.from != transition.to) navigation.reset();
    // Selector 6 constructs CPU rows on entering vehicle selection
    // (0x4191a7..2b2). They belong to the roster, across course picks.
    if (transition.from == FrontendScreen::versus_options &&
        transition.to == FrontendScreen::vehicle_selector && state.local_player_count == 1 &&
        !state.network_session) {
        races.begin_versus(state, frontend::versus_seed());
    }
    const bool new_campaign = transition.from == FrontendScreen::championship_options &&
                              transition.to == FrontendScreen::vehicle_selector;
    const bool loaded_campaign = transition.from == FrontendScreen::single_player_setup &&
                                 transition.to == FrontendScreen::championship_menu;
    if ((new_campaign || loaded_campaign) && !state.network_session)
        races.begin_championship(state, frontend::versus_seed());
    if (transition.effect == FrontendEffect::begin_tour)
        races.begin_tour(state, frontend::versus_seed());
    if (transition.effect == FrontendEffect::resume_tour)
        races.resume_tour(frontend::versus_seed());
    if (stats) stats->acted(state, races, before, control.activation());
    prepare_next_race();
    if (transition.to == FrontendScreen::main_menu &&
        (transition.from == FrontendScreen::overall_rating ||
         transition.from == FrontendScreen::not_qualified)) {
        auto &remaining = state.post_race.ending_playbacks;
        while (remaining > 0) {
            --remaining;
            const auto ending = play_native_championship_ending(
                screen, audio_backend, media.dat_path, state.sound_volume, &runtime, gamepads);
            if (ending == IntroEnd::quit) {
                quit_process = true;
                return;
            }
        }
    }
    // After a purchase the menu opens with its default focus.
    if (control.action == FrontendAction::buy_selected_vehicle &&
        (transition.to == FrontendScreen::championship_menu ||
         transition.to == FrontendScreen::tour_map || transition.to == FrontendScreen::tour_league))
        menu_focus.reset();
    // A sign on the road only chooses the world. Start is the next step.
    if (state.screen == FrontendScreen::tour_league && transition.from == state.screen &&
        control.kind == FrontendWidgetKind::sign && !pointer_x)
        focused = frontend_default_focus(state, frontend_controls(state));
    // Neither does a mode of Single Player.
    if (state.screen == FrontendScreen::single_player_setup && frontend_mode_menu(state) &&
        control.kind == FrontendWidgetKind::radio && !pointer_x)
        focused = frontend_default_focus(state, frontend_controls(state));
    // Keep focus on the same control when the list of controls
    // changes under it (garage). The four tires share an action.
    if (state.screen == FrontendScreen::championship_garage && !state.funds_dialog_open) {
        const auto updated = frontend_controls(state);
        for (std::size_t i = 0U; i < updated.size(); ++i) {
            if (updated[i].action == control.action && updated[i].bounds.x == control.bounds.x &&
                updated[i].bounds.y == control.bounds.y) {
                focused = static_cast<int>(i);
                break;
            }
        }
    }
    if (in_garage) {
        const auto id = frontend_garage_sound(credits_before, state.championship_credits);
        if (id == 194U) play_sound(media.volume_sound);
        if (id == 195U) play_sound(media.sale_sound);
    }
    if (transition.status == FrontendTransitionStatus::transitioned &&
        frontend_panel_slides_in(control.selection_action.value_or(control.action), transition.from,
                                 transition.to)) {
        play_sound(media.slide_sound);
        slide_pending = true;
    }
}

void Menu::edit_name(unsigned char character) {
    (void)edit_frontend_driver_name(state.edited_driver_name, character,
                                    [this](std::string_view name) {
                                        return render::FrontendCanvas::text_width(media.font, name);
                                    });
}

void Menu::cancel_presses() noexcept {
    enter_pressed = mouse_pressed = -1;
    mouse_over_pressed = volume_dragging = false;
    dragged_slider.reset();
}

bool Menu::handle_event(SDL_Event &event) {
    const bool enter_up = event.type == SDL_EVENT_KEY_UP &&
                          frontend_key(event.key.key) == FrontendKey::enter;
    const bool left_up = event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                         event.button.button == SDL_BUTTON_LEFT;
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST ||
        ((enter_up || left_up) && SDL_GetKeyboardFocus() != window)) {
        gamepad_focused = false;
        navigation.reset();
        cancel_presses();
        return true;
    }
    if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
        gamepad_focused = true;
        navigation.reset();
        return true;
    }
    if (event.type == SDL_EVENT_WINDOW_EXPOSED || event.type == SDL_EVENT_WINDOW_RESIZED)
        return true;
    if (state.lan.typing && event.type == SDL_EVENT_TEXT_INPUT) {
        for_each_frontend_ansi(event.text.text, [this](unsigned char c) {
            auto &line = state.lan.edit;
            if (line.size() >= lan::max_text)
                return;
            line.push_back(static_cast<char>(c));
            if (lan_text(line, lan::max_text + 3).size() > lan::max_text ||
                render::FrontendCanvas::text_width(media.font, line) > 370)
                line.pop_back();
        });
        return true;
    }
    if (event.type == SDL_EVENT_TEXT_INPUT &&
        (state.screen == FrontendScreen::driver_name_editor ||
         state.screen == FrontendScreen::first_run_name_editor) &&
        focused == 0) {
        // Control 0 of both name editors is the field.
        for_each_frontend_ansi(event.text.text,
                               [this](unsigned char character) { edit_name(character); });
        return true;
    }
    if (event.type == SDL_EVENT_KEY_DOWN) {
        key_down(event.key);
        return true;
    }
    if (enter_up) return release_enter();
    if (event.type == SDL_EVENT_MOUSE_MOTION) return mouse_motion(event);
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT)
        return mouse_down(event);
    if (event.type == SDL_EVENT_MOUSE_WHEEL && state.screen == FrontendScreen::stats &&
        event.wheel.y != 0.0F)
        return apply_frontend_action(state, event.wheel.y > 0.0F ? FrontendAction::stats_previous
                                                                 : FrontendAction::stats_next)
                   .status == FrontendTransitionStatus::selection_updated;
    if (left_up) return mouse_up(event);
    return false;
}

void Menu::key_down(const SDL_KeyboardEvent &event) {
    // Repeats count: the dialog does not test the repeat bit.
    const auto controls = frontend_controls(state);
    const FrontendKey key = frontend_key(event.key);
    if (state.lan.typing) {
        if (event.key == SDLK_BACKSPACE && !state.lan.edit.empty())
            state.lan.edit.pop_back();
        if (key == FrontendKey::enter && !event.repeat) {
            network.menu.submit_chat(state, network.session);
            network.trace(state, "chat");
        }
        if (key == FrontendKey::escape || key == FrontendKey::tab)
            state.lan.typing = false;
        if (key != FrontendKey::tab)
            return;
    }
    const bool combo = state.network_combo_open || state.open_player_combo < 4U;
    const bool capturing = state.binding_capture_index < state.driver_bindings.size();
    // Every key press sounds, whether or not focus moves; message
    // boxes, open combo lists and a binding capture are silent.
    if (!combo && !capturing && !frontend_keys_are_silent(state)) play_sound(media.focus_sound);
    const bool name_editor = state.screen == FrontendScreen::driver_name_editor ||
                             state.screen == FrontendScreen::first_run_name_editor;
    const bool on_control = focused >= 0 && static_cast<std::size_t>(focused) < controls.size() &&
                            controls[static_cast<std::size_t>(focused)].enabled;

    if (capturing) {
        // The original keeps capturing on function keys (observed
        // F1, F5, F10, F12; the others are inferred).
        const bool function_key =
            event.scancode >= SDL_SCANCODE_F1 && event.scancode <= SDL_SCANCODE_F12;
        if (!event.repeat && !function_key) {
            state.driver_bindings[state.binding_capture_index] =
                static_cast<std::uint16_t>(event.scancode);
            state.binding_capture_index = 0xffU;
        }
    } else if (combo) {
        const bool network = state.network_combo_open;
        const int player = state.open_player_combo;
        const int rows = network ? 2 : static_cast<int>(frontend_driver_count(state)) + 1;
        int highlight =
            std::min<int>(state.combo_highlight ? *state.combo_highlight
                          : network ? (state.network_tcp_ip ? 1 : 0)
                                    : state.player_combos[static_cast<std::size_t>(player)],
                          rows - 1);
        const auto result = frontend_combo_key(key, rows, highlight);
        if (result == FrontendComboResult::move) {
            state.combo_highlight = static_cast<std::uint8_t>(highlight);
        } else {
            state.combo_highlight.reset();
            const auto first =
                network ? FrontendAction::select_no_network : FrontendAction::select_player_row_1;
            const auto toggle =
                network ? static_cast<int>(FrontendAction::toggle_network_combo)
                        : static_cast<int>(FrontendAction::toggle_player_combo_1) + player;
            const int chosen = result == FrontendComboResult::accept
                                   ? static_cast<int>(first) +
                                         (network && highlight == 1
                                              ? static_cast<int>(FrontendAction::select_tcp_ip) -
                                                    static_cast<int>(first)
                                              : highlight)
                                   : toggle;
            (void)apply_frontend_action(state, static_cast<FrontendAction>(chosen));
            // The rows left the control list; stay on the combo.
            const auto updated = frontend_controls(state);
            for (std::size_t i = 0U; i < updated.size(); ++i) {
                if (updated[i].action == static_cast<FrontendAction>(toggle))
                    focused = static_cast<int>(i);
            }
        }
    } else if (name_editor && focused == 0 && event.key == SDLK_BACKSPACE) {
        edit_name(8U);
    } else if (name_editor && focused == 0 && key == FrontendKey::enter) {
        // Enter in the name field is Done at once, on the press.
        if (!event.repeat) activate_control(controls[0], std::nullopt);
    } else if (key == FrontendKey::escape) {
        // Escape clicks the screen's control 2, if it has one.
        if (const auto action = frontend_escape_action(state)) {
            const auto found =
                std::find_if(controls.begin(), controls.end(), [&](const FrontendControl &control) {
                    return control.action == *action;
                });
            if (found != controls.end()) {
                activate_control(*found, std::nullopt);
            } else {
                const auto transition = state.lan.live ? network.activate(state, *action, 0)
                                                       : apply_frontend_action(state, *action);
                quit_process = transition.effect == FrontendEffect::quit_application;
            }
        }
    } else if ((state.screen == FrontendScreen::tour_map ||
                state.screen == FrontendScreen::tour_league) &&
               key != FrontendKey::tab && frontend_focus_direction(key) != 0) {
        focused = step_frontend_road_focus(state, controls, focused, key);
        // The world under the focus is shown at once, like the next course in
        // the course selector.
        if (state.screen == FrontendScreen::tour_league && focused >= 0 &&
            controls[static_cast<std::size_t>(focused)].kind == FrontendWidgetKind::sign)
            (void)apply_frontend_action(state, controls[static_cast<std::size_t>(focused)].action);
    } else if (state.screen == FrontendScreen::stats && !state.stats.take_over &&
               key != FrontendKey::tab && frontend_focus_direction(key) != 0) {
        const auto step = step_frontend_stats(state, controls, focused, key);
        focused = step.focused;
        if (step.action) (void)apply_frontend_action(state, *step.action);
    } else if (state.screen == FrontendScreen::single_player_setup && frontend_mode_menu(state) &&
               key != FrontendKey::tab && frontend_focus_direction(key) != 0) {
        const auto step = step_frontend_modes(state, controls, focused, key);
        focused = step.focused;
        if (step.action) (void)apply_frontend_action(state, *step.action);
    } else if (state.screen == FrontendScreen::course_selector && on_control &&
               controls[static_cast<std::size_t>(focused)].kind == FrontendWidgetKind::list &&
               (key == FrontendKey::up || key == FrontendKey::down)) {
        // In the list of the Experimental League these keys move the choice.
        (void)apply_frontend_action(state, key == FrontendKey::up
                                               ? FrontendAction::course_previous_stage
                                               : FrontendAction::course_next_stage);
    } else if (const int direction = frontend_focus_direction(key); direction != 0) {
        focused = step_frontend_control_focus(controls, focused, direction);
    } else if (key == FrontendKey::enter && on_control) {
        enter_pressed = focused;
    }
}

bool Menu::release_enter() {
    bool redraw = false;
    const auto controls = frontend_controls(state);
    const int pressed = std::exchange(enter_pressed, -1);
    if (pressed >= 0) redraw = true;
    if (pressed >= 0 && pressed == focused && static_cast<std::size_t>(pressed) < controls.size()) {
        const auto &control = controls[static_cast<std::size_t>(pressed)];
        if (control.slider) {
            // The click lands at the left end: minimum value.
            activate_control(control, control.bounds.x);
        } else if (control.action == FrontendAction::options_volume_set) {
            (void)set_frontend_sound_volume(state,
                                            frontend_volume_slider_value(0, control.bounds.width));
        } else if (control.kind != FrontendWidgetKind::list) {
            // A list ignores the click that Enter sends.
            activate_control(control, std::nullopt);
        }
        // Opening a combo inserts its rows before the buttons.
        if (state.screen == FrontendScreen::multiplayer_entry) {
            const auto updated = frontend_controls(state);
            for (std::size_t i = 0U; i < updated.size(); ++i) {
                if (updated[i].tab_stop && updated[i].action == control.action &&
                    updated[i].bounds.y == control.bounds.y)
                    focused = static_cast<int>(i);
            }
        }
        redraw = true;
    }
    return redraw;
}

bool Menu::mouse_motion(SDL_Event &event) {
    bool redraw = false;
    (void)screen.locate(event);
    const auto controls = frontend_controls(state);
    if (dragged_slider) {
        activate_control(*dragged_slider, event.motion.x);
        redraw = true;
    }
    if (volume_dragging) {
        const auto slider =
            std::find_if(controls.begin(), controls.end(), [](const FrontendControl &control) {
                return control.action == FrontendAction::options_volume_set;
            });
        if (slider != controls.end()) {
            (void)set_frontend_sound_volume(
                state,
                frontend_volume_slider_value(static_cast<int>(event.motion.x - slider->bounds.x),
                                             slider->bounds.width));
            redraw = true;
        }
    }
    if (state.screen == FrontendScreen::championship_garage) {
        // The description line follows the pointer (observed);
        // moving inside one control keeps the line of a click.
        int under = -1;
        const SDL_FPoint point{event.motion.x, event.motion.y};
        for (std::size_t i = 0; i < controls.size(); ++i) {
            if (pointer_in_control(point, controls[i].bounds)) {
                under = static_cast<int>(i);
                break;
            }
        }
        if (under != garage_hover) {
            garage_hover = under;
            if (hover_frontend_garage(
                    state, under < 0 ? std::nullopt
                                     : std::optional<FrontendAction>{
                                           controls[static_cast<std::size_t>(under)].action}))
                redraw = true;
        }
    }
    if (mouse_pressed >= 0 && static_cast<std::size_t>(mouse_pressed) < controls.size()) {
        const SDL_FPoint point{event.motion.x, event.motion.y};
        const bool over =
            pointer_in_control(point, controls[static_cast<std::size_t>(mouse_pressed)].bounds);
        if (over != mouse_over_pressed) redraw = true;
        mouse_over_pressed = over;
    }
    // A held button keeps the focus where it was pressed.
    for (std::size_t i = 0; mouse_pressed < 0 && i < controls.size(); ++i) {
        const auto &control = controls[i];
        if (!control.enabled || event.motion.x < control.bounds.x ||
            event.motion.y < control.bounds.y ||
            event.motion.x >= control.bounds.x + control.bounds.width ||
            event.motion.y >= control.bounds.y + control.bounds.height) {
            continue;
        }
        if (frontend_emblem_control(control)) {
            if (focused != static_cast<int>(i)) {
                // The emblem takes the focus, with its sound.
                if (!frontend_screen_is_silent(state.screen)) play_sound(media.focus_sound);
                focused = static_cast<int>(i);
                redraw = true;
            }
        } else if (focused != static_cast<int>(i)) {
            // A list counts as one control: moving between its
            // rows is silent, and rows do not take the focus.
            const bool row = frontend_list_row(state, control);
            const bool from_row =
                hovered >= 0 && static_cast<std::size_t>(hovered) < controls.size() &&
                frontend_list_row(state, controls[static_cast<std::size_t>(hovered)]);
            if (!frontend_screen_is_silent(state.screen) &&
                frontend_pointer_focus_sounds(false, row, from_row))
                play_sound(media.focus_sound);
            // Over a row the list itself takes the focus
            // (observed on the Drivers screen).
            int target = static_cast<int>(i);
            if (row) {
                const auto list = std::find_if(
                    controls.begin(), controls.end(), [](const FrontendControl &candidate) {
                        return candidate.kind == FrontendWidgetKind::list;
                    });
                target =
                    list == controls.end() ? focused : static_cast<int>(list - controls.begin());
            }
            if (focused != target) {
                focused = target;
                redraw = true;
            }
        }
        hovered = static_cast<int>(i);
        break;
    }
    return redraw;
}

bool Menu::mouse_down(SDL_Event &event) {
    bool redraw = false;
    if (!screen.locate(event)) return false; // a click in the bars
    const auto controls = frontend_controls(state);
    for (std::size_t i = 0; i < controls.size(); ++i) {
        const auto &control = controls[i];
        if (!control.enabled || event.button.x < control.bounds.x ||
            event.button.y < control.bounds.y ||
            event.button.x >= control.bounds.x + control.bounds.width ||
            event.button.y >= control.bounds.y + control.bounds.height) {
            continue;
        }
        focused = static_cast<int>(i);
        if (frontend_list_row(state, control)) {
            // The list is one control; its first row stands for it.
            const auto list = std::find_if(controls.begin(), controls.end(),
                                           [](const FrontendControl &candidate) {
                                               return candidate.kind == FrontendWidgetKind::list;
                                           });
            focused = static_cast<int>(list - controls.begin());
        }
        if (control.action == FrontendAction::options_volume_set) {
            volume_dragging = true;
        }
        if (control.slider) dragged_slider = control;
        if (frontend_activates_on_release(control)) {
            mouse_pressed = static_cast<int>(i);
            mouse_over_pressed = true;
        } else {
            activate_control(control, event.button.x);
        }
        redraw = true;
        break;
    }
    // A click on an empty part of the garage keeps the line blank,
    // like the pointer entering it.
    if (state.screen == FrontendScreen::championship_garage && !state.funds_dialog_open &&
        std::none_of(controls.begin(), controls.end(), [&event](const FrontendControl &control) {
            const SDL_FPoint point{event.button.x, event.button.y};
            return pointer_in_control(point, control.bounds);
        })) {
        state.garage_line = {};
        redraw = true;
    }
    return redraw;
}

bool Menu::mouse_up(SDL_Event &event) {
    bool redraw = false;
    if (volume_dragging) {
        (void)screen.locate(event);
        std::optional<std::uint8_t> released;
        for (const auto &control : frontend_controls(state)) {
            const SDL_FPoint point{event.button.x, event.button.y};
            if (control.action == FrontendAction::options_volume_set &&
                pointer_in_control(point, control.bounds))
                released = frontend_volume_slider_value(
                    static_cast<int>(point.x - control.bounds.x), control.bounds.width);
        }
        // The new level sounds before the slider takes the
        // release point.
        state.preview_sound_volume = state.pending_sound_volume;
        play_sound(media.volume_sound);
        release_frontend_volume_slider(state, released);
        redraw = true;
    }
    volume_dragging = false;
    dragged_slider.reset();
    if (const int released = std::exchange(mouse_pressed, -1); released >= 0) {
        (void)screen.locate(event);
        const auto controls = frontend_controls(state);
        const SDL_FPoint point{event.button.x, event.button.y};
        redraw = true;
        if (static_cast<std::size_t>(released) < controls.size() &&
            pointer_in_control(point, controls[static_cast<std::size_t>(released)].bounds)) {
            const auto &control = controls[static_cast<std::size_t>(released)];
            activate_control(control, event.button.x);
        }
    }
    return redraw;
}

} // namespace mcr::app::frontend
