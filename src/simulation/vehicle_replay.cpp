#include "mcr/simulation/vehicle_replay.hpp"

#include <cmath>
#include <limits>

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

[[nodiscard]] bool matches_checkpoint(
    const VehicleState& actual,
    const VehicleReplayCheckpoint& checkpoint) noexcept {
    const auto close = [tolerance = checkpoint.absolute_tolerance](
                           double actual_value, double expected_value) {
        return std::isfinite(actual_value) && std::isfinite(expected_value) &&
               std::abs(actual_value - expected_value) <= tolerance;
    };
    return actual.tick == checkpoint.expected_state.tick &&
           actual.tick == checkpoint.tick &&
           close(actual.map_x_units, checkpoint.expected_state.map_x_units) &&
           close(actual.map_y_units, checkpoint.expected_state.map_y_units) &&
           close(actual.heading_radians,
                 checkpoint.expected_state.heading_radians) &&
           close(actual.forward_speed_units_per_second,
                 checkpoint.expected_state.forward_speed_units_per_second) &&
           close(actual.steering_angle_radians,
                 checkpoint.expected_state.steering_angle_radians) &&
           close(actual.wheel_rotation_radians,
                 checkpoint.expected_state.wheel_rotation_radians);
}

} // namespace

VehicleReplayResult run_vehicle_replay(const VehicleReplay& replay) noexcept {
    VehicleReplayResult result;
    result.final_state = replay.initial_state;
    const bool supported_format = replay.format_version == 1U ||
        replay.format_version == VehicleReplay::current_format_version;
    if (!supported_format ||
        replay.simulation_version !=
            VehicleReplay::current_simulation_version) {
        result.error = VehicleReplayError::unsupported_version;
        return result;
    }
    if (replay.format_version == 1U && !replay.reset_events.empty()) {
        result.error = VehicleReplayError::unsupported_version;
        return result;
    }
    if (!std::isfinite(replay.fixed_step_seconds) ||
        replay.fixed_step_seconds <= 0.0) {
        result.error = VehicleReplayError::invalid_timestep;
        return result;
    }
    if (!finite_state(replay.initial_state) ||
        replay.step_count > std::numeric_limits<std::uint64_t>::max() -
                                replay.initial_state.tick) {
        result.error = VehicleReplayError::invalid_step_count;
        return result;
    }

    const auto final_tick = replay.initial_state.tick + replay.step_count;
    auto previous_reset_tick = replay.initial_state.tick;
    bool first_reset = true;
    for (const auto& reset : replay.reset_events) {
        if (reset.tick < replay.initial_state.tick || reset.tick > final_tick) {
            result.error = VehicleReplayError::reset_out_of_range;
            result.failure_tick = reset.tick;
            return result;
        }
        if (!first_reset && reset.tick <= previous_reset_tick) {
            result.error = VehicleReplayError::invalid_reset_order;
            result.failure_tick = reset.tick;
            return result;
        }
        previous_reset_tick = reset.tick;
        first_reset = false;
    }

    auto previous_transition_tick = replay.initial_state.tick;
    bool first_transition = true;
    for (const auto& transition : replay.input_transitions) {
        if (transition.tick < replay.initial_state.tick ||
            transition.tick >= final_tick) {
            result.error = VehicleReplayError::transition_out_of_range;
            result.failure_tick = transition.tick;
            return result;
        }
        if (!first_transition && transition.tick <= previous_transition_tick) {
            result.error = VehicleReplayError::invalid_transition_order;
            result.failure_tick = transition.tick;
            return result;
        }
        if (!std::isfinite(transition.input.throttle) ||
            !std::isfinite(transition.input.brake_or_reverse) ||
            !std::isfinite(transition.input.steering)) {
            result.error = VehicleReplayError::step_failed;
            result.failure_tick = transition.tick;
            return result;
        }
        previous_transition_tick = transition.tick;
        first_transition = false;
    }

    auto previous_checkpoint_tick = replay.initial_state.tick;
    bool first_checkpoint = true;
    for (const auto& checkpoint : replay.checkpoints) {
        if (!std::isfinite(checkpoint.absolute_tolerance) ||
            checkpoint.absolute_tolerance < 0.0) {
            result.error = VehicleReplayError::checkpoint_mismatch;
            result.failure_tick = checkpoint.tick;
            return result;
        }
        if (checkpoint.tick < replay.initial_state.tick ||
            checkpoint.tick > final_tick) {
            result.error = VehicleReplayError::checkpoint_out_of_range;
            result.failure_tick = checkpoint.tick;
            return result;
        }
        if (!first_checkpoint && checkpoint.tick <= previous_checkpoint_tick) {
            result.error = VehicleReplayError::invalid_checkpoint_order;
            result.failure_tick = checkpoint.tick;
            return result;
        }
        previous_checkpoint_tick = checkpoint.tick;
        first_checkpoint = false;
    }

    VehicleInput current_input{};
    std::size_t transition_index = 0U;
    std::size_t reset_index = 0U;
    std::size_t checkpoint_index = 0U;
    const auto apply_resets_at_current_tick = [&]() {
        while (reset_index < replay.reset_events.size() &&
               replay.reset_events[reset_index].tick == result.final_state.tick) {
            const auto session_tick = result.final_state.tick;
            reset_vehicle(result.final_state);
            result.final_state.tick = session_tick;
            current_input = {};
            ++reset_index;
        }
    };
    const auto check_checkpoint_at_current_tick = [&]() {
        if (checkpoint_index < replay.checkpoints.size() &&
            replay.checkpoints[checkpoint_index].tick ==
                result.final_state.tick) {
            const auto& checkpoint = replay.checkpoints[checkpoint_index];
            if (!matches_checkpoint(result.final_state, checkpoint)) {
                result.error = VehicleReplayError::checkpoint_mismatch;
                result.failure_tick = result.final_state.tick;
                return false;
            }
            ++checkpoint_index;
        }
        return true;
    };

    apply_resets_at_current_tick();
    if (!check_checkpoint_at_current_tick()) return result;

    while (result.final_state.tick < final_tick) {
        while (transition_index < replay.input_transitions.size() &&
               replay.input_transitions[transition_index].tick ==
                   result.final_state.tick) {
            current_input = replay.input_transitions[transition_index].input;
            ++transition_index;
        }
        if (!simulate_vehicle_step(result.final_state, current_input,
                                   replay.fixed_step_seconds,
                                   replay.parameters)) {
            result.error = VehicleReplayError::step_failed;
            result.failure_tick = result.final_state.tick;
            return result;
        }
        apply_resets_at_current_tick();
        if (!check_checkpoint_at_current_tick()) return result;
    }
    return result;
}

} // namespace mcr::simulation
