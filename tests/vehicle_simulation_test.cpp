#include "mcr/simulation/vehicle_simulation.hpp"
#include "mcr/simulation/vehicle_replay.hpp"
#include "mcr/simulation/vehicle_replay_codec.hpp"
#include "mcr/render/native_drive_scene.hpp"

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <string>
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

void test_mirrored_steering_symmetry() {
    constexpr double step = 1.0 / 120.0;
    constexpr double tolerance = 1e-12;
    VehicleState left;
    VehicleState right;
    for (std::uint32_t tick = 0U; tick < 240U; ++tick) {
        const auto left_before = left;
        const auto right_before = right;
        const auto steering = tick < 60U ? 0.25 : 0.5;
        require(simulate_vehicle_step(
                    left, {.throttle = 1.0, .steering = steering}, step) &&
                    simulate_vehicle_step(
                        right, {.throttle = 1.0, .steering = -steering}, step),
                "mirrored steering pair failed to advance");
        const auto assert_no_lateral_velocity = [&](const VehicleState& before,
                                                     const VehicleState& after) {
            const auto dx = after.map_x_units - before.map_x_units;
            const auto dy = after.map_y_units - before.map_y_units;
            const auto delta_heading = std::remainder(
                after.heading_radians - before.heading_radians,
                2.0 * std::acos(-1.0));
            const auto expected_motion_heading = before.heading_radians +
                                                  delta_heading * 0.5;
            const auto actual_motion_heading = std::atan2(dy, dx);
            require(std::abs(std::remainder(
                        actual_motion_heading - expected_motion_heading,
                        2.0 * std::acos(-1.0))) <= tolerance,
                    "simulated displacement left the midpoint vehicle heading");
        };
        assert_no_lateral_velocity(left_before, left);
        assert_no_lateral_velocity(right_before, right);
    }
    require(left.heading_radians > 0.0 && right.heading_radians < 0.0 &&
                std::abs(std::abs(left.heading_radians) -
                         std::abs(right.heading_radians)) <= tolerance &&
                std::abs(left.map_x_units - right.map_x_units) <= tolerance &&
                std::abs(left.map_y_units + right.map_y_units) <= tolerance,
            "mirrored steering did not preserve forward motion and reverse lateral motion");
    const auto left_heading_before_release = left.heading_radians;
    const auto right_heading_before_release = right.heading_radians;
    const auto steering_before_release =
        std::abs(left.steering_angle_radians);
    for (std::uint32_t tick = 0U; tick < 120U; ++tick) {
        const auto left_before = left;
        const auto right_before = right;
        require(simulate_vehicle_step(left, {}, step) &&
                    simulate_vehicle_step(right, {}, step),
                "mirrored steering release failed to advance");
        const auto check_motion = [&](const VehicleState& before,
                                      const VehicleState& after) {
            const auto dx = after.map_x_units - before.map_x_units;
            const auto dy = after.map_y_units - before.map_y_units;
            const auto heading_delta = std::remainder(
                after.heading_radians - before.heading_radians,
                2.0 * std::acos(-1.0));
            const auto expected = before.heading_radians + heading_delta * 0.5;
            require(std::abs(std::remainder(
                        std::atan2(dy, dx) - expected,
                        2.0 * std::acos(-1.0))) <= tolerance,
                    "steering release introduced lateral vehicle motion");
        };
        check_motion(left_before, left);
        check_motion(right_before, right);
    }
    require(left.heading_radians > left_heading_before_release &&
                right.heading_radians < right_heading_before_release &&
                std::abs(left.steering_angle_radians) <
                    steering_before_release &&
                std::abs(left.steering_angle_radians +
                         right.steering_angle_radians) <= tolerance &&
                std::abs(left.heading_radians + right.heading_radians) <=
                    tolerance &&
                std::abs(left.map_x_units - right.map_x_units) <= tolerance &&
                std::abs(left.map_y_units + right.map_y_units) <= tolerance,
            "mirrored steering release broke direction or symmetry");
    const auto left_released = left;
    const auto right_released = right;
    reset_vehicle(left);
    reset_vehicle(right);
    require(same_state(left, canonical_vehicle_state()) &&
                same_state(right, canonical_vehicle_state()),
            "mirrored steering reset did not restore the shared zero pose");
    std::cout << std::setprecision(12)
              << "MCR09_MIRROR tolerance=" << tolerance
              << " left_heading=" << left_released.heading_radians
              << " right_heading=" << right_released.heading_radians
              << " left_steering=" << left_released.steering_angle_radians
              << " right_steering=" << right_released.steering_angle_radians
              << " left_world=" << left_released.map_x_units << ','
              << left_released.map_y_units
              << " right_world=" << right_released.map_x_units << ','
              << right_released.map_y_units
              << " reset=canonical-zero\n"
              << '\n';
}

