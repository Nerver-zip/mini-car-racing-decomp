#pragma once

#include "mcr/app/display_settings.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/app/game_data.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

namespace mcr::app {

// Called once, after the first picture reached the window. The text says
// where the compositor put it.
using FrontendReady = std::function<void(const std::string& placement)>;

[[nodiscard]] int run_native_frontend(
    const GameFiles& files,
    // AsphaltDuell.ini-compatible file for drivers, options and records.
    // Empty keeps everything process-local with a preset "Player" driver.
    const std::filesystem::path& profile_path = {},
    const DisplaySettings& display = {},
    const FrontendReady& ready = {},
    const RuntimeEnhancements& enhancements = {},
    const std::optional<std::filesystem::path>& review_dir = std::nullopt);

// A modal message box for problems before or outside the frontend window,
// such as missing game data. Falls back silently without a display.
void show_startup_error(const std::string& message);

}  // namespace mcr::app
