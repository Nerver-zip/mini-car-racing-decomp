#pragma once

#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <bit>
#include <cmath>
#include <cstdint>

namespace mcr::simulation {

// FUN_0040ef00 on every accepted (non-shield) hit: `+0xa0c = source` and
// `+0xb0c = (+0x8b8 + sign) / 3 = 120 / 3 = 40`. FUN_00408470 decrements
// `+0xb0c` once per tick (0x408491..0x408497), so the window is 40 ticks.
inline constexpr std::int32_t kFunRecentDamageTicks = 40;

inline void record_fun_damage_source(OriginalVehicleState& car,
                                     std::int32_t source) noexcept {
    car.fun_last_damage_source = source;
    car.fun_recent_damage_ticks = kFunRecentDamageTicks;
}

// Source attributed to a barrier impact (FUN_00409650, 0x409cfb..0x409d05):
// the last hit source while the window is open, otherwise the car itself
// (`+0xaa4`, loaded at 0x4099de).
[[nodiscard]] inline std::int32_t fun_barrier_damage_source(
    const OriginalVehicleState& car) noexcept {
    return car.fun_recent_damage_ticks > 0 ? car.fun_last_damage_source
                                           : car.fun_self_index;
}

// FUN_0040ef00 tail (0x40efa2..0x40efb8): the latch is set only when the
// damage destroys the car and the source is the car itself. Callers invoke
// this only for accepted hits (shield-blocked hits leave it untouched).
inline void record_fun_damage_penalty(OriginalVehicleState& car,
                                      std::int32_t source,
                                      std::int32_t victim) noexcept {
    record_fun_damage_source(car, source);
    car.fun_self_damage_penalty = car.current_health < 0 && source == victim;
}

// FUN_0040d1f0: the hit position is float and vehicle position/velocity are
// doubles. The stored float displacement and norm precede the velocity update.
inline void apply_fun_impact_impulse(
    OriginalVehicleState& car, const formats::AsphaltDuellCoursePoint& hit,
    float magnitude) noexcept {
    if (magnitude == 0.0F) return;
    const float dx = hit.x - static_cast<float>(car.pos_x);
    const float dy = hit.y - static_cast<float>(car.pos_y);
    const float dz = hit.z - static_cast<float>(car.pos_z);
    float length = static_cast<float>(std::sqrt(
        static_cast<long double>(dx) * dx + static_cast<long double>(dy) * dy +
        static_cast<long double>(dz) * dz));
    if (length == 0.0F) length = 1.0F;
    car.vel_x -= static_cast<double>(dx) / length * magnitude;
    car.vel_y -= static_cast<double>(dy) / length * magnitude;
    car.vel_z -= static_cast<double>(dz) / length * magnitude;
    car.grip_state = 0U;
}

// FUN_0040ef00: special remaining is the observed protection byte +0xb8c.
// Impact effects, last-hit attribution and the separate collision-damage
// handler are not represented here.
[[nodiscard]] inline bool apply_fun_projectile_damage(
    OriginalVehicleState& car, FunRefillState& equipment, std::int32_t damage) noexcept {
    if (equipment.special_remaining != 0U && damage > 15 && damage < 1000) {
        equipment.special_remaining = 0U;
        car.fun_shield_block_position = std::array<float, 2U>{
            static_cast<float>(car.pos_x), static_cast<float>(car.pos_y)};
        return false;
    }
    const auto health = std::bit_cast<std::uint32_t>(car.current_health);
    car.current_health = std::bit_cast<std::int32_t>(health - static_cast<std::uint32_t>(damage));
    return true;
}

} // namespace mcr::simulation
