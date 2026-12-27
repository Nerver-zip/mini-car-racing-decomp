#include "loop.hpp"

#include "mcr/app/gamepad_drive_input.hpp"
#include "mcr/app/lan_drive.hpp"
#include "mcr/app/lap_clock.hpp"
#include "mcr/app/native_original_drive_loop.hpp"
#include "mcr/app/race_stats.hpp"
#include "mcr/app/shortcut_warning.hpp"
#include "mcr/platform/gamepad_diag.hpp"
#include "mcr/platform/sdl_gamepads.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <SDL3/SDL.h>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <optional>
#include <utility>

namespace mcr::app::drive {

namespace {

[[nodiscard]] bool set_key(std::array<bool, key_count> &keys, SDL_Keycode code,
                           bool value) noexcept {
    std::optional<Key> key;
    switch (code) {
    case SDLK_W: key = w; break;
    case SDLK_UP: key = up; break;
    case SDLK_S: key = s; break;
    case SDLK_DOWN: key = down; break;
    case SDLK_A: key = a; break;
    case SDLK_LEFT: key = left; break;
    case SDLK_D: key = d; break;
    case SDLK_RIGHT: key = right; break;
    default: return false;
    }
    const auto index = static_cast<std::size_t>(*key);
    const bool changed = keys[index] != value;
    keys[index] = value;
    return changed;
}

// With configured scancodes (up, down, left, right) only those keys drive.
[[nodiscard]] bool set_bound_key(std::array<bool, key_count> &keys,
                                 const std::array<std::uint16_t, 4U> &bound, SDL_Scancode code,
                                 bool value) noexcept {
    constexpr std::array<Key, 4U> slots{up, down, left, right};
    for (std::size_t i = 0U; i < bound.size(); ++i) {
        if (bound[i] != static_cast<std::uint16_t>(code)) continue;
        const auto index = static_cast<std::size_t>(slots[i]);
        const bool changed = keys[index] != value;
        keys[index] = value;
        return changed;
    }
    return false;
}

} // namespace

simulation::OriginalVehicleInput DriveLoop::read_controls() const noexcept {
    const auto digital = map_drive_keys_to_original_input(
        race.controls.keys[a] || race.controls.keys[left],
        race.controls.keys[d] || race.controls.keys[right],
        race.controls.keys[w] || race.controls.keys[up],
        race.controls.keys[s] || race.controls.keys[down]);
    return resolve_player_vehicle_input(player_input_for_row(0U, digital));
}

std::size_t DriveLoop::gamepad_seat_for_row(std::size_t row) const noexcept {
    return championship_local_input_seat(race.options.championship_inputs, row)
        .value_or(race.options.runtime.players.size());
}

const GamepadDeviceSnapshot *DriveLoop::gamepad_device_for_row(std::size_t row) const noexcept {
    if (!race.options.runtime.effective[Feature::gamepad] || !race.options.gamepads) return nullptr;
    const auto seat = gamepad_seat_for_row(row);
    if (seat >= race.options.runtime.players.size()) return nullptr;
    return race.options.gamepads->assigned_to(seat);
}

GamepadCommands DriveLoop::gamepad_commands_for_row(std::size_t row) const noexcept {
    const auto seat = gamepad_seat_for_row(row);
    return seat < race.gamepad_commands.size() ? race.gamepad_commands[seat] : GamepadCommands{};
}

PlayerVehicleInput DriveLoop::player_input_for_row(
    std::size_t row, simulation::OriginalVehicleInput digital) const noexcept {
    PlayerVehicleInput result;
    result.digital = digital;
    const auto seat = gamepad_seat_for_row(row);
    if (seat >= race.gamepad_commands.size() || !gamepad_device_for_row(row)) return result;
    const auto &commands = race.gamepad_commands[seat];
    const auto &runtime = race.options.runtime;
    // LAN protocol 3 transmits the resolved analog value, so a networked
    // race honors the same switches as offline play.
    return combine_gamepad_player_input(digital, commands, runtime.effective[Feature::steering],
                                        runtime.effective[Feature::pedals]);
}

void DriveLoop::reset_gamepads() noexcept {
    gamepad_inputs.fill({});
    race.gamepad_commands.fill({});
    stop_haptics();
}

void DriveLoop::poll_gamepads() {
    const auto &runtime = race.options.runtime;
    if (!race.options.gamepads || !runtime.effective[Feature::gamepad])
        return;

    const auto assignments = race.options.gamepads->poll(runtime.players);
    std::array<bool, 4U> active_seats{};
    // Championship owner arrays can compact after elimination. Resolve by
    // original local seat so the remaining drivers retain their controllers.
    for (std::size_t row = 0; row < 8U; ++row) {
        const auto seat = gamepad_seat_for_row(row);
        if (seat < active_seats.size()) active_seats[seat] = true;
    }
    const bool sdl_focus = (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0U;
    gamepad_focused = sdl_focus;
    bool pause_requested = false;
    for (std::size_t seat = 0; seat < gamepad_inputs.size(); ++seat) {
        const auto *device = gamepad_focused && active_seats[seat] ? assignments[seat] : nullptr;
        race.gamepad_commands[seat] = gamepad_inputs[seat].poll(
            device, runtime.players[seat], runtime.effective[Feature::steering],
            runtime.effective[Feature::pedals]);
        pause_requested |= gamepad_inputs[seat].pause_pressed();
        if (seat == 0U) review_has_gamepad_input = device != nullptr;
        if (platform::gamepad_diag_enabled() && active_seats[seat]) {
            std::size_t matched_row = 0U;
            for (std::size_t row = 0U; row < 8U; ++row) {
                if (gamepad_seat_for_row(row) == seat) {
                    matched_row = row;
                    break;
                }
            }
            const auto *grid = fleet();
            const auto &car =
                (grid && matched_row < grid->size()) ? grid->car(matched_row) : race.state;
            platform::gamepad_diag_drive(
                car.tick, matched_row, seat, device ? device->instance_id : -1, gamepad_focused,
                sdl_focus, gamepad_inputs[seat].held_buttons(), gamepad_inputs[seat].held_axes(),
                race.gamepad_commands[seat], car.ctrl_steer_target, car.ctrl_throttle_target,
                car.ctrl_buttons_target);
        }
    }
    if (pause_requested) {
        if (race.options.network_race && race.options.network_race->network &&
            race.options.network_race->network->drive) {
            reset_gamepads();
            auto &link = *race.options.network_race->network->drive;
            const std::scoped_lock lock(link.access);
            (void)link.session.act({lan::Op::pause});
        } else {
            pause();
        }
    }
}

bool DriveLoop::drive_key(const SDL_KeyboardEvent &key, bool pressed) {
    return bound_keys ? set_bound_key(race.controls.keys, race.options.drive_scancodes,
                                      key.scancode, pressed)
                      : set_key(race.controls.keys, key.key, pressed);
}

void DriveLoop::poll_events() {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        case SDL_EVENT_QUIT: close_window(); return;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            platform::gamepad_diag_event("focus_lost", "drive_loop");
            gamepad_focused = false;
            race.controls = {};
            race_inputs = {};
            reset_gamepads();
            break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            platform::gamepad_diag_event("focus_gained", "drive_loop");
            gamepad_focused = true;
            break;
        case SDL_EVENT_KEY_DOWN: key_down(event.key); break;
        case SDL_EVENT_KEY_UP: key_up(event.key); break;
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_SHOWN:
        case SDL_EVENT_WINDOW_EXPOSED: race.scene_changed = true; break;
        default: break;
        }
    }
    poll_gamepads();
}

