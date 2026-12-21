#include "mcr/app/championship_input.hpp"
#include "mcr/app/gamepad_drive_input.hpp"
#include "mcr/lan/checkpoint.hpp"

#include <cassert>
#include <limits>
#include <cstdint>

namespace {
void all_digital_commands() {
    using namespace mcr::app;
    // Every combination of two pedals, two directions and five race
    // actions, including opposites. Compare the resulting commands, since
    // left and right together have the same effect as neither.
    const GamepadSettings settings;
    GamepadDeviceSnapshot device;
    device.available_axes = device.available_buttons = 0xffffffffU;
    constexpr std::array buttons{GamepadButton::dpad_left, GamepadButton::dpad_right,
                                 GamepadButton::south,     GamepadButton::west,
                                 GamepadButton::north,     GamepadButton::right_shoulder,
                                 GamepadButton::east};
    for (std::uint16_t mask = 0; mask < 512; ++mask) {
        device.axes[static_cast<unsigned>(GamepadAxis::right_trigger)] = (mask & 1) ? 1.F : 0.F;
        device.axes[static_cast<unsigned>(GamepadAxis::left_trigger)] = (mask & 2) ? 1.F : 0.F;
        device.buttons = 0;
        for (std::size_t i = 0; i < buttons.size(); ++i)
            if (mask & (4U << i))
                device.buttons |= 1U << static_cast<unsigned>(buttons[i]);
        const auto expected = lan_keyboard_input(mask);
        const auto check = [&](const auto &command) {
            assert(command.steering == expected.steering && command.throttle == expected.throttle &&
                   command.buttons == expected.buttons);
        };
        for (bool steering : {false, true}) {
            for (bool pedals : {false, true}) {
                const auto pad = interpret_gamepad(device, settings, steering, pedals);
                check(resolve_player_vehicle_input(
                    combine_gamepad_player_input({}, pad, steering, pedals)));
                check(resolve_player_vehicle_input(
                    combine_gamepad_player_input(expected, {}, steering, pedals)));
                // Protocol 3 keeps digital controller settings and keys exact.
                const auto sent = lan_player_command(combine_gamepad_player_input({}, pad, steering, pedals));
                assert(sent == mcr::lan::command_from_mask(mask));
                check(mcr::lan::controls(sent));
            }
        }
    }
}

void transitions() {
    using namespace mcr::app;
    GamepadDeviceSnapshot pad;
    pad.available_axes = pad.available_buttons = 0xffffffffU;
    pad.instance_id = 1;
    const auto south = 1U << static_cast<unsigned>(GamepadButton::south);
    const auto start = 1U << static_cast<unsigned>(GamepadButton::start);
    const auto stick = static_cast<unsigned>(GamepadAxis::left_x);
    const auto trigger = static_cast<unsigned>(GamepadAxis::right_trigger);
    GamepadDriveState input;
    const GamepadSettings settings;
    const auto poll = [&] { return input.poll(&pad, settings, true, true); };

    // The menu confirmation must not fire the first weapon. A held trigger
    // on focus return must not prevent new steering or pause presses.
    pad.buttons = south;
    pad.axes[trigger] = 1.0F;
    assert(lan_player_command(combine_gamepad_player_input({}, poll(), true, true)).empty());
    pad.axes[stick] = -0.5F;
    pad.buttons |= start;
    const auto turning = poll();
    assert(turning.throttle == 0.0F && turning.steering < -0.40F);
    assert(gamepad_action_buttons(turning) == 0 && input.pause_pressed());
    (void)poll();
    assert(!input.pause_pressed());
    pad.axes[trigger] = 0.02F;
    pad.buttons = 0;
    (void)poll();
    pad.axes[trigger] = 0.5F;
    pad.buttons = south;
    const auto driving = poll();
    assert(driving.throttle > 0.45F && driving.throttle < 0.50F);
    assert(gamepad_action_buttons(driving) == 1);
    ++pad.instance_id;
    assert(lan_player_command(combine_gamepad_player_input({}, poll(), true, true)).empty());
    pad.axes[stick] = 0.02F;
    (void)poll();
    pad.axes[stick] = 0.5F;
    assert(poll().steering > 0.40F);
    assert(input.poll(nullptr, settings, true, true).active_actions == 0U);
    assert(lan_player_command(combine_gamepad_player_input({}, poll(), true, true)).empty());

    // A calibrated stick and a trigger need not return to the exact same
    // ADC sample, even with both user deadzones at zero.
    GamepadSettings sensitive;
    sensitive.calibration.stick_center[stick] = 0.1F;
    sensitive.calibration.stick_deadzone = sensitive.calibration.trigger_deadzone = 0;
    pad.axes[stick] = 0.101F;
    pad.axes[trigger] = 0.002F;
    const auto released = input.poll(&pad, sensitive, true, true);
    assert(released.steering == 0 && released.throttle == 0);
    pad.axes[stick] = 0.55F;
    pad.axes[trigger] = 0.25F;
    const auto rearmed = input.poll(&pad, sensitive, true, true);
    assert(rearmed.steering > 0.49F && rearmed.steering < 0.51F && rearmed.throttle == 0.25F);
}
// LAN protocol 3 quantization and application (formats/NATIVE-LAN.md).
void analog_commands() {
    using namespace mcr::app;
    using mcr::lan::Command;
    using mcr::lan::controls;
    using mcr::lan::quantize_axis;
    // Endpoints, neutral and exact binary fractions survive unchanged.
    for (float v : {-1.0F, -0.5F, -0.25F, 0.0F, 0.25F, 0.5F, 1.0F, 1.0F / 1024.0F, -3.0F / 1024.0F})
        assert(static_cast<float>(quantize_axis(v)) / 1024.0F == v);
    // Round half away from zero, independent of the FPU rounding mode.
    assert(quantize_axis(0.5F / 1024.0F) == 1 && quantize_axis(-0.5F / 1024.0F) == -1);
    assert(quantize_axis(0.4999F / 1024.0F) == 0 && quantize_axis(1.5F / 1024.0F) == 2);
    assert(quantize_axis(2.5F / 1024.0F) == 3 && quantize_axis(-2.5F / 1024.0F) == -3);
    // Out-of-range and non-finite samples are clamped or neutral.
    assert(quantize_axis(1.7F) == 1024 && quantize_axis(-9.0F) == -1024);
    assert(quantize_axis(std::numeric_limits<float>::quiet_NaN()) == 0);
    assert(quantize_axis(std::numeric_limits<float>::infinity()) == 0);
    // Every representable command decodes exactly and re-quantizes to itself:
    // the sender's own simulation receives the same value as its peers.
    for (int q = -1024; q <= 1024; ++q) {
        const Command c{3, false, static_cast<std::int16_t>(q), static_cast<std::int16_t>(-q)};
        const auto applied = controls(c);
        assert(applied.steering * 1024.0F == static_cast<float>(q));
        assert(mcr::lan::quantize(applied) == c);
    }
    // All 512 key masks: protocol 3 applies exactly what protocol 2 applied.
    for (std::uint16_t mask = 0; mask < 512; ++mask) {
        const auto keys = mcr::simulation::original_input_from_drive_keys(
            mask & 4, mask & 8, mask & 1, mask & 2);
        const auto applied = controls(mcr::lan::command_from_mask(mask));
        assert(applied.steering == keys.steering && applied.throttle == keys.throttle &&
               applied.buttons == ((mask >> 4) & 31U));
    }
    assert(mcr::lan::command_from_mask(mcr::lan::retain_controls) == (Command{0, true, 0, 0}));

    // Mixed play on one peer or across peers: a keyboard driver's command
    // has endpoints only, a controller can supply partial values, and each
    // player's switches decide whether partial input is transmitted.
    GamepadCommands pad{.steering = 0.3F, .throttle = 0.6F, .brake = 0.2F};
    const auto analog = lan_player_command(combine_gamepad_player_input({}, pad, true, true));
    assert(analog == (Command{0, false, 307, 410}));
    // 0.3 * 1024 = 307.2 and (0.6 - 0.2) * 1024 = 409.6, rounded once.
    const auto steering_only =
        lan_player_command(combine_gamepad_player_input({}, {.steering = 0.3F}, true, false));
    assert(steering_only == (Command{0, false, 307, 0}));
    // Digital settings: the commands interpret_gamepad produces are 0 or 1.
    const auto digital =
        lan_player_command(combine_gamepad_player_input({}, {.steering = -1.0F, .throttle = 1.0F},
                                                        false, false));
    assert(digital == mcr::lan::command_from_mask(0x05));
    // Simultaneous equal pedals cancel before quantization.
    assert(lan_player_command(
               combine_gamepad_player_input({}, {.throttle = 0.7F, .brake = 0.7F}, true, true))
               .throttle == 0);
    // A keyboard key on the same seat saturates the controller's channel.
    const auto keyboard_and_pad = lan_player_command(
        combine_gamepad_player_input(lan_keyboard_input(0x01), {.brake = 0.25F}, true, true));
    assert(keyboard_and_pad.throttle == 768);
    const auto keyboard = lan_player_command(
        combine_gamepad_player_input(lan_keyboard_input(0x1f9), {}, true, true));
    assert(keyboard == mcr::lan::command_from_mask(0x1f9));
}
} // namespace

