// Reads a finished course with the game's own decoders.
#pragma once

#include "course_file.hpp"

#include <span>

namespace studio {

// Throws when the game could not load the course, and prints how close the
// stored picture is to the one that was rendered.
void check_course(std::span<const std::byte> course, const Rgb8 &picture, const Coverage &coverage);

} // namespace studio
