#include "loop.hpp"
#include "mcr/app/race_session.hpp"

#include "mcr/app/native_original_drive_loop.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace mcr::app::drive {

void DriveLoop::publish_scene() {
    fun.publish_effects(fleet());
    race.callbacks.update_scene(presentation_state(), race.skidmarks, race.smoke_pool);
    ++scene_updates;
    race.scene_changed = false;
}

void DriveLoop::update_title(FrameTime frame_time) {
    const auto elapsed_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(frame_time - start_time).count();
    if (elapsed_ms >= 0 && elapsed_ms % 250 < 17) {
        std::ostringstream title;
        title << (fun.session ? "Asphalt Duell Fun practice (partial rules) | speed "
                              : "Asphalt Duell Original Drive | speed ")
              << std::fixed << std::setprecision(2) << race.state.speed_2d << " | tick "
              << race.state.tick;
        if (trial) {
            // HUD data model (no original HUD layout recovered yet): race time
            // in the time-table format and the gantry lamp state.
            const auto text = simulation::format_original_race_time(trial->driver().total_ticks);
            const auto lamps = trial->lamps();
            title << " | " << text.data()
                  << " lamps=" << ((lamps & simulation::kLampRed) ? 'R' : '-')
                  << ((lamps & simulation::kLampYellow) ? 'Y' : '-')
                  << ((lamps & simulation::kLampGreen) ? 'G' : '-') << " lap "
                  << std::max(0, trial->driver().laps_started) << '/' << trial->config().laps
                  << (trial->driver().destroyed_count > 0 ? " DESTROYED" : "");
        }
        (void)SDL_SetWindowTitle(window, title.str().c_str());
    }
}

void DriveLoop::render() {
    if (versus && !race.options.network_race)
        versus->publish_render_anchors();
    race.callbacks.render(presentation_state(), race.skidmarks);
    if (race.script.capture_due && race.callbacks.on_qa_capture) {
        race.callbacks.on_qa_capture(presentation_state(), race.script.attempt,
                                     race.script.tick - 1U);
    }
    race.script.capture_due = false;
    if (race.script.pause_due) {
        if (fun.session && fun.log_telemetry)
            std::cout << "fun_qa_pause tick=" << fun.session->ticks()
                      << " countdown_stage=" << fun.session->countdown_stage() << std::endl;
        SDL_Event escape{};
        escape.type = SDL_EVENT_KEY_DOWN;
        escape.key.key = SDLK_ESCAPE;
        (void)SDL_PushEvent(&escape);
        race.script.pause_due = false;
    }
}

bool DriveLoop::finish_race() {
    if (trial && race.callbacks.on_finish && !race.options.playback_replay &&
        trial->post_finish_elapsed()) {
        stop_haptics();
        review_end_attempt("finished", trial->driver().total_ticks);
        const auto result = race.callbacks.on_finish(trial->driver().total_ticks);
        if (result.choice != NativeDriveFinishChoice::race_again) {
            if (result.choice == NativeDriveFinishChoice::leave) {
                drive_exit = NativeOriginalDriveLoopExit::race_finished;
            }
            return true;
        }
        race.options.time_trial->best_record_ticks = result.best_record_ticks;
        reset_active_session();
    }
    if (race.options.network_race && ((arena && arena->ready_for_results()) ||
                                      (versus && versus->results().race_finished())))
        race.options.network_race->effects_rng = race.cosmetic_rng.state_value();
    if (arena && arena->ready_for_results()) {
        stop_haptics();
        auto &record = *race.options.network_race;
        record.arena_rng = arena->gameplay_state();
        record.fun_standings = arena->standings();
        drive_exit = NativeOriginalDriveLoopExit::race_finished;
        return true;
    }
    if (versus && versus->results().race_finished()) {
        stop_haptics();
        if (race.callbacks.on_versus_finish) race.callbacks.on_versus_finish(*versus);
        drive_exit = NativeOriginalDriveLoopExit::race_finished;
        return true;
    }
    if (fun.session && fun.session->ready_for_results()) {
        stop_haptics();
        const auto choice = race.callbacks.on_fun_finish ? race.callbacks.on_fun_finish()
                                                         : NativeDriveFinishChoice::leave;
        if (choice == NativeDriveFinishChoice::race_again) {
            reset_active_session();
        } else {
            if (choice == NativeDriveFinishChoice::leave)
                drive_exit = NativeOriginalDriveLoopExit::race_finished;
            return true;
        }
    }
    return false;
}

} // namespace mcr::app::drive
