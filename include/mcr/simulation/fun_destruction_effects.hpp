#pragma once

#include "mcr/render/destruction_effect.hpp"
#include "mcr/simulation/fun_gameplay_rng.hpp"
#include "mcr/simulation/fun_projectile_impact_effects.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstdint>
#include <optional>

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
// Each axis is float(float(pos) - float(forward) * centre) (FUN_0040b9c0 0x40baf6..0x40bb15: the
// pos and forward operands are stored as float32 before the multiply, the result as float32).
[[nodiscard]] inline std::array<double, 3U> fun_render_anchor(
    const OriginalVehicleState& car, const OriginalVehicleParameters& params) noexcept {
    const float centre = params.model_contact_anchors
        ? params.model_contact_anchors->center_offset : 0.0F;
    const auto axis = [centre](double pos, double forward) noexcept {
        return static_cast<double>(static_cast<float>(
            static_cast<long double>(static_cast<float>(pos)) -
            static_cast<long double>(static_cast<float>(forward)) * static_cast<long double>(centre)));
    };
    return {axis(car.pos_x, car.forward_x), axis(car.pos_y, car.forward_y),
            axis(car.pos_z, car.forward_z)};
}

[[nodiscard]] constexpr std::uint8_t fun_destruction_effect_slot(std::uint64_t coordinator_tick) noexcept {
    return (coordinator_tick & 1U) != 0U ? std::uint8_t{14} : std::uint8_t{24};
}

// Runs steps 2 and 3 above. `cosmetic_rng` is the shared cosmetic state
// (0x470c4c); the returned particles are the burst's 14 ring slots.
inline std::array<render::DestructionParticle, 14U> spawn_fun_destruction(
    std::uint32_t& cosmetic_rng, std::uint64_t coordinator_tick,
    const FunDestructionPose& pose, FunProjectileImpactEffects& effects,
    FunCosmeticObserver observer = {}) {
    std::array<render::DestructionParticle, 14U> particles{};
    const render::DestructionSpawnState spawn{
        static_cast<float>(pose.x), static_cast<float>(pose.y), static_cast<float>(pose.z),
        static_cast<float>(pose.planar_vx), static_cast<float>(pose.planar_vy),
        static_cast<float>(pose.vz), pose.layer};
    render::spawn_fun_destruction_burst_with(particles, [&](render::BurstDraw draw) {
        constexpr std::array tags{FunCosmeticDraw::burst_gate, FunCosmeticDraw::burst_angle_x,
            FunCosmeticDraw::burst_angle_y, FunCosmeticDraw::burst_radius,
            FunCosmeticDraw::burst_omega_x, FunCosmeticDraw::burst_omega_y, FunCosmeticDraw::burst_omega_z};
        const auto before = cosmetic_rng;
        const auto result = render::next_destruction_random(cosmetic_rng);
        observer.observe(tags[static_cast<std::size_t>(draw)], before, cosmetic_rng);
        return result;
    }, spawn);
    effects.add_world(fun_destruction_effect_slot(coordinator_tick),
                      std::array<float, 3U>{static_cast<float>(pose.x), static_cast<float>(pose.y),
                                            static_cast<float>(pose.z)},
                      pose.layer);
    return particles;
}

// One driver's destroyed pass in a coordinator loop, then the end-of-tick anchor store. This is
// the single path for the local car, the QA fixtures and the hosted cars. `render_anchor` holds
// the anchor stored at the end of the previous tick (empty before the first update). A car that
// was active and is now destroyed uses that anchor for the burst and the explosion; the current
// pose is the fallback only when no previous anchor exists. Every call stores this tick's anchor.
// Without the shared cosmetic state and the effect pool (null pointers) no destroyed visuals run
// and nothing is drawn, but the anchor is still stored.
inline void run_fun_destroyed_pass(bool was_active, const OriginalVehicleState& car,
                                   const OriginalVehicleParameters& params,
                                   std::optional<std::array<double, 3U>>& render_anchor,
                                   std::uint64_t coordinator_tick, std::uint32_t* cosmetic_rng,
                                   FunProjectileImpactEffects* impact_effects) {
    if (was_active && !car.car_active && cosmetic_rng != nullptr && impact_effects != nullptr) {
        const auto anchor = render_anchor ? *render_anchor : fun_render_anchor(car, params);
        spawn_fun_destruction(*cosmetic_rng, coordinator_tick,
                              FunDestructionPose{anchor[0], anchor[1], anchor[2], car.vel_x,
                                                 car.vel_y, car.vel_z,
                                                 static_cast<std::uint8_t>(car.current_layer)},
                              *impact_effects);
    }
    render_anchor = fun_render_anchor(car, params);
}

} // namespace mcr::simulation
