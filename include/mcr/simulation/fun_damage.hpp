#pragma once

#include "mcr/simulation/extended.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/deterministic_math.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <bit>
#include <cmath>
#include <cstdint>

namespace mcr::simulation {

// FUN_0040ef00 on every accepted (non-shield) hit: `+0xa0c = source` and
// `+0xb0c = (+0x8b8 + sign) / 3 = 120 / 3 = 40`. FUN_00408470 decrements
// `+0xb0c` once per tick (0x408484, stored at 0x408497), so the window is 40 ticks.
inline constexpr std::int32_t kFunRecentDamageTicks = 40;

// DEC edx at 0x408484 wraps at INT32_MIN. Signed comparisons only apply
// when a barrier selects the source, never when advancing the clock.
inline void advance_fun_damage_clock(OriginalVehicleState& car) noexcept {
    const auto ticks = std::bit_cast<std::uint32_t>(car.fun_recent_damage_ticks);
    car.fun_recent_damage_ticks = std::bit_cast<std::int32_t>(ticks - 1U);
}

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

// FUN_00409650 barrier damage strength and amount (0x409c21..0x409d24). The x87
// code keeps the operands in the 53-bit double format but stores each
// intermediate with `fstp DWORD`: the forward components, the normal components
// ([esp+0x14] = normal y, [esp+0x18] = normal x), the planar velocity, the
// planar speed ([esp+0x60]), the normal speed `v.n / |v|` ([esp+0x20]), the head-on
// term clamped to [0, 0.5] plus 0.5 and the strength ([esp+0x64]). The amount is
// `ftol(strength * 10 + 0.5)` through FUN_0040ef00. Constants (pinned EXE):
// 0.5, 0.0, 1.0, -1.0, 2.0, 1.4f, 0.45f, 10.0.
struct OriginalBarrierImpact {
    float strength{};
    std::int32_t damage{};
};

[[nodiscard]] inline OriginalBarrierImpact original_barrier_impact(
    double forward_x, double forward_y, double normal_x, double normal_y,
    double vel_x, double vel_y, float nominal_speed) noexcept {
    const float fx = static_cast<float>(forward_x);
    const float fy = static_cast<float>(forward_y);
    const float nx = static_cast<float>(normal_x);
    const float ny = static_cast<float>(normal_y);
    const float vx = static_cast<float>(vel_x);
    const float vy = static_cast<float>(vel_y);
    // A cancelled normal represents the two unordered divisions at
    // 0x409a76/82. The x87 clamps select head = 0 and ratio = -1.
    const bool cancelled = nx == 0.0F && ny == 0.0F;

    // Head-on term: 1 + (forward . normal), stored as float and clamped to [0, 0.5].
    const double d = static_cast<double>(fy) * static_cast<double>(ny) +
                     static_cast<double>(fx) * static_cast<double>(nx);
    float head = static_cast<float>(0.5 - ((-d) - 0.5));
    if (cancelled || !(head >= 0.0F)) {
        head = 0.0F;
    } else if (head > 0.5F) {
        head = 0.5F;
    }
    const float u = static_cast<float>(static_cast<double>(head) + 0.5);

    // Planar speed and normal speed, both stored as float.
    const float speed = static_cast<float>(dmath::sqrt(vel_x * vel_x + vel_y * vel_y));
    float normal_speed_ratio = cancelled || speed == 0.0F ? -1.0F : static_cast<float>(
        (static_cast<double>(vy) * static_cast<double>(ny) +
         static_cast<double>(vx) * static_cast<double>(nx)) /
        static_cast<double>(speed));
    // 0x409bf1..0x409c14: > 0 stores 0; an unordered value (NaN, speed 0) fails
    // the `< -1` test and is stored as -1, as the x87 flags give.
    if (normal_speed_ratio > 0.0F) {
        normal_speed_ratio = 0.0F;
    }
    if (!(normal_speed_ratio >= -1.0F)) {
        normal_speed_ratio = -1.0F;
    }

    // raw = -(u * v.n/|v|) * |v|; scale = clamp(raw / (nominal / 2) * 1.4f - 0.45f, 0, 1).
    const double raw = -(static_cast<double>(u) * static_cast<double>(normal_speed_ratio)) *
                       static_cast<double>(speed);
    const double half_nominal = static_cast<double>(nominal_speed) / 2.0;
    float strength = static_cast<float>(raw / half_nominal * static_cast<double>(1.4F) -
                                        static_cast<double>(0.45F));
    if (!(strength >= 0.0F)) {
        strength = 0.0F;
    } else if (strength > 1.0F) {
        strength = 1.0F;
    }
    return {strength, static_cast<std::int32_t>(static_cast<double>(strength) * 10.0 + 0.5)};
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
    float length = static_cast<float>(dmath::sqrt(
        static_cast<Extended>(dx) * dx + static_cast<Extended>(dy) * dy +
        static_cast<Extended>(dz) * dz));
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
    OriginalVehicleState& car, FunRefillState& equipment, std::int32_t damage,
    bool record_shield_position = true) noexcept {
    if (equipment.special_remaining != 0U && damage > 15 && damage < 1000) {
        equipment.special_remaining = 0U;
        if (record_shield_position)
            car.fun_shield_block_position = std::array<float, 2U>{
                static_cast<float>(car.pos_x), static_cast<float>(car.pos_y)};
        return false;
    }
    const auto health = std::bit_cast<std::uint32_t>(car.current_health);
    car.current_health = std::bit_cast<std::int32_t>(health - static_cast<std::uint32_t>(damage));
    return true;
}

} // namespace mcr::simulation
