#include "mcr/simulation/deterministic_math.hpp"
#include "mcr/simulation/vehicle_simulation.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mcr::simulation {
namespace {

[[nodiscard]] bool finite_state(const VehicleState& state) noexcept {
    return std::isfinite(state.map_x_units) &&
           std::isfinite(state.map_y_units) &&
           std::isfinite(state.heading_radians) &&
           std::isfinite(state.forward_speed_units_per_second) &&
           std::isfinite(state.steering_angle_radians) &&
           std::isfinite(state.wheel_rotation_radians);
}

[[nodiscard]] bool valid_parameters(const VehicleParameters& p) noexcept {
    return std::isfinite(p.forward_acceleration) &&
           p.forward_acceleration > 0.0 &&
           std::isfinite(p.reverse_acceleration) &&
           p.reverse_acceleration > 0.0 &&
           std::isfinite(p.braking_deceleration) &&
           p.braking_deceleration > 0.0 &&
           std::isfinite(p.rolling_resistance) &&
           p.rolling_resistance >= 0.0 &&
           std::isfinite(p.speed_drag) && p.speed_drag >= 0.0 &&
           std::isfinite(p.maximum_forward_speed) &&
           p.maximum_forward_speed > 0.0 &&
           std::isfinite(p.maximum_reverse_speed) &&
           p.maximum_reverse_speed > 0.0 &&
           std::isfinite(p.maximum_steering_angle_radians) &&
           p.maximum_steering_angle_radians > 0.0 &&
           std::isfinite(p.steering_response_per_second) &&
           p.steering_response_per_second > 0.0 &&
           std::isfinite(p.wheelbase_units) && p.wheelbase_units > 0.0 &&
           std::isfinite(p.wheel_radius_units) && p.wheel_radius_units > 0.0 &&
           std::isfinite(p.reverse_transition_speed) &&
           p.reverse_transition_speed >= 0.0;
}

[[nodiscard]] double approach_zero(double value, double amount) noexcept {
    if (value > amount) return value - amount;
    if (value < -amount) return value + amount;
    return 0.0;
}

} // namespace

FixedStepClock::AdvanceResult FixedStepClock::advance(
    std::int64_t elapsed_nanoseconds) noexcept {
    AdvanceResult result;
    constexpr std::uint64_t units_per_step = 1'000'000'000ULL;
    if (elapsed_nanoseconds < 0) {
        result.invalid_elapsed = true;
        result.interpolation_fraction =
            static_cast<double>(accumulator_units_) /
            static_cast<double>(units_per_step);
        return result;
    }

    const auto accepted_nanoseconds = std::min<std::int64_t>(
        elapsed_nanoseconds, maximum_frame_delta_nanoseconds);
    result.frame_delta_clamped =
        elapsed_nanoseconds > maximum_frame_delta_nanoseconds;
    accumulator_units_ +=
        static_cast<std::uint64_t>(accepted_nanoseconds) *
        static_cast<std::uint64_t>(kObservedUpdateFrequencyHz);

    const auto available_steps = accumulator_units_ / units_per_step;
    result.steps = static_cast<std::uint32_t>(std::min<std::uint64_t>(
        available_steps, maximum_steps_per_frame));
    accumulator_units_ -=
        static_cast<std::uint64_t>(result.steps) * units_per_step;

    // If a stall produced more work than the per-frame bound, discard complete
    // steps and keep only the fractional remainder. This is an explicit
    // responsiveness policy, not original-game behavior.
    if (accumulator_units_ >= units_per_step) {
        result.dropped_steps = accumulator_units_ / units_per_step;
        accumulator_units_ %= units_per_step;
    }
    result.interpolation_fraction =
        static_cast<double>(accumulator_units_) /
        static_cast<double>(units_per_step);
    return result;
}

void FixedStepClock::reset() noexcept {
    accumulator_units_ = 0U;
}

