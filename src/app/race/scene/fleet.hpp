#pragma once

#include "hud_frame.hpp"
#include "race/assets/destruction.hpp"
#include "race/assets/vehicle.hpp"

#include "mcr/simulation/original_physics.hpp"

#include <cstddef>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::app::race {

struct ChampionshipDriverViewState {
    VehicleIndicator indicator;
    std::size_t rank{};
    int lap{};
    int score{};
    int ammo_ticks{-1};
    int time_centis{};
    int health{};
    int max_health{80};
    int last_lap_ticks{-1};
    int lapping_bonus_ticks{-1};
    int cash_ticks{-1};
    int armor_ticks{-1};
    int attack_bonus_ticks{-1};
    int attack_bonus_combo{};
    int explosion_age{-1};
    std::uint8_t lamps{};
    bool wrong_way{};
    bool illegal_shortcut{}; // Enhanced only
    bool false_start{};
    bool display_destroyed{};
    std::array<std::int32_t, 3U> front_ids{-1, -1, -1};
    std::array<std::uint32_t, 3U> front_ammo{};
    std::int32_t rear_id{-1};
    std::uint32_t rear_ammo{};
    std::int32_t extra_id{-1};
    std::uint32_t extra_ammo{};
};

// Participant slots stay stable across a rematch. The scene index maps
// each slot to the corresponding decoded car, including its paint.
struct OpponentFleet {
    std::vector<LoadedVehicle> scenes;
    std::vector<std::optional<DestructionGeometry>> fragments;
    std::vector<std::vector<render::DestructionParticle>> debris;
    std::vector<std::size_t> scene_for_driver;
    std::vector<simulation::OriginalVehicleState> states;

    // A circuit grid includes every human, even the current camera owner.
    // Only a solo scene needs the separate subject passed by the compositor.
    [[nodiscard]] std::span<const simulation::OriginalVehicleState> effect_sources(
        const simulation::OriginalVehicleState &solo) const noexcept {
        if (states.empty()) return {&solo, 1};
        return states;
    }

    std::vector<simulation::OriginalVehicleParameters> parameters;
    std::vector<ChampionshipDriverViewState> championship_view_states;
    // Ticks since the explosion of each car, -1 while it drives. The view states above have
    // it only in modes with a view per driver.
    std::vector<int> explosion_ages;
    bool ready{};
    std::size_t player_rank{};
};

} // namespace mcr::app::race
