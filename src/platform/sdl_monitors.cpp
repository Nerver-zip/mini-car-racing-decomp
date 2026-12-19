#include "mcr/platform/sdl_monitors.hpp"

#include <algorithm>
#include <cmath>
#include <memory>

namespace mcr::platform {

float display_density(SDL_DisplayID id) {
    const auto *mode = SDL_GetDesktopDisplayMode(id);
    return mode && mode->pixel_density > 0.0F ? mode->pixel_density : 1.0F;
}

Monitors monitors() {
    Monitors result;
    int count = 0;
    const std::unique_ptr<SDL_DisplayID, decltype(&SDL_free)> ids(SDL_GetDisplays(&count),
                                                                  SDL_free);
    const auto primary = SDL_GetPrimaryDisplay();
    for (int i = 0; ids && i < count; ++i) {
        const auto id = ids.get()[i];
        SDL_Rect bounds{}, usable{};
        if (!SDL_GetDisplayBounds(id, &bounds))
            continue;
        if (!SDL_GetDisplayUsableBounds(id, &usable))
            usable = bounds;
        // Wayland counts points here; a chosen window size counts pixels.
        const float density = display_density(id);
        const auto pixels = [density](int points) {
            return std::max(1, static_cast<int>(std::lround(static_cast<float>(points) * density)));
        };
        const char *name = SDL_GetDisplayName(id);
        result.ids.push_back(id);
        result.info.push_back({name ? name : "",
                               {pixels(usable.w), pixels(usable.h)},
                               {pixels(bounds.w), pixels(bounds.h)},
                               id == primary});
    }
    return result;
}

} // namespace mcr::platform
