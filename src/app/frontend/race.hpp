#pragma once

#include "mcr/app/game_data.hpp"
#include "mcr/app/race_session.hpp"

#include <cstdint>
#include <functional>
#include <span>

namespace mcr::app {
enum class NativeDrivePauseChoice;
}

namespace mcr::app::frontend {

class NetworkGame;
class Screen;
[[nodiscard]] RaceReturn
play_network(FrontendNavigationState &state, RaceSession &races, NetworkGame &network,
             const GameFiles &files, const Screen &screen,
             const std::function<NativeDrivePauseChoice(std::span<const std::uint16_t>)> &panel);

[[nodiscard]] std::uint32_t versus_seed();

[[nodiscard]] RaceReturn play_race(FrontendNavigationState &state, RaceSession &races,
                                   const GameFiles &files, const Screen &screen);

} // namespace mcr::app::frontend
