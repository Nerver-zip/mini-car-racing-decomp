// The ground of a course at twice the size, for the game's enhanced textures.
#pragma once

#include "render.hpp"

#include <cstddef>
#include <filesystem>
#include <span>

namespace studio {

inline constexpr int large_scale = 2;

// Cuts `picture`, which starts at the course's first pixel, into the pages that
// the game asks for. Where the course has no picture they go on as the game
// itself continues the small one. The file only fits exactly this course.
void write_large(const std::filesystem::path &to, std::span<const std::byte> course,
                 const Rgb8 &picture, int quality = 90);

} // namespace studio
