#pragma once

#include "mcr/simulation/vehicle_simulation.hpp"
#include "mcr/simulation/vehicle_replay.hpp"

#include <SDL3/SDL.h>

#include <filesystem>
#include <functional>
#include <optional>
#include <utility>

namespace mcr::app {

struct NativeLegacyDriveLoopCallbacks {
    std::function<void(const simulation::VehicleState&)> update_scene;
    std::function<void()> render;
    // Optional handler for non-driving key presses; returning true resets the
    // vehicle state and simulation clock (for example after course/car switch).
    std::function<bool(SDL_Keycode)> on_key_down;
    // Optional per-tick hook invoked after each 120 Hz step with the active
    // input and post-step tick counter.
    std::function<void(const simulation::VehicleInput&, std::uint64_t)> on_step;
    // Optional hook invoked when the user or replay resets the vehicle.
    std::function<void()> on_reset;
};

struct NativeLegacyDriveLoopOptions {
    std::optional<std::filesystem::path> record_trace_path;
    bool collect_diagnostics{};
    std::optional<std::filesystem::path> diagnostic_trace_path;
    std::optional<simulation::VehicleReplay> playback_replay;
    // When true, replay inputs run on the live fixed-step clock instead of
    // advancing a bounded batch per render frame.
    bool playback_live_clock{};
    simulation::VehicleParameters parameters{};
};

// Explicit legacy loop for VehicleState/VehicleReplay v2. The active --drive
// viewer uses run_native_original_drive_loop instead.
[[nodiscard]] int run_native_legacy_drive_loop(
    SDL_Window* window,
    NativeLegacyDriveLoopCallbacks callbacks,
    NativeLegacyDriveLoopOptions options = {});

// Source compatibility for pre-MCR-10 callers. This remains the legacy
// VehicleState loop and must not be used for OriginalVehicleState gameplay.
using NativeDriveLoopCallbacks = NativeLegacyDriveLoopCallbacks;
using NativeDriveLoopOptions = NativeLegacyDriveLoopOptions;
[[nodiscard]] inline int run_native_drive_loop(
    SDL_Window* window, NativeDriveLoopCallbacks callbacks,
    NativeDriveLoopOptions options = {}) {
    return run_native_legacy_drive_loop(window, std::move(callbacks),
                                        std::move(options));
}

} // namespace mcr::app
