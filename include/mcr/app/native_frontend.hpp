#pragma once

#include <filesystem>

namespace mcr::app {

[[nodiscard]] int run_native_frontend(
    const std::filesystem::path& dat_path,
    const std::filesystem::path& system_font8_path);

}  // namespace mcr::app
