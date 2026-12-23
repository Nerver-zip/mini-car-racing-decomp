#include "mcr/platform/sdl_gamepads.hpp"
#include "mcr/platform/gamepad_diag.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_joystick.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <array>
#include <memory>
#include <span>
#include <string>

namespace mcr::platform {
namespace {
static_assert(static_cast<int>(app::GamepadAxis::right_trigger) == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
static_assert(static_cast<int>(app::GamepadButton::misc6) == SDL_GAMEPAD_BUTTON_MISC6);
static_assert(app::gamepad_button_count <= 32U);
[[nodiscard]] std::string base_id(SDL_Gamepad *gamepad, SDL_JoystickID id) {
    std::array<char, 64U> guid_text{};
    SDL_GUIDToString(SDL_GetGamepadGUIDForID(id), guid_text.data(),
                     static_cast<int>(guid_text.size()));
    std::string result = "sdl:";
    result += guid_text.data();
    const char *serial = SDL_GetGamepadSerial(gamepad);
    if (serial && serial[0] != '\0') {
        result += ":serial:";
        result += serial;
    } else if (const char *path = SDL_GetGamepadPath(gamepad); path && path[0] != '\0') {
        result += ":path:";
        result += path;
    }
    return result;
}

[[nodiscard]] bool has_persistent_identity(SDL_Gamepad *gamepad) noexcept {
    const char *serial = SDL_GetGamepadSerial(gamepad);
    if (serial && serial[0] != '\0')
        return true;
    const char *path = SDL_GetGamepadPath(gamepad);
    return path && path[0] != '\0';
}

[[nodiscard]] float stick_axis(Sint16 raw) noexcept {
    return raw < 0 ? static_cast<float>(raw) / 32768.0F : static_cast<float>(raw) / 32767.0F;
}

[[nodiscard]] float trigger_axis(Sint16 raw) noexcept {
    return static_cast<float>(std::clamp<int>(raw, 0, 32767)) / 32767.0F;
}
} // namespace

SdlGamepads::SdlGamepads() noexcept { initialized_ = SDL_InitSubSystem(SDL_INIT_GAMEPAD); }

SdlGamepads::~SdlGamepads() {
    close_all();
    if (initialized_)
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

std::vector<std::string> SdlGamepads::unmapped_joysticks() const {
    std::vector<std::string> names;
    if (!initialized_)
        return names;
    int count = 0;
    const std::unique_ptr<SDL_JoystickID, decltype(&SDL_free)> ids{SDL_GetJoysticks(&count),
                                                                   &SDL_free};
    for (int i = 0; ids && i < count; ++i) {
        const auto id = ids.get()[i];
        if (!SDL_IsGamepad(id)) {
            const char *name = SDL_GetJoystickNameForID(id);
            names.emplace_back(name && *name ? name : "Unknown joystick");
        }
    }
    return names;
}

void SdlGamepads::close_all() noexcept {
    for (auto &[id, opened] : open_) {
        (void)id;
        if (!opened.handle)
            continue;
        if (opened.rumbling) {
            const bool ok = SDL_RumbleGamepad(opened.handle, 0U, 0U, 0U);
            if (gamepad_diag_enabled())
                gamepad_diag_rumble("close_stop", id, opened.device_id, 0U, 0U, 0U, ok,
                                    ok ? "" : SDL_GetError());
            (void)ok;
        }
        if (gamepad_diag_enabled())
            gamepad_diag_device("closed", id, opened.device_id, "", false, "close_all");
        SDL_CloseGamepad(opened.handle);
    }
    open_.clear();
    assignment_resolver_.reset();
    assigned_instances_ = {};
    devices_.clear();
}

void SdlGamepads::poll() {
    devices_.clear();
    assigned_instances_ = {};
    if (!initialized_)
        return;

    // The caller processes the SDL event queue. This refreshes controller
    // values without pumping unrelated window, keyboard or text events again.
    SDL_UpdateJoysticks();
    int count = 0;
    const std::unique_ptr<SDL_JoystickID, decltype(&SDL_free)> list{SDL_GetGamepads(&count),
                                                                    &SDL_free};
    const std::span<const SDL_JoystickID> ids(list.get(),
                                              list ? static_cast<std::size_t>(count) : 0U);
    // A removal and a reconnect can arrive between two frames. Retire
    // disconnected handles before deciding which identity a new pad can use.
    for (auto it = open_.begin(); it != open_.end();) {
        auto &opened = it->second;
        if (std::find(ids.begin(), ids.end(), it->first) == ids.end() || !opened.handle ||
            !SDL_GamepadConnected(opened.handle)) {
            if (opened.handle) {
                if (opened.rumbling) {
                    const bool ok = SDL_RumbleGamepad(opened.handle, 0U, 0U, 0U);
                    if (gamepad_diag_enabled())
                        gamepad_diag_rumble("close_stop", it->first, opened.device_id, 0U, 0U, 0U,
                                            ok, ok ? "" : SDL_GetError());
                    (void)ok;
                }
                if (gamepad_diag_enabled())
                    gamepad_diag_device("disconnected", it->first, opened.device_id, "", false, "");
                SDL_CloseGamepad(opened.handle);
            }
            it = open_.erase(it);
        } else {
            ++it;
        }
    }

    for (const auto id : ids) {
        if (open_.contains(id))
            continue;
        SDL_Gamepad *gamepad = SDL_OpenGamepad(id);
        if (!gamepad) {
            if (gamepad_diag_enabled())
                gamepad_diag_device("open_failed", id, "", "", false, SDL_GetError());
            continue;
        }

        const std::string base = base_id(gamepad, id);
        bool direct_id_is_live = false;
        for (const auto &[other_id, entry] : open_) {
            (void)other_id;
            direct_id_is_live = direct_id_is_live || entry.device_id == base;
        }
        std::string device_id = base;
        if (!has_persistent_identity(gamepad) || direct_id_is_live) {
            // Keep the occurrence of every connected fallback unit fixed.
            // Scanning live entries finds the smallest free discriminator
            // and avoids a separate lifetime/counter registry.
            for (std::uint32_t unit = 1U;; ++unit) {
                const std::string candidate = base + ":unit:" + std::to_string(unit);
                const bool in_use = std::any_of(open_.begin(), open_.end(), [&](const auto &entry) {
                    return entry.second.device_id == candidate;
                });
                if (!in_use) {
                    device_id = candidate;
                    break;
                }
            }
        }
        if (gamepad_diag_enabled()) {
            const char *name = SDL_GetGamepadName(gamepad);
            const auto props = SDL_GetGamepadProperties(gamepad);
            const bool has_rumble =
                props != 0U &&
                SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false);
            gamepad_diag_device("opened", id, device_id, name ? name : "", has_rumble, "");
        }
        open_.emplace(id, OpenGamepad{gamepad, std::move(device_id), false});
    }
    devices_.reserve(open_.size());
    for (const auto &[id, opened] : open_) {
        SDL_Gamepad *gamepad = opened.handle;
        if (!gamepad || !SDL_GamepadConnected(gamepad))
            continue;
        app::GamepadDeviceSnapshot snapshot;
        snapshot.device_id = opened.device_id;
        if (const char *name = SDL_GetGamepadName(gamepad))
            snapshot.name = name;
        snapshot.instance_id = static_cast<std::int32_t>(id);
        for (std::size_t axis = 0U; axis < app::gamepad_axis_count; ++axis) {
            const auto sdl_axis = static_cast<SDL_GamepadAxis>(axis);
            const Sint16 value = SDL_GetGamepadAxis(gamepad, sdl_axis);
            snapshot.axes[axis] = axis >= static_cast<std::size_t>(app::GamepadAxis::left_trigger)
                                      ? trigger_axis(value)
                                      : stick_axis(value);
            if (SDL_GamepadHasAxis(gamepad, sdl_axis))
                snapshot.available_axes |= (1U << axis);
        }
        for (std::size_t button = 0U; button < app::gamepad_button_count; ++button) {
            const auto sdl_button = static_cast<SDL_GamepadButton>(button);
            if (SDL_GamepadHasButton(gamepad, sdl_button))
                snapshot.available_buttons |= (std::uint32_t{1} << button);
            if (SDL_GetGamepadButton(gamepad, sdl_button))
                snapshot.buttons |= (std::uint32_t{1} << button);
        }
        const auto properties = SDL_GetGamepadProperties(gamepad);
        snapshot.has_rumble =
            properties != 0U &&
            SDL_GetBooleanProperty(properties, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false);
        if (gamepad_diag_enabled())
            gamepad_diag_poll(snapshot);
        devices_.push_back(std::move(snapshot));
    }
    std::sort(devices_.begin(), devices_.end(),
              [](const auto &a, const auto &b) { return a.instance_id < b.instance_id; });
}

std::array<const app::GamepadDeviceSnapshot *, 4U>
SdlGamepads::poll(const std::array<app::GamepadSettings, 4U> &settings) {
    poll();
    const auto assigned = assignment_resolver_.resolve(settings, devices_);
    for (std::size_t seat = 0U; seat < assigned.size(); ++seat)
        assigned_instances_[seat] =
            assigned[seat] ? static_cast<SDL_JoystickID>(assigned[seat]->instance_id) : 0U;
    return assigned;
}

const app::GamepadDeviceSnapshot *SdlGamepads::assigned_to(std::size_t seat) const noexcept {
    if (seat >= assigned_instances_.size() || assigned_instances_[seat] == 0U)
        return nullptr;
    const auto it = std::find_if(devices_.begin(), devices_.end(), [&](const auto &device) {
        return device.instance_id == static_cast<std::int32_t>(assigned_instances_[seat]);
    });
    return it == devices_.end() ? nullptr : &*it;
}

const app::GamepadDeviceSnapshot *SdlGamepads::find(std::string_view device_id) const noexcept {
    const auto it = std::find_if(devices_.begin(), devices_.end(),
                                 [&](const auto &device) { return device.device_id == device_id; });
    return it == devices_.end() ? nullptr : &*it;
}

std::optional<SDL_JoystickID>
SdlGamepads::find_instance(std::string_view device_id) const noexcept {
    const auto *device = find(device_id);
    if (!device || device->instance_id < 0)
        return std::nullopt;
    return static_cast<SDL_JoystickID>(device->instance_id);
}

bool SdlGamepads::rumble(std::string_view device_id, std::uint16_t low, std::uint16_t high,
                         std::uint32_t duration_ms) noexcept {
    const auto instance = find_instance(device_id);
    if (!instance) {
        gamepad_diag_rumble("start", 0, device_id, low, high, duration_ms, false,
                            "instance_not_found");
        return false;
    }
    const auto it = open_.find(*instance);
    if (it == open_.end() || !it->second.handle) {
        gamepad_diag_rumble("start", *instance, device_id, low, high, duration_ms, false,
                            "no_handle");
        return false;
    }
    SDL_Gamepad *gamepad = it->second.handle;
    const auto properties = SDL_GetGamepadProperties(gamepad);
    if (properties == 0U ||
        !SDL_GetBooleanProperty(properties, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false)) {
        gamepad_diag_rumble("start", *instance, device_id, low, high, duration_ms, false,
                            "no_rumble_cap");
        return false;
    }
    const bool ok = SDL_RumbleGamepad(gamepad, low, high, duration_ms);
    if (gamepad_diag_enabled())
        gamepad_diag_rumble("start", *instance, device_id, low, high, duration_ms, ok,
                            ok ? "" : SDL_GetError());
    if (!ok)
        return false;
    it->second.rumbling = low != 0U || high != 0U;
    return true;
}

bool SdlGamepads::stop_rumble(std::string_view device_id) noexcept {
    const auto instance = find_instance(device_id);
    if (!instance) {
        gamepad_diag_rumble("stop", 0, device_id, 0U, 0U, 0U, false, "instance_not_found");
        return false;
    }
    const auto it = open_.find(*instance);
    if (it == open_.end() || !it->second.handle) {
        gamepad_diag_rumble("stop", *instance, device_id, 0U, 0U, 0U, false, "no_handle");
        return false;
    }
    const bool stopped = SDL_RumbleGamepad(it->second.handle, 0U, 0U, 0U);
    if (gamepad_diag_enabled())
        gamepad_diag_rumble("stop", *instance, device_id, 0U, 0U, 0U, stopped,
                            stopped ? "" : SDL_GetError());
    if (stopped)
        it->second.rumbling = false;
    return stopped;
}

} // namespace mcr::platform
