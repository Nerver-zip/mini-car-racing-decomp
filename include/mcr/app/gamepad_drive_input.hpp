#pragma once

#include "mcr/app/gamepad.hpp"
#include "mcr/app/player_vehicle_input.hpp"
#include "mcr/lan/checkpoint.hpp"

#include <algorithm>
#include <cstdint>

namespace mcr::app {

// VehicleFleet's action layout is front weapons 0..2, extra, then rear.
[[nodiscard]] constexpr std::uint32_t
gamepad_action_buttons(const GamepadCommands &commands) noexcept {
    std::uint32_t result{};
    for (std::size_t front = 0U; front < 3U; ++front) {
        const auto action = static_cast<GamepadAction>(
            static_cast<unsigned>(GamepadAction::front_weapon_1) + static_cast<unsigned>(front));
        if (commands.active_actions & gamepad_action_bit(action))
            result |= 1U << front;
    }
    if (commands.active_actions & gamepad_action_bit(GamepadAction::extra))
        result |= 1U << 3U;
    if (commands.active_actions & gamepad_action_bit(GamepadAction::rear_weapon))
        result |= 1U << 4U;
    return result;
}

// Mix a controller with existing keyboard commands. Matching directions
// reinforce each other, opposite directions cancel as they do in the
// original digital key poll, and analog features preserve pedal pressure.
[[nodiscard]] inline PlayerVehicleInput
combine_gamepad_player_input(simulation::OriginalVehicleInput keyboard,
                             const GamepadCommands &commands, bool analog_steering,
                             bool analog_pedals) noexcept {
    PlayerVehicleInput result;
    result.digital = keyboard;
    result.digital.steering = std::clamp(keyboard.steering + commands.steering, -1.0F, 1.0F);
    result.digital.buttons |= gamepad_action_buttons(commands);
    result.analog_steering = std::clamp(keyboard.steering + commands.steering, -1.0F, 1.0F);
    result.analog_throttle =
        std::clamp(std::max(keyboard.throttle, 0.0F) + commands.throttle, 0.0F, 1.0F);
    result.analog_brake =
        std::clamp(std::max(-keyboard.throttle, 0.0F) + commands.brake, 0.0F, 1.0F);
    // Saturate each original forward/reverse channel before resolving the
    // opposite commands. This matches digital LAN masks and analog pedals.
    result.digital.throttle = result.analog_throttle - result.analog_brake;
    result.analog_steering_enabled = analog_steering;
    result.analog_pedals_enabled = analog_pedals;
    return result;
}

// LAN protocol 3, sender side. A keyboard mask keeps its digital meaning:
// each key contributes a full-scale endpoint and opposite keys cancel.
[[nodiscard]] inline simulation::OriginalVehicleInput
lan_keyboard_input(std::uint16_t mask) noexcept {
    return lan::controls(lan::command_from_mask(mask & lan::button_mask));
}

// Resolve the player's keyboard and controller exactly as offline play does
// (combine_gamepad_player_input with that player's enabled features), then
// quantize once. Every peer, the sender included, applies lan::controls of
// the transmitted command, never the unquantized local value.
[[nodiscard]] inline lan::Command lan_player_command(const PlayerVehicleInput &input) noexcept {
    return lan::quantize(resolve_player_vehicle_input(input));
}

} // namespace mcr::app
