#pragma once

#include "mcr/app/circuit_race.hpp"
#include "mcr/app/frontend_state.hpp"
#include "mcr/simulation/championship_progress.hpp"
#include "mcr/simulation/versus_grid.hpp"
#include "mcr/simulation/versus_roster.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace mcr::app {

[[nodiscard]] constexpr simulation::CpuDifficulty cpu_difficulty(ChampionshipDifficulty difficulty) {
    switch (difficulty) {
    case ChampionshipDifficulty::easy: return simulation::CpuDifficulty::easy;
    case ChampionshipDifficulty::hard: return simulation::CpuDifficulty::hard;
    default: return simulation::CpuDifficulty::medium;
    }
}

// Participant order stays fixed even if a local driver is eliminated and
// the remaining human drivers no longer occupy consecutive participant IDs.
using ChampionshipParticipant = CircuitDriver;
static_assert(CircuitDriver{}.driver_slot == frontend_no_player);

struct ChampionshipSession {
    static constexpr int laps = 4; // Selector +0x3044 via 0x41ade7.
    simulation::ChampionshipProgress progress;
    std::array<ChampionshipParticipant, 8> participants{};
    simulation::VersusGridState starts;
    std::uint32_t objects_rng{};
    std::uint8_t paint_cursor{};

    [[nodiscard]] static ChampionshipSession create(const FrontendNavigationState& state,
                                                     std::uint32_t seed);
    // A network row has no profile on the other machines. Drivers are
    // mapped to local keys only when a race is prepared.
    [[nodiscard]] static ChampionshipSession create_network(
        std::span<const std::uint8_t> paints, simulation::CpuDifficulty difficulty,
        std::uint32_t seed);
    [[nodiscard]] static ChampionshipSession restore(const FrontendNavigationState& state,
                                                      std::uint32_t seed);
    // The participants of a saved line-up with their purchase queues rebuilt.
    // League, race, points and paint cursor are left at their start values.
    [[nodiscard]] static ChampionshipSession from_roster(
        const formats::AsphaltDuellSavedChampionship& roster, std::uint32_t seed);
    void prepare_cpus();
    [[nodiscard]] std::size_t course() const;
    [[nodiscard]] formats::AsphaltDuellSavedChampionship snapshot() const;
    [[nodiscard]] CircuitGrid grid() noexcept {
        return {participants, progress.difficulty, laps, starts, objects_rng};
    }
    // The eight drivers, cars and starting slots as they are now.
    [[nodiscard]] formats::AsphaltDuellSavedChampionship roster() const;
    [[nodiscard]] simulation::ChampionshipTransition advance();
};

} // namespace mcr::app
