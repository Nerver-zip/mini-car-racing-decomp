#pragma once

#include "race/assets/destruction.hpp"
#include "race/assets/vehicle.hpp"

#include "mcr/simulation/original_physics.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace mcr::app::race {

// Participant slots stay stable across a rematch. The scene index maps
// each slot to the corresponding decoded car, including its paint.
struct OpponentFleet {
    std::vector<LoadedVehicle> scenes;
    std::vector<std::optional<DestructionGeometry>> fragments;
    std::vector<std::vector<render::DestructionParticle>> debris;
    std::vector<std::size_t> scene_for_driver;
    std::vector<simulation::OriginalVehicleState> states;
    std::vector<simulation::OriginalVehicleParameters> parameters;
    bool ready{};
    std::size_t player_rank{};
};

} // namespace mcr::app::race
