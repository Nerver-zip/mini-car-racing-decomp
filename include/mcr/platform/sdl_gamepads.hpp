#pragma once

#include "mcr/app/gamepad.hpp"
#include <SDL3/SDL_gamepad.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace mcr::platform {

// SDL3 adapter that owns one SDL_INIT_GAMEPAD reference and all opened
// SDL_Gamepad handles. Call poll() on the thread that owns the SDL event loop.
// IDs prefer a controller serial, then an SDL path. Backends that provide
// neither use a GUID and a retained occurrence number. Identical units on
// those backends are distinct while connected, though reconnect identity is
// necessarily best-effort when the operating system reports no unique path.
class SdlGamepads {
  public:
    SdlGamepads() noexcept;
    ~SdlGamepads();
    SdlGamepads(const SdlGamepads &) = delete;
    SdlGamepads &operator=(const SdlGamepads &) = delete;
    SdlGamepads(SdlGamepads &&) = delete;
    SdlGamepads &operator=(SdlGamepads &&) = delete;

    [[nodiscard]] bool available() const noexcept { return initialized_; }
    // Launcher diagnostics only. Unmapped joysticks cannot supply standard
    // gamepad actions and must never receive a player assignment.
    [[nodiscard]] std::vector<std::string> unmapped_joysticks() const;
    // Refresh discovery and all snapshots. Disconnected devices are closed and
    // removed immediately, so no stale command or rumble handle remains.
    void poll();
    // Poll and resolve local controller ownership as one operation. Automatic
    // assignments persist for this service's lifetime across race/menu exits.
    [[nodiscard]] std::array<const app::GamepadDeviceSnapshot *, 4U>
    poll(const std::array<app::GamepadSettings, 4U> &settings);
    [[nodiscard]] const app::GamepadDeviceSnapshot *assigned_to(std::size_t seat) const noexcept;
    [[nodiscard]] const std::vector<app::GamepadDeviceSnapshot> &devices() const noexcept {
        return devices_;
    }
    [[nodiscard]] const app::GamepadDeviceSnapshot *find(std::string_view device_id) const noexcept;
    [[nodiscard]] std::optional<SDL_JoystickID>
    find_instance(std::string_view device_id) const noexcept;

    // SDL's standard low/high-frequency motor intensities are [0,65535].
    [[nodiscard]] bool rumble(std::string_view device_id, std::uint16_t low, std::uint16_t high,
                              std::uint32_t duration_ms) noexcept;
    [[nodiscard]] bool stop_rumble(std::string_view device_id) noexcept;

  private:
    struct OpenGamepad {
        SDL_Gamepad *handle{};
        std::string device_id;
        bool rumbling{};
    };
    void close_all() noexcept;
    bool initialized_{};
    // IDs and rumble state live beside the SDL handle, preserving each
    // connected unit's identity through additions and removals.
    std::unordered_map<SDL_JoystickID, OpenGamepad> open_;
    app::GamepadAssignmentResolver assignment_resolver_;
    std::array<SDL_JoystickID, 4U> assigned_instances_{};
    std::vector<app::GamepadDeviceSnapshot> devices_;
};

} // namespace mcr::platform
