#include "loop.hpp"

#include "mcr/platform/sdl_gamepads.hpp"

#include <iostream>

namespace mcr::app::drive {

void DriveLoop::stop_haptics() noexcept {
    for (auto &output : haptics) {
        if (output.instance < 0)
            continue;
        if (output.playing && race.options.gamepads)
            (void)race.options.gamepads->stop_rumble(output.device);
        output = {};
    }
}

void DriveLoop::update_haptics() {
    const auto &config = race.options.runtime;
    auto *pads = race.options.gamepads;
    if (!config.effective[Feature::vibration] || !pads || !config.vibration_strength)
        return;
    if (!gamepad_focused || !(SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS)) {
        stop_haptics();
        return;
    }

    const auto *grid = fleet();
    const std::size_t rows = grid ? grid->size() : 1;
    for (std::size_t row = 0; row < rows; ++row) {
        // Follow exactly the same ownership lookup as input. Never keep a
        // pending effect across disconnection, even on a same-ID reconnect.
        auto &output = haptics[row];
        const auto *pad = gamepad_device_for_row(row);
        if (output.instance < 0 && (!pad || !pad->has_rumble))
            continue;
        if (!pad || !pad->has_rumble || pad->instance_id != output.instance) {
            if (output.playing)
                (void)pads->stop_rumble(output.device);
            output = {};
            if (!pad || !pad->has_rumble)
                continue;
            output.device = pad->device_id;
            output.instance = pad->instance_id;
        }
        const auto &car = grid ? grid->car(row) : race.state;
        const auto *equipment = grid            ? &grid->inventory(row)
                                : fun.equipment ? &*fun.equipment
                                                : nullptr;
        const auto levels = output.mixer.step(car, equipment, config.vibration_strength);
        if (!levels)
            continue;
        if (*levels == Rumble{}) {
            (void)pads->stop_rumble(output.device);
            output.playing = false;
        } else {
            // A short lease also bounds a pulse when ticks stall at a LAN barrier.
            output.playing = pads->rumble(output.device, levels->low, levels->high, 70);
        }
        if (log_gamepads)
            std::cout << "pad_feedback " << car.tick << ' ' << row << ' ' << output.instance << ' '
                      << levels->low << ' ' << levels->high << std::endl;
    }
}

} // namespace mcr::app::drive
