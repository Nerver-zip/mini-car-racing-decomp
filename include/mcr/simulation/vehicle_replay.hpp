#pragma once

#include "mcr/simulation/vehicle_simulation.hpp"

#include <cstdint>
#include <vector>

namespace mcr::simulation {

struct VehicleReplayInputTransition {
    // The input becomes active immediately before this tick is simulated.
    std::uint64_t tick{};
    VehicleInput input{};
};

struct VehicleReplayResetEvent {
    // Reset vehicle kinematics at this session-tick boundary. A final-boundary
    // reset is applied after the last step. The tick remains monotonic.
    std::uint64_t tick{};
};

struct VehicleReplayCheckpoint {
    // State after all steps up to this tick have completed.
    std::uint64_t tick{};
    VehicleState expected_state{};
    double absolute_tolerance{};
};

struct VehicleReplay {
    static constexpr std::uint32_t current_format_version = 2U;
    static constexpr std::uint32_t current_simulation_version = 1U;

    std::uint32_t format_version{current_format_version};
    std::uint32_t simulation_version{current_simulation_version};
    VehicleState initial_state{};
    VehicleParameters parameters{};
    double fixed_step_seconds{1.0 / kObservedUpdateFrequencyHz};
    std::uint64_t step_count{};
    std::vector<VehicleReplayResetEvent> reset_events;
    std::vector<VehicleReplayInputTransition> input_transitions;
    std::vector<VehicleReplayCheckpoint> checkpoints;
};

enum class VehicleReplayError : std::uint8_t {
    none,
    unsupported_version,
    invalid_step_count,
    invalid_timestep,
    invalid_transition_order,
    transition_out_of_range,
    invalid_reset_order,
    reset_out_of_range,
    invalid_checkpoint_order,
    checkpoint_out_of_range,
    step_failed,
    checkpoint_mismatch,
};

struct VehicleReplayResult {
    VehicleReplayError error{VehicleReplayError::none};
    VehicleState final_state{};
    std::uint64_t failure_tick{};

    [[nodiscard]] constexpr explicit operator bool() const noexcept {
        return error == VehicleReplayError::none;
    }
};

// Runs a tick-indexed input replay without clocks, files, or graphics.
[[nodiscard]] VehicleReplayResult run_vehicle_replay(
    const VehicleReplay& replay) noexcept;

} // namespace mcr::simulation