void test_inferred_geometry_coefficients_against_retained_values() {
    constexpr double step = 1.0 / 120.0;
    const VehicleParameters inferred_parameters{};
    auto retained_parameters = inferred_parameters;
    retained_parameters.wheelbase_units = 30.0;
    retained_parameters.wheel_radius_units = 0.42;
    VehicleState inferred;
    inferred.forward_speed_units_per_second = 10.0;
    VehicleState retained = inferred;
    // Keep both wheel rotations below the simulation's +/-pi normalization
    // boundary so their ratio reflects radius rather than wrapped angles.
    for (std::uint32_t tick = 0U; tick < 12U; ++tick) {
        require(simulate_vehicle_step(
                    inferred, {.steering = 0.5}, step,
                    inferred_parameters) &&
                    simulate_vehicle_step(
                        retained, {.steering = 0.5}, step,
                        retained_parameters),
                "wheelbase comparison trajectory failed to advance");
    }
    const auto heading_ratio = inferred.heading_radians /
                               retained.heading_radians;
    const auto wheel_rotation_ratio = inferred.wheel_rotation_radians /
                                      retained.wheel_rotation_radians;
    require(heading_ratio > 3.42 && heading_ratio < 3.43 &&
                wheel_rotation_ratio > 0.416 && wheel_rotation_ratio < 0.417 &&
                inferred.map_y_units > retained.map_y_units &&
                inferred.map_x_units < retained.map_x_units,
            "DAT-projected geometry did not change turn radius and wheel spin as expected");
    std::cout << std::setprecision(12)
              << "MCR09_GEOMETRY_COMPARE inferred="
              << inferred_parameters.wheelbase_units << ','
              << inferred_parameters.wheel_radius_units
              << " retained=" << retained_parameters.wheelbase_units << ','
              << retained_parameters.wheel_radius_units
              << " heading=" << inferred.heading_radians << ':'
              << retained.heading_radians
              << " heading_ratio=" << heading_ratio
              << " world=" << inferred.map_x_units << ','
              << inferred.map_y_units << ':' << retained.map_x_units << ','
              << retained.map_y_units
              << " wheel_rotation=" << inferred.wheel_rotation_radians << ':'
              << retained.wheel_rotation_radians
              << " wheel_ratio=" << wheel_rotation_ratio << '\n';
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

void test_mcr09_coherence_trajectory(const VehicleReplay& replay) {
    require(replay.step_count == 1800U && replay.reset_events.size() == 1U &&
                replay.reset_events[0U].tick == 960U &&
                replay.parameters.wheelbase_units == 8.7593 &&
                replay.parameters.wheel_radius_units == 1.0094,
            "MCR-09 trace lost its reset or inferred DAT geometry coefficients");

    VehicleState state = replay.initial_state;
    VehicleState previous_sample = state;
    VehicleInput active_input{};
    std::size_t input_index = 0U;
    std::size_t reset_index = 0U;
    const auto apply_reset = [&] {
        while (reset_index < replay.reset_events.size() &&
               replay.reset_events[reset_index].tick == state.tick) {
            const auto monotonic_tick = state.tick;
            reset_vehicle(state);
            state.tick = monotonic_tick;
            active_input = {};
            ++reset_index;
        }
    };
    const auto sample = [&](const char* phase) {
        const auto dx = state.map_x_units - previous_sample.map_x_units;
        const auto dy = state.map_y_units - previous_sample.map_y_units;
        const auto raster = mcr::render::native_drive_course_raster_camera(
            state, {5143, 1925}, 4.0, -0.40, 640, 460);
        require(raster.has_value(),
                "MCR-09 trace state did not produce a bounded raster camera");
        std::cout << std::setprecision(10)
                  << "MCR09_STATE phase=" << phase
                  << " tick=" << state.tick
                  << " x=" << state.map_x_units
                  << " y=" << state.map_y_units
                  << " heading=" << state.heading_radians
                  << " speed=" << state.forward_speed_units_per_second
                  << " steering=" << state.steering_angle_radians
                  << " wheel=" << state.wheel_rotation_radians
                  << " dx=" << dx << " dy=" << dy
                  << " raster=" << (*raster)[0] << ',' << (*raster)[1]
                  << " raster_delta=" << (*raster)[0] - 5143 << ','
                  << (*raster)[1] - 1925 << '\n';
        previous_sample = state;
    };
    const auto advance_to = [&](std::uint64_t target_tick) {
        apply_reset();
        while (state.tick < target_tick) {
            while (input_index < replay.input_transitions.size() &&
                   replay.input_transitions[input_index].tick == state.tick) {
                active_input =
                    replay.input_transitions[input_index].input;
                ++input_index;
            }
            require(simulate_vehicle_step(state, active_input,
                                          replay.fixed_step_seconds,
                                          replay.parameters),
                    "MCR-09 deterministic trajectory step failed");
            apply_reset();
        }
    };

    advance_to(120U);
    sample("acceleration");
    require(state.forward_speed_units_per_second > 4.9 &&
                state.map_x_units > 2.0,
            "MCR-09 trace did not accelerate along vehicle-local forward");
    advance_to(240U);
    sample("gradual-left");
    const auto left_heading = state.heading_radians;
    const auto left_steering = state.steering_angle_radians;
    require(left_heading > 0.0 && state.map_y_units > 0.0 &&
                left_steering > 0.0,
            "positive steering did not produce a leftward world trajectory");

    advance_to(360U);
    sample("left-release");
    require(state.heading_radians > left_heading &&
                std::abs(state.steering_angle_radians) < left_steering,
            "released left steering did not recover while momentum continued");

    const auto heading_before_right = state.heading_radians;
    advance_to(480U);
    sample("gradual-right");
    const auto right_heading = state.heading_radians;
    require(right_heading < heading_before_right,
            "right steering did not turn heading back toward the right");
    advance_to(600U);
    sample("right-release");
    require(std::abs(state.steering_angle_radians) < 0.01,
            "released right steering did not return near center");

    const auto before_sustained_turn = state.heading_radians;
    advance_to(900U);
    sample("sustained-left");
    require(state.heading_radians > before_sustained_turn + 0.2,
            "sustained steering did not continue changing heading");

    advance_to(960U);
    sample("reset");
    require(state.map_x_units == 0.0 && state.map_y_units == 0.0 &&
                state.heading_radians == 0.0 &&
                state.forward_speed_units_per_second == 0.0 &&
                state.steering_angle_radians == 0.0 &&
                state.wheel_rotation_radians == 0.0,
            "reset did not restore the physical pose at its monotonic tick");

    advance_to(1080U);
    sample("post-reset-acceleration");
    advance_to(1440U);
    sample("post-reset-sustained-right");
    require(state.heading_radians < 0.0 && state.map_y_units < 0.0,
            "post-reset right steering did not produce a rightward trajectory");
    const auto right_steering = std::abs(state.steering_angle_radians);
    advance_to(1800U);
    sample("post-reset-release");
    require(std::abs(state.steering_angle_radians) < right_steering,
            "post-reset steering release did not recover toward center");

    const auto first = run_vehicle_replay(replay);
    const auto second = run_vehicle_replay(replay);
    require(first && second && same_state(first.final_state, second.final_state) &&
                same_state(first.final_state, state),
            "trace-backed MCR-09 trajectory did not replay deterministically");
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

int main(int argc, char** argv) {
    require(argc == 1 || argc == 2,
            "expected no arguments or one deterministic replay trace path");
    test_no_input_and_invalid_steps();
    test_acceleration_and_speed_limit();
    test_coasting_and_braking();
    test_reverse_and_transition();
    test_steering_and_recovery();
    test_mirrored_steering_symmetry();
    test_inferred_geometry_coefficients_against_retained_values();
    test_deterministic_repetition_and_reset();
    test_heading_normalization_and_input_clamping();
    test_fixed_step_clock_is_render_schedule_independent();
    test_tick_indexed_replay_and_checkpoint();
    if (argc == 2) {
        std::ifstream trace_file(argv[1], std::ios::binary);
        if (!trace_file) {
            std::cerr << "Could not open MCR-09 trace: " << argv[1] << '\n';
            return 1;
        }
        const auto trace_begin = std::istreambuf_iterator<char>(trace_file);
        const auto trace_end = std::istreambuf_iterator<char>();
        const std::string trace_text{trace_begin, trace_end};
        const auto parsed = parse_vehicle_replay(trace_text);
        const auto* replay = std::get_if<VehicleReplay>(&parsed);
        if (replay == nullptr) {
            std::cerr << "MCR-09 trace parse failed\n";
            return 1;
        }
        test_mcr09_coherence_trajectory(*replay);
    }
    return 0;
}
