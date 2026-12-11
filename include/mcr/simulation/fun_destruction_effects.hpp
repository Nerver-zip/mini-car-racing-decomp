#pragma once

#include "mcr/render/destruction_effect.hpp"
#include "mcr/simulation/fun_projectile_impact_effects.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstdint>

namespace mcr::simulation {

// Destroyed-driver pass of FUN_004201b0 (0x420501..0x42059d), for one driver
// whose health is below zero:
//   1. FUN_0040d380 (the caller's TimeTrialSession/lifecycle destroyed handler);
//   2. FUN_00410460 at 0x420548: the 14-slot burst on the shared cosmetic LCG;
//   3. the explosion world effect at 0x42054d..0x42059d: victim -1, flag 1,
//      layer = the car's layer (`+0x7b8`), position = the destruction pose.
// Step 3 draws nothing. Its slot is picked by bit 0 of the coordinator tick
// (`test $1, [esi+0x16d4]` at 0x42054d): odd ticks use slot 14 (the
// 0x231e2 table entry), even ticks use slot 24 (the 0x231f6 entry). Captured:
// the start-pose kill at tick 499 (odd) spawns slot 14 and the Quantumtorpedo
// kill at tick 584 (even) spawns slot 24 (MCR-13 round 22). The countdown and
// frame count come from the slot definition (4 and 22/25 ticks per frame).
// The gate bytes that select these entries (0x23371, 0x2337b) are 1 in every
// capture; a zero gate would drop the record (FUN_00407850 returns -1).
struct FunDestructionPose {
    double x{};
    double y{};
    double z{};
    double planar_vx{};
    double planar_vy{};
    double vz{};
    std::uint8_t layer{};
};

// The destroyed car's render anchor (+0xb68, written at 0x40bada..0x40bb17 from the pose
// and the model centre): pos - forward * field_7dc. FUN_004201b0 passes this anchor, not
// the physics position, to the explosion effect. The captured runs show it one tick old
// (pre-teleport), so callers store it at the end of each tick (MCR-13 round 22).
// `params.model_contact_anchors` supplies field_7dc; without a model the centre is zero.
[[nodiscard]] inline std::array<double, 3U> fun_render_anchor(
    const OriginalVehicleState& car, const OriginalVehicleParameters& params) noexcept {
    const double centre = params.model_contact_anchors
        ? static_cast<double>(params.model_contact_anchors->center_offset) : 0.0;
    return {car.pos_x - car.forward_x * centre, car.pos_y - car.forward_y * centre,
            car.pos_z - car.forward_z * centre};
}

[[nodiscard]] constexpr std::uint8_t fun_destruction_effect_slot(std::uint64_t coordinator_tick) noexcept {
    return (coordinator_tick & 1U) != 0U ? std::uint8_t{14} : std::uint8_t{24};
}

// Runs steps 2 and 3 above. `cosmetic_rng` is the shared cosmetic state
// (0x470c4c); the returned particles are the burst's 14 ring slots.
inline std::array<render::DestructionParticle, 14U> spawn_fun_destruction(
    std::uint32_t& cosmetic_rng, std::uint64_t coordinator_tick,
    const FunDestructionPose& pose, FunProjectileImpactEffects& effects) {
    std::array<render::DestructionParticle, 14U> particles{};
    const render::DestructionSpawnState spawn{
        static_cast<float>(pose.x), static_cast<float>(pose.y), static_cast<float>(pose.z),
        static_cast<float>(pose.planar_vx), static_cast<float>(pose.planar_vy),
        static_cast<float>(pose.vz), pose.layer};
    render::spawn_fun_destruction_burst(particles, cosmetic_rng, spawn);
    effects.add_world(fun_destruction_effect_slot(coordinator_tick),
                      std::array<float, 3U>{static_cast<float>(pose.x), static_cast<float>(pose.y),
                                            static_cast<float>(pose.z)},
                      pose.layer);
    return particles;
}

} // namespace mcr::simulation
