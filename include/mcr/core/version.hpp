#pragma once

#include <string_view>

namespace mcr {

// The reconstructed game logic will live in this platform-independent layer.
// This version identifier belongs to our project, not the original game.
[[nodiscard]] std::string_view project_version() noexcept;

} // namespace mcr

