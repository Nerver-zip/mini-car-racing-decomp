#pragma once

#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace mcr::app {

// Original FUN_00410860 definitions, record +0x20, indexed by weapon ID.
inline constexpr std::array<std::uint32_t, 9U> fun_front_capacity_per_level{
    10U, 1U, 1U, 1U, 1U, 1U, 1U, 1U, 1U};

// Map Fun garage levels to FUN_0040d440's upgrade arithmetic. One original
// purchased level of each matches; other upgrade combinations remain open.
// The from_model_index defaults belong to the separate Time Trial setup.
[[nodiscard]] inline simulation::OriginalVehicleParameters
fun_vehicle_parameters(std::size_t model, const VehicleLoadout& loadout) noexcept {
    return simulation::OriginalVehicleParameters::from_model_index(
        model, loadout.motor, loadout.tires, loadout.armor);
}

[[nodiscard]] inline std::array<std::int32_t, 3U>
fun_front_weapon_ids(const VehicleLoadout& loadout) noexcept {
    std::array<std::int32_t, 3U> ids{-1, -1, -1};
    for (std::size_t i = 0; i < ids.size(); ++i) {
        const auto item = loadout.front[i];
        if (item.level == 0U || item.level > garage_maximum_level ||
            item.cell >= frontend_weapon_order.size()) continue;
        ids[i] = frontend_weapon_order[item.cell];
    }
    return ids;
}

// The selected front item stores a display cell; the original uses a weapon
// ID. Capacity model (static, pinned SHA-256 75df25..):
//   front: remaining = level * FUN_00410860 capacity (ID 0 = 10, others 1);
//   rear (cells 0-4, FUN_0040f060 table +8 = 1 for all five): remaining = level;
//   extra (Jumpjets, Nitro): remaining = garage level, with no multiplier (0x4229f0
//     copies the raw level into +0x974, and FUN_0040ed20 copies it unchanged);
//   special cell 1 (Active armor): one protection charge (+0xb09 = 1).
// See analysis/evidence/MCR-13-EQUIPMENT-CAPACITY.md.
[[nodiscard]] inline simulation::FunRefillState
fun_front_refill_state(const VehicleLoadout& loadout) noexcept {
    simulation::FunRefillState state{};
    for (std::size_t i = 0; i < state.front.size(); ++i) {
        const auto item = loadout.front[i];
        if (item.level == 0U || item.level > garage_maximum_level ||
            item.cell >= frontend_weapon_order.size()) continue;
        const auto id = frontend_weapon_order[item.cell];
        state.front[i].factor = item.level;
        state.front[i].multiplier = fun_front_capacity_per_level[id];
    }
    if (loadout.back.cell <= 4U && loadout.back.level > 0U &&
        loadout.back.level <= garage_maximum_level) {
        state.rear_factor = loadout.back.level;
        state.rear_multiplier = 1U;
    }
    if (loadout.special.cell == 1U && loadout.special.level > 0U)
        state.special_capacity = 1U;
    if ((loadout.extra.cell == 2U || loadout.extra.cell == 3U) &&
        loadout.extra.level > 0U && loadout.extra.level <= garage_maximum_level)
        state.extra_capacity = loadout.extra.level;
    simulation::refill_fun_equipment(state);
    return state;
}

// Garage special cell 0 is Ram-Booster (cell 1 is Active armor). The garage copy
// FUN_004229f0 (0x422201) writes vehicle +0xb08 = 1 for special cell 0, and
// leaves it unchanged otherwise. The native gate tests only the cell; the
// original does not appear to read the level byte (unverified, see
// MCR-13-EQUIPMENT-CAPACITY.md). The flag is an input to the native car-to-car
// collision (VehicleCollisionBody::ram_booster). Its reachability in the Fun
// race is in MCR-13-CAR-COLLISION-RAM-BOOSTER.md.
[[nodiscard]] inline bool fun_ram_booster_equipped(const VehicleLoadout& loadout) noexcept {
    return loadout.special.cell == 0U && loadout.special.level > 0U;
}

// Carries the loadout's collision-only flag into the vehicle state. The flag
// is read only by the car-to-car routine (via CombatScenario). Normal solo
// Fun sessions never call that routine, so the flag has no effect there.
// Future multiplayer/AI must step resolve_vehicle_collision for each ordered
// pair after vehicle physics, as CombatScenario does.
inline void fun_apply_ram_booster(simulation::OriginalVehicleState& state,
                                  const VehicleLoadout& loadout) noexcept {
    state.fun_ram_booster_source = fun_ram_booster_equipped(loadout);
}

} // namespace mcr::app
