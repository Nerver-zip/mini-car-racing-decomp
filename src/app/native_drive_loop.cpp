#include "mcr/app/native_drive_loop.hpp"

#include "mcr/app/native_drive_loop_diagnostics.hpp"
#include "mcr/simulation/vehicle_replay.hpp"
#include "mcr/simulation/vehicle_replay_codec.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace mcr::app {
namespace {

enum ControlKey : std::size_t {
    accelerate_w,
    accelerate_up,
    brake_s,
    brake_down,
    steer_a,
    steer_left,
    steer_d,
    steer_right,
    control_key_count,
};

[[nodiscard]] bool set_control_key(
    std::array<bool, control_key_count>& pressed,
    SDL_Keycode key,
    bool down) noexcept {
    std::optional<ControlKey> selected;
    switch (key) {
    case SDLK_W: selected = accelerate_w; break;
    case SDLK_UP: selected = accelerate_up; break;
    case SDLK_S: selected = brake_s; break;
    case SDLK_DOWN: selected = brake_down; break;
    case SDLK_A: selected = steer_a; break;
    case SDLK_LEFT: selected = steer_left; break;
    case SDLK_D: selected = steer_d; break;
    case SDLK_RIGHT: selected = steer_right; break;
    default: return false;
    }
    const auto index = static_cast<std::size_t>(*selected);
    const bool changed = pressed[index] != down;
    pressed[index] = down;
    return changed;
}

[[nodiscard]] simulation::VehicleInput make_input(
    const std::array<bool, control_key_count>& pressed) noexcept {
    const bool left = pressed[steer_a] || pressed[steer_left];
    const bool right = pressed[steer_d] || pressed[steer_right];
    return {
        .throttle = (pressed[accelerate_w] || pressed[accelerate_up]) ? 1.0 : 0.0,
        .brake_or_reverse = (pressed[brake_s] || pressed[brake_down]) ? 1.0 : 0.0,
        .steering = left == right ? 0.0 : left ? 1.0 : -1.0,
    };
}

[[nodiscard]] bool same_input(
    const simulation::VehicleInput& left,
    const simulation::VehicleInput& right) noexcept {
    return left.throttle == right.throttle &&
           left.brake_or_reverse == right.brake_or_reverse &&
           left.steering == right.steering;
}

void write_replay_file(const std::filesystem::path& path,
                       const simulation::VehicleReplay& replay) {
    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path());
    }
    const auto encoded = simulation::serialize_vehicle_replay(replay);
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) throw std::runtime_error("could not create replay trace: " + path.string());
    file.write(encoded.data(), static_cast<std::streamsize>(encoded.size()));
    if (!file) throw std::runtime_error("could not write replay trace: " + path.string());
}

[[nodiscard]] bool same_replay_state(
    const simulation::VehicleState& actual,
    const simulation::VehicleState& expected) noexcept {
    const auto close = [](double left, double right) {
        constexpr double tolerance = 1.0e-10;
        return std::isfinite(left) && std::isfinite(right) &&
               std::abs(left - right) <= tolerance;
    };
    return actual.tick == expected.tick &&
           close(actual.map_x_units, expected.map_x_units) &&
           close(actual.map_y_units, expected.map_y_units) &&
           close(actual.heading_radians, expected.heading_radians) &&
           close(actual.forward_speed_units_per_second,
                 expected.forward_speed_units_per_second) &&
           close(actual.steering_angle_radians,
                 expected.steering_angle_radians) &&
           close(actual.wheel_rotation_radians,
                 expected.wheel_rotation_radians);
}

[[nodiscard]] double nanoseconds_to_milliseconds(
    std::uint64_t nanoseconds) noexcept {
    return static_cast<double>(nanoseconds) / 1'000'000.0;
}

void print_latency_summary(
    std::string_view metric,
    const diagnostics::BoundedLatencyWindow& samples) {
    const auto summary = samples.summarize();
    std::cout << std::fixed << std::setprecision(3)
              << "drive_latency=metric=" << metric
              << " samples=" << summary.sample_count
              << " window_capacity=" << diagnostics::kLatencySampleCapacity
              << " p50_ms="
              << nanoseconds_to_milliseconds(summary.p50_nanoseconds)
              << " p95_ms="
              << nanoseconds_to_milliseconds(summary.p95_nanoseconds)
              << " max_ms="
              << nanoseconds_to_milliseconds(summary.maximum_nanoseconds)
              << '\n';
}

