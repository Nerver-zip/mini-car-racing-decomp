#pragma once

#include "mcr/simulation/vehicle_simulation.hpp"
#include "mcr/simulation/vehicle_replay.hpp"

#include <SDL3/SDL.h>

#include <filesystem>
#include <functional>
#include <optional>

namespace mcr::app {

struct NativeDriveLoopCallbacks {
    std::function<void(const simulation::VehicleState&)> update_scene;
    std::function<void()> render;
};

struct NativeDriveLoopOptions {
    std::optional<std::filesystem::path> record_trace_path;
    bool collect_diagnostics{};
    std::optional<std::filesystem::path> diagnostic_trace_path;
    std::optional<simulation::VehicleReplay> playback_replay;
    // When true, replay inputs run on the live fixed-step clock instead of
    // advancing a bounded batch per render frame.
    bool playback_live_clock{};
    simulation::VehicleParameters parameters{};
};

// SDL input and presentation policy for the interactive viewer. The vehicle
// step and replay remain in the graphics-free simulation library.
[[nodiscard]] int run_native_drive_loop(
    SDL_Window* window,
    NativeDriveLoopCallbacks callbacks,
    NativeDriveLoopOptions options = {});

} // namespace mcr::app
