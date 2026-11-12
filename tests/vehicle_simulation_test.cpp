#include "mcr/simulation/vehicle_simulation.hpp"
#include "mcr/simulation/vehicle_replay.hpp"
#include "mcr/simulation/vehicle_replay_codec.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <vector>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

bool same_state(const mcr::simulation::VehicleState& left,
                const mcr::simulation::VehicleState& right) {
    return left.map_x_units == right.map_x_units &&
           left.map_y_units == right.map_y_units &&
           left.heading_radians == right.heading_radians &&
           left.forward_speed_units_per_second ==
               right.forward_speed_units_per_second &&
           left.steering_angle_radians == right.steering_angle_radians &&
           left.wheel_rotation_radians == right.wheel_rotation_radians &&
           left.tick == right.tick;
}

using namespace mcr::simulation;

void test_no_input_and_invalid_steps() {
    VehicleState state = canonical_vehicle_state();
    require(simulate_vehicle_step(state, {}, 1.0 / 120.0),
            "no-input fixed step failed");
    require(same_state(state, VehicleState{.tick = 1}),
            "a stationary vehicle moved without input");

    const VehicleState before = state;
    require(!simulate_vehicle_step(
                state, {}, std::numeric_limits<double>::infinity()),
            "infinite timestep was accepted");
    require(same_state(state, before), "invalid step changed vehicle state");
}

void test_acceleration_and_speed_limit() {
    VehicleState state;
    for (int tick = 0; tick < 120; ++tick) {
        require(simulate_vehicle_step(state, {.throttle = 1.0}, 1.0 / 120.0),
                "acceleration step failed");
    }
    require(state.forward_speed_units_per_second > 4.9,
            "held throttle did not accelerate continuously");
    require(state.map_x_units > 2.0,
            "accelerating vehicle did not move along its heading");

    for (int tick = 0; tick < 1200; ++tick) {
        require(simulate_vehicle_step(state, {.throttle = 1.0}, 1.0 / 120.0),
                "speed-limit step failed");
    }
    require(state.forward_speed_units_per_second == 22.0,
            "forward speed limit was not enforced");
}

void test_coasting_and_braking() {
    VehicleState coast;
    coast.forward_speed_units_per_second = 12.0;
    VehicleState brake = coast;
    for (int tick = 0; tick < 120; ++tick) {
        require(simulate_vehicle_step(coast, {}, 1.0 / 120.0),
                "coasting step failed");
        require(simulate_vehicle_step(
                    brake, {.brake_or_reverse = 1.0}, 1.0 / 120.0),
                "braking step failed");
    }
    require(coast.forward_speed_units_per_second < 12.0 &&
                coast.forward_speed_units_per_second > 10.0,
            "released throttle did not coast down gradually");
    require(brake.forward_speed_units_per_second <
                coast.forward_speed_units_per_second,
            "braking did not decelerate faster than coasting");
}

void test_reverse_and_transition() {
    VehicleState state;
    for (int tick = 0; tick < 240; ++tick) {
        require(simulate_vehicle_step(
                    state, {.brake_or_reverse = 1.0}, 1.0 / 120.0),
                "reverse step failed");
    }
    require(state.forward_speed_units_per_second < -4.9,
            "brake/reverse input did not engage reverse after stopping");
    require(state.forward_speed_units_per_second >= -6.0,
            "reverse speed limit was exceeded");
    require(state.map_x_units < 0.0,
            "reverse travel did not follow the negative forward direction");

    const double reverse_speed = state.forward_speed_units_per_second;
    require(simulate_vehicle_step(state, {.throttle = 1.0}, 1.0 / 120.0),
            "reverse-to-forward transition step failed");
    require(state.forward_speed_units_per_second > reverse_speed,
            "throttle did not brake reverse motion toward forward travel");
}

void test_steering_and_recovery() {
    VehicleState left;
    VehicleState right;
    left.forward_speed_units_per_second = 8.0;
    right.forward_speed_units_per_second = 8.0;
    for (int tick = 0; tick < 120; ++tick) {
        require(simulate_vehicle_step(left, {.steering = 1.0}, 1.0 / 120.0),
                "left steering step failed");
        require(simulate_vehicle_step(right, {.steering = -1.0}, 1.0 / 120.0),
                "right steering step failed");
    }
    require(left.heading_radians > 0.0 && left.map_y_units > 0.0,
            "left steering did not turn the trajectory left");
    require(right.heading_radians < 0.0 && right.map_y_units < 0.0,
            "right steering did not turn the trajectory right");

    const double steering_before_release = left.steering_angle_radians;
    for (int tick = 0; tick < 120; ++tick) {
        require(simulate_vehicle_step(left, {}, 1.0 / 120.0),
                "steering recovery step failed");
    }
    require(std::abs(left.steering_angle_radians) < steering_before_release,
            "released steering did not recover toward center");
}

