#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace mcr::app {

// These ordinals match SDL's standardized gamepad axes and buttons. The
// portable layer has no SDL dependency so settings and tests work headlessly.
enum class GamepadAxis : std::uint8_t {
    left_x,
    left_y,
    right_x,
    right_y,
    left_trigger,
    right_trigger,
    count
};
enum class GamepadButton : std::uint8_t {
    south,
    east,
    west,
    north,
    back,
    guide,
    start,
    left_stick,
    right_stick,
    left_shoulder,
    right_shoulder,
    dpad_up,
    dpad_down,
    dpad_left,
    dpad_right,
    misc1,
    right_paddle1,
    left_paddle1,
    right_paddle2,
    left_paddle2,
    touchpad,
    misc2,
    misc3,
    misc4,
    misc5,
    misc6,
    count
};
enum class GamepadAction : std::uint8_t {
    steering,
    steer_left,
    steer_right,
    accelerate,
    brake,
    front_weapon_1,
    front_weapon_2,
    front_weapon_3,
    rear_weapon,
    extra,
    pause,
    confirm,
    cancel,
    menu_up,
    menu_down,
    menu_left,
    menu_right,
    count
};
inline constexpr std::size_t gamepad_axis_count = static_cast<std::size_t>(GamepadAxis::count);
inline constexpr std::size_t gamepad_button_count = static_cast<std::size_t>(GamepadButton::count);
inline constexpr std::size_t gamepad_action_count = static_cast<std::size_t>(GamepadAction::count);
static_assert(gamepad_axis_count <= 32 && gamepad_button_count <= 32 && gamepad_action_count <= 32);
[[nodiscard]] constexpr std::uint32_t gamepad_action_bit(GamepadAction action) noexcept {
    return std::uint32_t{1} << static_cast<unsigned>(action);
}

enum class GamepadBindingType : std::uint8_t { none, button, axis };
// `signed_axis` preserves [-1,1], `positive` maps [0,1], `negative` maps
// negative axis travel to [0,1]. Trigger axes are always [0,1] in snapshots.
enum class GamepadAxisMode : std::uint8_t { signed_axis, positive, negative };
struct GamepadBinding {
    GamepadBindingType type{GamepadBindingType::none};
    std::uint8_t index{};
    GamepadAxisMode mode{GamepadAxisMode::signed_axis};
    friend constexpr bool operator==(const GamepadBinding &, const GamepadBinding &) = default;
};

struct GamepadCalibration {
    float stick_deadzone{0.12F};
    float trigger_deadzone{0.04F};
    float sensitivity{1.0F};
    float digital_press_threshold{0.48F};
    float digital_release_threshold{0.32F};
    std::array<float, 4> stick_center{};
    bool invert_steering{};
    friend constexpr bool operator==(const GamepadCalibration &,
                                     const GamepadCalibration &) = default;
};

struct GamepadSettings {
    std::string device_id;
    std::array<std::array<GamepadBinding, 2>, gamepad_action_count> bindings{};
    GamepadCalibration calibration{};
    GamepadSettings();
    friend bool operator==(const GamepadSettings &, const GamepadSettings &) = default;
};

struct GamepadDeviceSnapshot {
    std::string device_id;
    std::string name;
    std::int32_t instance_id{-1};
    // Standard SDL gamepad ranges: sticks [-1,1], triggers [0,1].
    std::array<float, gamepad_axis_count> axes{};
    // Bit N is standardized SDL gamepad button N.
    std::uint32_t buttons{};
    std::uint32_t available_axes{};
    std::uint32_t available_buttons{};
    bool has_rumble{};
    bool connected{true};
};

struct GamepadCommands {
    float steering{}; // [-1,1], positive is right
    float throttle{}; // [0,1]
    float brake{};    // [0,1]
    std::uint32_t active_actions{};
};

inline constexpr std::string_view automatic_gamepad_device_id{"@automatic"};
// Explicit assignments have priority, then surviving automatic seats, then
// new automatic assignments. Duplicate requests go to the first seat only.
// Returned pointers stay valid for the lifetime of the device snapshots.
class GamepadAssignmentResolver {
  public:
    [[nodiscard]] std::array<const GamepadDeviceSnapshot *, 4U>
    resolve(const std::array<GamepadSettings, 4U> &, std::span<const GamepadDeviceSnapshot>);
    void reset() noexcept { resolved_ids_ = {}; }

  private:
    std::array<std::string, 4U> resolved_ids_{};
};
[[nodiscard]] std::string_view gamepad_action_label(GamepadAction) noexcept;
[[nodiscard]] std::string_view gamepad_axis_label(GamepadAxis) noexcept;
[[nodiscard]] std::string gamepad_binding_label(const GamepadBinding &);
[[nodiscard]] float gamepad_binding_value(const GamepadBinding &, const GamepadDeviceSnapshot &,
                                          const GamepadCalibration &) noexcept;
[[nodiscard]] GamepadCommands interpret_gamepad(const GamepadDeviceSnapshot &,
                                                const GamepadSettings &, bool analog_steering,
                                                bool analog_pedals,
                                                std::uint32_t previous_actions = 0U) noexcept;

// One seat's physical controls held across a boundary must return to rest
// before they can be used again. Other controls remain usable immediately.
class GamepadDriveState {
  public:
    [[nodiscard]] GamepadCommands poll(const GamepadDeviceSnapshot *device,
                                       const GamepadSettings &settings, bool analog_steering,
                                       bool analog_pedals) noexcept;
    [[nodiscard]] bool pause_pressed() const noexcept { return pause_pressed_; }
    [[nodiscard]] std::uint32_t held_buttons() const noexcept { return held_buttons_; }
    [[nodiscard]] std::uint32_t held_axes() const noexcept { return held_axes_; }

  private:
    std::int32_t instance_{-1};
    std::uint32_t held_buttons_{};
    std::uint32_t held_axes_{};
    std::uint32_t previous_actions_{};
    bool pause_pressed_{};
};

// Steering needs a bidirectional stick. Other actions take a newly pressed
// button or the strongest deliberate movement away from the resting value.
[[nodiscard]] std::optional<GamepadBinding>
capture_gamepad_binding(const GamepadDeviceSnapshot &current, const GamepadDeviceSnapshot &baseline,
                        GamepadAction action) noexcept;

} // namespace mcr::app
