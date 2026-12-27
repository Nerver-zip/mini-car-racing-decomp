#pragma once

#include "mcr/hd/course_art.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace mcr::hd {

// JPEG makes the project's own large pictures small enough to download.
// Quality is 1 to 100.
[[nodiscard]] std::vector<std::byte> write_jpeg(const Rgb8Image &picture, int quality);
// Throws std::runtime_error for anything but a picture of exactly this size.
[[nodiscard]] Rgb8Image read_jpeg(std::span<const std::byte> bytes, int width, int height);

} // namespace mcr::hd