void write_motion_sample(std::ostream& output,
                         const diagnostics::MotionSample& sample) {
    output << sample.tick << ',' << sample.map_x_units << ','
           << sample.map_y_units << ',' << sample.heading_radians << ','
           << sample.steering_angle_radians << ','
           << sample.forward_speed_units_per_second << ','
           << sample.delta_x_units << ',' << sample.delta_y_units << ',';
    if (sample.has_displacement) {
        output << sample.velocity_direction_radians << ','
               << sample.heading_delta_radians << ','
               << sample.signed_velocity_heading_error_radians << ','
               << sample.signed_motion_model_error_radians;
    } else {
        output << "nan," << sample.heading_delta_radians
               << ",nan,nan";
    }
    output << ',' << (sample.has_displacement ? 1 : 0) << '\n';
    if (!output) throw std::runtime_error("failed writing drive diagnostic trace");
}

} // namespace

int run_native_legacy_drive_loop(SDL_Window* window,
                                 NativeLegacyDriveLoopCallbacks callbacks,
                                 NativeLegacyDriveLoopOptions options) {
    if (window == nullptr || !callbacks.update_scene || !callbacks.render) {
        throw std::invalid_argument("native drive loop requires a window and callbacks");
    }

    constexpr double fixed_step_seconds =
        1.0 / simulation::kObservedUpdateFrequencyHz;
    if (options.playback_replay && options.record_trace_path) {
        throw std::invalid_argument(
            "recording a replay while playing one is not supported");
    }
    if (options.playback_live_clock && !options.playback_replay) {
        throw std::invalid_argument(
            "live-clock replay requires a parsed vehicle replay");
    }
    const bool collect_diagnostics = options.collect_diagnostics ||
                                     options.diagnostic_trace_path.has_value();
    simulation::VehicleReplayResult expected_playback_result;
    if (options.playback_replay) {
        expected_playback_result =
            simulation::run_vehicle_replay(*options.playback_replay);
        if (!expected_playback_result) {
            throw std::invalid_argument(
                "vehicle replay failed validation before playback (error=" +
                std::to_string(static_cast<unsigned>(
                    expected_playback_result.error)) + ", tick=" +
                std::to_string(expected_playback_result.failure_tick) + ")");
        }
        if (std::abs(options.playback_replay->fixed_step_seconds -
                     fixed_step_seconds) > 1.0e-12) {
            throw std::invalid_argument(
                "native drive replay playback requires a 120 Hz fixed step");
        }
    }
    const double active_step_seconds = options.playback_replay
        ? options.playback_replay->fixed_step_seconds : fixed_step_seconds;
    simulation::VehicleState state = options.playback_replay
        ? options.playback_replay->initial_state
        : simulation::canonical_vehicle_state();
    simulation::VehicleReplay replay;
    replay.initial_state = state;
    replay.parameters = options.parameters;
    replay.fixed_step_seconds = active_step_seconds;

    simulation::FixedStepClock clock;
    diagnostics::FixedStepAccounting clock_accounting;
    diagnostics::BoundedLatencyWindow interval_samples;
    diagnostics::BoundedLatencyWindow simulation_step_samples;
    diagnostics::BoundedLatencyWindow render_samples;
    diagnostics::BoundedLatencyWindow scene_update_samples;
    diagnostics::BoundedLatencyWindow explicit_delay_samples;
    std::ofstream diagnostic_trace;
    if (options.diagnostic_trace_path) {
        if (!options.diagnostic_trace_path->parent_path().empty()) {
            std::filesystem::create_directories(
                options.diagnostic_trace_path->parent_path());
        }
        diagnostic_trace.open(*options.diagnostic_trace_path,
                              std::ios::out | std::ios::trunc | std::ios::binary);
        if (!diagnostic_trace) {
            throw std::runtime_error(
                "could not create drive diagnostic trace: " +
                options.diagnostic_trace_path->string());
        }
        diagnostic_trace
            << "tick,map_x_units,map_y_units,heading_radians,"
               "steering_angle_radians,forward_speed_units_per_second,"
               "delta_x_units,delta_y_units,velocity_direction_radians,"
               "heading_delta_radians,signed_velocity_heading_error_radians,"
               "signed_motion_model_error_radians,has_displacement\n";
    }
    std::optional<std::uint64_t> final_playback_tick;
    if (options.playback_replay) {
        final_playback_tick =
            options.playback_replay->initial_state.tick +
            options.playback_replay->step_count;
    }
    std::uint64_t playback_ticks_processed{};
    std::size_t playback_transition_index{};
    std::size_t playback_reset_index{};
    simulation::VehicleInput playback_input{};
    std::uint64_t total_simulation_steps{};
    std::uint64_t total_simulation_step_nanoseconds{};
    std::uint64_t motion_sample_count{};
    std::uint64_t moving_sample_count{};
    double maximum_forward_heading_error{};
    double maximum_reverse_heading_error{};
    double maximum_forward_model_error{};
    double maximum_reverse_model_error{};
    std::array<bool, control_key_count> pressed{};
    simulation::VehicleInput applied_input{};
    auto previous_frame = std::chrono::steady_clock::now();
    const auto drive_start = previous_frame;
    auto next_title_update = previous_frame;
    std::uint64_t total_dropped_steps{};
    std::uint64_t frame_count{};
    std::uint64_t scene_update_count{};
    std::uint64_t total_frame_nanoseconds{};
    std::uint64_t total_scene_update_nanoseconds{};
    std::uint64_t total_render_nanoseconds{};
    std::uint64_t maximum_frame_nanoseconds{};
    std::uint64_t maximum_scene_update_nanoseconds{};
    std::uint64_t maximum_render_nanoseconds{};
    bool running = true;
    bool scene_changed = true;
    auto apply_playback_resets_at_current_tick = [&] {
        if (!options.playback_replay) return;
        const auto& resets = options.playback_replay->reset_events;
        while (playback_reset_index < resets.size() &&
               resets[playback_reset_index].tick == state.tick) {
            const auto session_tick = state.tick;
            simulation::reset_vehicle(state);
            state.tick = session_tick;
            if (callbacks.on_reset) {
                callbacks.on_reset();
            }
            playback_input = {};
            applied_input = {};
            ++playback_reset_index;
            scene_changed = true;
        }
    };

    const auto initial_scene_update_start = std::chrono::steady_clock::now();
    callbacks.update_scene(state);
    const auto initial_scene_update_nanoseconds = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - initial_scene_update_start).count());
    total_scene_update_nanoseconds += initial_scene_update_nanoseconds;
    maximum_scene_update_nanoseconds = initial_scene_update_nanoseconds;
    if (collect_diagnostics) {
        scene_update_samples.add(initial_scene_update_nanoseconds);
    }
    ++scene_update_count;
    if (options.playback_replay) {
        std::cout << "drive_playback=mode="
                  << (options.playback_live_clock
                          ? "live_clocked_trace"
                          : "trace_paced")
                  << "; controls ignored except Esc; "
                  << "steps=" << options.playback_replay->step_count
                  << " start_tick="
                  << options.playback_replay->initial_state.tick
                  << " fixed_step_s=" << options.playback_replay->fixed_step_seconds
                  << '\n';
    } else {
        std::cout << "drive_controls=W/Up accelerate; S/Down brake then reverse; "
                     "A/Left steer left; D/Right steer right; R reset; Esc exit\n"
                  << "drive_model=deterministic 120 Hz, inferred parameters; "
                     "press keys only while this window is focused\n";
    }
    int swap_interval{};
    const bool swap_interval_query_succeeded =
        SDL_GL_GetSwapInterval(&swap_interval);
    const bool use_fallback_delay = diagnostics::use_fallback_frame_delay(
        swap_interval_query_succeeded, swap_interval);
    std::cout << "drive_pacing=mode="
              << (use_fallback_delay ? "delay_fallback" : "swap_interval")
              << " swap_interval_query="
              << (swap_interval_query_succeeded ? "success" : "failed")
              << " swap_interval=" << swap_interval
              << " fallback_target_fps=" << (use_fallback_delay ? 60 : 0)
              << '\n';

    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_EVENT_QUIT:
                running = false;
                break;
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                pressed.fill(false);
                break;
            case SDL_EVENT_KEY_DOWN:
                if (event.key.key == SDLK_ESCAPE) {
                    running = false;
                } else if (!options.playback_replay &&
                           event.key.key == SDLK_R && !event.key.repeat) {
                    const auto session_tick = state.tick;
                    simulation::reset_vehicle(state);
                    state.tick = session_tick;
                    if (callbacks.on_reset) {
                        callbacks.on_reset();
                    }
                    if (replay.reset_events.empty() ||
                        replay.reset_events.back().tick != state.tick) {
                        replay.reset_events.push_back({state.tick});
                    }
                    if (!replay.checkpoints.empty() &&
                        replay.checkpoints.back().tick == state.tick) {
                        replay.checkpoints.back().expected_state = state;
                    }
                    clock.reset();
                    clock_accounting.reset_fractional_phase();
                    pressed.fill(false);
                    applied_input = {};
                    previous_frame = std::chrono::steady_clock::now();
                    scene_changed = true;
                } else if (!options.playback_replay && !event.key.repeat) {
                    if (!set_control_key(pressed, event.key.key, true) &&
                        callbacks.on_key_down &&
                        callbacks.on_key_down(event.key.key)) {
                        const auto session_tick = state.tick;
                        simulation::reset_vehicle(state);
                        state.tick = session_tick;
                        if (replay.reset_events.empty() ||
                            replay.reset_events.back().tick != state.tick) {
                            replay.reset_events.push_back({state.tick});
                        }
                        if (!replay.checkpoints.empty() &&
                            replay.checkpoints.back().tick == state.tick) {
                            replay.checkpoints.back().expected_state = state;
                        }
                        clock.reset();
                        clock_accounting.reset_fractional_phase();
                        pressed.fill(false);
                        applied_input = {};
                        previous_frame = std::chrono::steady_clock::now();
                        scene_changed = true;
                    }
                }
                break;
            case SDL_EVENT_KEY_UP:
                (void)set_control_key(pressed, event.key.key, false);
                break;
            case SDL_EVENT_WINDOW_RESTORED:
            case SDL_EVENT_WINDOW_SHOWN:
            case SDL_EVENT_WINDOW_EXPOSED:
                scene_changed = true;
                break;
            default:
                break;
            }
        }
        if (!running) break;
        apply_playback_resets_at_current_tick();
        if (final_playback_tick && state.tick >= *final_playback_tick) break;

        const auto frame_time = std::chrono::steady_clock::now();
        const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
            frame_time - previous_frame).count();
        previous_frame = frame_time;
        const auto frame_nanoseconds = elapsed > 0
            ? static_cast<std::uint64_t>(elapsed) : 0U;
        total_frame_nanoseconds += frame_nanoseconds;
        maximum_frame_nanoseconds =
            std::max(maximum_frame_nanoseconds, frame_nanoseconds);
        ++frame_count;
        const auto clock_result = clock.advance(elapsed);
        total_dropped_steps += clock_result.dropped_steps;
        const auto clock_sample =
            clock_accounting.record_frame(elapsed, clock_result);
        if (collect_diagnostics) {
            interval_samples.add(frame_nanoseconds);
            if (!clock_sample.accounting_matches_clock) {
                std::cerr << "drive_clock=diagnostic_accounting_mismatch\n";
            }
        }

        const auto pending_input = make_input(pressed);
        auto steps_this_frame = clock_result.steps;
        if (options.playback_replay && !options.playback_live_clock) {
            // Playback advances a deterministic batch per rendered frame,
            // independent of elapsed wall time. Live mode uses the clock result.
            const auto remaining = options.playback_replay->step_count -
                                   playback_ticks_processed;
            steps_this_frame = static_cast<std::uint32_t>(std::min<
                std::uint64_t>(remaining,
                    simulation::FixedStepClock::maximum_steps_per_frame));
        } else if (options.playback_replay) {
            const auto remaining = options.playback_replay->step_count -
                                   playback_ticks_processed;
            steps_this_frame = static_cast<std::uint32_t>(
                std::min<std::uint64_t>(remaining, clock_result.steps));
        }
        for (std::uint32_t step = 0U; step < steps_this_frame; ++step) {
            const auto previous_state = state;
            auto current_input = pending_input;
            if (options.playback_replay) {
                const auto& transitions =
                    options.playback_replay->input_transitions;
                while (playback_transition_index < transitions.size() &&
                       transitions[playback_transition_index].tick == state.tick) {
                    playback_input =
                        transitions[playback_transition_index].input;
                    ++playback_transition_index;
                }
                current_input = playback_input;
            }
            if (!options.playback_replay &&
                !same_input(current_input, applied_input)) {
                replay.input_transitions.push_back(
                    {state.tick, current_input});
                applied_input = current_input;
            }
            const auto simulation_step_start = collect_diagnostics
                ? std::chrono::steady_clock::now()
                : std::chrono::steady_clock::time_point{};
            const auto step_input =
                options.playback_replay ? current_input : applied_input;
            if (!simulation::simulate_vehicle_step(
                    state,
                    step_input,
                    active_step_seconds,
                    options.playback_replay
                        ? options.playback_replay->parameters
                        : options.parameters)) {
                throw std::runtime_error("vehicle simulation rejected a fixed step");
            }
            if (callbacks.on_step) {
                callbacks.on_step(step_input, state.tick);
            }
            if (collect_diagnostics) {
                const auto simulation_step_nanoseconds =
                    static_cast<std::uint64_t>(
                        std::chrono::duration_cast<std::chrono::nanoseconds>(
                            std::chrono::steady_clock::now() -
                            simulation_step_start).count());
                total_simulation_step_nanoseconds +=
                    simulation_step_nanoseconds;
                simulation_step_samples.add(simulation_step_nanoseconds);
            }
            ++total_simulation_steps;
            if (options.playback_replay) ++playback_ticks_processed;
            if (collect_diagnostics) {
                const auto motion = diagnostics::make_motion_sample(
                    previous_state, state);
                ++motion_sample_count;
                if (motion.has_displacement) {
                    ++moving_sample_count;
                    if (motion.forward_speed_units_per_second >= 0.0) {
                        maximum_forward_heading_error = std::max(
                            maximum_forward_heading_error,
                            std::abs(motion.signed_velocity_heading_error_radians));
                        maximum_forward_model_error = std::max(
                            maximum_forward_model_error,
                            std::abs(motion.signed_motion_model_error_radians));
                    } else {
                        maximum_reverse_heading_error = std::max(
                            maximum_reverse_heading_error,
                            std::abs(motion.signed_velocity_heading_error_radians));
                        maximum_reverse_model_error = std::max(
                            maximum_reverse_model_error,
                            std::abs(motion.signed_motion_model_error_radians));
                    }
                }
                if (options.diagnostic_trace_path) {
                    write_motion_sample(diagnostic_trace, motion);
                }
            }
            if (options.record_trace_path && state.tick % 120U == 0U) {
                replay.checkpoints.push_back({state.tick, state, 0.0});
            }
            if (options.playback_replay) {
                apply_playback_resets_at_current_tick();
            }
            scene_changed = true;
        }

        if (scene_changed) {
            const auto scene_update_start = std::chrono::steady_clock::now();
            callbacks.update_scene(state);
            const auto scene_update_nanoseconds = static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    std::chrono::steady_clock::now() - scene_update_start).count());
            total_scene_update_nanoseconds += scene_update_nanoseconds;
            maximum_scene_update_nanoseconds = std::max(
                maximum_scene_update_nanoseconds, scene_update_nanoseconds);
            if (collect_diagnostics) {
                scene_update_samples.add(scene_update_nanoseconds);
            }
            ++scene_update_count;
            scene_changed = false;
        }

        if (frame_time >= next_title_update) {
            std::ostringstream title;
            title << "Asphalt Duell A1 Drive | speed "
                  << std::fixed << std::setprecision(1)
                  << state.forward_speed_units_per_second
                  << " units/s | heading " << std::setprecision(2)
                  << state.heading_radians << " rad | tick " << state.tick
                  << " | inferred model";
            (void)SDL_SetWindowTitle(window, title.str().c_str());
            next_title_update = frame_time + std::chrono::milliseconds(250);
        }
        const auto render_start = std::chrono::steady_clock::now();
        callbacks.render();
        const auto render_nanoseconds = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now() - render_start).count());
        total_render_nanoseconds += render_nanoseconds;
        maximum_render_nanoseconds = std::max(
            maximum_render_nanoseconds, render_nanoseconds);
        if (collect_diagnostics) render_samples.add(render_nanoseconds);
        // Let a nonzero swap interval pace presentation. If the driver has no
        // interval (as under Xvfb), wait only for the remainder of a 60 Hz
        // frame; already-slow renders receive no extra fixed delay.
        if (use_fallback_delay) {
            const auto explicit_delay_start = std::chrono::steady_clock::now();
            const auto frame_work_nanoseconds =
                std::chrono::duration_cast<std::chrono::nanoseconds>(
                    explicit_delay_start - frame_time).count();
            const auto delay_milliseconds =
                diagnostics::fallback_frame_delay_milliseconds(
                    frame_work_nanoseconds);
            if (delay_milliseconds != 0U) SDL_Delay(delay_milliseconds);
            if (collect_diagnostics) {
                const auto explicit_delay_nanoseconds =
                    static_cast<std::uint64_t>(
                        std::chrono::duration_cast<std::chrono::nanoseconds>(
                            std::chrono::steady_clock::now() -
                            explicit_delay_start).count());
                explicit_delay_samples.add(explicit_delay_nanoseconds);
            }
        }
    }

    const auto& clock_totals = clock_accounting.totals();
    if ((!options.playback_replay || options.playback_live_clock) &&
        (total_dropped_steps != 0U || clock_totals.clamped_frames != 0U)) {
        std::cerr << "drive_clock=catch_up_dropped_steps="
                  << total_dropped_steps
                  << " frame_delta_clamped_frames="
                  << clock_totals.clamped_frames
                  << " discarded_wall_nanoseconds="
                  << clock_totals.clamped_nanoseconds << '\n';
    }
    if (frame_count != 0U) {
        const auto average_milliseconds = [](std::uint64_t total,
                                             std::uint64_t count) {
            return static_cast<double>(total) /
                static_cast<double>(count) / 1'000'000.0;
        };
        std::cout << std::fixed << std::setprecision(2)
                  << "drive_perf=frames=" << frame_count
                  << " avg_frame_ms="
                  << average_milliseconds(total_frame_nanoseconds, frame_count)
                  << " max_frame_ms="
                  << static_cast<double>(maximum_frame_nanoseconds) / 1'000'000.0
                  << " avg_scene_update_ms="
                  << average_milliseconds(total_scene_update_nanoseconds,
                                          scene_update_count)
                  << " max_scene_update_ms="
                  << static_cast<double>(maximum_scene_update_nanoseconds) /
                         1'000'000.0
                  << " avg_render_ms="
                  << average_milliseconds(total_render_nanoseconds, frame_count)
                  << " max_render_ms="
                  << static_cast<double>(maximum_render_nanoseconds) / 1'000'000.0
                  << '\n';
    }
    if (diagnostic_trace.is_open()) {
        diagnostic_trace.flush();
        if (!diagnostic_trace) {
            throw std::runtime_error("failed flushing drive diagnostic trace");
        }
        diagnostic_trace.close();
        std::cout << "drive_motion_trace="
                  << options.diagnostic_trace_path->string()
                  << " samples=" << motion_sample_count << '\n';
    }
    if (collect_diagnostics) {
        const auto drive_end = std::chrono::steady_clock::now();
        const auto session_wall_nanoseconds = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                drive_end - drive_start).count());
        const auto& totals = clock_totals;
        const double wall_seconds =
            static_cast<double>(session_wall_nanoseconds) / 1'000'000'000.0;
        const double simulation_seconds =
            static_cast<double>(total_simulation_steps) * active_step_seconds;
        std::cout << std::fixed << std::setprecision(3);
        if (options.playback_replay && !options.playback_live_clock) {
            std::cout << "drive_pacing_reference=mode=trace_paced_replay (clock counts are "
                         "hypothetical live-scheduler capacity, not dropped replay ticks)"
                      << " session_wall_s=" << wall_seconds
                      << " clock_input_wall_s="
                      << static_cast<double>(totals.wall_elapsed_nanoseconds) /
                             1'000'000'000.0
                      << " clock_accepted_s="
                      << static_cast<double>(totals.accepted_nanoseconds) /
                             1'000'000'000.0
                      << " frame_delta_clamped_s="
                      << static_cast<double>(totals.clamped_nanoseconds) /
                             1'000'000'000.0
                      << " available_steps=" << totals.available_steps
                      << " candidate_steps=" << totals.processed_steps
                      << " candidate_catch_up_drops="
                      << totals.catch_up_dropped_steps
                      << " candidate_clamp_lost_steps="
                      << totals.clamped_dropped_steps
                      << " simulation_steps=" << total_simulation_steps
                      << " simulated_s=" << simulation_seconds
                      << " wall_minus_simulated_s="
                      << wall_seconds - simulation_seconds << '\n';
        } else {
            std::cout << "drive_clock=mode=live_scheduler"
                      << " input_source="
                      << (options.playback_live_clock
                              ? "tick_indexed_trace" : "keyboard")
                      << " session_wall_s=" << wall_seconds
                      << " clock_input_wall_s="
                      << static_cast<double>(totals.wall_elapsed_nanoseconds) /
                             1'000'000'000.0
                      << " clock_accepted_s="
                      << static_cast<double>(totals.accepted_nanoseconds) /
                             1'000'000'000.0
                      << " frame_delta_clamped_s="
                      << static_cast<double>(totals.clamped_nanoseconds) /
                             1'000'000'000.0
                      << " available_steps=" << totals.available_steps
                      << " processed_steps=" << totals.processed_steps
                      << " catch_up_dropped_steps="
                      << totals.catch_up_dropped_steps
                      << " frame_delta_clamped_steps="
                      << totals.clamped_dropped_steps
                      << " clamped_frames=" << totals.clamped_frames
                      << " accounting_mismatches=" << totals.accounting_mismatches
                      << " clock_processed_steps=" << totals.processed_steps
                      << " simulation_steps=" << total_simulation_steps
                      << " simulated_s=" << simulation_seconds
                      << " wall_minus_simulated_s="
                      << wall_seconds - simulation_seconds << '\n';
        }
        print_latency_summary("loop_interval", interval_samples);
        print_latency_summary("simulation_step", simulation_step_samples);
        print_latency_summary("render", render_samples);
        print_latency_summary("scene_update", scene_update_samples);
        print_latency_summary("explicit_delay", explicit_delay_samples);
        std::cout << std::fixed << std::setprecision(6)
                  << "drive_simulation=steps=" << total_simulation_steps
                  << " avg_step_ms="
                  << (total_simulation_steps == 0U ? 0.0
                      : static_cast<double>(total_simulation_step_nanoseconds) /
                            static_cast<double>(total_simulation_steps) /
                            1'000'000.0)
                  << '\n'
                  << "drive_motion=steps=" << motion_sample_count
                  << " moving_steps=" << moving_sample_count
                  << " max_forward_velocity_heading_error_rad="
                  << maximum_forward_heading_error
                  << " max_reverse_velocity_heading_error_rad="
                  << maximum_reverse_heading_error
                  << " max_forward_midpoint_model_error_rad="
                  << maximum_forward_model_error
                  << " max_reverse_midpoint_model_error_rad="
                  << maximum_reverse_model_error << '\n';
    }
    if (options.playback_replay) {
        const bool complete = playback_ticks_processed ==
                              options.playback_replay->step_count;
        if (complete && !same_replay_state(
                state, expected_playback_result.final_state)) {
            throw std::runtime_error(
                "native replay playback final state disagrees with the portable replay");
        }
        std::cout << "replay_playback=steps=" << playback_ticks_processed
                  << " expected_steps=" << options.playback_replay->step_count
                  << " status=" << (complete ? "verified" : "interrupted")
                  << '\n';
    }
    if (options.record_trace_path) {
        replay.step_count = state.tick - replay.initial_state.tick;
        if (replay.checkpoints.empty() ||
            replay.checkpoints.back().tick != state.tick) {
            replay.checkpoints.push_back({state.tick, state, 0.0});
        }
        write_replay_file(*options.record_trace_path, replay);
        std::cout << "replay_trace=" << options.record_trace_path->string()
                  << " steps=" << replay.step_count
                  << " transitions=" << replay.input_transitions.size()
                  << " checkpoints=" << replay.checkpoints.size() << '\n';
    }
    return 0;
}

} // namespace mcr::app
