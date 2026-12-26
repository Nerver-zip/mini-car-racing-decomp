#pragma once

#include "mcr/app/game_data.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/app/stats_keeper.hpp"
#include "mcr/render/frontend_steps.hpp"

#include <cstdint>
#include <functional>

namespace mcr::app {
enum class NativeDrivePauseChoice;
class ReviewSession;
namespace race {
class ReviewFrameWriter;
}
}

namespace mcr::platform { class SdlGamepads; }

namespace mcr::app::frontend {

class NetworkGame;
class Screen;
[[nodiscard]] RaceReturn
play_network(FrontendNavigationState &state, RaceSession &races, NetworkGame &network,
             StatsKeeper *stats, const GameFiles &files, const Screen &screen,
             const std::function<NativeDrivePauseChoice(const render::FrontendBackdrop &)> &panel,
             const RuntimeEnhancements &runtime, mcr::platform::SdlGamepads *gamepads);

[[nodiscard]] std::uint32_t versus_seed();

// `stats` is absent while the statistics are off.
[[nodiscard]] RaceReturn play_race(FrontendNavigationState &state, RaceSession &races,
                                   StatsKeeper *stats, const GameFiles &files, const Screen &screen,
                                   const RuntimeEnhancements &runtime,
                                   mcr::platform::SdlGamepads *gamepads,
                                   ReviewSession *review = nullptr,
                                   race::ReviewFrameWriter *review_writer = nullptr);

} // namespace mcr::app::frontend
