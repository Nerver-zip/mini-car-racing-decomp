#pragma once

// The display contract shared by the game's command line, the launcher's
// choices and the per-user display file. Portable: no SDL and no window.

#include "mcr/render/presentation.hpp"

#include <array>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::app {

enum class WindowMode : std::uint8_t { windowed, borderless };

inline constexpr render::Extent logical_frame{640, 480};

// Window sizes offered to players, smallest first, in the original 4:3.
inline constexpr std::array<render::Extent, 10> window_sizes{{{640, 480},
                                                              {800, 600},
                                                              {960, 720},
                                                              {1024, 768},
                                                              {1280, 960},
                                                              {1440, 1080},
                                                              {1600, 1200},
                                                              {1920, 1440},
                                                              {2560, 1920},
                                                              {2880, 2160}}};
// Also offered when the Enhanced picture fills wide windows.
inline constexpr std::array<render::Extent, 12> wide_window_sizes{{{854, 480},
                                                                   {1280, 720},
                                                                   {1280, 800},
                                                                   {1600, 900},
                                                                   {1680, 1050},
                                                                   {1920, 1080},
                                                                   {1920, 1200},
                                                                   {2560, 1080},
                                                                   {2560, 1440},
                                                                   {2560, 1600},
                                                                   {3440, 1440},
                                                                   {3840, 2160}}};
inline constexpr int max_window_side = 16384;

struct DisplaySettings {
    // A monitor is a position ("0") or a name ("DELL U2720Q"). Positions
    // change when a monitor is unplugged, so the launcher stores the name
    // and keeps the position as a second hint. Empty means the primary.
    std::string monitor;
    std::optional<int> monitor_index;
    WindowMode mode{WindowMode::windowed};
    // Windowed picture in pixels. Empty keeps the game's default window,
    // 640x480 desktop units, which a scaled desktop enlarges.
    render::Extent resolution{};
    render::OutputPolicy output{};
    bool operator==(const DisplaySettings &) const = default;
};

[[nodiscard]] std::string_view name(WindowMode mode) noexcept;
[[nodiscard]] std::string_view name(render::ScalePolicy scale) noexcept;
[[nodiscard]] std::string_view name(render::Sampling sampling) noexcept;
[[nodiscard]] std::string format_resolution(render::Extent size);
[[nodiscard]] std::optional<render::Extent> parse_resolution(std::string_view text);

// Options: --monitor, --display-mode, --resolution, --scaling, --filter.
[[nodiscard]] bool is_display_option(std::string_view option) noexcept;
// Returns a player-readable problem, or nullopt after changing `settings`.
[[nodiscard]] std::optional<std::string>
apply_display_option(DisplaySettings &settings, std::string_view option, std::string_view value);
// The same settings as command-line arguments, for a child process.
[[nodiscard]] std::vector<std::string> display_arguments(const DisplaySettings &settings);

struct DisplayFile {
    DisplaySettings settings;
    bool present{};
    // Set when the file was damaged; `settings` then holds the defaults.
    std::optional<std::string> problem;
};

// "mcr-display 1" followed by one "key = value" per line. Unknown keys are
// ignored, so a newer launcher may add one. A wrong header, a bad value or
// an oversized file resets everything.
[[nodiscard]] DisplayFile parse_display_file(std::string_view text);
[[nodiscard]] std::string format_display_file(const DisplaySettings &settings);
[[nodiscard]] std::filesystem::path display_file(const std::filesystem::path &user_dir);
[[nodiscard]] DisplayFile read_display_file(const std::filesystem::path &path);

struct MonitorInfo {
    std::string name;
    render::Extent usable; // pixels available to a window, without panels
    render::Extent pixels; // whole monitor
    bool primary{};
};

struct MonitorChoice {
    std::size_t index{};
    // The requested monitor is gone or ambiguous; another one is used.
    bool substituted{};
};

// A unique name wins, then the stored position with that name, then the
// position alone, then the primary. Requires at least one monitor.
[[nodiscard]] MonitorChoice choose_monitor(const DisplaySettings &settings,
                                           std::span<const MonitorInfo> monitors);

// A windowed size that does not fit (plus its decorations) is reported
// rather than hidden, so the launcher can explain it.
[[nodiscard]] bool window_fits(render::Extent size, const MonitorInfo &monitor,
                               render::Extent decorations) noexcept;
// The size to use when `wanted` does not fit: a wide one for a wide one.
[[nodiscard]] render::Extent largest_fitting_window(const MonitorInfo &monitor,
                                                    render::Extent decorations,
                                                    render::Extent wanted = {}) noexcept;

} // namespace mcr::app
