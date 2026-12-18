#pragma once

#include "mcr/app/game_data.hpp"

#include <string>

namespace mcr::app {

// Open every resource that menus and races take from the player's two files:
// the DAT index, both system fonts, wheel texture, smoke noise, weapon
// palettes, debris meshes and computer names. Throws std::runtime_error
// naming the first one that is missing; a game that would silently use a
// fallback visual is not a complete installation. Returns a JSON object that
// says where each came from (mini-car-racing --check-data).
std::string check_original_resources(const GameFiles &files);

} // namespace mcr::app
