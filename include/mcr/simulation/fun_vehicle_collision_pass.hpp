#pragma once

// Opt-in car-to-car pass for the Fun drive loop (MCR-13). Portable: no SDL, no
// filesystem, no clock.
//
// The pass orders the pairs as the original coordinator does (FUN_004201b0
// calls FUN_0040d9b0 for i = 1..N-1, j = 0..i-1, with `this` = car i) and calls
// the production routine resolve_vehicle_collision for each pair. Damage is then
// applied through the Fun damage path (apply_fun_projectile_damage, the
// protection window) and attributed through FunCombatAttribution, shared by
// CombatScenario and the runtime. The Ram-Booster source flag is read from
// each car's OriginalVehicleState::fun_ram_booster_source (set by
// app::fun_apply_ram_booster for the local car, or by the caller for a hosted
// spec), so the garage purchase reaches the routine through the state.
//
// Inputs are explicit. The box extents (+0x800..+0x80c) and the nominal mass
// (+0xaa8) are not derived from the model (MCR-13-CAR-COLLISION-RAM-BOOSTER.md),
// so each member supplies them. The model ellipse is not an input of the
// routine; it stays in OriginalVehicleParameters for the barrier and owner
// contact code.
//
// Nothing here runs unless the caller invokes it. The drive loop only does so
// when NativeOriginalDriveLoopOptions::fun_vehicle_collisions is set.

#include "mcr/simulation/fun_combat_attribution.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_gameplay_rng.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace mcr::simulation {

// Collision body inputs of one participant, in the order used by
// VehicleCollisionBody::extents: {lateral min, lateral max, longitudinal min,
// longitudinal max}. Each axis needs min < max, and the mass must be positive.
struct FunCollisionInputs {
    std::array<float, 4U> extents{};
    float mass{};

    [[nodiscard]] bool valid() const noexcept {
        return mass > 0.0F && extents[0] < extents[1] && extents[2] < extents[3];
    }
};

// One participant in the pass. `car` and `equipment` are borrowed for the call.
// `id` is the participant index used for attribution and as the damage cause
// (the original's +0xaa4). Ids must be unique within one call.
struct FunCollisionMember {
    std::uint8_t id{};
    OriginalVehicleState* car{};
    FunRefillState* equipment{};
    FunCollisionInputs inputs{};
};

// One FUN_0040ef00 request from the routine, after the victim order of the
// original. `blocked` is set when protection consumed the request.
struct FunVehicleCollisionDamage {
    std::uint8_t victim{};
    std::uint8_t source{};
    std::int32_t amount{};
    bool blocked{};
};

// The collision spark request of one pair (FUN_0040e40f..0x40e46c): raised only
// when the pair's maximum impulse is positive. The spark is at the `this` car's
// position. The drive loop turns each spark into the collision_barrier cue (sound
// key 368, enqueued at 0x40e43e inside FUN_0040d9b0).
struct FunVehicleCollisionSpark {
    std::array<float, 2U> position{};
    std::int32_t intensity{};
};

struct FunVehicleCollisionCue {
    enum class Kind { shield, spark };
    Kind kind{};
    std::array<float, 2U> position{};
    std::int32_t intensity{};
};

struct FunVehicleCollisionReport {
    std::size_t pairs_tested{};
    std::size_t contacts{};
    std::vector<FunVehicleCollisionDamage> damage;
    std::vector<FunVehicleCollisionSpark> sparks;
    // Requests in pair and damage order, with the pair's spark last.
    std::vector<FunVehicleCollisionCue> cues;
};

// Runs the pass over `members` (any order; sorted by id internally). Throws
// std::invalid_argument on a null pointer, duplicate ids or invalid inputs. Car
// state is written back as the routine's outputs: position, velocity, yaw and
// grip. Damage is applied only through apply_fun_projectile_damage, and each
// unblocked request records its source as the production damage path does.
FunVehicleCollisionReport resolve_fun_vehicle_collisions(std::span<FunCollisionMember> members,
                                                         FunCombatAttribution& combat);

// Viewer policy for the car-to-car pass in a Fun session with equipment. `env` is the raw
// MCR_FUN_VEHICLE_COLLISIONS value (nullptr when unset): "1" forces the pass on, "0" or any
// other value turns it off. Unset means on, in every Fun sandbox, including the QA stationary
// fixture (MCR_QA_FUN_CONTROLLED_PARTICIPANT): the original runs the routine on every frame, so
// a live multi-car session is the case the pass exists for. A solo car has no pair and is
// unaffected. Earlier rounds defaulted to off with the fixture to keep its baseline; see
// docs/DEVIATIONS.md (D-30).
[[nodiscard]] constexpr bool fun_vehicle_collisions_requested(const char* env) noexcept {
    return env == nullptr || env[0] == '1';
}

// One driver for the shared motion -> pairs -> contact update. The optional
// render sinks only belong to the local driver. Fixed QA targets still take
// part in the pair pass. Pre-stepped fixtures need only the contact half.
enum class FunMotion { drive, inactive, fixed, contact_only };
struct FunVehicleUpdate {
    FunCollisionMember member;
    const OriginalVehicleParameters& parameters;
    OriginalVehicleInput input{};
    FunMotion motion{FunMotion::drive};
    SkidMarkPool* skid_marks{};
    OriginalSmokePool* smoke{};
    bool advance_inactive_clock{};
    bool reapply_each_tick{}; // Versus computer latch at 0x403899 / 0x403ddd
    WheelEffects wheels{WheelEffects::immediate};
};

enum class FunVehiclePhase { motion, pairs, contact, finalize };
using FunVehicleObserver = void (*)(void*, FunVehiclePhase, std::uint8_t, const OriginalVehicleState&);

// Each member is borrowed through the call. Drivers arrive in coordinator
// order. The observer receives each phase in that order, including fixed cars.
FunVehicleCollisionReport step_fun_vehicles(
    const CourseCollisionWorld& world, std::span<const FunVehicleUpdate> drivers,
    bool collisions, FunCombatAttribution& combat,
    FunVehicleObserver observer = nullptr, void* context = nullptr,
    std::uint32_t* cosmetic_rng = nullptr, FunCosmeticObserver cosmetics = {});

} // namespace mcr::simulation
