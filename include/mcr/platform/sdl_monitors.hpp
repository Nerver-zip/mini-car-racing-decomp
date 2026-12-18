#pragma once

// The connected monitors in pixels, for the game and the launcher alike.

#include "mcr/app/display_settings.hpp"

#include <SDL3/SDL.h>

#include <vector>

namespace mcr::platform {

// Pixels per desktop point: 1 on X11 and Windows, more on Wayland.
[[nodiscard]] float display_density(SDL_DisplayID id);

struct Monitors {
    std::vector<SDL_DisplayID> ids;
    std::vector<app::MonitorInfo> info;
};
[[nodiscard]] Monitors monitors();

} // namespace mcr::platform
