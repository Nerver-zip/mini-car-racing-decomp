#include "mcr/platform/sdl_gamepads.hpp"
#include "mcr/platform/gamepad_diag.hpp"

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_joystick.h>
#include <SDL3/SDL_platform.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

namespace {
struct RumbleProbe {
    unsigned calls{};
    std::uint16_t low{}, high{};
};
bool SDLCALL record_rumble(void *opaque, Uint16 low, Uint16 high) {
    auto &probe = *static_cast<RumbleProbe *>(opaque);
    ++probe.calls;
    probe.low = low;
    probe.high = high;
    return true;
}

// Optional hardware inventory for the platform report. Do not print serial
// numbers, paths or player input, or send any motor commands to real pads.
int capabilities() {
    mcr::platform::SdlGamepads service;
    if (!service.available())
        return 77;
    SDL_PumpEvents();
    service.poll();
    std::cout << "mapped=" << service.devices().size()
              << " unmapped=" << service.unmapped_joysticks().size() << '\n';
    for (const auto &device : service.devices()) {
        const auto id = static_cast<SDL_JoystickID>(device.instance_id);
        const auto *type = SDL_GetGamepadStringForType(SDL_GetGamepadTypeForID(id));
        std::cout << std::hex << SDL_GetGamepadVendorForID(id) << ':'
                  << SDL_GetGamepadProductForID(id) << std::dec
                  << " type=" << (type ? type : "unknown")
                  << " buttons=" << std::popcount(device.available_buttons)
                  << " rumble_reported=" << device.has_rumble << " axes=";
        for (std::size_t i = 0; i < mcr::app::gamepad_axis_count; ++i)
            if (device.available_axes & (1U << i))
                std::cout << '['
                          << mcr::app::gamepad_axis_label(static_cast<mcr::app::GamepadAxis>(i))
                          << ']';
        std::cout << '\n';
    }
    return service.devices().empty() ? 77 : 0;
}
} // namespace

int main(int argc, char **argv) {
    if (!SDL_Init(SDL_INIT_GAMEPAD))
        return 77;
    if (argc == 2 && std::string_view(argv[1]) == "--capabilities") {
        const auto code = capabilities();
        SDL_Quit();
        return code;
    }
    RumbleProbe probe;
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.vendor_id = 0x1209U;
    desc.product_id = 0x4d43U;
    desc.naxes = static_cast<Uint16>(mcr::app::gamepad_axis_count);
    desc.nbuttons = static_cast<Uint16>(mcr::app::gamepad_button_count);
    desc.name = "MCRE virtual gamepad";
    desc.axis_mask = (1U << static_cast<unsigned>(SDL_GAMEPAD_AXIS_COUNT)) - 1U;
    desc.button_mask = (1U << static_cast<unsigned>(SDL_GAMEPAD_BUTTON_COUNT)) - 1U;
    desc.userdata = &probe;
    desc.Rumble = record_rumble;
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    assert(id != 0U);
    std::array<char, 64U> guid{};
    SDL_GUIDToString(SDL_GetGamepadGUIDForID(id), guid.data(), static_cast<int>(guid.size()));
    const std::string mapping =
        std::string(guid.data()) +
        ",MCRE virtual gamepad,a:b0,b:b1,x:b2,y:b3,back:b4,guide:b5,start:b6,"
        "leftstick:b7,rightstick:b8,leftshoulder:b9,rightshoulder:b10,dpup:b11,"
        "dpdown:b12,dpleft:b13,dpright:b14,leftx:a0,lefty:a1,rightx:a2,righty:a3,"
        "lefttrigger:a4,righttrigger:a5,platform:" +
        SDL_GetPlatform() + ",";
    assert(SDL_AddGamepadMapping(mapping.c_str()) >= 0);
    SDL_PumpEvents();
    assert(SDL_IsGamepad(id));

    SDL_Joystick *joystick = SDL_OpenJoystick(id);
    assert(joystick != nullptr);
    assert(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 16384));
    assert(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 24575));
    assert(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, true));
    SDL_UpdateJoysticks();
    SDL_PumpEvents();

    {
        mcr::platform::SdlGamepads service;
        assert(service.available());
        std::array<mcr::app::GamepadSettings, 4U> players{};
        service.poll();
        auto device_at = std::find_if(
            service.devices().begin(), service.devices().end(),
            [id](const auto &entry) { return entry.instance_id == static_cast<std::int32_t>(id); });
        assert(device_at != service.devices().end());
        const std::string device_key = device_at->device_id;
        players[0].device_id = device_key;
        auto assigned = service.poll(players);
        assert(assigned[0] && assigned[0]->instance_id == static_cast<std::int32_t>(id));
        assert(assigned[1] == nullptr);
        assert(service.assigned_to(0U) == assigned[0]);
        assert(service.assigned_to(4U) == nullptr);
        assert(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 24575));
        SDL_PumpEvents();
        assigned = service.poll(players);
        device_at = std::find_if(
            service.devices().begin(), service.devices().end(),
            [id](const auto &entry) { return entry.instance_id == static_cast<std::int32_t>(id); });
        assert(device_at != service.devices().end());
        const auto &device = *device_at;
        assert(device.instance_id == static_cast<std::int32_t>(id));
        assert(device.name == "MCRE virtual gamepad");
        assert(device.axes[static_cast<std::size_t>(mcr::app::GamepadAxis::left_x)] > 0.49F);
        assert(device.axes[static_cast<std::size_t>(mcr::app::GamepadAxis::right_trigger)] > 0.74F);
        assert((device.buttons & (1U << static_cast<unsigned>(mcr::app::GamepadButton::south))) !=
               0U);
        assert(device.has_rumble);
        assert((device.available_buttons &
                (1U << static_cast<unsigned>(mcr::app::GamepadButton::south))) != 0U);
        assert((device.available_axes &
                (1U << static_cast<unsigned>(mcr::app::GamepadAxis::right_trigger))) != 0U);
        assert(service.find(device_key) != nullptr);
        assert(service.find_instance(device_key) == id);
        assert(service.rumble(device_key, 0x1234U, 0x5678U, 250U));
        assert(probe.calls == 1U && probe.low == 0x1234U && probe.high == 0x5678U);
        assert(service.stop_rumble(device_key));
        assert(probe.calls == 2U && probe.low == 0U && probe.high == 0U);

        // Opt-in diagnostic JSONL logging is gated at compile time by MCR_ENABLE_GAMEPAD_DIAG.
        const auto diag_path =
            std::filesystem::temp_directory_path() / "mcr_sdl_gamepads_diag_test.jsonl";
        std::filesystem::remove(diag_path);
        const std::string diag_str = diag_path.string();
