#pragma once

#include <filesystem>
#include <string>

namespace mcr::app {

[[nodiscard]] int run_native_frontend(
    const std::filesystem::path& dat_path,
    const std::filesystem::path& system_font8_path,
    // AsphaltDuell.ini-compatible file for drivers, options and records.
    // Empty keeps everything process-local with a preset "Player" driver.
    const std::filesystem::path& profile_path = {});

// A modal message box for problems before or outside the frontend window,
// such as missing game data. Falls back silently without a display.
void show_startup_error(const std::string& message);

}  // namespace mcr::app
