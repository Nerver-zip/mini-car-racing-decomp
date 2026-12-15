#pragma once

#include "fun.hpp"
#include "replay.hpp"
#include "runtime.hpp"

#include "mcr/simulation/vehicle_simulation.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>

namespace mcr::app::drive {

// One window, one active race, one clock. Only the frame loop decides when
// to sample the clock, stop a step batch, publish a scene and draw it.
class DriveLoop {
  public:
    DriveLoop(SDL_Window *window, Runtime &race);
    NativeOriginalDriveLoopExit run();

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
    NativeOriginalDriveLoopExit drive_exit = NativeOriginalDriveLoopExit::window_closed;
    bool running = true;
    bool context_changes_allowed{};
    bool bound_keys{};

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
    void publish_objects(const simulation::VehicleFleet &grid, std::size_t local_row);
    void grid_effects(const simulation::VehicleFleet &grid);
    std::array<simulation::RaceRequest, 8> race_inputs{};
    bool log_versus{};
    bool log_commands{};
    simulation::FunVehicleCollisionReport contacts;

    void poll_events();
    void key_down(const SDL_KeyboardEvent &key);
    void key_up(const SDL_KeyboardEvent &key);
    void pause();
    void change_context(SDL_Keycode key);
    bool drive_key(const SDL_KeyboardEvent &key, bool pressed);
    simulation::OriginalVehicleInput read_controls() const noexcept;
    void reset_active_session();
    void reset_clock();

    void advance_frame(FrameTime frame_time);
    [[nodiscard]] bool step_once(simulation::OriginalVehicleInput input);
    void update_trial(const simulation::OriginalVehicleInput &input);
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