#if MCR_ENABLE_GAMEPAD_DIAG
        mcr::platform::gamepad_diag_reopen(diag_str.c_str());
        assert(mcr::platform::gamepad_diag_enabled());
        assigned = service.poll(players);
        assert(assigned[0] != nullptr);
        assert(service.rumble(device_key, 0x2222U, 0x3333U, 70U));
        assert(service.stop_rumble(device_key));
        mcr::platform::gamepad_diag_reopen(nullptr);
        assert(!mcr::platform::gamepad_diag_enabled());
        {
            std::ifstream in(diag_path);
            std::ostringstream buf;
            buf << in.rdbuf();
            const std::string text = buf.str();
            assert(text.find("\"kind\":\"session\"") != std::string::npos);
            assert(text.find("\"kind\":\"sdl_poll\"") != std::string::npos);
            assert(text.find("\"kind\":\"rumble\",\"action\":\"start\"") != std::string::npos);
            assert(text.find("\"kind\":\"rumble\",\"action\":\"stop\"") != std::string::npos);
            assert(text.find("\"ok\":true") != std::string::npos);
            assert(text.find("\"t_ns\":") != std::string::npos);
        }
        std::filesystem::remove(diag_path);
#else
        assert(!mcr::platform::gamepad_diag_enabled());
        mcr::platform::gamepad_diag_reopen(diag_str.c_str());
        assert(!mcr::platform::gamepad_diag_enabled());
        assert(!std::filesystem::exists(diag_path));
