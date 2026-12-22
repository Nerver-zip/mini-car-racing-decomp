#pragma once

#include "mcr/render/gl_api.hpp"

namespace mcr::hd {

// Throws std::runtime_error with the driver's message.
[[nodiscard]] GLuint make_program(const char *vertex, const char *fragment);

} // namespace mcr::hd
