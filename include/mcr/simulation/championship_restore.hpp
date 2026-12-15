#pragma once

#include "mcr/formats/asphalt_duell_profile.hpp"
#include "mcr/simulation/versus_roster.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace mcr::simulation {

enum class RestoredChampionshipRole : std::uint8_t {
    human,
    computer,
    vacant,
};

struct RestoredChampionshipParticipant {
    std::uint32_t slot{};
    RestoredChampionshipRole role{RestoredChampionshipRole::vacant};
    std::int32_t driver_id{-1};
    std::int32_t credits{};
    formats::AsphaltDuellSavedCar car{};
    std::int32_t start_slot{};
    // Loaded car fields plus the newly rebuilt purchase queue for CPU rows.
    std::optional<OriginalVersusCpuParticipant> cpu;
};

struct OriginalChampionshipRestore {
    std::uint8_t league{};
    std::uint8_t difficulty{};
    std::uint32_t next_driver{};
    std::array<RestoredChampionshipParticipant,
               formats::asphalt_duell_championship_participants> participants{};

    // FUN_0041c220 makes seven calls at 0x41c33d, for row indices 1..7.
    std::uint32_t queue_restore_calls{};
    std::uint32_t queues_rebuilt{};
    // State immediately after the startup seed helper and after provisional
    // selector-2 setup followed by saved-row queue reconstruction.
    std::uint32_t rng_state_before{};
    std::uint32_t rng_state_after{};
    std::uint32_t provisional_cpus_built{};
    std::vector<OriginalVersusSetupDraw> provisional_setup_draws;
};

// Reconstructs FUN_00419000's provisional selector-2 CPU setup, then the saved
// rows and per-CPU queue rebuilds performed by FUN_0041c220. The caller passes
// the raw seed consumed by the original startup seed helper. Setup defaults
// are profile group 1 and initial money 11500, assigned by FUN_00418c10.
[[nodiscard]] std::optional<OriginalChampionshipRestore>
original_championship_restore(
    const formats::AsphaltDuellSavedChampionship& save,
    std::uint32_t raw_seed);

} // namespace mcr::simulation
