#include "mcr/platform/gamepad_diag.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <string>
#include <unordered_map>

namespace mcr::platform {
namespace {

constexpr std::int64_t heartbeat_ns = 250'000'000;
constexpr float axis_epsilon = 0.005F;

struct PollState {
    bool connected{};
    std::uint32_t buttons{};
    std::array<float, app::gamepad_axis_count> axes{};
    std::int64_t last_t_ns{};
};

struct DriveState {
    std::int32_t instance_id{-1};
    bool focused{};
    bool sdl_focus{};
    std::uint32_t held_buttons{};
    std::uint32_t held_axes{};
    std::uint32_t active_actions{};
    std::uint32_t ctrl_buttons{};
    float steer{};
    float throttle{};
    float brake{};
    float ctrl_steer{};
    float ctrl_throttle{};
    std::int64_t last_t_ns{};
};

struct DiagState {
    std::mutex mutex;
    std::atomic<bool> initialized{false};
    std::atomic<bool> enabled{false};
    std::ofstream stream;
    std::unordered_map<std::int32_t, PollState> last_polls;
    std::unordered_map<std::size_t, DriveState> last_drives;
};

DiagState &state() noexcept {
    static DiagState instance;
    return instance;
}

[[nodiscard]] std::int64_t monotonic_ns() noexcept {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

[[nodiscard]] std::int64_t wall_ms() noexcept {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

void write_json_string(std::ostream &out, std::string_view value) {
    out.put('"');
    for (const unsigned char ch : value) {
        switch (ch) {
        case '"': out << "\\\""; break;
        case '\\': out << "\\\\"; break;
        case '\n': out << "\\n"; break;
        case '\r': out << "\\r"; break;
        case '\t': out << "\\t"; break;
        default:
            if (ch < 0x20U) {
                char buf[7];
                std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(ch));
                out << buf;
            } else {
                out.put(static_cast<char>(ch));
            }
            break;
        }
    }
    out.put('"');
}

void write_float4(std::ostream &out, float value) {
    if (!std::isfinite(value)) value = 0.0F;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.4f", static_cast<double>(value));
    out << buf;
}

void write_session_header_locked(DiagState &s) {
    const char *hidapi = std::getenv("SDL_JOYSTICK_HIDAPI");
    const char *ps4 = std::getenv("SDL_JOYSTICK_HIDAPI_PS4");
    s.stream << "{\"t_ns\":" << monotonic_ns() << ",\"kind\":\"session\",\"t_wall_ms\":"
             << wall_ms() << ",\"sdl_hidapi\":";
    write_json_string(s.stream, hidapi ? hidapi : "");
    s.stream << ",\"sdl_hidapi_ps4\":";
    write_json_string(s.stream, ps4 ? ps4 : "");
    s.stream << "}\n";
    s.stream.flush();
}

void open_locked(DiagState &s, const char *path) noexcept {
    try {
        s.last_polls.clear();
        s.last_drives.clear();
        if (s.stream.is_open()) s.stream.close();
        if (!path || *path == '\0') {
            s.enabled.store(false, std::memory_order_release);
            s.initialized.store(true, std::memory_order_release);
            return;
        }
        s.stream.open(path, std::ios::out | std::ios::app);
        if (s.stream.is_open()) {
            write_session_header_locked(s);
            s.enabled.store(true, std::memory_order_release);
        } else {
            s.enabled.store(false, std::memory_order_release);
        }
        s.initialized.store(true, std::memory_order_release);
    } catch (...) {
        s.enabled.store(false, std::memory_order_release);
        s.initialized.store(true, std::memory_order_release);
    }
}

void ensure_initialized(DiagState &s) noexcept {
    if (s.initialized.load(std::memory_order_acquire)) return;
    std::lock_guard<std::mutex> lock(s.mutex);
    if (s.initialized.load(std::memory_order_relaxed)) return;
    open_locked(s, std::getenv("MCR_GAMEPAD_DIAG_LOG"));
}

[[nodiscard]] bool differs(float a, float b) noexcept { return std::fabs(a - b) >= axis_epsilon; }

} // namespace

bool gamepad_diag_enabled() noexcept {
    auto &s = state();
    ensure_initialized(s);
    return s.enabled.load(std::memory_order_acquire);
}

void gamepad_diag_reopen(const char *path) noexcept {
    auto &s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    open_locked(s, path);
}

void gamepad_diag_device(std::string_view event, SDL_JoystickID instance_id,
                         std::string_view device_id, std::string_view name, bool has_rumble,
                         std::string_view detail) noexcept {
    if (!gamepad_diag_enabled()) return;
    try {
        auto &s = state();
        std::lock_guard<std::mutex> lock(s.mutex);
        if (!s.stream.is_open()) return;
        s.stream << "{\"t_ns\":" << monotonic_ns() << ",\"kind\":\"device\",\"event\":";
        write_json_string(s.stream, event);
        s.stream << ",\"instance\":" << static_cast<std::int64_t>(instance_id)
                 << ",\"device_id\":";
        write_json_string(s.stream, device_id);
        s.stream << ",\"name\":";
        write_json_string(s.stream, name);
        s.stream << ",\"has_rumble\":" << (has_rumble ? "true" : "false") << ",\"detail\":";
        write_json_string(s.stream, detail);
        s.stream << "}\n";
        s.stream.flush();
    } catch (...) {}
}

void gamepad_diag_poll(const app::GamepadDeviceSnapshot &snapshot) noexcept {
    if (!gamepad_diag_enabled()) return;
    try {
        auto &s = state();
        std::lock_guard<std::mutex> lock(s.mutex);
        if (!s.stream.is_open()) return;
        const std::int64_t now = monotonic_ns();
        const auto it = s.last_polls.find(snapshot.instance_id);
        bool emit = it == s.last_polls.end() || (now - it->second.last_t_ns) >= heartbeat_ns;
        if (!emit) {
            const auto &prev = it->second;
            emit = prev.connected != snapshot.connected || prev.buttons != snapshot.buttons;
            for (std::size_t i = 0U; !emit && i < app::gamepad_axis_count; ++i)
                emit = differs(prev.axes[i], snapshot.axes[i]);
        }
        if (!emit) return;
        s.last_polls[snapshot.instance_id] =
            PollState{snapshot.connected, snapshot.buttons, snapshot.axes, now};
        s.stream << "{\"t_ns\":" << now << ",\"kind\":\"sdl_poll\",\"instance\":"
                 << snapshot.instance_id << ",\"device_id\":";
        write_json_string(s.stream, snapshot.device_id);
        s.stream << ",\"connected\":" << (snapshot.connected ? "true" : "false")
                 << ",\"buttons\":" << snapshot.buttons << ",\"axes\":[";
        for (std::size_t i = 0U; i < app::gamepad_axis_count; ++i) {
            if (i != 0U) s.stream.put(',');
            write_float4(s.stream, snapshot.axes[i]);
        }
        s.stream << "]}\n";
        s.stream.flush();
    } catch (...) {}
}

void gamepad_diag_rumble(std::string_view action, SDL_JoystickID instance_id,
                         std::string_view device_id, std::uint16_t low, std::uint16_t high,
                         std::uint32_t duration_ms, bool ok, std::string_view error) noexcept {
    if (!gamepad_diag_enabled()) return;
    try {
        auto &s = state();
        std::lock_guard<std::mutex> lock(s.mutex);
        if (!s.stream.is_open()) return;
        s.stream << "{\"t_ns\":" << monotonic_ns() << ",\"kind\":\"rumble\",\"action\":";
        write_json_string(s.stream, action);
        s.stream << ",\"instance\":" << static_cast<std::int64_t>(instance_id)
                 << ",\"device_id\":";
        write_json_string(s.stream, device_id);
        s.stream << ",\"low\":" << low << ",\"high\":" << high << ",\"duration_ms\":"
                 << duration_ms << ",\"ok\":" << (ok ? "true" : "false") << ",\"error\":";
        write_json_string(s.stream, error);
        s.stream << "}\n";
        s.stream.flush();
    } catch (...) {}
}

void gamepad_diag_drive(std::uint64_t tick, std::size_t row, std::size_t seat,
                        std::int32_t instance_id, bool focused, bool sdl_focus,
                        std::uint32_t held_buttons, std::uint32_t held_axes,
                        const app::GamepadCommands &cmd, float ctrl_steer, float ctrl_throttle,
                        std::uint32_t ctrl_buttons) noexcept {
    if (!gamepad_diag_enabled()) return;
    try {
        auto &s = state();
        std::lock_guard<std::mutex> lock(s.mutex);
        if (!s.stream.is_open()) return;
        const std::int64_t now = monotonic_ns();
        const auto it = s.last_drives.find(seat);
        bool emit = it == s.last_drives.end() || (now - it->second.last_t_ns) >= heartbeat_ns;
        if (!emit) {
            const auto &prev = it->second;
            emit = prev.instance_id != instance_id || prev.focused != focused ||
                   prev.sdl_focus != sdl_focus || prev.held_buttons != held_buttons ||
                   prev.held_axes != held_axes || prev.active_actions != cmd.active_actions ||
                   prev.ctrl_buttons != ctrl_buttons || differs(prev.steer, cmd.steering) ||
                   differs(prev.throttle, cmd.throttle) || differs(prev.brake, cmd.brake) ||
                   differs(prev.ctrl_steer, ctrl_steer) ||
                   differs(prev.ctrl_throttle, ctrl_throttle);
        }
        if (!emit) return;
        s.last_drives[seat] = DriveState{instance_id,
                                         focused,
                                         sdl_focus,
                                         held_buttons,
                                         held_axes,
                                         cmd.active_actions,
                                         ctrl_buttons,
                                         cmd.steering,
                                         cmd.throttle,
                                         cmd.brake,
                                         ctrl_steer,
                                         ctrl_throttle,
                                         now};
        s.stream << "{\"t_ns\":" << now << ",\"kind\":\"drive_poll\",\"tick\":" << tick
                 << ",\"row\":" << row << ",\"seat\":" << seat << ",\"instance\":" << instance_id
                 << ",\"focused\":" << (focused ? "true" : "false")
                 << ",\"sdl_focus\":" << (sdl_focus ? "true" : "false")
                 << ",\"held_buttons\":" << held_buttons << ",\"held_axes\":" << held_axes
                 << ",\"steer\":";
        write_float4(s.stream, cmd.steering);
        s.stream << ",\"throttle\":";
        write_float4(s.stream, cmd.throttle);
        s.stream << ",\"brake\":";
        write_float4(s.stream, cmd.brake);
        s.stream << ",\"actions\":" << cmd.active_actions << ",\"ctrl_steer\":";
        write_float4(s.stream, ctrl_steer);
        s.stream << ",\"ctrl_throttle\":";
        write_float4(s.stream, ctrl_throttle);
        s.stream << ",\"ctrl_buttons\":" << ctrl_buttons << "}\n";
        s.stream.flush();
    } catch (...) {}
}

void gamepad_diag_event(std::string_view event, std::string_view detail) noexcept {
    if (!gamepad_diag_enabled()) return;
    try {
        auto &s = state();
        std::lock_guard<std::mutex> lock(s.mutex);
        if (!s.stream.is_open()) return;
        s.stream << "{\"t_ns\":" << monotonic_ns() << ",\"kind\":\"event\",\"event\":";
        write_json_string(s.stream, event);
        s.stream << ",\"detail\":";
        write_json_string(s.stream, detail);
        s.stream << "}\n";
        s.stream.flush();
    } catch (...) {}
}

} // namespace mcr::platform