void test_deterministic_repetition_and_reset() {
    VehicleState first;
    VehicleState second;
    constexpr double step = 1.0 / 120.0;
    for (int tick = 0; tick < 900; ++tick) {
        VehicleInput input{};
        if (tick < 300) input.throttle = 1.0;
        if (tick >= 120 && tick < 540) input.steering = 0.6;
        if (tick >= 600 && tick < 720) input.brake_or_reverse = 1.0;
        require(simulate_vehicle_step(first, input, step),
                "first deterministic sequence failed");
        require(simulate_vehicle_step(second, input, step),
                "second deterministic sequence failed");
    }
    require(same_state(first, second),
            "identical fixed-step input sequences diverged");

    reset_vehicle(first);
    require(same_state(first, canonical_vehicle_state()),
            "reset did not restore the canonical state");
}

void test_heading_normalization_and_input_clamping() {
    require(normalize_heading(9.0 * 3.14159265358979323846) <=
                3.14159265358979323846,
            "heading normalization exceeded pi");
    const VehicleInput input = clamp_vehicle_input(
        {.throttle = 4.0, .brake_or_reverse = -2.0, .steering = -4.0});
    require(input.throttle == 1.0 && input.brake_or_reverse == 0.0 &&
                input.steering == -1.0,
            "input clamping produced an invalid normalized control");
}

