#include "mcr/app/native_drive_loop.hpp"

#include "mcr/simulation/vehicle_replay.hpp"
#include "mcr/simulation/vehicle_replay_codec.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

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

} // namespace

int run_native_drive_loop(SDL_Window* window,
                          NativeDriveLoopCallbacks callbacks,
                          NativeDriveLoopOptions options) {
    if (window == nullptr || !callbacks.update_scene || !callbacks.render) {
        throw std::invalid_argument("native drive loop requires a window and callbacks");
    }

    constexpr double fixed_step_seconds = 1.0 / simulation::kObservedUpdateFrequencyHz;
    simulation::VehicleState state = simulation::canonical_vehicle_state();
    simulation::VehicleReplay replay;
    replay.initial_state = state;
    replay.parameters = options.parameters;
    replay.fixed_step_seconds = fixed_step_seconds;

    simulation::FixedStepClock clock;
    std::array<bool, control_key_count> pressed{};
    simulation::VehicleInput applied_input{};
    auto previous_frame = std::chrono::steady_clock::now();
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

    const auto initial_scene_update_start = std::chrono::steady_clock::now();
    callbacks.update_scene(state);
    const auto initial_scene_update_nanoseconds = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - initial_scene_update_start).count());
    total_scene_update_nanoseconds += initial_scene_update_nanoseconds;
    maximum_scene_update_nanoseconds = initial_scene_update_nanoseconds;
    ++scene_update_count;
    std::cout << "drive_controls=W/Up accelerate; S/Down brake then reverse; "
                 "A/Left steer left; D/Right steer right; R reset; Esc exit\n"
              << "drive_model=deterministic 120 Hz, inferred parameters; "
                 "press keys only while this window is focused\n";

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
                } else if (event.key.key == SDLK_R && !event.key.repeat) {
                    simulation::reset_vehicle(state);
                    replay.initial_state = state;
                    replay.input_transitions.clear();
                    replay.checkpoints.clear();
                    clock.reset();
                    pressed.fill(false);
                    applied_input = {};
                    previous_frame = std::chrono::steady_clock::now();
                    scene_changed = true;
                } else if (!event.key.repeat) {
                    (void)set_control_key(pressed, event.key.key, true);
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

        const auto pending_input = make_input(pressed);
        for (std::uint32_t step = 0U; step < clock_result.steps; ++step) {
            if (!same_input(pending_input, applied_input)) {
                replay.input_transitions.push_back(
                    {state.tick, pending_input});
                applied_input = pending_input;
            }
            if (!simulation::simulate_vehicle_step(
                    state, applied_input, fixed_step_seconds,
                    options.parameters)) {
                throw std::runtime_error("vehicle simulation rejected a fixed step");
            }
            if (options.record_trace_path && state.tick % 120U == 0U) {
                replay.checkpoints.push_back({state.tick, state, 0.0});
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
        // Keep the software scanline renderer from spinning at an unbounded
        // presentation rate. Simulation remains fixed-step and can process
        // several updates between these approximately 60 Hz frames.
        SDL_Delay(15U);
    }

    if (total_dropped_steps != 0U) {
        std::cerr << "drive_clock=total_dropped_fixed_steps="
                  << total_dropped_steps
                  << " after bounded frame stalls\n";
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
