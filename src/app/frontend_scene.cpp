#include "mcr/app/frontend_scene.hpp"

#include "mcr/render/frontend_canvas.hpp"

#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

namespace mcr::app {

formats::FrontendImage decode_frontend_scene(std::span<const std::byte> encoded,
                                             std::uint32_t resource,
                                             render::VisualSource *visuals) {
    auto decoded = formats::decode_asphalt_duell_frontend_image(encoded);
    auto *image = std::get_if<formats::FrontendImage>(&decoded);
    if (image == nullptr || image->width != render::frontend_width ||
        image->height != render::frontend_height) {
        throw std::runtime_error("DAT scene resource " + std::to_string(resource) +
                                 " is not a supported 640x480 image");
    }
    image->rgb565 =
        render::resolve_visual(visuals, resource, encoded,
                               {{static_cast<int>(image->width), static_cast<int>(image->height)},
                                std::move(image->rgb565)})
            .rgb565;
    return std::move(*image);
}

} // namespace mcr::app
