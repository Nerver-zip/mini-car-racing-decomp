#pragma once

#include "mcr/app/gamepad.hpp"
#include <SDL3/SDL_joystick.h>

#include <cstddef>
#include <cstdint>
#include <string_view>

#ifndef MCR_ENABLE_GAMEPAD_DIAG
#define MCR_ENABLE_GAMEPAD_DIAG 0
#endif

namespace mcr::platform {

#if MCR_ENABLE_GAMEPAD_DIAG

// Opt-in monotonic JSONL diagnostic tracing controlled by MCR_GAMEPAD_DIAG_LOG.
// When unset/empty, every entry point is a fast no-op with zero allocations or I/O.
[[nodiscard]] bool gamepad_diag_enabled() noexcept;

// Close any active diagnostic stream and, when path is non-empty, append a new
// session to path. Used by tests to verify emitted records deterministically.
void gamepad_diag_reopen(const char *path) noexcept;

void gamepad_diag_device(std::string_view event, SDL_JoystickID instance_id,
                         std::string_view device_id, std::string_view name, bool has_rumble,
                         std::string_view detail = {}) noexcept;

void gamepad_diag_poll(const app::GamepadDeviceSnapshot &snapshot) noexcept;

void gamepad_diag_rumble(std::string_view action, SDL_JoystickID instance_id,
                         std::string_view device_id, std::uint16_t low, std::uint16_t high,
                         std::uint32_t duration_ms, bool ok,
                         std::string_view error = {}) noexcept;

void gamepad_diag_drive(std::uint64_t tick, std::size_t row, std::size_t seat,
                        std::int32_t instance_id, bool focused, bool sdl_focus,
                        std::uint32_t held_buttons, std::uint32_t held_axes,
                        const app::GamepadCommands &cmd, float ctrl_steer, float ctrl_throttle,
                        std::uint32_t ctrl_buttons) noexcept;

void gamepad_diag_event(std::string_view event, std::string_view detail = {}) noexcept;

#else

[[nodiscard]] inline constexpr bool gamepad_diag_enabled() noexcept { return false; }
inline void gamepad_diag_reopen(const char *) noexcept {}
inline void gamepad_diag_device(std::string_view, SDL_JoystickID, std::string_view,
                                std::string_view, bool, std::string_view = {}) noexcept {}
inline void gamepad_diag_poll(const app::GamepadDeviceSnapshot &) noexcept {}
inline void gamepad_diag_rumble(std::string_view, SDL_JoystickID, std::string_view,
                                std::uint16_t, std::uint16_t, std::uint32_t, bool,
                                std::string_view = {}) noexcept {}
inline void gamepad_diag_drive(std::uint64_t, std::size_t, std::size_t, std::int32_t, bool,
                               bool, std::uint32_t, std::uint32_t, const app::GamepadCommands &,
                               float, float, std::uint32_t) noexcept {}
inline void gamepad_diag_event(std::string_view, std::string_view = {}) noexcept {}

#endif

} // namespace mcr::platform