int main() {
    analog_commands();
    all_digital_commands();
    transitions();
    using namespace mcr::app;
    GamepadCommands commands;
    commands.steering = -1.0F;
    commands.throttle = 1.0F;
    commands.brake = 1.0F;
    for (const auto action :
         {GamepadAction::front_weapon_1, GamepadAction::front_weapon_2,
          GamepadAction::front_weapon_3, GamepadAction::extra, GamepadAction::rear_weapon})
        commands.active_actions |= gamepad_action_bit(action);
    assert(gamepad_action_buttons(commands) == 0x1fU);
    // Full steering and opposing full pedals: actions and left only.
    assert(lan_player_command(combine_gamepad_player_input({}, commands, false, false)) ==
           (mcr::lan::Command{0x1f, false, -1024, 0}));

    commands.steering = 1.0F;
    assert(lan_player_command(combine_gamepad_player_input({}, commands, true, true)) ==
           (mcr::lan::Command{0x1f, false, 1024, 0}));
    commands.steering = 0.0F;
    commands.throttle = 0.0F;
    commands.brake = 0.0F;
    commands.active_actions = 0U;
    assert(lan_player_command(combine_gamepad_player_input({}, commands, true, true)).empty());

    mcr::simulation::OriginalVehicleInput keyboard{
        .steering = -1.0F, .throttle = 1.0F, .buttons = 2U};
    commands.steering = 1.0F;
    commands.throttle = 0.4F;
    commands.brake = 0.25F;
    commands.active_actions = gamepad_action_bit(GamepadAction::rear_weapon);
    const auto combined = combine_gamepad_player_input(keyboard, commands, true, true);
    assert(combined.digital.steering == 0.0F);
    assert(combined.analog_steering == 0.0F);
    assert(combined.analog_throttle == 1.0F);
    assert(combined.analog_brake == 0.25F);
    assert(combined.digital.buttons == ((2U) | (1U << 4U)));
    const auto resolved = resolve_player_vehicle_input(combined);
    assert(resolved.steering == 0.0F && resolved.throttle == 0.75F);

    const auto digital_only =
        combine_gamepad_player_input({.steering = -1.0F, .throttle = 0.5F}, commands, false, false);
    assert(!digital_only.analog_steering_enabled && !digital_only.analog_pedals_enabled);
    assert(digital_only.digital.steering == 0.0F);
    assert(digital_only.digital.throttle == 0.65F);
    const auto resolved_digital = resolve_player_vehicle_input(digital_only);
    assert(resolved_digital.steering == 0.0F && resolved_digital.throttle == 0.65F);

    GamepadCommands opposing_pedals{.steering = 1.0F, .throttle = 1.0F, .brake = 1.0F};
    const auto saturated_opposition = combine_gamepad_player_input(
        {.steering = -1.0F, .throttle = 1.0F}, opposing_pedals, false, false);
    assert(saturated_opposition.digital.steering == 0.0F);
    assert(saturated_opposition.digital.throttle == 0.0F);
    const auto saturated_analog = combine_gamepad_player_input(
        {.steering = -1.0F, .throttle = 1.0F}, opposing_pedals, true, true);
    const auto resolved_saturated_analog = resolve_player_vehicle_input(saturated_analog);
    assert(resolved_saturated_analog.steering == 0.0F);
    assert(resolved_saturated_analog.throttle == 0.0F);
    const auto opposite_drive_signs =
        combine_gamepad_player_input({.throttle = -1.0F}, {.throttle = 1.0F}, false, false);
    assert(opposite_drive_signs.digital.throttle == 0.0F);

    // The driver profile slot can differ from the stable controller seat.
    ChampionshipLocalInputMap owners{};
    owners[0] = {2U, 7U};
    owners[1] = {5U, 3U};
    assert(championship_local_input_seat(owners, 2U) == 0U);
    assert(championship_local_input_seat(owners, 5U) == 1U);
    assert(!championship_local_input_seat(owners, 0U));
    // Unplugging one seat must not transfer commands, weapon presses, or
    // threshold history to a different owner's car.
    GamepadDeviceSnapshot a, b;
    a.instance_id = 5;
    b.instance_id = 9;
    a.available_axes = a.available_buttons = b.available_axes = b.available_buttons = 0xffffffffU;
    GamepadDriveState seats[2];
    GamepadSettings settings;
    const auto drive = [&](std::size_t row, const GamepadDeviceSnapshot *device,
                           mcr::simulation::OriginalVehicleInput keys = {}) {
        auto &seat = seats[*championship_local_input_seat(owners, row)];
        return resolve_player_vehicle_input(combine_gamepad_player_input(
            keys, seat.poll(device, settings, true, true), true, true));
    };
    (void)drive(2, &a);
    (void)drive(5, &b);
    a.axes[0] = -0.5F;
    b.axes[0] = 1.0F;
    a.axes[5] = 0.5F;
    b.axes[4] = 1.0F;
    a.buttons = 1U << static_cast<unsigned>(GamepadButton::south);
    b.buttons = 1U << static_cast<unsigned>(GamepadButton::east);
    const auto first = drive(2, &a, {.buttons = 2});
    const auto second = drive(5, &b);
    assert(first.steering < -0.4F && first.throttle > 0.45F && first.buttons == 3);
    assert(second.steering == 1 && second.throttle == -1 && second.buttons == 16);
    assert(drive(2, nullptr, {.throttle = 1}).throttle == 1);
    owners[0] = {5U, 3U, 1U};
    owners[1] = {};
    assert(championship_local_input_seat(owners, 5U) == 1U);
    assert(drive(5, &b).buttons == 16);
    ChampionshipLocalInputMap solo{};
    assert(championship_local_input_seat(solo, 0U) == 0U);
    assert(!championship_local_input_seat(solo, 1U));
}
