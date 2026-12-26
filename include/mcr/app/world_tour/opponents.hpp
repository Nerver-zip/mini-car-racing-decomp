#pragma once

#include "mcr/app/world_tour/content.hpp"
#include "mcr/simulation/versus_roster.hpp"

#include <cstdint>
#include <vector>

namespace mcr::app::world_tour {

inline constexpr std::size_t opponent_count = 7;

// The computer drivers of a world for the grid slots 1 to 7, with their cars
// bought and equipped. Each has a front weapon. Only their paint depends on
// the player, whose own it leaves out.
[[nodiscard]] std::vector<simulation::OriginalVersusCpuParticipant>
make_opponents(const Opponents &definition, std::uint8_t player_paint);

} // namespace mcr::app::world_tour