#endif

        // Two identical units get distinct keys. Adding or removing a lower
        // instance must leave the survivor's assigned key unchanged.
        RumbleProbe second_probe;
        SDL_VirtualJoystickDesc second_desc = desc;
        second_desc.userdata = &second_probe;
        const SDL_JoystickID second_id = SDL_AttachVirtualJoystick(&second_desc);
        assert(second_id != 0U);
        SDL_PumpEvents();
        service.poll();
        const auto second_it = std::find_if(
            service.devices().begin(), service.devices().end(), [second_id](const auto &entry) {
                return entry.instance_id == static_cast<std::int32_t>(second_id);
            });
        assert(second_it != service.devices().end());
        const std::string second_key = second_it->device_id;
        players[1].device_id = second_key;
        assigned = service.poll(players);
        assert(second_key != device_key);
        assert(assigned[0] && assigned[0]->instance_id == static_cast<std::int32_t>(id));
        assert(assigned[1] && assigned[1]->instance_id == static_cast<std::int32_t>(second_id));
        const auto first_again = service.find_instance(device_key);
        assert(first_again == id);
        assert(SDL_DetachVirtualJoystick(id));
        SDL_PumpEvents();
        assigned = service.poll(players);
        assert(service.find_instance(device_key) == std::nullopt);
        assert(service.find_instance(second_key) == second_id);
        assert(assigned[0] == nullptr && assigned[1] &&
               assigned[1]->instance_id == static_cast<std::int32_t>(second_id));
        assert(service.assigned_to(0U) == nullptr);
        assert(service.assigned_to(1U)->instance_id == static_cast<std::int32_t>(second_id));

        RumbleProbe replacement_probe;
        SDL_VirtualJoystickDesc replacement_desc = desc;
        replacement_desc.userdata = &replacement_probe;
        replacement_desc.Rumble = nullptr;
        const SDL_JoystickID replacement_id = SDL_AttachVirtualJoystick(&replacement_desc);
        assert(replacement_id != 0U);
        SDL_PumpEvents();
        service.poll();
        const auto replacement_it =
            std::find_if(service.devices().begin(), service.devices().end(),
                         [replacement_id](const auto &entry) {
                             return entry.instance_id == static_cast<std::int32_t>(replacement_id);
                         });
        assert(replacement_it != service.devices().end());
        const std::string replacement_key = replacement_it->device_id;
        players[0].device_id = replacement_key;
        assigned = service.poll(players);
        const auto current_replacement = service.find(replacement_key);
        assert(replacement_key != second_key);
        assert(current_replacement && !current_replacement->has_rumble);
        assert(!service.rumble(replacement_key, 0xffffU, 0xffffU, 100U));
        assert(service.find_instance(second_key) == second_id);
        assert(assigned[0] &&
               assigned[0]->instance_id == static_cast<std::int32_t>(replacement_id));
        assert(assigned[1] && assigned[1]->instance_id == static_cast<std::int32_t>(second_id));

        assert(service.rumble(second_key, 0x1111U, 0x2222U, 1000U));
        assert(second_probe.calls == 1U);
        assert(service.stop_rumble(second_key));
        assert(second_probe.calls == 2U && second_probe.low == 0U && second_probe.high == 0U);
        // A quick disconnect/reconnect can arrive as one event batch.
        // The old handle must not reserve the key of its replacement.
        assert(SDL_DetachVirtualJoystick(replacement_id));
        const SDL_JoystickID quick_id = SDL_AttachVirtualJoystick(&replacement_desc);
        assert(quick_id != 0U && quick_id != replacement_id);
        SDL_PumpEvents();
        assigned = service.poll(players);
        assert(assigned[0] && assigned[0]->instance_id == static_cast<std::int32_t>(quick_id));
        assert(assigned[1] && assigned[1]->instance_id == static_cast<std::int32_t>(second_id));
        assert(SDL_DetachVirtualJoystick(second_id));
        assert(SDL_DetachVirtualJoystick(quick_id));
        SDL_PumpEvents();
        assigned = service.poll(players);
        // Once SDL reports a detached device, its virtual rumble callback is
        // no longer callable. The service removes the handle and its lease.
        assert(second_probe.calls == 2U);
        assert(assigned[0] == nullptr && assigned[1] == nullptr);
        assert(service.find_instance(second_key) == std::nullopt);
        assert(service.find_instance(replacement_key) == std::nullopt);

        SDL_VirtualJoystickDesc stick;
        SDL_INIT_INTERFACE(&stick);
        stick.type = SDL_JOYSTICK_TYPE_FLIGHT_STICK;
        stick.name = "MCRE unmapped joystick";
        stick.naxes = 1;
        stick.nbuttons = 1;
        const auto raw = SDL_AttachVirtualJoystick(&stick);
        assert(raw && !SDL_IsGamepad(raw));
        SDL_PumpEvents();
        service.poll();
        const auto missing = service.unmapped_joysticks();
        assert(std::ranges::find(missing, stick.name) != missing.end());
        assert(std::ranges::none_of(service.devices(), [&](const auto &device) {
            return device.instance_id == static_cast<std::int32_t>(raw);
        }));
        assert(SDL_DetachVirtualJoystick(raw));
    }
    SDL_CloseJoystick(joystick);
    // Releasing and reacquiring SDL_INIT_GAMEPAD (used by the launcher while
    // the game runs) must leave SDL3 able to enumerate controllers again.
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    assert(SDL_InitSubSystem(SDL_INIT_GAMEPAD));
    SDL_Quit();
}
