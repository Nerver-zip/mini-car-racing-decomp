#pragma once

#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <bit>
#include <cstdint>

namespace mcr::simulation {

// FUN_0040ef00: special remaining is the observed protection byte +0xb8c.
// Impact effects, last-hit attribution and the separate collision-damage
// handler are not represented here.
[[nodiscard]] inline bool apply_fun_projectile_damage(
    OriginalVehicleState& car, FunRefillState& equipment, std::int32_t damage) noexcept {
    if (equipment.special_remaining != 0U && damage > 15 && damage < 1000) {
        equipment.special_remaining = 0U;
        return false;
    }
    const auto health = std::bit_cast<std::uint32_t>(car.current_health);
    car.current_health = std::bit_cast<std::int32_t>(health - static_cast<std::uint32_t>(damage));
    return true;
}

} // namespace mcr::simulation
