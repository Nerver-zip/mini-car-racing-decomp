#pragma once

#include "mcr/app/race_session.hpp"

namespace mcr::app {

// Names use participant order. Only local slots receive a personal
// elimination message or ending playback. The ledger is shared by all.
void settle_championship(PostRaceReport &report, ChampionshipSession &game,
                         const FrontendRaceRecord &record,
                         const std::array<std::string, 8> &human_names, RaceReturn &outcome);

} // namespace mcr::app
