#pragma once

#include "mcr/app/race_session.hpp"

#include <cstdint>
#include <filesystem>

struct SDL_Window;

namespace mcr::app::frontend {

[[nodiscard]] std::uint32_t versus_seed();

[[nodiscard]] RaceReturn play_race(FrontendNavigationState &state, RaceSession &races,
                                   const std::filesystem::path &dat_path,
                                   const std::filesystem::path &font_path, SDL_Window *window);

} // namespace mcr::app::frontend
