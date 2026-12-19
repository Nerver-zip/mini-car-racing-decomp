#pragma once

#include <string_view>

namespace mcr {

// The game's release version, an ordered SemVer number set in CMakeLists.txt.
// It belongs to this project, not to the original game.
[[nodiscard]] std::string_view game_version() noexcept;
// The source commit of a package build, or empty. For diagnostics only: it
// never orders releases.
[[nodiscard]] std::string_view build_revision() noexcept;
// Both, as "0.2.0+gabc1234".
[[nodiscard]] std::string_view project_version() noexcept;
// "linux-x86_64" or "windows-x86_64" on the supported desktops.
[[nodiscard]] std::string_view build_target() noexcept;

} // namespace mcr