void DriveLoop::key_down(const SDL_KeyboardEvent &key) {
    if ((fun.session || versus) && !key.repeat && race.options.fun_extra_scancode != 0U &&
        race.options.fun_extra_scancode == static_cast<std::uint16_t>(key.scancode))
        race.controls.extra = true;
    if ((fun.has_rear() || versus) && !key.repeat && race.options.fun_rear_scancode != 0U &&
        race.options.fun_rear_scancode == static_cast<std::uint16_t>(key.scancode)) {
        race.controls.rear = true;
    }
    if ((fun.has_front() || versus) && !key.repeat) {
        for (std::size_t i = 0; i < race.controls.front.size(); ++i) {
            if (race.options.fun_front_scancodes[i] != 0U &&
                race.options.fun_front_scancodes[i] == static_cast<std::uint16_t>(key.scancode)) {
                race.controls.front[i] = true;
            }
        }
    }
    if (fun.has_local_fire()) {
        for (std::size_t i = 0; i < race.controls.local.size(); ++i) {
            if (race.options.local_fire_participant->fire_scancodes[i] != 0U &&
                race.options.local_fire_participant->fire_scancodes[i] ==
                    static_cast<std::uint16_t>(key.scancode))
                race.controls.local[i] = true;
        }
    }
    if (key.key == SDLK_ESCAPE) {
        pause();
    } else if (race.options.review && key.key == SDLK_F9 && !key.repeat) {
        race.options.review->on_bookmark("hotkey_f9", true);
    } else if (!race.options.playback_replay && !key.repeat) {
        if (drive_key(key, true) || race.options.frontend_session) return;
        if (key.key == SDLK_R) reset_active_session();
        else if (race.callbacks.on_key_down) change_context(key.key);
    }
}

void DriveLoop::key_up(const SDL_KeyboardEvent &key) {
    if (race.options.fun_extra_scancode != 0U &&
        race.options.fun_extra_scancode == static_cast<std::uint16_t>(key.scancode))
        race.controls.extra = false;
    if (race.options.fun_rear_scancode != 0U &&
        race.options.fun_rear_scancode == static_cast<std::uint16_t>(key.scancode))
        race.controls.rear = false;
    for (std::size_t i = 0; i < race.controls.front.size(); ++i) {
        if (race.options.fun_front_scancodes[i] != 0U &&
            race.options.fun_front_scancodes[i] == static_cast<std::uint16_t>(key.scancode))
            race.controls.front[i] = false;
    }
    if (fun.has_local_fire()) {
        for (std::size_t i = 0; i < race.controls.local.size(); ++i) {
            if (race.options.local_fire_participant->fire_scancodes[i] != 0U &&
                race.options.local_fire_participant->fire_scancodes[i] ==
                    static_cast<std::uint16_t>(key.scancode))
                race.controls.local[i] = false;
        }
    }
    (void)drive_key(key, false);
}

