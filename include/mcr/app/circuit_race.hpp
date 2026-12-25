#pragma once

#include "mcr/app/frontend_garage.hpp"
#include "mcr/simulation/cpu_parameters.hpp"
#include "mcr/simulation/versus_grid.hpp"
#include "mcr/simulation/versus_roster.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>

// Eight drivers on a starting grid. The race puts them there and returns who
// came where. What that means is up to the mode that asked for the race.
namespace mcr::app {

struct CircuitDriver {
    std::uint8_t driver_slot{0xffU}; // of a human; frontend_no_player for a computer
    std::uint8_t paint{};
    VehicleLoadout car{};
    std::optional<simulation::OriginalVersusCpuParticipant> cpu;
};

struct CircuitRace {
    std::array<CircuitDriver, 8> drivers{};
    simulation::CpuDifficulty difficulty{simulation::CpuDifficulty::medium};
    int laps{4};
    simulation::VersusGridState starts;
    std::uint32_t objects_rng{};
};

// The same as a view, for a mode that keeps these in its own session.
struct CircuitGrid {
    std::span<const CircuitDriver, 8> drivers;
    simulation::CpuDifficulty difficulty;
    int laps;
    simulation::VersusGridState &starts;
    std::uint32_t &objects_rng;
};

} // namespace mcr::app
