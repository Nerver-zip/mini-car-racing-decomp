#pragma once

#include <filesystem>

namespace mcr::app {

[[nodiscard]] int run_native_frontend(
    const std::filesystem::path& dat_path,
    const std::filesystem::path& system_font8_path,
    // AsphaltDuell.ini-compatible file for drivers, options and records.
    // Empty keeps everything process-local with a preset "Player" driver.
    const std::filesystem::path& profile_path = {});

}  // namespace mcr::app
