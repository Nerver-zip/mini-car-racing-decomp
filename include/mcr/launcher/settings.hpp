#pragma once

#include "mcr/launcher/trust.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace mcr::launcher {

// The launcher's own preferences, per user and separate from the game's
// display.cfg and profile. A damaged file gives the defaults.
struct Settings {
    int text_scale{100}; // percent, 100 to 200
    bool high_contrast{};
    bool reduced_motion{};
    bool keep_open{true};      // come back after the game
    bool check_on_start{true}; // one request to the feed, nothing else
    int artwork_device{};      // 0 chooses, 1 graphics card, 2 processor
    Channel channel{Channel::stable};
    std::vector<std::string> installations; // most recent first
    bool operator==(const Settings &) const = default;
};
[[nodiscard]] Settings parse_settings(std::string_view json);
[[nodiscard]] std::string format_settings(const Settings &settings);
[[nodiscard]] std::filesystem::path settings_file(const std::filesystem::path &user_dir);
[[nodiscard]] Settings load_settings(const std::filesystem::path &user_dir);
void save_settings(const std::filesystem::path &user_dir, const Settings &settings);
// Move this installation to the front of the list and drop vanished ones.
void remember_installation(Settings &settings, const std::filesystem::path &root);

} // namespace mcr::launcher
