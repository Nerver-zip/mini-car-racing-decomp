#include "flat_ground.hpp"

#include "mcr/app/gamepad_drive_input.hpp"
#include "mcr/app/haptics.hpp"
#include "mcr/lan/checkpoint.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/simulation/original_vehicle_replay.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <array>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string_view>

namespace {
using namespace mcr::app;
using namespace mcr::simulation;

void require(bool condition, const char *message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

struct DriveResult {
    OriginalVehicleState state;
    float steer_target{};
    float throttle_target{};
    double rendered_wheel_angle{};
};

DriveResult drive_for_ticks(float steering, float throttle, float brake, int ticks = 120,
                            double initial_speed = 0.0, std::size_t model_index = 2U) {
    auto car = canonical_a1_initial_state();
    car.vel_x = initial_speed * car.forward_x;
    car.vel_y = initial_speed * car.forward_y;
    car.speed = initial_speed;
    car.speed_2d = static_cast<float>(initial_speed);
    auto parameters = OriginalVehicleParameters::from_model_index(model_index);
    const auto world = mcr::test::make_ground_world(32.0F);
    PlayerVehicleInput player{
        .digital = {},
        .analog_steering = steering,
        .analog_throttle = throttle,
        .analog_brake = brake,
        .analog_steering_enabled = true,
        .analog_pedals_enabled = true,
    };
    const auto command = resolve_player_vehicle_input(player);
    for (int tick = 0; tick < ticks; ++tick)
        require(step_original_vehicle(car, command, parameters, world, nullptr, nullptr, true),
                "original vehicle step failed during analog drive experiment");
    return {car, car.ctrl_steer_target, car.ctrl_throttle_target,
            mcr::render::original_visual_wheel_angle(car.visual_steer_angle, 1.3F)};
}

void test_digital_path_compatibility_and_independence() {
    const auto digital = original_input_from_drive_keys(true, true, true, false);
    const PlayerVehicleInput disabled{
        .digital = digital,
        .analog_steering = -0.5F,
        .analog_throttle = 0.1F,
        .analog_brake = 0.9F,
        .analog_steering_enabled = false,
        .analog_pedals_enabled = false,
    };
    const auto resolved = resolve_player_vehicle_input(disabled);
    require(resolved.steering == digital.steering && resolved.throttle == digital.throttle &&
                resolved.buttons == digital.buttons,
            "disabled analog features changed original digital commands");

    const PlayerVehicleInput steering_only{
        .digital = digital,
        .analog_steering = 0.25F,
        .analog_throttle = 0.1F,
        .analog_brake = 0.9F,
        .analog_steering_enabled = true,
        .analog_pedals_enabled = false,
    };
    const auto steering_command = resolve_player_vehicle_input(steering_only);
    require(steering_command.steering == 0.25F && steering_command.throttle == digital.throttle,
            "analog steering changed the digital pedal command");

    const PlayerVehicleInput pedals_only{
        .digital = digital,
        .analog_steering = -0.75F,
        .analog_throttle = 0.1F,
        .analog_brake = 0.9F,
        .analog_steering_enabled = false,
        .analog_pedals_enabled = true,
    };
    const auto pedal_command = resolve_player_vehicle_input(pedals_only);
    require(pedal_command.steering == digital.steering &&
                std::abs(pedal_command.throttle + 0.8F) < 1e-6F,
            "analog pedals changed digital steering or failed signed subtraction");

    const auto opposing_keys = original_input_from_drive_keys(true, true, true, true);
    require(opposing_keys.steering == 0.0F && opposing_keys.throttle == 0.0F,
            "original opposing digital controls no longer cancel");
    const auto opposing_pedals = original_input_from_drive_keys(false, false, true, true);
    require(opposing_pedals.throttle == 0.0F &&
                original_input_from_drive_keys(false, false, true, false).throttle == 1.0F &&
                original_input_from_drive_keys(false, false, false, true).throttle == -1.0F,
            "original digital accelerate and brake precedence changed");
}

void test_analog_sanitization_and_edges() {
    const auto make = [](float steering, float throttle, float brake) {
        return resolve_player_vehicle_input(PlayerVehicleInput{
            .digital = {.steering = -0.25F, .throttle = 0.5F, .buttons = 7U},
            .analog_steering = steering,
            .analog_throttle = throttle,
            .analog_brake = brake,
            .analog_steering_enabled = true,
            .analog_pedals_enabled = true,
        });
    };
    const auto low = make(-2.0F, -1.0F, 0.0F);
    require(low.steering == -1.0F && low.throttle == 0.0F,
            "analog inputs did not clamp below their ranges");
    const auto high = make(2.0F, 1.0F, 2.0F);
    require(high.steering == 1.0F && high.throttle == 0.0F,
            "analog inputs did not clamp above their ranges");
    require(make(0.0F, 0.0F, 2.0F).throttle == -1.0F,
            "over-range brake pressure did not clamp to full braking");
    const auto nonfinite =
        make(std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), 0.0F);
    require(nonfinite.steering == 0.0F && nonfinite.throttle == 0.0F,
            "non-finite axis samples were not neutralized");
    const auto balanced = make(0.0F, 0.5F, 0.5F);
    require(balanced.steering == 0.0F && balanced.throttle == 0.0F,
            "balanced simultaneous pedal pressure was not neutral");
}

void test_full_scale_matches_original_and_partial_inputs_change_physics() {
    const PlayerVehicleInput maximum{
        .digital = original_input_from_drive_keys(false, true, true, false),
        .analog_steering = 1.0F,
        .analog_throttle = 1.0F,
        .analog_brake = 0.0F,
        .analog_steering_enabled = true,
        .analog_pedals_enabled = true,
    };
    auto analog_car = canonical_a1_initial_state();
    auto digital_car = analog_car;
    const auto params = OriginalVehicleParameters::from_model_index(2U);
    const auto world = mcr::test::make_ground_world(32.0F);
    const auto analog_command = resolve_player_vehicle_input(maximum);
    const auto digital_command = maximum.digital;
    require(analog_command.steering == digital_command.steering &&
                analog_command.throttle == digital_command.throttle,
            "maximum analog input did not resolve to equivalent digital values");
    for (int tick = 0; tick < 120; ++tick) {
        require(step_original_vehicle(analog_car, analog_command, params, world, nullptr, nullptr,
                                      true),
                "maximum analog vehicle step failed");
        require(step_original_vehicle(digital_car, digital_command, params, world, nullptr, nullptr,
                                      true),
                "original digital vehicle step failed");
    }
    require(original_vehicle_state_digest(analog_car) == original_vehicle_state_digest(digital_car),
            "maximum analog input diverged from equivalent original command");

    const auto full = drive_for_ticks(0.0F, 1.0F, 0.0F);
    const auto tenth = drive_for_ticks(0.0F, 0.1F, 0.0F);
    const auto quarter = drive_for_ticks(0.0F, 0.25F, 0.0F);
    require(tenth.throttle_target == 0.1F && quarter.throttle_target == 0.25F &&
                full.state.speed_2d > quarter.state.speed_2d &&
                quarter.state.speed_2d > tenth.state.speed_2d && tenth.state.speed_2d > 0.0F,
            "partial throttle did not produce ordered intermediate vehicle speed");

    const auto hard_right = drive_for_ticks(1.0F, 1.0F, 0.0F);
    const auto gentle_right = drive_for_ticks(0.25F, 1.0F, 0.0F);
    const auto neutral = drive_for_ticks(0.0F, 1.0F, 0.0F);
    require(gentle_right.steer_target == 0.25F && hard_right.steer_target == 1.0F &&
                std::abs(gentle_right.state.yaw - neutral.state.yaw) > 0.01 &&
                std::abs(gentle_right.state.yaw - neutral.state.yaw) <
                    std::abs(hard_right.state.yaw - neutral.state.yaw),
            "partial steering did not produce a controlled intermediate one-second turn");
    for (const double initial_speed : {0.25, 0.5, 1.0, 1.5, 2.0}) {
        const auto straight = drive_for_ticks(0.0F, 0.0F, 0.0F, 60, initial_speed);
        const auto curved = drive_for_ticks(0.25F, 0.0F, 0.0F, 60, initial_speed);
        require(std::abs(curved.state.yaw - straight.state.yaw) > 1e-5 &&
                    curved.state.grip_state != 0U,
                "partial steering did not produce a controlled curve across forward speeds");
    }

    const auto brake_tenth = drive_for_ticks(0.0F, 0.0F, 0.1F);
    const auto brake_full = drive_for_ticks(0.0F, 0.0F, 1.0F);
    require(brake_tenth.state.speed_2d > 0.0F &&
                brake_full.state.speed_2d > brake_tenth.state.speed_2d &&
                brake_tenth.throttle_target < 0.0F,
            "partial brake did not make a lower-magnitude reverse/braking command");
    const auto coast_from_speed = drive_for_ticks(0.0F, 0.0F, 0.0F, 60, 1.5);
    const auto gentle_brake_from_speed = drive_for_ticks(0.0F, 0.0F, 0.1F, 60, 1.5);
    const auto hard_brake_from_speed = drive_for_ticks(0.0F, 0.0F, 1.0F, 60, 1.5);
    const auto forward_component = [](const OriginalVehicleState &s) {
        return s.vel_x * s.forward_x + s.vel_y * s.forward_y;
    };
    require(forward_component(coast_from_speed.state) >
                    forward_component(gentle_brake_from_speed.state) &&
                forward_component(gentle_brake_from_speed.state) >
                    forward_component(hard_brake_from_speed.state) &&
                forward_component(hard_brake_from_speed.state) > 0.0,
            "partial brake did not progressively reduce forward travel before reverse");
}

void test_default_vehicle_range_and_wheel_response(bool measure) {
    if (measure)
        std::cout << "model,speed10,speed25,speed100,coast,brake10,brake100,yaw10,yaw25,yaw100,"
                     "wheel10,wheel25,wheel100\n"
                  << std::fixed << std::setprecision(6);
    for (std::size_t model = 0U; model < kOriginalVehicleModelCount; ++model) {
        const auto max_digital = original_input_from_drive_keys(false, true, true, false);
        const auto max_analog = resolve_player_vehicle_input(PlayerVehicleInput{
            .digital = max_digital,
            .analog_steering = 1.0F,
            .analog_throttle = 1.0F,
            .analog_brake = 0.0F,
            .analog_steering_enabled = true,
            .analog_pedals_enabled = true,
        });
        auto digital_car = canonical_a1_initial_state();
        auto analog_car = digital_car;
        const auto parameters = OriginalVehicleParameters::from_model_index(model);
        const auto world = mcr::test::make_ground_world(32.0F);
        for (int tick = 0; tick < 120; ++tick) {
            require(step_original_vehicle(digital_car, max_digital, parameters, world, nullptr,
                                          nullptr, true) &&
                        step_original_vehicle(analog_car, max_analog, parameters, world, nullptr,
                                              nullptr, true),
                    "vehicle maximum-command equivalence step failed");
        }
        require(original_vehicle_state_digest(digital_car) ==
                    original_vehicle_state_digest(analog_car),
                "full-scale analog control diverged from digital for a default model");

        const auto tenth = drive_for_ticks(0.0F, 0.1F, 0.0F, 120, 0.0, model);
        const auto quarter = drive_for_ticks(0.0F, 0.25F, 0.0F, 120, 0.0, model);
        const auto full = drive_for_ticks(0.0F, 1.0F, 0.0F, 120, 0.0, model);
        require(tenth.state.speed_2d > 0.0F && tenth.state.speed_2d < quarter.state.speed_2d &&
                    quarter.state.speed_2d < full.state.speed_2d,
                "partial throttle ordering failed for a default vehicle model");

        const auto coast = drive_for_ticks(0.0F, 0.0F, 0.0F, 60, 1.5, model);
        const auto gentle_brake = drive_for_ticks(0.0F, 0.0F, 0.1F, 60, 1.5, model);
        const auto hard_brake = drive_for_ticks(0.0F, 0.0F, 1.0F, 60, 1.5, model);
        const auto forward_component = [](const OriginalVehicleState &state) {
            return state.vel_x * state.forward_x + state.vel_y * state.forward_y;
        };
        require(forward_component(coast.state) > forward_component(gentle_brake.state) &&
                    forward_component(gentle_brake.state) > forward_component(hard_brake.state),
                "partial brake ordering failed for a default vehicle model");

        const auto straight = drive_for_ticks(0.0F, 1.0F, 0.0F, 120, 0.0, model);
        const auto gentle = drive_for_ticks(0.25F, 1.0F, 0.0F, 120, 0.0, model);
        const auto sharp = drive_for_ticks(1.0F, 1.0F, 0.0F, 120, 0.0, model);
        const auto very_gentle = drive_for_ticks(0.1F, 1.0F, 0.0F, 120, 0.0, model);
        const double turn_10 = std::abs(very_gentle.state.yaw - straight.state.yaw);
        const double turn_25 = std::abs(gentle.state.yaw - straight.state.yaw);
        const double turn_100 = std::abs(sharp.state.yaw - straight.state.yaw);
        if (measure)
            std::cout << model << ',' << tenth.state.speed_2d << ',' << quarter.state.speed_2d
                      << ',' << full.state.speed_2d << ',' << forward_component(coast.state) << ','
                      << forward_component(gentle_brake.state) << ','
                      << forward_component(hard_brake.state) << ',' << turn_10 << ',' << turn_25
                      << ',' << turn_100 << ',' << very_gentle.rendered_wheel_angle << ','
                      << gentle.rendered_wheel_angle << ',' << sharp.rendered_wheel_angle << '\n';
        require(turn_10 > 0.0 && turn_10 < turn_25 && turn_25 < turn_100 &&
                    gentle.rendered_wheel_angle != 0.0 && gentle.state.visual_steer_angle != 0.0F &&
                    straight.rendered_wheel_angle == 0.0,
                "partial steering or neutral wheel pose failed for a default vehicle model");
        require(very_gentle.state.visual_steer_angle != 0.0F &&
                    (very_gentle.rendered_wheel_angle == 0.0) ==
                        (model == 0U || model == 5U || model == 6U || model == 7U),
                "low-angle wheel quantization changed for the default vehicle model");
        // Full scale intentionally follows the original command exactly. The
        // original tire-grip branch can make final yaw non-monotonic, so this
        // checks wheel signal presence rather than prescribing a new response.
        require(sharp.state.visual_steer_angle != 0.0F && sharp.rendered_wheel_angle != 0.0,
                "full steering was absent from the published wheel pose");
        require(full.state.wheel_spin != 0.0F &&
                    mcr::render::original_visual_wheel_angle(full.state.wheel_spin, 2.0) != 0.0,
                "full throttle did not advance wheel-spin animation for a default model");
    }
}

void test_analog_surface_and_polling() {
    const auto world = mcr::test::make_ground_world(32.0F, 0U, 1U);
    const auto parameters = OriginalVehicleParameters::from_model_index(2U);
    auto car = canonical_a1_initial_state();
    car.face_flags = 1;
    const auto offroad = world.surface_params(1);
    require(offroad.throttle_factor == 0.8F, "off-road throttle fixture changed");
    float expected = 0.5F;
    for (int tick = 0; tick < 12; ++tick) {
        // Move the stick and ease off halfway through a six-tick poll.
        const auto command = resolve_player_vehicle_input({
            .analog_steering = tick < 3 ? 0.25F : -0.5F,
            .analog_throttle = tick < 3 ? 0.5F : 0.25F,
            .analog_steering_enabled = true,
            .analog_pedals_enabled = true,
        });
        if (tick == 6)
            expected = command.throttle;
        expected *= offroad.throttle_factor;
        require(step_original_vehicle(car, command, parameters, world, nullptr, nullptr, true),
                "off-road integration failed");
        require(car.surface_index == 1 && car.ctrl_steer_target == (tick < 6 ? 0.25F : -0.5F) &&
                    car.ctrl_throttle_target == (tick < 6 ? 0.5F : 0.25F) &&
                    std::abs(car.ctrl_throttle - expected) < 1e-6F,
                "partial input bypassed the original latch or surface response");
    }
}

void test_analog_release_preserves_original_neutral_yaw_alignment() {
    const auto world = mcr::test::make_ground_world(32.0F);
    const auto params = OriginalVehicleParameters::from_model_index(2U);
    auto neutral = canonical_a1_initial_state();
    neutral.pos_z = 0.5;
    neutral.vel_x = 1.89;
    neutral.vel_y = 0.0;
    neutral.vel_z = 0.0;
    neutral.yaw = 4.667041;
    neutral.contact_state = GroundContactState::airborne;
    neutral.airborne_flag = 1U;
    auto partial = neutral;
    const double yaw_before = neutral.yaw;
    const PlayerVehicleInput released{
        .digital = {},
        .analog_steering = 0.0F,
        .analog_throttle = 0.0F,
        .analog_brake = 0.0F,
        .analog_steering_enabled = true,
        .analog_pedals_enabled = true,
    };
    auto held = released;
    held.analog_steering = 0.25F;
    require(step_original_vehicle(neutral, resolve_player_vehicle_input(released), params, world),
            "neutral analog release step failed");
    require(step_original_vehicle(partial, resolve_player_vehicle_input(held), params, world),
            "partial analog steering step failed");
    const auto grid_distance = [](double yaw) {
        const auto fixed =
            static_cast<std::int32_t>(std::trunc(yaw / 3.141592502593994 / 2.0 * 65536.0));
        return std::abs(yaw - static_cast<double>(fixed) / 65536.0 * 6.283185308);
    };
    require(neutral.ctrl_steer_target == 0.0F && neutral.visual_steer_angle == 0.0F &&
                mcr::render::original_visual_wheel_angle(neutral.visual_steer_angle, 1.3F) == 0.0 &&
                grid_distance(neutral.yaw) < 1e-9,
            "neutral analog release did not retain the original yaw snap and centered wheels");
    require(partial.ctrl_steer_target == 0.25F && partial.visual_steer_angle != 0.0F &&
                grid_distance(partial.yaw) > 1e-9 && partial.yaw == yaw_before,
            "partial analog steering did not keep the original non-neutral yaw path");
}

std::array<RaceDriverSetup, 2U> cpu_grid(CpuDifficulty difficulty) {
    std::array<RaceDriverSetup, 2U> grid{};
    for (std::size_t i = 0; i < grid.size(); ++i) {
        grid[i].car = canonical_a1_initial_state();
        grid[i].car.pos_x = 0.0;
        grid[i].car.pos_y = i == 0U ? -40.0 : 40.0;
        grid[i].parameters = OriginalVehicleParameters::from_model_index(2U);
        grid[i].parameters.model_contact_anchors.emplace();
        grid[i].collision = {{-0.045F, 0.045F, -0.1F, 0.1F}, 2.25F};
        grid[i].route.start_stage = 3;
    }
    grid[1].computer_controlled = true;
    const auto cpu = original_cpu_parameters(24U, difficulty);
    require(cpu.has_value(), "CPU fixture profile is unavailable");
    grid[1].controller = *cpu;
    return grid;
}

void test_equivalent_races(CpuDifficulty difficulty, bool analog, bool dirt) {
    const auto world = mcr::test::make_ground_world(100.0F, 0, dirt ? 1 : 0);
    const auto grid = cpu_grid(difficulty);
    OpponentCourseNavigation navigation;
    navigation.links.resize(1U);
    RaceDrivers keyboard(world, grid, navigation);
    RaceDrivers gamepad(world, grid, navigation);
    GamepadDeviceSnapshot pad;
    pad.instance_id = 1;
    pad.available_axes = pad.available_buttons = 0xffffffffU;
    const GamepadSettings settings;
    GamepadDriveState input;
    RaceHaptics observer;
    bool pulsed = false, stopped = false;
    // Prime at -1, then compare every fixed step including AI, route, RNG,
    // inventory, object state and contacts. Only the second run observes
    // haptic events. Neither run has access to SDL.
    for (int tick = -1; tick < 480; ++tick) {
        const bool left = tick >= 180 && tick < 240;
        const bool right = tick >= 60 && tick < 120;
        const bool forward = tick >= 0 && tick < 300;
        const bool reverse = tick >= 360 && tick < 440;
        std::array<RaceRequest, 2U> requests{};
        requests[0].input = original_input_from_drive_keys(left, right, forward, reverse);
        mcr::lan::Checkpoint reference;
        reference.contacts(keyboard.step(requests));
        reference.circuit(keyboard);

        pad.axes[static_cast<unsigned>(GamepadAxis::left_x)] = left ? -1.F : right ? 1.F : 0.F;
        pad.axes[static_cast<unsigned>(GamepadAxis::right_trigger)] = forward ? 1.F : 0.F;
        pad.axes[static_cast<unsigned>(GamepadAxis::left_trigger)] = reverse ? 1.F : 0.F;
        const auto controls = input.poll(&pad, settings, analog, analog);
        requests[0].input = resolve_player_vehicle_input(
            combine_gamepad_player_input({}, controls, analog, analog));
        mcr::lan::Checkpoint candidate;
        candidate.contacts(gamepad.step(requests));
        if (const auto motors = observer.step(gamepad.car(0), &gamepad.inventory(0), 80)) {
            if (*motors != Rumble{})
                pulsed = true;
            else if (pulsed)
                stopped = true;
        }
        candidate.circuit(gamepad);
        if (reference.digest() != candidate.digest()) {
            std::cerr << "difficulty " << static_cast<int>(difficulty) << ", analog " << analog
                      << ", dirt " << dirt << ", first differing tick " << tick << '\n';
            require(false, "equivalent gamepad commands changed a race checkpoint");
        }
    }
    if (dirt)
        require(pulsed && stopped, "the checkpoint comparison ran without a complete tire pulse");
}

void test_cpu_command_is_independent_from_player_adapter() {
    const auto world = mcr::test::make_ground_world(100.0F);
    const auto grid = cpu_grid(CpuDifficulty::easy);
    OpponentCourseNavigation navigation;
    navigation.links.resize(1U);

    RaceDrivers keyboard_race(world, grid, navigation);
    RaceDrivers analog_race(world, grid, navigation);
    std::array<RaceRequest, 2U> keyboard_requests{};
    std::array<RaceRequest, 2U> analog_requests{};
    const PlayerVehicleInput analog_player{
        .digital = original_input_from_drive_keys(false, false, false, false),
        .analog_steering = 0.4F,
        .analog_throttle = 0.35F,
        .analog_brake = 0.0F,
        .analog_steering_enabled = true,
        .analog_pedals_enabled = true,
    };
    analog_requests[0].input = resolve_player_vehicle_input(analog_player);

    keyboard_requests[0].input = original_input_from_drive_keys(false, false, true, false);
    // Keep each run's input schedule fixed. The CPU is 80 world units from
    // the human, outside contact and nearby-car interactions.
    for (int tick = -1; tick < 180; ++tick) {
        (void)keyboard_race.step(keyboard_requests);
        (void)analog_race.step(analog_requests);
        const auto &keyboard_decision = keyboard_race.decision(1U);
        const auto &analog_decision = analog_race.decision(1U);
        require(keyboard_decision.command.steering == analog_decision.command.steering &&
                    keyboard_decision.command.throttle == analog_decision.command.throttle &&
                    keyboard_decision.command.buttons == analog_decision.command.buttons &&
                    original_vehicle_state_digest(keyboard_race.car(1U)) ==
                        original_vehicle_state_digest(analog_race.car(1U)),
                "human analog input changed an identical distant CPU during the 180-tick run");
    }
}
} // namespace

int main(int argc, char **argv) {
    test_digital_path_compatibility_and_independence();
    test_analog_sanitization_and_edges();
    test_full_scale_matches_original_and_partial_inputs_change_physics();
    test_default_vehicle_range_and_wheel_response(argc == 2 &&
                                                  std::string_view(argv[1]) == "--measure");
    test_analog_surface_and_polling();
    test_analog_release_preserves_original_neutral_yaw_alignment();
    for (auto difficulty : {CpuDifficulty::easy, CpuDifficulty::medium, CpuDifficulty::hard}) {
        for (bool dirt : {false, true}) {
            test_equivalent_races(difficulty, false, dirt);
            test_equivalent_races(difficulty, true, dirt);
        }
    }
    test_cpu_command_is_independent_from_player_adapter();
}
