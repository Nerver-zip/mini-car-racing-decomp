#include "loop.hpp"

#include "mcr/app/lap_clock.hpp"
#include "mcr/app/native_original_drive_loop.hpp"
#include "mcr/app/race_stats.hpp"
#include "mcr/app/shortcut_warning.hpp"
#include "mcr/platform/gamepad_diag.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace mcr::app::drive {

DriveLoop::DriveLoop(SDL_Window *window, Runtime &race)
    : window(window), race(race), fun(race), replay(race) {
    if (race.options.time_trial) trial.emplace(*race.options.time_trial);
    log_gamepads = race.options.gamepads && std::getenv("MCR_QA_GAMEPAD_LOG");
    log_versus = std::getenv("MCR_QA_VERSUS_LOG") != nullptr;
    log_commands = log_versus && std::getenv("MCR_QA_VERSUS_COMMANDS");
    if (race.options.fun_session && race.options.network_race)
        start_arena();
    else if (!race.options.versus_grid.empty())
        start_versus();
    if (race.options.review_start_sim_tick) {
        race.state.tick = *race.options.review_start_sim_tick;
    }
    replay.begin(trial.has_value());
    if (!race.options.network_race)
        race.script.load((race.options.time_trial || race.options.fun_session || versus) &&
                             !race.options.playback_replay,
                         versus.has_value());
    previous_frame = std::chrono::steady_clock::now();
    start_time = previous_frame;
    context_changes_allowed = !race.options.record_trace_path && !race.options.playback_replay &&
                              !race.options.diagnostic_trace_path && !versus;
}

void DriveLoop::review_begin_attempt() {
    if (!race.options.review) return;
    review_attempt_tick = 0U;
    review_input_cursor = 0U;
    review_playback_input = {};
    auto meta = race.options.review_track;
    meta.start_sim_tick = race.state.tick;
    meta.initial_state_digest = simulation::original_vehicle_state_digest(race.state);
    race.options.review->begin_attempt(meta);
    review_attempt_open = true;
}

void DriveLoop::review_end_attempt(const char *outcome, std::int32_t finish_ticks) {
    if (!race.options.review || !review_attempt_open) return;
    race.options.review->end_attempt(outcome, simulation::original_vehicle_state_digest(race.state),
                                     finish_ticks);
    review_attempt_open = false;
}

NativeOriginalDriveLoopExit DriveLoop::run() {
    replay.reset_at_current_tick();
    replay.check_playback_checkpoint();
    if (trial && race.callbacks.on_session) race.callbacks.on_session(*trial);
    if (fun.session && race.callbacks.on_fun_session) race.callbacks.on_fun_session(*fun.session);
    fun.prepare_fixtures();
    fun.log_pose();
    if (fun.qa_participants && race.callbacks.on_fun_qa_target)
        race.callbacks.on_fun_qa_target(fun.qa_participants->car(0));
    race.callbacks.update_scene(race.state, race.skidmarks, race.smoke_pool);
    ++scene_updates;
    review_begin_attempt();
    if (race.options.playback_replay) {
        std::cout << "original_replay=mode="
                  << (race.options.playback_live_clock ? "live_clocked" : "trace_paced")
                  << " steps=" << race.options.playback_replay->step_count
                  << " start_tick=" << race.state.tick << '\n';
    } else if (race.options.frontend_session) {
        std::cout << "original_drive_controls=driver bindings; Esc pause\n";
    } else {
        std::cout << "original_drive_controls=W/Up accelerate; S/Down brake/reverse; "
                     "A/Left steer left; D/Right steer right; R reset; Esc exit\n";
    }

    bound_keys = race.options.drive_scancodes != std::array<std::uint16_t, 4U>{};
    platform::gamepad_diag_event("drive_start");
    if (race.options.network_race) {
        const auto exit = run_network();
        platform::gamepad_diag_event("drive_end");
        return exit;
    }

    while (running) {
        if (race.options.review) {
            (void)race.options.review->poll_command(false);
        }
        poll_events();
        if (!running) break;
        replay.reset_at_current_tick();
        if (race.options.playback_replay &&
            replay.processed_steps >= race.options.playback_replay->step_count)
            break;

        const auto frame_time = std::chrono::steady_clock::now();
        if (rendered_frames > 0U) {
            review_last_frame_ms =
                std::chrono::duration<double, std::milli>(frame_time - previous_frame).count();
        }
        advance_frame(frame_time);
        // The isolated original can compose only at requested ticks.
        // FUN_004392d0 ages skid records at composition, so even an
        // unpublished scene update would change the next replacement draw.
        if (!race.script.capture_only || race.script.capture_due || race.script.pause_due) {
            if (race.scene_changed) publish_scene();
            if (!race.options.frontend_session) update_title(frame_time);
            render();
        }
        if (finish_race()) break;
        if (race.options.review_playback_stop_ticks > 0U &&
            review_attempt_tick >= race.options.review_playback_stop_ticks) {
            drive_exit = NativeOriginalDriveLoopExit::race_finished;
            break;
        }
        ++rendered_frames;
        int swap_interval{};
        if (!SDL_GL_GetSwapInterval(&swap_interval) || swap_interval == 0) {
            SDL_Delay(1);
        }
    }
    review_end_attempt(drive_exit == NativeOriginalDriveLoopExit::race_finished   ? "finished"
                       : drive_exit == NativeOriginalDriveLoopExit::race_cancelled ? "cancelled"
                                                                                   : "window_closed",
                       trial ? trial->driver().total_ticks : 0);
    replay.finish();
    if (race.options.collect_diagnostics) {
        std::cout << "original_drive_perf=frames=" << rendered_frames
                  << " scene_updates=" << scene_updates << " ticks=" << replay.processed_steps
                  << " final_tick=" << race.state.tick
                  << " skid_segments=" << race.skidmarks.segments().size() << '\n';
    }
    if (race.callbacks.on_reset) race.callbacks.on_reset();
    platform::gamepad_diag_event("drive_end");
    return drive_exit;
}

