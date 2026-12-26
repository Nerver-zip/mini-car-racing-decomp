#pragma once

#include "fun.hpp"
#include "lan_forecast.hpp"
#include "replay.hpp"
#include "runtime.hpp"
#include "tick_times.hpp"

#include "mcr/app/haptics.hpp"
#include "mcr/app/player_vehicle_input.hpp"
#include "mcr/simulation/vehicle_simulation.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <limits>

namespace mcr::app::drive {

// One window, one active race, one clock. Only the frame loop decides when
// to sample the clock, stop a step batch, publish a scene and draw it.
class DriveLoop {
  public:
    DriveLoop(SDL_Window *window, Runtime &race);
    ~DriveLoop() { stop_haptics(); }
    NativeOriginalDriveLoopExit run();
    [[nodiscard]] const GamepadDeviceSnapshot *gamepad_device_for_row(std::size_t row) const noexcept;
    [[nodiscard]] GamepadCommands gamepad_commands_for_row(std::size_t row) const noexcept;
    // Keyboard and controller combined with this player's enabled analog
    // features, the same resolution used offline (LAN protocol 3 quantizes it).
    [[nodiscard]] PlayerVehicleInput player_input_for_row(
        std::size_t row, simulation::OriginalVehicleInput digital) const noexcept;

  private:
    using FrameTime = std::chrono::steady_clock::time_point;
    SDL_Window *window;
    Runtime &race;
    FunRace fun;
    Replay replay;
    simulation::FixedStepClock clock;
    FrameTime previous_frame;
    FrameTime start_time;
    std::uint64_t scene_updates{};
    std::uint64_t rendered_frames{};
    std::uint64_t review_attempt_tick{};
    std::size_t review_input_cursor{};
    simulation::OriginalVehicleInput review_playback_input{};
    bool review_attempt_open{};
    bool review_has_gamepad_input{};
    double review_last_frame_ms{};
    void review_begin_attempt();
    void review_end_attempt(const char *outcome, std::int32_t finish_ticks = 0);
    NativeOriginalDriveLoopExit drive_exit = NativeOriginalDriveLoopExit::window_closed;
    bool running = true;
    bool context_changes_allowed{};
    bool bound_keys{};
    bool gamepad_focused{true};
    std::array<GamepadDriveState, 4U> gamepad_inputs{};
    void reset_gamepads() noexcept;

    // Deterministic playback keeps an independent Time Trial car for the HUD.
    simulation::OriginalVehicleState hud_shadow_state = race.context.initial_state;
    bool hud_shadow_initialized = false;
    bool hud_shadow_authoritative = false;
    std::optional<simulation::TimeTrialSession> trial;

    std::optional<simulation::RaceDrivers> versus;
    std::optional<simulation::FunDrivers> arena;
    [[nodiscard]] simulation::VehicleFleet *fleet() {
        if (arena)
            return &*arena;
        return versus ? &*versus : nullptr;
    }
    void start_arena();
    void publish_arena();
    void show(const simulation::RaceDrivers &grid);
    void show(const simulation::FunDrivers &grid);
    // Playing windows that were missed long ago: their sounds are stale.
    bool catching_up{};
    std::optional<LanForecast> forecast;
    void publish_objects(const simulation::VehicleFleet &grid, std::size_t local_row);
    void grid_effects(const simulation::VehicleFleet &grid);
    std::array<simulation::RaceRequest, 8> race_inputs{};
    bool log_versus{};
    bool log_commands{};
    simulation::FunVehicleCollisionReport contacts;
    TickTimes times;

    struct HapticOutput {
        RaceHaptics mixer;
        std::string device;
        std::int32_t instance{-1};
        bool playing{};
    };
    std::array<HapticOutput, 8> haptics{};
    bool log_gamepads{};
    void trace_controller_inputs();
    void update_haptics();
    void stop_haptics() noexcept;

    void poll_events();
    void poll_gamepads();
    void key_down(const SDL_KeyboardEvent &key);
    void key_up(const SDL_KeyboardEvent &key);
    void pause();
    void close_window();
    void change_context(SDL_Keycode key);
    bool drive_key(const SDL_KeyboardEvent &key, bool pressed);
    simulation::OriginalVehicleInput read_controls() const noexcept;
    [[nodiscard]] std::size_t gamepad_seat_for_row(std::size_t row) const noexcept;
    void reset_active_session();
    void reset_clock();

    void advance_frame(FrameTime frame_time);
    [[nodiscard]] bool step_once(simulation::OriginalVehicleInput input);
    void update_trial(const simulation::OriginalVehicleInput &input);
    void observe_tick();
    NativeOriginalDriveLoopExit run_network();
    void sample_offline_grid(simulation::OriginalVehicleInput &input);
    void start_versus();
    void publish_versus();
    void step_versus(simulation::OriginalVehicleInput &input);

    const simulation::OriginalVehicleState &presentation_state() const noexcept {
        return hud_shadow_authoritative ? hud_shadow_state : race.state;
    }
    void publish_scene();
    void update_title(FrameTime frame_time);
    void render();
    [[nodiscard]] bool finish_race();
};

} // namespace mcr::app::drive
