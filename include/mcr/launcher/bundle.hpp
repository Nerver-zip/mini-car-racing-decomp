#pragma once

// A setup program is the start program with both packages appended:
//
//   program | launcher package | game package | index (JSON) | trailer
//
// The trailer is the index size (8 bytes, little endian) and 16 bytes of
// magic. It is searched for near the end, so a code signature may follow.

#include "mcr/launcher/package.hpp"

#include <filesystem>
#include <vector>

namespace mcr::launcher {

inline constexpr std::uint64_t max_after_trailer = 64U << 10U;

// The appended packages, or an empty list for a plain program. Throws
// LauncherError{untrusted} when the trailer is there but the rest is
// damaged. Each package is hashed against the index.
[[nodiscard]] std::vector<PackageSource> read_bundle(const std::filesystem::path &program);

// Producer side.
void write_bundle(const std::filesystem::path &program,
                  const std::vector<std::filesystem::path> &packages,
                  const std::filesystem::path &output);

} // namespace mcr::launcher