void DriveLoop::close_window() {
    if (versus && race.callbacks.on_versus_closed) race.callbacks.on_versus_closed(*versus);
    running = false;
}

void DriveLoop::pause() {
    reset_gamepads();
    if (!race.callbacks.on_pause) {
        running = false;
        return;
    }
    platform::gamepad_diag_event("pause_enter", "drive_loop");
    if (race.options.review && review_attempt_open) {
        race.options.review->on_pause(true, review_attempt_tick, race.state.tick);
    }
    const auto choice = race.callbacks.on_pause();
    const char *choice_name = "unknown";
    switch (choice) {
    case NativeDrivePauseChoice::resume: choice_name = "resume"; break;
    case NativeDrivePauseChoice::restart: choice_name = "restart"; break;
    case NativeDrivePauseChoice::cancel_race: choice_name = "cancel_race"; break;
    case NativeDrivePauseChoice::window_closed: choice_name = "window_closed"; break;
    }
    platform::gamepad_diag_event("pause_exit", choice_name);
    if (race.options.review && review_attempt_open) {
        if (choice == NativeDrivePauseChoice::resume)
            race.options.review->on_pause(false, review_attempt_tick, race.state.tick);
        else if (choice == NativeDrivePauseChoice::restart)
            review_end_attempt("restarted", trial ? trial->driver().total_ticks : 0);
        else if (choice == NativeDrivePauseChoice::cancel_race)
            review_end_attempt("cancelled", trial ? trial->driver().total_ticks : 0);
        else
            review_end_attempt("window_closed", trial ? trial->driver().total_ticks : 0);
    }
    switch (choice) {
    case NativeDrivePauseChoice::resume:
        race.controls = {};
        replay.applied_input = {};
        race_inputs = {};
        reset_clock();
        break;
    case NativeDrivePauseChoice::restart: reset_active_session(); break;
    case NativeDrivePauseChoice::cancel_race:
        if (versus && race.callbacks.on_versus_finish)
            race.callbacks.on_versus_finish(*versus);
        drive_exit = NativeOriginalDriveLoopExit::race_cancelled;
        running = false;
        break;
    case NativeDrivePauseChoice::window_closed: close_window(); break;
    }
}

void DriveLoop::change_context(SDL_Keycode key) {
    auto next_context = race.callbacks.on_key_down(key, context_changes_allowed);
    if (next_context && context_changes_allowed && !trial) {
        const auto session_tick = race.state.tick;
        const bool ram_booster = race.context.initial_state.fun_ram_booster_source;
        race.context = std::move(*next_context);
        race.context.initial_state.tick = session_tick;
        race.context.initial_state.fun_ram_booster_source = ram_booster;
        race.state = race.context.initial_state;
        race.skidmarks.clear();
        race.smoke_pool.clear();
        race.controls.keys.fill(false);
        replay.applied_input = {};
        if (race.callbacks.on_reset) race.callbacks.on_reset();
        reset_clock();
        std::cout << "original_drive_context=course=" << race.context.identity.course_resource_id
                  << " vehicle_resource=" << race.context.identity.vehicle_resource_id
                  << " model=" << race.context.identity.model_index
                  << " variant=" << race.context.identity.variant << " tick=" << race.state.tick
                  << '\n';
    }
}

void DriveLoop::reset_clock() {
    clock.reset();
    previous_frame = std::chrono::steady_clock::now();
    race.scene_changed = true;
}

void DriveLoop::reset_active_session() {
    reset_gamepads();
    if (race.options.stats) race.options.stats->restart();
    if (race.options.shortcuts) race.options.shortcuts->restart();
    if (race.options.lap_clock) race.options.lap_clock->restart();
    const auto session_tick = race.state.tick;
    race.state = race.context.initial_state;
    race.state.tick = session_tick;
    hud_shadow_state = race.context.initial_state;
    hud_shadow_state.tick = session_tick;
    hud_shadow_initialized = false;
    hud_shadow_authoritative = false;
    race.skidmarks.clear();
    race.smoke_pool.clear();
    replay.replay_input = {};
    race.controls.keys.fill(false);
    fun.reset_controls();
    replay.applied_input = {};
    if (race.callbacks.on_reset) race.callbacks.on_reset();
    if (trial) trial.emplace(*race.options.time_trial);
    if (versus) start_versus();
    if (fun.session) fun.restart();
    race.script.restart();
    replay.restart(session_tick);
    reset_clock();
    review_begin_attempt();
}

} // namespace mcr::app::drive
