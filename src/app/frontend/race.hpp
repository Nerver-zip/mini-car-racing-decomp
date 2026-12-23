#pragma once

#include "mcr/app/game_data.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/render/frontend_steps.hpp"

#include <cstdint>
#include <functional>

namespace mcr::app {
enum class NativeDrivePauseChoice;
}

namespace mcr::platform { class SdlGamepads; }

namespace mcr::app::frontend {

class NetworkGame;
class Screen;
[[nodiscard]] RaceReturn
play_network(FrontendNavigationState &state, RaceSession &races, NetworkGame &network,
             const GameFiles &files, const Screen &screen,
             const std::function<NativeDrivePauseChoice(const render::FrontendBackdrop &)> &panel,
             const RuntimeEnhancements &runtime, mcr::platform::SdlGamepads *gamepads);

[[nodiscard]] std::uint32_t versus_seed();

[[nodiscard]] RaceReturn play_race(FrontendNavigationState &state, RaceSession &races,
                                   const GameFiles &files, const Screen &screen,
                                   const RuntimeEnhancements &runtime,
                                   mcr::platform::SdlGamepads *gamepads);

} // namespace mcr::app::frontend
