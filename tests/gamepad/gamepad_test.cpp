#include "mcr/app/enhancements.hpp"
#include "mcr/app/gamepad.hpp"

#include <array>
#include <cassert>
#include <stdexcept>
#include <string>

using namespace mcr::app;

int main() {
    GamepadSettings settings;
    assert(settings.device_id.empty());
    assert(settings.bindings[static_cast<std::size_t>(GamepadAction::steering)][0].index ==
           static_cast<std::uint8_t>(GamepadAxis::left_x));
    assert(settings.bindings[static_cast<std::size_t>(GamepadAction::front_weapon_3)][0].index ==
           static_cast<std::uint8_t>(GamepadButton::north));

    // Exact settings round trip, including both binding slots and calibration.
    settings.device_id = "sdl:fixture:port-1";
    settings.calibration.stick_center[0] = 0.025F;
    settings.calibration.sensitivity = 1.4F;
    settings.bindings[static_cast<std::size_t>(GamepadAction::steering)][1] = {
        GamepadBindingType::button, static_cast<std::uint8_t>(GamepadButton::left_stick),
        GamepadAxisMode::signed_axis};
    EnhancementSettings file;
    file.players[0] = settings;
    const auto roundtrip = parse_enhancements(format_enhancements(file));
    assert(roundtrip.problem.empty() && roundtrip.settings == file);
    const auto single_binding = parse_enhancements(
        R"({"players":[{"device_id":"","bindings":{"steering":{"type":"axis","index":0,"mode":"signed"}}}]})");
    assert(single_binding.problem.empty());
    const auto &old_style = single_binding.settings.players[0];
    assert(old_style.bindings[static_cast<std::size_t>(GamepadAction::steering)][0] ==
           settings.bindings[static_cast<std::size_t>(GamepadAction::steering)][0]);
    assert(old_style.bindings[static_cast<std::size_t>(GamepadAction::steering)][1].type ==
           GamepadBindingType::none);
    assert(parse_enhancements(R"({"players":[{"version":3}]})").read_only);
    const auto bad_thresholds = parse_enhancements(
        R"({"players":[{"calibration":{"digital_press_threshold":0.2,"digital_release_threshold":0.4}}]})");
    assert(!bad_thresholds.problem.empty() && bad_thresholds.settings.players[0].device_id.empty());

    const GamepadSettings defaults;
    GamepadDeviceSnapshot complete;
    complete.available_axes = (1U << gamepad_axis_count) - 1U;
    complete.available_buttons = (1U << gamepad_button_count) - 1U;
    auto edge_sample = complete;
    const auto &steering_binding =
        defaults.bindings[static_cast<std::size_t>(GamepadAction::steering)][0];
    edge_sample.axes[static_cast<std::size_t>(GamepadAxis::left_x)] =
        defaults.calibration.stick_deadzone;
    assert(gamepad_binding_value(steering_binding, edge_sample, defaults.calibration) == 0.0F);
    edge_sample.axes[static_cast<std::size_t>(GamepadAxis::left_x)] = 0.13F;
    assert(gamepad_binding_value(steering_binding, edge_sample, defaults.calibration) > 0.0F);
    const auto &throttle_binding =
        defaults.bindings[static_cast<std::size_t>(GamepadAction::accelerate)][0];
    edge_sample.axes[static_cast<std::size_t>(GamepadAxis::right_trigger)] =
        defaults.calibration.trigger_deadzone;
    assert(gamepad_binding_value(throttle_binding, edge_sample, defaults.calibration) == 0.0F);
    edge_sample.axes[static_cast<std::size_t>(GamepadAxis::right_trigger)] = 0.05F;
    assert(gamepad_binding_value(throttle_binding, edge_sample, defaults.calibration) > 0.0F);

    auto sample = complete;
    sample.device_id = "pad-a";
    sample.axes[static_cast<std::size_t>(GamepadAxis::left_x)] = 0.2F;
    auto commands = interpret_gamepad(sample, settings, true, true);
    assert(commands.steering > 0.0F && commands.steering < 0.15F);
    commands = interpret_gamepad(sample, settings, false, false);
    assert(commands.steering == 0.0F);
    sample.axes[static_cast<std::size_t>(GamepadAxis::left_x)] = -0.7F;
    commands = interpret_gamepad(sample, settings, true, true);
    assert(commands.steering < -0.6F);
    sample.axes[static_cast<std::size_t>(GamepadAxis::left_x)] = 0.7F;
    commands = interpret_gamepad(sample, settings, false, false);
    assert(commands.steering == 1.0F);

    // Trigger normalization is proportional in analog mode and has a stable
    // press/release hysteresis when mapped as digital input.
    sample.axes[static_cast<std::size_t>(GamepadAxis::right_trigger)] = 0.70F;
    commands = interpret_gamepad(sample, settings, true, true);
    assert(commands.throttle > 0.68F && commands.throttle < 0.70F);
    commands = interpret_gamepad(sample, settings, true, false);
    assert(commands.throttle == 1.0F);
    sample.axes[static_cast<std::size_t>(GamepadAxis::right_trigger)] = 0.40F;
    commands = interpret_gamepad(sample, settings, true, false,
                                 gamepad_action_bit(GamepadAction::accelerate));
    assert(commands.throttle == 1.0F);
    sample.axes[static_cast<std::size_t>(GamepadAxis::right_trigger)] = 0.20F;
    commands = interpret_gamepad(sample, settings, true, false,
                                 gamepad_action_bit(GamepadAction::accelerate));
    assert(commands.throttle == 0.0F);

    sample.buttons = std::uint32_t{1} << static_cast<unsigned>(GamepadButton::dpad_left);
    commands = interpret_gamepad(sample, settings, false, false);
    assert(commands.steering == -1.0F);
    assert((commands.active_actions & gamepad_action_bit(GamepadAction::steer_left)) != 0U);
    assert((commands.active_actions & gamepad_action_bit(GamepadAction::steer_right)) == 0U);
    sample.buttons |= std::uint32_t{1} << static_cast<unsigned>(GamepadButton::south);
    commands = interpret_gamepad(sample, settings, false, false);
    assert((commands.active_actions & gamepad_action_bit(GamepadAction::front_weapon_1)) != 0U);
    sample.connected = false;
    commands = interpret_gamepad(sample, settings, true, true, 0xffffffffU);
    assert(commands.active_actions == 0U && commands.steering == 0.0F && commands.throttle == 0.0F);

    // Split-axis steering follows the steering switch, independent of the
    // pedal switch. Each one-sided input retains its sign and magnitude.
    auto separate = defaults;
    separate.bindings[static_cast<unsigned>(GamepadAction::steer_left)] =
        defaults.bindings[static_cast<unsigned>(GamepadAction::brake)];
    separate.bindings[static_cast<unsigned>(GamepadAction::steer_right)] =
        defaults.bindings[static_cast<unsigned>(GamepadAction::accelerate)];
    sample = complete;
    sample.axes[static_cast<unsigned>(GamepadAxis::left_trigger)] = 0.4F;
    commands = interpret_gamepad(sample, separate, true, false);
    assert(commands.steering < -0.37F && commands.steering > -0.38F && commands.brake == 0);
    commands = interpret_gamepad(sample, separate, false, true);
    assert(commands.steering == 0 && commands.brake > 0.37F);
    sample.axes[static_cast<unsigned>(GamepadAxis::right_trigger)] = 0.4F;
    assert(interpret_gamepad(sample, separate, true, true).steering == 0);
    sample.axes[static_cast<unsigned>(GamepadAxis::right_trigger)] = 1.0F;
    assert(interpret_gamepad(sample, separate, false, true).steering == 1);
    sample.axes[static_cast<unsigned>(GamepadAxis::left_x)] = -1.0F;
    assert(interpret_gamepad(sample, separate, true, true).steering == -1);

    // Binding capture ignores stick drift, catches a deliberate axis move,
    // recognizes trigger travel and accepts button edges.
    auto before = complete;
    GamepadDeviceSnapshot after = before;
    after.axes[0] = 0.02F;
    assert(!capture_gamepad_binding(after, before, GamepadAction::steering));
    after.axes[0] = -0.7F;
    auto captured = capture_gamepad_binding(after, before, GamepadAction::steering);
    assert(captured && captured->type == GamepadBindingType::axis && captured->index == 0U &&
           captured->mode == GamepadAxisMode::signed_axis);
    after = before;
    after.axes[static_cast<std::size_t>(GamepadAxis::left_trigger)] = 0.4F;
    assert(!capture_gamepad_binding(after, before, GamepadAction::steering));
    captured = capture_gamepad_binding(after, before, GamepadAction::accelerate);
    assert(captured && captured->index == static_cast<std::uint8_t>(GamepadAxis::left_trigger) &&
           captured->mode == GamepadAxisMode::positive);
    after = before;
    after.axes[static_cast<std::size_t>(GamepadAxis::left_y)] = -0.35F;
    captured = capture_gamepad_binding(after, before, GamepadAction::menu_up);
    assert(captured && captured->index == static_cast<std::uint8_t>(GamepadAxis::left_y) &&
           captured->mode == GamepadAxisMode::negative);
    assert(gamepad_binding_value(*captured, after, GamepadCalibration{}) > 0.25F);
    after = before;
    after.buttons = std::uint32_t{1} << static_cast<unsigned>(GamepadButton::west);
    assert(!capture_gamepad_binding(after, before, GamepadAction::steering));
    captured = capture_gamepad_binding(after, before, GamepadAction::confirm);
    assert(captured && captured->type == GamepadBindingType::button &&
           captured->index == static_cast<std::uint8_t>(GamepadButton::west));
    after = before;
    before.axes[static_cast<std::size_t>(GamepadAxis::left_x)] = 0.7F;
    after = before;
    after.axes[static_cast<std::size_t>(GamepadAxis::left_x)] = 0.0F;
    assert(!capture_gamepad_binding(after, before, GamepadAction::menu_right));
    before = complete;
    before.axes[static_cast<std::size_t>(GamepadAxis::right_trigger)] = 0.8F;
    after = complete;
    assert(!capture_gamepad_binding(after, before, GamepadAction::accelerate));
    after.axes[static_cast<std::size_t>(GamepadAxis::left_x)] = 0.31F;
    captured = capture_gamepad_binding(after, {}, GamepadAction::menu_right);
    assert(captured && captured->mode == GamepadAxisMode::positive);

    // Apply the measured physical center before splitting a stick axis into
    // positive and negative actions.
    sample = complete;
    GamepadCalibration calibrated;
    calibrated.stick_center[0] = 0.2F;
    const GamepadBinding right_half{GamepadBindingType::axis, 0U, GamepadAxisMode::positive};
    sample.axes[0] = 0.2F;
    assert(gamepad_binding_value(right_half, sample, calibrated) == 0.0F);
    sample.axes[0] = 0.6F;
    assert(gamepad_binding_value(right_half, sample, calibrated) > 0.4F);

    // The replacement controller has no left stick. The saved trim from
    // the previous one must not create movement from a missing axis.
    sample.available_axes &= ~1U;
    sample.axes[0] = 0.0F;
    assert(gamepad_binding_value(steering_binding, sample, calibrated) == 0.0F);
    sample.axes[0] = 1.0F;
    assert(!capture_gamepad_binding(sample, complete, GamepadAction::steering));
    sample = complete;
    sample.instance_id = 8;
    sample.buttons = 1U;
    assert(!capture_gamepad_binding(sample, complete, GamepadAction::confirm));

    // Automatic P1 skips all explicit reservations and does not duplicate a
    // device already claimed by another local player.
    std::array<GamepadSettings, 4U> players{};
    players[0].device_id = std::string(automatic_gamepad_device_id);
    players[1].device_id = "pad-a";
    std::array<GamepadDeviceSnapshot, 2U> devices{};
    devices[0].device_id = "pad-a";
    devices[1].device_id = "pad-b";
    GamepadAssignmentResolver resolver;
    const auto assigned = resolver.resolve(players, devices);
    assert(assigned[0] == &devices[1]);
    assert(assigned[1] == &devices[0]);
    players[2].device_id = "pad-a";
    const auto duplicates = resolver.resolve(players, devices);
    assert(duplicates[1] == &devices[0] && duplicates[2] == nullptr);
    players[1].device_id = "missing-pad";
    const auto unplugged = resolver.resolve(players, devices);
    assert(unplugged[0] == &devices[1] && unplugged[1] == nullptr);

    // Automatic seats retain surviving controller ownership through a hot
    // unplug, then fill the disconnected seat when its pad returns.
    players = {};
    players[0].device_id = std::string(automatic_gamepad_device_id);
    players[1].device_id = std::string(automatic_gamepad_device_id);
    resolver.reset();
    const auto initial = resolver.resolve(players, devices);
    assert(initial[0] == &devices[0] && initial[1] == &devices[1]);
    std::array<GamepadDeviceSnapshot, 1U> remaining{devices[1]};
    const auto while_unplugged = resolver.resolve(players, remaining);
    assert(while_unplugged[0] == nullptr && while_unplugged[1] == &remaining[0]);
    std::array<GamepadDeviceSnapshot, 2U> reconnected{devices[1], devices[0]};
    const auto after_reconnect = resolver.resolve(players, reconnected);
    assert(after_reconnect[0] == &reconnected[1] && after_reconnect[1] == &reconnected[0]);

    // Changing a later seat from automatic to explicit takes priority, even
    // when the earlier seat had been using that controller on the last poll.
    players[3].device_id = "pad-a";
    const auto manual = resolver.resolve(players, reconnected);
    assert(!manual[0] && manual[1] == &reconnected[0] && manual[3] == &reconnected[1]);
    players[3].device_id.clear();
    const auto released = resolver.resolve(players, reconnected);
    assert(released[0] == &reconnected[1] && released[1] == &reconnected[0] && !released[3]);

    assert(gamepad_action_label(GamepadAction::rear_weapon) == "Rear weapon");
    assert(gamepad_binding_label({GamepadBindingType::axis, 4U, GamepadAxisMode::positive}) ==
           "Left trigger");
}
