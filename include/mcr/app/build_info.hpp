#pragma once

#include <string>

namespace mcr::app {

// Layout of AsphaltDuell.ini as this build writes it. It is the original
// game's own format. A later build that changes the meaning of the file must
// raise this number and write it beside the profile (profile_schema_file).
inline constexpr int profile_schema = 1;

// What `mini-car-racing --build-info` prints: one JSON object describing this
// executable. The launcher reads the LAN identity from here rather than from
// release notes, and a package is healthy only if it answers.
[[nodiscard]] std::string build_info();

} // namespace mcr::app
