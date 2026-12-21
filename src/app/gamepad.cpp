#include "mcr/app/gamepad.hpp"

#include <algorithm>
#include <cmath>

namespace mcr::app {
namespace {
constexpr std::array<std::string_view, gamepad_action_count> action_labels{
    "Steering",       "Steer left",     "Steer right", "Accelerate", "Brake",     "Front weapon 1",
    "Front weapon 2", "Front weapon 3", "Rear weapon", "Extra",      "Pause",     "Confirm",
    "Cancel",         "Menu up",        "Menu down",   "Menu left",  "Menu right"};
constexpr std::array<std::string_view, gamepad_axis_count> axis_labels{
    "Left stick X",  "Left stick Y", "Right stick X",
    "Right stick Y", "Left trigger", "Right trigger"};
constexpr std::array<std::string_view, gamepad_button_count> button_labels{
    "South (A / Cross)",
    "East (B / Circle)",
    "West (X / Square)",
    "North (Y / Triangle)",
    "Back / Select",
    "Guide",
    "Start",
    "Left stick press",
    "Right stick press",
    "Left shoulder",
    "Right shoulder",
    "D-pad up",
    "D-pad down",
    "D-pad left",
    "D-pad right",
    "Misc 1",
    "Right paddle 1",
    "Left paddle 1",
    "Right paddle 2",
    "Left paddle 2",
    "Touchpad",
    "Misc 2",
    "Misc 3",
    "Misc 4",
    "Misc 5",
    "Misc 6",
};

[[nodiscard]] constexpr std::size_t index(GamepadAction action) noexcept {
    return static_cast<std::size_t>(action);
}
[[nodiscard]] float unit(float value) noexcept { return std::clamp(value, 0.0F, 1.0F); }
[[nodiscard]] float signed_unit(float value) noexcept { return std::clamp(value, -1.0F, 1.0F); }
[[nodiscard]] float curved(float value, const GamepadCalibration &c) noexcept {
    const float magnitude = std::clamp(std::abs(value), 0.0F, 1.0F);
    const float dz = std::clamp(c.stick_deadzone, 0.0F, 0.95F);
    if (magnitude <= dz)
        return 0.0F;
    const float normalized = (magnitude - dz) / (1.0F - dz);
    const float sensitivity = std::clamp(c.sensitivity, 0.25F, 4.0F);
    const float shaped = std::pow(normalized, 1.0F / sensitivity);
    return std::copysign(std::clamp(shaped, 0.0F, 1.0F), value);
}
[[nodiscard]] float trigger_value(float value, const GamepadCalibration &c) noexcept {
    const float dz = std::clamp(c.trigger_deadzone, 0.0F, 0.95F);
    value = unit(value);
    return value <= dz ? 0.0F : (value - dz) / (1.0F - dz);
}
[[nodiscard]] bool active(float value, std::uint32_t previous, GamepadAction action,
                          const GamepadCalibration &c) noexcept {
    const bool was_active = (previous & gamepad_action_bit(action)) != 0U;
    const float threshold =
        was_active ? std::max(0.02F, c.digital_release_threshold) : c.digital_press_threshold;
    return value >= std::clamp(threshold, 0.02F, 1.0F);
}
[[nodiscard]] float binding_raw(const GamepadBinding &binding, const GamepadDeviceSnapshot &sample,
                                const GamepadCalibration &calibration) noexcept {
    if (!sample.connected)
        return 0.0F;
    if (binding.type == GamepadBindingType::button) {
        if (binding.index >= gamepad_button_count ||
            !(sample.available_buttons & (1U << binding.index)))
            return 0.0F;
        return (sample.buttons & (std::uint32_t{1} << binding.index)) != 0U ? 1.0F : 0.0F;
    }
    if (binding.type != GamepadBindingType::axis || binding.index >= gamepad_axis_count ||
        !(sample.available_axes & (1U << binding.index)))
        return 0.0F;
    float axis = sample.axes[binding.index];
    if (binding.index >= static_cast<std::uint8_t>(GamepadAxis::left_trigger))
        return unit(axis);
    // Center calibration belongs to the physical stick axis and must precede
    // direction splitting, otherwise a noisy center can activate both sides.
    if (binding.index < calibration.stick_center.size()) {
        const float center = std::clamp(calibration.stick_center[binding.index], -0.5F, 0.5F);
        axis = (axis - center) / (axis >= center ? (1.0F - center) : (1.0F + center));
        axis = signed_unit(axis);
    }
    switch (binding.mode) {
    case GamepadAxisMode::signed_axis:
        return axis;
    case GamepadAxisMode::positive:
        return unit(axis);
    case GamepadAxisMode::negative:
        return unit(-axis);
    }
    return 0.0F;
}
[[nodiscard]] float binding_value(const GamepadBinding &binding,
                                  const GamepadDeviceSnapshot &sample,
                                  const GamepadCalibration &calibration) noexcept {
    float value = binding_raw(binding, sample, calibration);
    if (binding.type != GamepadBindingType::axis)
        return value;
    const bool trigger = binding.index >= static_cast<std::uint8_t>(GamepadAxis::left_trigger);
    if (trigger)
        return trigger_value(value, calibration);
    return curved(value, calibration);
}

} // namespace

GamepadSettings::GamepadSettings() {
    using A = GamepadAction;
    using B = GamepadButton;
    const auto button = [this](A action, B source) {
        bindings[index(action)][0] = {GamepadBindingType::button,
                                      static_cast<std::uint8_t>(source)};
    };
    const auto axis = [this](A action, GamepadAxis source, GamepadAxisMode direction) {
        bindings[index(action)][0] = {GamepadBindingType::axis, static_cast<std::uint8_t>(source),
                                      direction};
    };
    axis(A::steering, GamepadAxis::left_x, GamepadAxisMode::signed_axis);
    button(A::steer_left, B::dpad_left);
    button(A::steer_right, B::dpad_right);
    axis(A::accelerate, GamepadAxis::right_trigger, GamepadAxisMode::positive);
    axis(A::brake, GamepadAxis::left_trigger, GamepadAxisMode::positive);
    button(A::front_weapon_1, B::south);
    button(A::front_weapon_2, B::west);
    button(A::front_weapon_3, B::north);
    button(A::rear_weapon, B::east);
    button(A::extra, B::right_shoulder);
    button(A::pause, B::start);
    button(A::confirm, B::south);
    button(A::cancel, B::east);
    button(A::menu_up, B::dpad_up);
    button(A::menu_down, B::dpad_down);
    button(A::menu_left, B::dpad_left);
    button(A::menu_right, B::dpad_right);
}

std::array<const GamepadDeviceSnapshot *, 4U>
GamepadAssignmentResolver::resolve(const std::array<GamepadSettings, 4U> &settings,
                                   std::span<const GamepadDeviceSnapshot> devices) {
    std::array<const GamepadDeviceSnapshot *, 4U> result{};
    const auto claim = [&](std::size_t seat, std::string_view id) {
        for (const auto &device : devices) {
            if (!device.connected || (!id.empty() && id != device.device_id))
                continue;
            const auto taken = [&](const auto *other) {
                return other && other->device_id == device.device_id;
            };
            if (std::ranges::none_of(result, taken)) {
                result[seat] = &device;
                return;
            }
        }
    };

    // First reserve every explicit choice. A duplicate goes to the first
    // seat only. An absent device cannot be claimed by an automatic seat.
    for (std::size_t seat = 0; seat < settings.size(); ++seat) {
        const auto &id = settings[seat].device_id;
        if (!id.empty() && id != automatic_gamepad_device_id)
            claim(seat, id);
    }
    // Reserve all surviving automatic assignments before filling gaps, so
    // unplugging P1 cannot take P2's still-connected controller.
    for (std::size_t seat = 0; seat < settings.size(); ++seat)
        if (settings[seat].device_id == automatic_gamepad_device_id && !resolved_ids_[seat].empty())
            claim(seat, resolved_ids_[seat]);
    for (std::size_t seat = 0; seat < settings.size(); ++seat) {
        const bool automatic = settings[seat].device_id == automatic_gamepad_device_id;
        if (automatic && !result[seat])
            claim(seat, {});
        if (automatic && result[seat])
            resolved_ids_[seat] = result[seat]->device_id;
        else
            resolved_ids_[seat].clear();
    }
    return result;
}

std::string_view gamepad_action_label(GamepadAction action) noexcept {
    const auto i = index(action);
    return i < action_labels.size() ? action_labels[i] : std::string_view{"Unknown action"};
}
std::string_view gamepad_axis_label(GamepadAxis axis) noexcept {
    const auto i = static_cast<std::size_t>(axis);
    return i < axis_labels.size() ? axis_labels[i] : std::string_view{"Unknown axis"};
}
std::string gamepad_binding_label(const GamepadBinding &binding) {
    if (binding.type == GamepadBindingType::none)
        return "Unassigned";
    if (binding.type == GamepadBindingType::button) {
        return binding.index < button_labels.size() ? std::string(button_labels[binding.index])
                                                    : "Unknown button";
    }
    if (binding.index >= axis_labels.size())
        return "Unknown axis";
    std::string result(axis_labels[binding.index]);
    if (binding.index < static_cast<std::uint8_t>(GamepadAxis::left_trigger)) {
        if (binding.mode == GamepadAxisMode::positive)
            result += " +";
        if (binding.mode == GamepadAxisMode::negative)
            result += " −";
    }
    return result;
}

float gamepad_binding_value(const GamepadBinding &binding, const GamepadDeviceSnapshot &sample,
                            const GamepadCalibration &calibration) noexcept {
    return binding_value(binding, sample, calibration);
}

GamepadCommands interpret_gamepad(const GamepadDeviceSnapshot &sample,
                                  const GamepadSettings &settings, bool analog_steering,
                                  bool analog_pedals, std::uint32_t previous_actions) noexcept {
    GamepadCommands output;
    if (!sample.connected)
        return output;
    std::array<float, gamepad_action_count> values{};
    for (std::size_t action = 0U; action < gamepad_action_count; ++action) {
        for (const auto &binding : settings.bindings[action]) {
            const float value = binding_value(binding, sample, settings.calibration);
            // An unbound alternate must not erase a negative stick value.
            if (std::abs(value) > std::abs(values[action]))
                values[action] = value;
        }
    }
    for (std::size_t action = 0U; action < gamepad_action_count; ++action) {
        const auto id = static_cast<GamepadAction>(action);
        float measure = values[action];
        if (id == GamepadAction::steering)
            measure = std::abs(measure);
        if (active(measure, previous_actions, id, settings.calibration))
            output.active_actions |= gamepad_action_bit(id);
    }

    const auto steer_index = index(GamepadAction::steering);
    float steer = values[steer_index];
    if (settings.calibration.invert_steering)
        steer = -steer;
    if (!analog_steering) {
        const bool active_axis =
            (output.active_actions & gamepad_action_bit(GamepadAction::steering)) != 0U;
        steer = active_axis ? std::copysign(1.0F, steer) : 0.0F;
    }
    const auto amount = [&](GamepadAction action, bool proportional) {
        const bool held = (output.active_actions & gamepad_action_bit(action)) != 0U;
        return proportional ? unit(values[index(action)]) : (held ? 1.0F : 0.0F);
    };
    // A pair of triggers or half axes can stand in for a bidirectional stick.
    // Prefer the stronger control. A D-pad overrides the stick on a tie.
    const float split = amount(GamepadAction::steer_right, analog_steering) -
                        amount(GamepadAction::steer_left, analog_steering);
    output.steering = std::abs(split) >= std::abs(steer) ? split : signed_unit(steer);
    output.throttle = amount(GamepadAction::accelerate, analog_pedals);
    output.brake = amount(GamepadAction::brake, analog_pedals);
    return output;
}

GamepadCommands GamepadDriveState::poll(const GamepadDeviceSnapshot *device,
                                        const GamepadSettings &settings, bool analog_steering,
                                        bool analog_pedals) noexcept {
    if (!device || !device->connected) {
        *this = {};
        return {};
    }
    if (instance_ != device->instance_id) {
        instance_ = device->instance_id;
        held_buttons_ = device->buttons;
        held_axes_ = device->available_axes;
        previous_actions_ = 0;
    }
    held_buttons_ &= device->buttons;
    const auto blocked_axes = held_axes_;
    for (std::size_t i = 0; held_axes_ && i < gamepad_axis_count; ++i) {
        if (!(held_axes_ & (1U << i)))
            continue;
        const GamepadBinding axis{GamepadBindingType::axis, static_cast<std::uint8_t>(i),
                                  GamepadAxisMode::signed_axis};
        // With the deadzone set to zero an analog sensor may never report
        // exactly its measured center. Allow 1% noise when rearming only.
        // Suppress the release sample itself, then use the configured curve.
        const auto &calibration = settings.calibration;
        const float deadzone = i < calibration.stick_center.size() ? calibration.stick_deadzone
                                                                   : calibration.trigger_deadzone;
        if (std::abs(binding_raw(axis, *device, calibration)) <= std::max(0.01F, deadzone))
            held_axes_ &= ~(1U << i);
    }
    // Copy only the live values. Device identifiers can contain long paths.
    GamepadDeviceSnapshot sample;
    sample.axes = device->axes;
    sample.buttons = device->buttons & ~held_buttons_;
    sample.available_buttons = device->available_buttons;
    sample.available_axes = device->available_axes & ~blocked_axes;
    const auto result =
        interpret_gamepad(sample, settings, analog_steering, analog_pedals, previous_actions_);
    pause_pressed_ = (result.active_actions & ~previous_actions_ &
                      gamepad_action_bit(GamepadAction::pause)) != 0;
    previous_actions_ = result.active_actions;
    return result;
}

std::optional<GamepadBinding> capture_gamepad_binding(const GamepadDeviceSnapshot &current,
                                                      const GamepadDeviceSnapshot &baseline,
                                                      GamepadAction action) noexcept {
    if (!current.connected || !baseline.connected || current.instance_id != baseline.instance_id ||
        current.device_id != baseline.device_id)
        return std::nullopt;
    // Steering spans left and right. Use the separate steer_left and
    // steer_right actions for one-sided controls such as buttons/triggers.
    const bool full_axis = action == GamepadAction::steering;
    const std::uint32_t pressed = current.buttons & current.available_buttons & ~baseline.buttons;
    if (!full_axis && pressed != 0U) {
        for (std::size_t button = 0U; button < gamepad_button_count; ++button) {
            if ((pressed & (std::uint32_t{1} << button)) != 0U)
                return GamepadBinding{GamepadBindingType::button, static_cast<std::uint8_t>(button),
                                      GamepadAxisMode::signed_axis};
        }
    }
    float largest = 0.0F;
    std::optional<GamepadBinding> found;
    for (std::size_t axis = 0U; axis < gamepad_axis_count; ++axis) {
        const float delta = current.axes[axis] - baseline.axes[axis];
        const bool trigger = axis >= static_cast<std::size_t>(GamepadAxis::left_trigger);
        if (!(current.available_axes & (1U << axis)) || (full_axis && trigger))
            continue;
        const float current_magnitude = std::abs(current.axes[axis]);
        const float baseline_magnitude = std::abs(baseline.axes[axis]);
        // Capture deliberate travel away from center. A user releasing a
        // resting trigger or stick while opening capture must not bind it.
        const float score =
            trigger
                ? delta
                : ((current.axes[axis] * baseline.axes[axis] < 0.0F && current_magnitude >= 0.30F)
                       ? std::abs(delta)
                       : current_magnitude - baseline_magnitude);
        const float gate = trigger ? 0.22F : 0.30F;
        if (score <= gate || score <= largest)
            continue;
        largest = score;
        found = GamepadBinding{GamepadBindingType::axis, static_cast<std::uint8_t>(axis),
                               GamepadAxisMode::positive};
        if (!trigger) {
            if (full_axis)
                found->mode = GamepadAxisMode::signed_axis;
            else
                found->mode = current.axes[axis] >= 0.0F ? GamepadAxisMode::positive
                                                         : GamepadAxisMode::negative;
        }
    }
    return found;
}

} // namespace mcr::app
