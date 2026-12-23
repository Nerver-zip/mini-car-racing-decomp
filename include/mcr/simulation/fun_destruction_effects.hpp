#pragma once

#include "mcr/render/destruction_effect.hpp"
#include "mcr/simulation/extended.hpp"
#include "mcr/simulation/fun_gameplay_rng.hpp"
#include "mcr/simulation/fun_projectile_impact_effects.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation {

// Destroyed-driver pass of FUN_004201b0 (0x420501..0x42059d), for one driver
// whose health is below zero:
//   1. FUN_0040d380 (the caller's TimeTrialSession/lifecycle destroyed handler);
//   2. FUN_00410460 at 0x420548: the driver's burst on the shared cosmetic LCG;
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
// the physics position, to the explosion effect. It is as old as the last rendered
// frame (MCR-14 V14), one tick in the MCR-13 round 22 capture.
// `params.model_contact_anchors` supplies field_7dc; without a model the centre is zero.
// Each axis is float(float(pos) - float(forward) * centre) (FUN_0040b9c0 0x40baf6..0x40bb15: the
// pos and forward operands are stored as float32 before the multiply, the result as float32).
[[nodiscard]] inline std::array<double, 3U> fun_render_anchor(
    const OriginalVehicleState& car, const OriginalVehicleParameters& params) noexcept {
    const float centre = params.model_contact_anchors
        ? params.model_contact_anchors->center_offset : 0.0F;
    const auto axis = [centre](double pos, double forward) noexcept {
        return static_cast<double>(static_cast<float>(
            static_cast<Extended>(static_cast<float>(pos)) -
            static_cast<Extended>(static_cast<float>(forward)) * static_cast<Extended>(centre)));
    };
    return {axis(car.pos_x, car.forward_x), axis(car.pos_y, car.forward_y),
            axis(car.pos_z, car.forward_z)};
}

[[nodiscard]] constexpr std::uint8_t fun_destruction_effect_slot(std::uint64_t coordinator_tick) noexcept {
    return (coordinator_tick & 1U) != 0U ? std::uint8_t{14} : std::uint8_t{24};
}

// FUN_00424a70 pretypes eleven shared slots, then one per nonempty
// component group in increasing order. Use model-local object indices so
// driver-specific mesh handles never enter the simulation.
using DestructionGroups = std::array<bool, 9U>;

[[nodiscard]] inline std::vector<render::DestructionParticle>
make_destruction_ring(const DestructionGroups& groups) {
    constexpr std::array<std::uint16_t, 11> common{5, 6, 7, 8, 8, 9, 9, 9, 10, 10, 10};
    std::vector<render::DestructionParticle> ring;
    ring.reserve(common.size() + groups.size());
    for (const auto id : common) ring.emplace_back().object_index = id;
    for (std::size_t i = 0; i < groups.size(); ++i)
        if (groups[i]) ring.emplace_back().object_index = static_cast<std::uint16_t>(11 + i);
    return ring;
}

inline void spawn_fun_debris(std::span<render::DestructionParticle> particles,
                             std::uint32_t& cosmetic_rng, const FunDestructionPose& pose,
                             FunCosmeticObserver observer = {}) {
    const render::DestructionSpawnState spawn{
        static_cast<float>(pose.x), static_cast<float>(pose.y), static_cast<float>(pose.z),
        pose.planar_vx, pose.planar_vy, pose.vz, pose.layer};
    render::spawn_fun_destruction_burst_with(particles, [&](render::BurstDraw draw) {
        constexpr std::array tags{FunCosmeticDraw::burst_gate, FunCosmeticDraw::burst_angle_x,
            FunCosmeticDraw::burst_angle_y, FunCosmeticDraw::burst_radius,
            FunCosmeticDraw::burst_omega_x, FunCosmeticDraw::burst_omega_y, FunCosmeticDraw::burst_omega_z};
        const auto before = cosmetic_rng;
        const auto result = render::next_destruction_random(cosmetic_rng);
        observer.observe(tags[static_cast<std::size_t>(draw)], before, cosmetic_rng);
        return result;
    }, spawn);
}

// Convenience for the captured three-group Fun scenarios.
inline std::array<render::DestructionParticle, 14U> spawn_fun_destruction(
    std::uint32_t& cosmetic_rng, std::uint64_t coordinator_tick,
    const FunDestructionPose& pose, FunProjectileImpactEffects& effects,
    FunCosmeticObserver observer = {}) {
    std::array<render::DestructionParticle, 14U> particles{};
    spawn_fun_debris(particles, cosmetic_rng, pose, observer);
    effects.add_world(fun_destruction_effect_slot(coordinator_tick),
                      std::array<float, 3U>{static_cast<float>(pose.x), static_cast<float>(pose.y),
                                            static_cast<float>(pose.z)},
                      pose.layer);
    return particles;
}

// The fireball uses the published render anchor. At 0x410558 the
// fragments start at the current physics position, even between frames.
inline void emit_fun_destruction(const OriginalVehicleState& car,
                                 const std::array<double, 3>& anchor,
                                 std::uint64_t coordinator_tick, std::uint32_t& cosmetic_rng,
                                 FunProjectileImpactEffects& impact_effects,
                                 std::span<render::DestructionParticle> ring = {}) {
    std::array<render::DestructionParticle, 14> transient{};
    if (ring.empty()) ring = transient;
    const auto layer = static_cast<std::uint8_t>(car.current_layer);
    spawn_fun_debris(ring, cosmetic_rng, {car.pos_x, car.pos_y, car.pos_z,
                                           car.vel_x, car.vel_y, car.vel_z, layer});
    impact_effects.add_world(fun_destruction_effect_slot(coordinator_tick),
        std::array{float(anchor[0]), float(anchor[1]), float(anchor[2])}, layer);
}

// Fun callers with one presentation per tick also store the next anchor here.
inline void run_fun_destroyed_pass(bool was_active, const OriginalVehicleState& car,
                                   const OriginalVehicleParameters& params,
                                   std::optional<std::array<double, 3U>>& render_anchor,
                                   std::uint64_t coordinator_tick, std::uint32_t* cosmetic_rng,
                                   FunProjectileImpactEffects* impact_effects,
                                   std::span<render::DestructionParticle> ring = {}) {
    if (was_active && !car.car_active && cosmetic_rng != nullptr && impact_effects != nullptr) {
        const auto anchor = render_anchor ? *render_anchor : fun_render_anchor(car, params);
        emit_fun_destruction(car, anchor, coordinator_tick, *cosmetic_rng, *impact_effects, ring);
    }
    render_anchor = fun_render_anchor(car, params);
}

} // namespace mcr::simulation
