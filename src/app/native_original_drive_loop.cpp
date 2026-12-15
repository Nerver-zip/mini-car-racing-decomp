#include "drive/loop.hpp"

#include "mcr/app/native_original_drive_loop.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <stdexcept>

namespace mcr::app {

simulation::OriginalVehicleInput map_drive_keys_to_original_input(bool turn_left, bool turn_right,
                                                                  bool accelerate,
                                                                  bool brake_or_reverse) noexcept {
    return simulation::original_input_from_drive_keys(turn_left, turn_right, accelerate,
                                                      brake_or_reverse);
}

NativeOriginalDriveLoopExit
run_native_original_drive_loop(SDL_Window *window, OriginalVehicleDriveContext context,
                               NativeOriginalDriveLoopCallbacks callbacks,
                               NativeOriginalDriveLoopOptions options) {
    if (window == nullptr || !callbacks.update_scene || !callbacks.render) {
        throw std::invalid_argument(
            "original drive loop requires a window and scene/render callbacks");
    }
    if (!options.versus_grid.empty()) {
        const bool arena = options.network_race && options.fun_session &&
                           options.fun_session->participants == options.versus_grid.size();
        const bool circuit = !options.fun_session && options.versus_objects_rng;
        if ((!arena && !circuit) || options.time_trial || options.playback_replay ||
            options.record_trace_path)
            throw std::invalid_argument("invalid multiplayer race configuration");
    }
    if (options.time_trial && options.record_trace_path) {
        throw std::invalid_argument(
            "the Time Trial session cannot be combined with replay recording");
    }
    if (options.record_trace_path && options.playback_replay) {
        throw std::invalid_argument("recording and playing an original replay cannot be combined");
    }
    if (options.playback_live_clock && !options.playback_replay) {
        throw std::invalid_argument("live original replay requires a replay trace");
    }
    drive::Runtime race(context, callbacks, options);
    // Replays start at green; only the shared gate's phase depends on this.
    if (race.options.playback_replay) {
        race.smoke_pool.step_lifetimes(simulation::kOriginalSmokeStepsBeforeGreen);
    }
    if (race.options.fun_session && (race.options.time_trial || race.options.playback_replay ||
                                     race.options.record_trace_path)) {
        throw std::invalid_argument("Fun session cannot use Time Trial or replay");
    }
    return drive::DriveLoop(window, race).run();
}

} // namespace mcr::app