// QA only. Observe the actual targets after the fixed-step poll, including
// the human seat to grid mapping. No device paths or driver names are logged.
void DriveLoop::trace_controller_inputs() {
    const auto *grid = fleet();
    const auto rows = grid ? grid->size() : 1U;
    for (std::size_t row = 0; row < rows; ++row) {
        const auto &car = grid ? grid->car(row) : race.state;
        if (car.tick % 6) continue;
        const auto *device = gamepad_device_for_row(row);
        std::cout << "pad_sample " << car.tick << ' ' << row << ' '
                  << (device ? device->instance_id : -1) << ' ' << car.ctrl_steer_target
                  << ' ' << car.ctrl_throttle_target << ' ' << car.ctrl_buttons_target
                  << ' ' << car.speed_2d << ' ' << car.current_health << std::endl;
    }
}

void DriveLoop::advance_frame(FrameTime frame_time) {
    const auto elapsed_ns =
        std::chrono::duration_cast<std::chrono::nanoseconds>(frame_time - previous_frame).count();
    previous_frame = frame_time;
    auto step_count = clock.advance(elapsed_ns).steps;
    auto input_now = read_controls();
    if (std::getenv("MCR_DEBUG_AUTOTHROTTLE") != nullptr) {
        input_now.throttle = 1.0F; // QA aid: headless full-throttle drive
    }
    if (race.options.playback_replay) {
        const auto remaining = race.options.playback_replay->step_count - replay.processed_steps;
        if (race.options.playback_live_clock) {
            step_count = static_cast<std::uint32_t>(std::min<std::uint64_t>(remaining, step_count));
        } else {
            const auto cap = race.options.playback_render_every_tick
                                 ? 1U
                                 : simulation::FixedStepClock::maximum_steps_per_frame;
            step_count = static_cast<std::uint32_t>(std::min<std::uint64_t>(remaining, cap));
        }
    }

    if (!race.options.review_playback_inputs.empty() &&
        std::getenv("MCR_QA_INPUT_PACED") == nullptr) {
        step_count = simulation::FixedStepClock::maximum_steps_per_frame;
    }

    if (!race.script.inputs.empty() && std::getenv("MCR_QA_INPUT_PACED") == nullptr) {
        // Run ahead of real time; results depend only on the tick index.
        // MCR_QA_INPUT_PACED keeps real time for audio recordings.
        // The comparison runner draws after ticks 0, 20, 40, ...
        // Extra requested captures still cut the current batch short.
        step_count = race.script.grid_stride
                         ? static_cast<std::uint32_t>(20 - (race.script.tick + 19) % 20)
                         : simulation::FixedStepClock::maximum_steps_per_frame;
    }

    for (std::uint32_t step = 0; step < step_count; ++step) {
        if (step_once(input_now)) break;
    }
}

// Return true to end the current batch before the renderer or a dialog
// consumes this tick. Sampling live controls happens once per frame.
// Reads the finished tick. A network match gets here for confirmed ticks
// only: the forecast has cars of its own.
void DriveLoop::observe_tick() {
    if (auto *shortcuts = race.options.shortcuts) {
        if (versus) shortcuts->step(*versus);
        else if (trial) shortcuts->step(*trial, race.state);
    }
    if (auto *laps = race.options.lap_clock; laps && versus) {
        const auto &player = versus->session(0).driver();
        laps->step(player.laps_started, player.total_ticks);
    }
    auto *stats = race.options.stats;
    if (!stats) return;
    const auto timed = times.stats();
    if (arena) stats->step(*arena, contacts);
    else if (versus) stats->step(*versus, contacts);
    else if (fun.session) stats->step(*fun.session, race.state);
    else if (trial) stats->step(*trial, race.state);
}

