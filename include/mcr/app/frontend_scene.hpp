#pragma once

#include "mcr/formats/asphalt_duell_frontend_image.hpp"
#include "mcr/render/visual_source.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace mcr::app {

// One full-screen menu scene from its DAT entry, 640x480 whatever `visuals`
// supplies. Throws when the entry itself is not such a scene.
[[nodiscard]] formats::FrontendImage decode_frontend_scene(std::span<const std::byte> encoded,
                                                           std::uint32_t resource,
                                                           render::VisualSource *visuals);

} // namespace mcr::app