void test_fixed_step_clock_is_render_schedule_independent() {
    const auto run_schedule = [](std::uint32_t frame_count,
                                 std::uint32_t longer_frame_count,
                                 std::int64_t shorter_frame_nanoseconds,
                                 std::int64_t longer_frame_nanoseconds) {
        FixedStepClock clock;
        VehicleState state;
        for (std::uint32_t frame = 0; frame < frame_count; ++frame) {
            const auto elapsed = frame < longer_frame_count
                ? longer_frame_nanoseconds : shorter_frame_nanoseconds;
            const auto advance = clock.advance(elapsed);
            require(!advance.frame_delta_clamped &&
                        advance.dropped_steps == 0U,
                    "ordinary render schedule dropped fixed steps");
            for (std::uint32_t step = 0; step < advance.steps; ++step) {
                const auto tick = state.tick;
                const VehicleInput input{
                    .throttle = tick < 60U ? 1.0 : 0.0,
                    .steering = tick >= 30U && tick < 90U ? 0.5 : 0.0,
                };
                require(simulate_vehicle_step(state, input, 1.0 / 120.0),
                        "render-schedule simulation step failed");
            }
        }
        return state;
    };

    // Both schedules sum to exactly one second: 60 Hz and 144 Hz.
    const auto at_60_hz = run_schedule(60U, 40U, 16'666'666, 16'666'667);
    const auto at_144_hz = run_schedule(144U, 64U, 6'944'444, 6'944'445);
    require(at_60_hz.tick == 120U && at_144_hz.tick == 120U,
            "render schedules did not process the same number of 120 Hz ticks");
    require(same_state(at_60_hz, at_144_hz),
            "fixed-step results depended on rendering frequency");

    FixedStepClock stalled;
    const auto seventy_milliseconds = stalled.advance(70'000'000);
    require(!seventy_milliseconds.frame_delta_clamped &&
                seventy_milliseconds.steps == 8U &&
                seventy_milliseconds.dropped_steps == 0U,
            "ordinary 70 ms frame dropped fixed steps");

    stalled.reset();
    const auto at_frame_cap = stalled.advance(250'000'000);
    require(!at_frame_cap.frame_delta_clamped &&
                at_frame_cap.steps == 30U &&
                at_frame_cap.dropped_steps == 0U,
            "250 ms bounded catch-up did not process all 120 Hz steps");

    stalled.reset();
    const auto catch_up = stalled.advance(2'000'000'000);
    require(catch_up.frame_delta_clamped && catch_up.steps == 30U &&
                catch_up.dropped_steps == 0U,
            "large stall did not apply the bounded catch-up policy");
    require(stalled.advance(-1).invalid_elapsed,
            "negative elapsed time was not rejected");
}

void test_tick_indexed_replay_and_checkpoint() {
    VehicleReplay replay;
    replay.step_count = 360U;
    replay.reset_events = {{0U}, {120U}, {240U}, {360U}};
    replay.input_transitions = {
        {0U, {.throttle = 1.0}},
        {60U, {.throttle = 1.0, .steering = 0.75}},
        {120U, {.throttle = 1.0, .steering = -0.5}},
        {180U, {.brake_or_reverse = 1.0}},
        {240U, {.throttle = 1.0}},
        {300U, {.brake_or_reverse = 1.0}},
    };

    VehicleState expected = replay.initial_state;
    VehicleInput current{};
    std::size_t transition_index = 0U;
    std::size_t reset_index = 0U;
    const auto apply_resets_at_current_tick = [&] {
        while (reset_index < replay.reset_events.size() &&
               replay.reset_events[reset_index].tick == expected.tick) {
            const auto session_tick = expected.tick;
            reset_vehicle(expected);
            expected.tick = session_tick;
            current = {};
            ++reset_index;
        }
    };
    for (std::uint64_t step = 0U; step < replay.step_count; ++step) {
        apply_resets_at_current_tick();
        while (transition_index < replay.input_transitions.size() &&
               replay.input_transitions[transition_index].tick == expected.tick) {
            current = replay.input_transitions[transition_index].input;
            ++transition_index;
        }
        require(simulate_vehicle_step(expected, current,
                                     replay.fixed_step_seconds,
                                     replay.parameters),
                "checkpoint source sequence failed");
        apply_resets_at_current_tick();
        if (expected.tick == 120U || expected.tick == 240U ||
            expected.tick == 300U ||
            expected.tick == replay.initial_state.tick + replay.step_count) {
            replay.checkpoints.push_back({expected.tick, expected, 0.0});
        }
    }

    const auto first = run_vehicle_replay(replay);
    const auto second = run_vehicle_replay(replay);
    require(first && second && same_state(first.final_state, expected),
            "tick-indexed replay did not match its checkpoint");
    require(same_state(first.final_state, second.final_state),
            "identical replay runs diverged");
    require(first.final_state.tick == 360U &&
                first.final_state.map_x_units == 0.0 &&
                first.final_state.map_y_units == 0.0 &&
                first.final_state.forward_speed_units_per_second == 0.0 &&
                replay.checkpoints[2U].expected_state.map_x_units > 0.0 &&
                replay.checkpoints[2U].expected_state
                        .forward_speed_units_per_second > 0.0,
            "initial, intermediate, or final replay reset was not applied at its monotonic tick");

    const auto encoded = serialize_vehicle_replay(replay);
    const auto decoded_result = parse_vehicle_replay(encoded);
    const auto* decoded = std::get_if<VehicleReplay>(&decoded_result);
    require(decoded != nullptr && decoded->step_count == replay.step_count &&
                decoded->format_version == VehicleReplay::current_format_version &&
                decoded->reset_events.size() == replay.reset_events.size() &&
                decoded->input_transitions.size() ==
                    replay.input_transitions.size() &&
                decoded->checkpoints.size() == replay.checkpoints.size(),
            "replay text codec did not preserve the recorded sequence");
    const auto decoded_run = run_vehicle_replay(*decoded);
    require(decoded_run && same_state(decoded_run.final_state, expected),
            "decoded replay did not reproduce its final checkpoint");

    VehicleReplay version_one;
    version_one.format_version = 1U;
    version_one.step_count = 1U;
    version_one.input_transitions = {{0U, {.throttle = 1.0}}};
    const auto version_one_text = serialize_vehicle_replay(version_one);
    const auto version_one_parsed = parse_vehicle_replay(version_one_text);
    const auto* version_one_decoded =
        std::get_if<VehicleReplay>(&version_one_parsed);
    require(version_one_decoded != nullptr &&
                version_one_decoded->format_version == 1U &&
                version_one_decoded->reset_events.empty() &&
                run_vehicle_replay(*version_one_decoded),
            "legacy version-one replay no longer parses and runs");
    require(std::holds_alternative<VehicleReplayParseError>(parse_vehicle_replay(
                version_one_text + "RESET,0\n")),
            "version-one replay accepted a version-two RESET row");

    const auto bad_result = parse_vehicle_replay(
        "MCRTRACE,1,1\nSTEP,0.01,0\nINITIAL,0,0,0,0,0,0,0\n"
        "PARAMS,1,1,1,0,0,2,1,0.4,2,3,0.3,0.2\nBOGUS\n");
    require(std::holds_alternative<VehicleReplayParseError>(bad_result),
            "unknown replay text row was accepted");

    replay.input_transitions = {{120U, {}}, {60U, {.throttle = 1.0}}};
    require(run_vehicle_replay(replay).error ==
                VehicleReplayError::invalid_transition_order,
            "out-of-order replay transitions were accepted");

    replay.input_transitions.clear();
    replay.reset_events = {{240U}, {120U}};
    require(run_vehicle_replay(replay).error ==
                VehicleReplayError::invalid_reset_order,
            "out-of-order replay reset events were accepted");
    replay.reset_events = {{361U}};
    require(run_vehicle_replay(replay).error ==
                VehicleReplayError::reset_out_of_range,
            "out-of-range replay reset event was accepted");
}

} // namespace

int main() {
    test_no_input_and_invalid_steps();
    test_acceleration_and_speed_limit();
    test_coasting_and_braking();
    test_reverse_and_transition();
    test_steering_and_recovery();
    test_deterministic_repetition_and_reset();
    test_heading_normalization_and_input_clamping();
    test_fixed_step_clock_is_render_schedule_independent();
    test_tick_indexed_replay_and_checkpoint();
    return 0;
}
