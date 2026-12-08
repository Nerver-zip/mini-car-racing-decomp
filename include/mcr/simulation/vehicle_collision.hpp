#pragma once

// Native port of the original car-to-car collision routine FUN_0040d9b0
// (RVA 0xd9b0, thiscall, one stack argument). The original calls it once per
// unordered pair (one call per pair, j < i) from the per-update coordinator
// FUN_004201b0 at 0x4202bd, with `this` = car i and the stack argument = car j.
// Both cars are moved by each call (runtime rows: one call per tick for the pair;
// MCR-13 round 5 evidence).
//
// Portable: no SDL, graphics, clock or filesystem. The native race loop does not
// call this yet; CombatScenario calls it as an opt-in pairwise step
// (CombatScenarioConfig::vehicle_collisions, see the MCR-13 collision notes).
//
// Numerics: stores the original performs with `fstp DWORD` are emulated with
// float rounding and `fstp QWORD` with double rounding. The x87 80-bit
// intermediates are approximated with double, so results are not claimed to be
// bit-exact with the original.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace mcr::simulation {

// Collision-relevant vehicle state. Original offsets are given per field.
struct VehicleCollisionBody {
    // Pose and motion. Double precision in the original.
    double pos_x{};   // +0x6f8
    double pos_y{};   // +0x700
    double pos_z{};   // +0x708
    double vel_x{};   // +0x738
    double vel_y{};   // +0x740
    double yaw{};     // +0x770, heading in radians; the collision adds a spin term
    double cos_yaw{1.0};  // +0x750, heading unit vector used by the box and normal terms
    double sin_yaw{};     // +0x758

    // Half-extents +0x800, +0x804, +0x808, +0x80c (float). Corner k uses
    // extents[3] (+0x80c) for k = 0, 3 and extents[2] (+0x808) for k = 1, 2 as
    // the longitudinal term, and extents[1] (+0x804) for k = 0, 1 and extents[0]
    // (+0x800) for k = 2, 3 as the lateral term. The values are used as stored.
    std::array<float, 4> extents{};

    float nominal_mass{};       // +0xaa8, divides the impulse term (name inferred)
    std::int32_t participant{}; // +0xaa4, passed as the damage cause of the other car

    bool alive{true};           // +0x795 != 0
    bool grip{true};            // +0x8b4, cleared on a victim
    bool ram_booster{false};    // +0xb08, source flag that scales the impulse; see the note
    bool geometry_dirty{true};  // +0x840, set on a victim, cleared by the routine
    float last_impulse{};       // +0xb7c, the victim's last impulse magnitude

    // Cached geometry from refresh_vehicle_collision_geometry (FUN_0040d850).
    // corners: +0x810..+0x82f as (x, y) float pairs. aabb: +0x830 min x,
    // +0x834 max x, +0x838 min y, +0x83c max y.
    std::array<std::array<float, 2>, 4> corners{};
    std::array<float, 4> aabb{};
};

// One FUN_0040ef00(amount, cause) call on a victim. The original makes this
// call for every victim once the contact stage is reached, including amount 0.
struct VehicleCollisionDamage {
    std::size_t victim{};   // 0 = first argument (this), 1 = second (other)
    std::int32_t amount{};  // trunc(10 * impulse + 0.5); impulse is at most 4.5
    std::int32_t cause{};   // the other car's participant id (+0xaa4)
};

// The original's collision spark: FUN_00443e10(0x170, x, y) with the first
// car's position, then FUN_00443fc0(handle, intensity). The original skips the
// second call when the first returns a negative handle; callers must do the same
// when their event system can fail.
struct VehicleCollisionEffect {
    std::int32_t event_id{0x170};
    float x{};
    float y{};
    std::int32_t intensity{};  // trunc((0.9 * max_impulse + 0.1) * 255)
};

struct VehicleCollisionResult {
    bool contact{};                  // damage stage reached
    std::size_t crossings{};         // edge pairs that cross (count of contact points)
    float best_depth{-1.0F};        // max over crossing pairs of the depth term
    std::array<float, 2> normal{};  // from first car to second: (b - a) / |b - a|
    std::array<float, 2> displacement{};  // best_depth * normal (before the split)
    float max_impulse{};             // largest victim impulse magnitude
    std::array<VehicleCollisionDamage, 2> damage{};
    std::size_t damage_count{};
    std::optional<VehicleCollisionEffect> effect;
};

// FUN_0040d850: recomputes corners and the AABB from the pose and extents.
void refresh_vehicle_collision_geometry(VehicleCollisionBody& body) noexcept;

// FUN_0040d9b0. `first` is the `this` car (original car i) and `second` is the
// other car (original car j). Both bodies may be modified: positions are split
// by half the depth vector, velocities are replaced, yaw gets a spin term,
// grip is cleared and the geometry is marked dirty.
VehicleCollisionResult resolve_vehicle_collision(VehicleCollisionBody& first,
                                                 VehicleCollisionBody& second) noexcept;

}  // namespace mcr::simulation
