#pragma once

#include "mcr/app/race_session.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>

struct SDL_Window;

namespace mcr::app {
enum class NativeDrivePauseChoice;
}

namespace mcr::app::frontend {

class NetworkGame;
[[nodiscard]] RaceReturn
play_network(FrontendNavigationState &state, RaceSession &races, NetworkGame &network,
             const std::filesystem::path &font_path, SDL_Window *window,
             const std::function<NativeDrivePauseChoice(std::span<const std::uint16_t>)> &panel);

[[nodiscard]] std::uint32_t versus_seed();

[[nodiscard]] RaceReturn play_race(FrontendNavigationState &state, RaceSession &races,
                                   const std::filesystem::path &dat_path,
                                   const std::filesystem::path &font_path, SDL_Window *window);

} // namespace mcr::app::frontend