bool DriveLoop::step_once(simulation::OriginalVehicleInput input) {
    const auto timed = times.tick();
    if (!race.options.review_playback_inputs.empty()) {
        const auto &transitions = race.options.review_playback_inputs;
        while (review_input_cursor < transitions.size() &&
               transitions[review_input_cursor].attempt_tick <= review_attempt_tick) {
            const auto &tr = transitions[review_input_cursor++];
            review_playback_input = {tr.steering, tr.throttle, tr.buttons};
        }
        input = review_playback_input;
    }
    race.script.advance(input);
    const auto review_raw_input = input;
    if (race.callbacks.on_input)
        race.callbacks.on_input(input, race.state,
                                trial    ? &*trial
                                : versus ? &versus->session(0)
                                         : nullptr);
    replay.apply_input(input);
    fun.apply_fixtures();
    bool run_physics = true;
    if (trial && race.options.playback_replay) {
        // HUD-only session during deterministic playback: mirror the
        // coordinator tick order (0x4201bc begin, physics, then the
        // destroyed/probe/countdown passes) on a copy of the replayed
        // car, without mutating the replayed physics state.
        (void)trial->begin_tick();
    } else if (trial) {
        if (trial->begin_tick()) input = {};
        run_physics = trial->pre_step(race.state, input, false, &race.context.collision_world);
        // Keep latched targets after finishing. The vehicle step
        // zeros applied controls after the latch (0x40850d..21).
    }
    if (fun.session) run_physics = fun.before_step();

    // NOTE: the sessionless replay path (record/playback) intentionally
    // does NOT mirror the coordinator destroyed pass (0x420512..0x420537
    // -> FUN_0040d380 clears +0x795): the destruction function and
    // respawn are deferred to dedicated tracing (MCR-10 scope is
    // pre-death behavior only). A replay whose driver dies therefore
    // keeps integrating past the death tick; the c4-bounce compare
    // accepts divergence after tick 2801 for this reason.
    // Fun motion runs with the hosted cars in the group update below.
    if (arena) {
        contacts = arena->step(std::span(race_inputs).first(arena->size()), &race.skidmarks,
                               &race.smoke_pool, race.callbacks.on_versus_skid);
        grid_effects(*arena);
        publish_arena();
    } else if (versus) {
        step_versus(input);
    } else if (!fun.session) {
        if (!simulation::step_time_trial_vehicle(
                run_physics, race.state, input, race.context.parameters,
                race.context.collision_world, &race.skidmarks, &race.smoke_pool,
                fun.equipment ? &fun.equipment->special_remaining : nullptr)) {
            throw std::runtime_error("original physics rejected a fixed step");
        }
    } else if (!run_physics) {
        // Fun: the barrier pass and the tick follow the car-to-car pass.
        // Global FUN_00413220 also ages already-emitted trails.
        race.smoke_pool.step_lifetimes(1);
        race.state.collision_spark_this_tick = false;
        race.state.barrier_sound_this_tick = false;
        race.state.hazard_sound_count = 0U;
    }
    if (trial) update_trial(input);
    if (fun.session) fun.step(input, run_physics);
    observe_tick();
    if (race.options.review && review_attempt_open) {
        const bool illegal_shortcut = race.options.shortcuts && race.options.shortcuts->visible(0);
        const auto occ = race.callbacks.review_occlusion
                             ? race.callbacks.review_occlusion()
                             : std::pair<bool, std::uint8_t>{false, 0U};
        const auto sample = make_review_tick_sample(
            presentation_state(), review_raw_input, trial ? &*trial : nullptr, illegal_shortcut,
            occ.first, occ.second, review_has_gamepad_input, review_attempt_tick, "racing",
            review_last_frame_ms);
        race.options.review->observe_tick(sample);
    }
    ++review_attempt_tick;

    // A grid advances every car in RaceDrivers, including the local one.
    if (!fleet()) {
        auto &car = hud_shadow_authoritative ? hud_shadow_state : race.state;
        car.step_damage_smoke(&race.cosmetic_rng.state());
    }
    race.skidmarks.step_lifetimes(1);
    replay.record_step(input, trial ? &*trial : nullptr);
    replay.reset_at_current_tick();
    replay.check_playback_checkpoint();
    if (race.callbacks.on_step) {
        race.callbacks.on_step(presentation_state(), race.skidmarks);
    } else {
        (void)race.skidmarks.take_emitted_segments();
    }
    race.scene_changed = true;
    if (log_gamepads) trace_controller_inputs();
    update_haptics();
    if (trial && race.callbacks.on_finish && !race.options.playback_replay &&
        trial->post_finish_elapsed()) {
        return true;
    }
    if ((arena && arena->ready_for_results()) || (versus && versus->results().race_finished()) ||
        (fun.session && fun.session->ready_for_results()) || race.script.capture_due ||
        race.script.pause_due ||
        (race.options.review_playback_stop_ticks > 0U &&
         review_attempt_tick >= race.options.review_playback_stop_ticks))
        return true;
    return false;
}

} // namespace mcr::app::drive