VehicleInput clamp_vehicle_input(VehicleInput input) noexcept {
    if (!std::isfinite(input.throttle)) input.throttle = 0.0;
    if (!std::isfinite(input.brake_or_reverse)) input.brake_or_reverse = 0.0;
    if (!std::isfinite(input.steering)) input.steering = 0.0;
    input.throttle = std::clamp(input.throttle, 0.0, 1.0);
    input.brake_or_reverse = std::clamp(input.brake_or_reverse, 0.0, 1.0);
    input.steering = std::clamp(input.steering, -1.0, 1.0);
    return input;
}

VehicleState canonical_vehicle_state() noexcept {
    return {};
}

void reset_vehicle(VehicleState& state) noexcept {
    state = canonical_vehicle_state();
}

double normalize_heading(double heading_radians) noexcept {
    if (!std::isfinite(heading_radians)) return 0.0;
    return std::remainder(heading_radians, 2.0 * std::numbers::pi);
}

bool simulate_vehicle_step(
    VehicleState& state,
    VehicleInput requested_input,
    double timestep_seconds,
    const VehicleParameters& parameters) noexcept {
    if (!finite_state(state) || !valid_parameters(parameters) ||
        !std::isfinite(timestep_seconds) || timestep_seconds <= 0.0 ||
        !std::isfinite(requested_input.throttle) ||
        !std::isfinite(requested_input.brake_or_reverse) ||
        !std::isfinite(requested_input.steering)) {
        return false;
    }

    const VehicleInput input = clamp_vehicle_input(requested_input);
    VehicleState next = state;

    const double target_steering =
        input.steering * parameters.maximum_steering_angle_radians;
    const double steering_delta = target_steering - next.steering_angle_radians;
    const double maximum_steering_change =
        parameters.steering_response_per_second * timestep_seconds;
    next.steering_angle_radians += std::clamp(
        steering_delta, -maximum_steering_change, maximum_steering_change);

    double speed = next.forward_speed_units_per_second;
    if (input.brake_or_reverse > 0.0) {
        if (speed > parameters.reverse_transition_speed) {
            speed = approach_zero(
                speed,
                parameters.braking_deceleration * input.brake_or_reverse *
                    timestep_seconds);
        } else {
            const double reverse_delta = parameters.reverse_acceleration *
                input.brake_or_reverse * timestep_seconds;
            speed = std::max(-parameters.maximum_reverse_speed, speed - reverse_delta);
        }
    } else if (input.throttle > 0.0) {
        if (speed < -parameters.reverse_transition_speed) {
            speed = approach_zero(
                speed,
                parameters.braking_deceleration * input.throttle *
                    timestep_seconds);
        } else {
            speed += parameters.forward_acceleration * input.throttle *
                     timestep_seconds;
            speed = std::min(speed, parameters.maximum_forward_speed);
        }
    } else {
        const double coast_deceleration = parameters.rolling_resistance +
            parameters.speed_drag * std::abs(speed);
        speed = approach_zero(speed, coast_deceleration * timestep_seconds);
    }

    if (std::abs(speed) <= parameters.reverse_transition_speed &&
        input.brake_or_reverse == 0.0 && input.throttle == 0.0) {
        speed = 0.0;
    }
    next.forward_speed_units_per_second = speed;

    const double yaw_rate = speed * dmath::tan(next.steering_angle_radians) /
                            parameters.wheelbase_units;
    const double heading_delta = yaw_rate * timestep_seconds;
    const double midpoint_heading = next.heading_radians + heading_delta * 0.5;
    next.map_x_units += dmath::cos(midpoint_heading) * speed * timestep_seconds;
    next.map_y_units += dmath::sin(midpoint_heading) * speed * timestep_seconds;
    next.heading_radians = normalize_heading(next.heading_radians + heading_delta);
    next.wheel_rotation_radians = normalize_heading(
        next.wheel_rotation_radians +
        speed * timestep_seconds / parameters.wheel_radius_units);
    ++next.tick;

    if (!finite_state(next)) return false;
    state = next;
    return true;
}

} // namespace mcr::simulation
