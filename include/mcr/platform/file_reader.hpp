#pragma once

// One open file, only for reading. Linux and Windows each have their own
// source file.

#include "mcr/core/byte_reader.hpp"

#include <filesystem>
#include <memory>

namespace mcr::platform {

// Never creates, changes or locks the file. Opening and reading throw
// FileError with this path.
[[nodiscard]] std::unique_ptr<ByteReader> open_reader(const std::filesystem::path &path);

} // namespace mcr::platform
