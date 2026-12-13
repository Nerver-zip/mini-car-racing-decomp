#pragma once

#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/frontend_navigation.hpp"

#include <SDL3/SDL.h>
#include <cstddef>
#include <filesystem>
#include <string_view>

namespace mcr::app::frontend {

void configure_diagnostics(FrontendNavigationState &state);
void log_screen(const FrontendNavigationState &state);
[[nodiscard]] GarageFrames fixed_garage_frames(std::string_view value);
[[nodiscard]] double fixed_vehicle_angle(std::string_view list, std::size_t model, unsigned paint,
                                         double fallback);
void capture_rendered_frame(SDL_Renderer *renderer, const std::filesystem::path &path);

} // namespace mcr::app::frontend
