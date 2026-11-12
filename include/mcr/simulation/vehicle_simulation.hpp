#pragma once

#include <cstdint>

namespace mcr::simulation {

// The pinned executable's race loop requests 120 updates per second. This is
// an observed timing target; the movement model below remains an approximation.
inline constexpr double kObservedUpdateFrequencyHz = 120.0;

struct VehicleInput {
    // Throttle and brake are normalized to [0, 1]; steering is in [-1, 1]
    // with positive values turning left.
    double throttle{};
    double brake_or_reverse{};
    double steering{};
};

struct VehicleState {
    // These are reconstructed plane coordinates. They are not the original
    // runtime's +0x6f8/+0x700 coordinates or the DAT raster-camera arguments.
    double map_x_units{};
    double map_y_units{};
    double heading_radians{};
    double forward_speed_units_per_second{};
    double steering_angle_radians{};
    double wheel_rotation_radians{};
    std::uint64_t tick{};
};

struct VehicleParameters {
    // Movement coefficients are analyst-selected. Lengths and speeds use the
    // reconstructed plane's units; wheelbase and wheel radius are inferred
    // source-unit-consistent estimates from DAT 261 and its captured A1
    // matrix, using the 4 px/map-unit raster scale for wheelbase; pending
    // original runtime calibration.
    double forward_acceleration{5.0};
    double reverse_acceleration{2.5};
    double braking_deceleration{10.0};
    double rolling_resistance{0.35};
    double speed_drag{0.025};
    double maximum_forward_speed{22.0};
    double maximum_reverse_speed{6.0};
    double maximum_steering_angle_radians{0.35};
    double steering_response_per_second{3.5};
    double wheelbase_units{8.7593};
    double wheel_radius_units{1.0094};
    double reverse_transition_speed{0.25};
};

class FixedStepClock {
public:
    static constexpr std::int64_t maximum_frame_delta_nanoseconds =
        250'000'000;
    // The finite catch-up bound exactly covers the capped elapsed interval at
    // the observed 120 Hz update rate; time beyond the 250 ms frame cap is
    // still explicitly discarded and reported.
    static constexpr std::uint32_t maximum_steps_per_frame =
        static_cast<std::uint32_t>(
            (maximum_frame_delta_nanoseconds *
                 static_cast<std::int64_t>(kObservedUpdateFrequencyHz) +
             999'999'999LL) /
            1'000'000'000LL);

    struct AdvanceResult {
        std::uint32_t steps{};
        std::uint64_t dropped_steps{};
        double interpolation_fraction{};
        bool frame_delta_clamped{};
        bool invalid_elapsed{};
    };

    // Converts monotonic elapsed nanoseconds into bounded fixed simulation
    // steps. The integer accumulator uses 120 units per nanosecond and 1e9
    // units per step, avoiding per-render-frame timestep scaling.
    [[nodiscard]] AdvanceResult advance(
        std::int64_t elapsed_nanoseconds) noexcept;
    void reset() noexcept;

private:
    std::uint64_t accumulator_units_{};
};

[[nodiscard]] VehicleInput clamp_vehicle_input(VehicleInput input) noexcept;
[[nodiscard]] VehicleState canonical_vehicle_state() noexcept;
void reset_vehicle(VehicleState& state) noexcept;

// Advances one deterministic simulation step. Invalid time, controls, or
// parameters leave state untouched and return false.
[[nodiscard]] bool simulate_vehicle_step(
    VehicleState& state,
    VehicleInput input,
    double timestep_seconds,
    const VehicleParameters& parameters = {}) noexcept;

[[nodiscard]] double normalize_heading(double heading_radians) noexcept;

} // namespace mcr::simulation
