// Deterministic checks for the native port of FUN_0040d850 / FUN_0040d9b0.
// Expected values are derived by hand from the x86 decode in
// analysis/evidence/MCR-13-CAR-COLLISION-RAM-BOOSTER.md, not copied from the
// implementation output. Tolerances cover float32 store rounding only.

#include "mcr/app/fun_loadout.hpp"
#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/vehicle_collision.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>

using namespace mcr::simulation;

namespace {

int failures = 0;

void check(bool ok, const char* label) {
    if (!ok) {
        std::cerr << "FAIL: " << label << "\n";
        ++failures;
    }
}

bool near(double value, double expected, double tolerance) {
    return std::fabs(value - expected) <= tolerance;
}

// Unit box centred on the pose for yaw 0: half-extents +-0.5 on both axes.
VehicleCollisionBody unit_box(double x, double y, double vx, double vy,
                              std::int32_t participant) {
    VehicleCollisionBody body;
    body.pos_x = x;
    body.pos_y = y;
    body.vel_x = vx;
    body.vel_y = vy;
    body.cos_yaw = 1.0;
    body.sin_yaw = 0.0;
    body.extents = {-0.5F, 0.5F, -0.5F, 0.5F};
    body.nominal_mass = 2.0F;
    body.participant = participant;
    return body;
}

void test_geometry() {
    // extents[0..3] = {+0x800, +0x804, +0x808, +0x80c} = {-0.25, 0.5, -1.0, 2.0}.
    VehicleCollisionBody body;
    body.pos_x = 0.0;
    body.pos_y = 0.0;
    body.cos_yaw = 1.0;
    body.sin_yaw = 0.0;
    body.extents = {-0.25F, 0.5F, -1.0F, 2.0F};
    refresh_vehicle_collision_geometry(body);
    // yaw 0: x = h, y = w. k0 (2.0, 0.5), k1 (-1.0, 0.5), k2 (-1.0, -0.25), k3 (2.0, -0.25).
    check(body.corners[0] == std::array<float, 2>{2.0F, 0.5F} &&
              body.corners[1] == std::array<float, 2>{-1.0F, 0.5F} &&
              body.corners[2] == std::array<float, 2>{-1.0F, -0.25F} &&
              body.corners[3] == std::array<float, 2>{2.0F, -0.25F},
          "yaw 0 corners follow the k-to-extent mapping");
    check(body.aabb[0] == -1.0F && body.aabb[1] == 2.0F && body.aabb[2] == -0.25F &&
              body.aabb[3] == 0.5F,
          "yaw 0 AABB is min/max of the corners");
    check(!body.geometry_dirty, "refresh clears the geometry latch");

    // Quarter turn: u = 0, v = 1, so x = -w and y = h.
    body.cos_yaw = 0.0;
    body.sin_yaw = 1.0;
    body.pos_x = 0.0;
    body.pos_y = 0.0;
    refresh_vehicle_collision_geometry(body);
    check(body.corners[0] == std::array<float, 2>{-0.5F, 2.0F} &&
              body.corners[1] == std::array<float, 2>{-0.5F, -1.0F} &&
              body.corners[2] == std::array<float, 2>{0.25F, -1.0F} &&
              body.corners[3] == std::array<float, 2>{0.25F, 2.0F},
          "quarter-turn corners rotate the local extents");
    check(body.aabb[0] == -0.5F && body.aabb[1] == 0.25F && body.aabb[2] == -1.0F &&
              body.aabb[3] == 2.0F,
          "quarter-turn AABB");
}

void test_dirty_latch_and_separation() {
    // A clean latch means the cached (stale) box is used, even if the pose moved.
    auto a = unit_box(0.0, 0.0, 0.0, 0.0, 1);
    auto b = unit_box(0.5, 0.0, 0.0, 0.0, 2);
    a.geometry_dirty = false;
    b.geometry_dirty = false;
    a.aabb = {100.0F, 101.0F, 100.0F, 101.0F};  // stale and far away
    b.aabb = {-1.0F, 1.0F, -1.0F, 1.0F};
    const auto stale = resolve_vehicle_collision(a, b);
    check(!stale.contact && stale.damage_count == 0U,
          "clean latch keeps the cached AABB and rejects the pair");

    // A set latch refreshes both boxes before the AABB test.
    a = unit_box(0.0, 0.0, 0.0, 0.0, 1);
    b = unit_box(10.0, 0.0, 0.0, 0.0, 2);
    const auto far = resolve_vehicle_collision(a, b);
    check(!far.contact && far.crossings == 0U, "separated boxes give no contact");
    check(!a.geometry_dirty && !b.geometry_dirty,
          "refresh runs before the separation test and clears both latches");
    check(a.pos_x == 0.0 && b.pos_x == 10.0 && a.vel_x == 0.0,
          "separated boxes are not modified");

    // Dead cars return before any geometry work.
    a = unit_box(0.0, 0.0, 0.0, 0.0, 1);
    b = unit_box(0.2, 0.0, 0.0, 0.0, 2);
    b.alive = false;
    const auto dead = resolve_vehicle_collision(a, b);
    check(!dead.contact && a.geometry_dirty && b.geometry_dirty,
          "dead car returns before refresh");
}

void test_height_gate() {
    auto a = unit_box(0.0, 0.0, 10.0, 0.0, 1);
    auto b = unit_box(0.9, 0.05, 0.0, 0.0, 2);
    b.pos_z = 0.1;  // |dz| >= 0.05 exits after the crossing scan
    const auto out = resolve_vehicle_collision(a, b);
    check(!out.contact && out.crossings > 0U && out.damage_count == 0U,
          "height difference of 0.1 rejects the contact after crossings");
    check(a.vel_x == 10.0 && b.vel_x == 0.0 && a.grip && b.grip,
          "height rejection leaves velocities and grip unchanged");
}

// Head-on approach along the axis with a small lateral offset to avoid
// degenerate edge crossings. Hand-derived values (yaw 0, mass 2, e = 0.45):
//   normal n = (0.99846, 0.05547), c = -0.99846, so x = -1 and e = 0.45;
//   each victim's impulse before the clamp is about 2.70, so it clamps to 1.5
//   and damage = trunc(10 * 1.5 + 0.5) = 15 each way;
//   with the first car flagged as Ram-Booster the second car takes 45;
//   velocities after the contact: first (2.7638, -0.2492), second (7.2362, 0.2492).
void test_head_on_contact() {
    auto a = unit_box(0.0, 0.0, 10.0, 0.0, 1);
    auto b = unit_box(0.9, 0.05, 0.0, 0.0, 2);
    const auto out = resolve_vehicle_collision(a, b);
    check(out.contact && out.crossings >= 2U, "head-on boxes produce a contact");
    check(out.damage_count == 2U, "both victims are charged");
    check(out.damage[0].victim == 0U && out.damage[0].amount == 15 &&
              out.damage[0].cause == 2,
          "first car takes 15 from the second car's id");
    check(out.damage[1].victim == 1U && out.damage[1].amount == 15 &&
              out.damage[1].cause == 1,
          "second car takes 15 from the first car's id");
    check(near(out.max_impulse, 1.5, 1e-6), "largest impulse is the clamp value");
    check(near(out.normal[0], 0.99847, 1e-4) && near(out.normal[1], 0.05547, 1e-4),
          "normal points from the first car to the second");
    check(out.displacement[0] != 0.0F && out.best_depth > 0.0F,
          "positive depth gives a displacement");
    // Positional split: the first car moves by -I/2 and the second by +I/2.
    check(near(a.pos_x + b.pos_x, 0.9, 1e-6) && near(a.pos_y + b.pos_y, 0.05, 1e-6),
          "position split is symmetric about the original centres");
    check(a.pos_x * out.normal[0] + a.pos_y * out.normal[1] < 0.0,
          "first car moves against the normal");
    check(near(a.vel_x, 2.7638, 0.001) && near(a.vel_y, -0.2492, 0.001),
          "first car rebounds with restitution 0.45 (hand value 5 - 2.2362, -0.2492)");
    check(near(b.vel_x, 7.2362, 0.001) && near(b.vel_y, 0.2492, 0.001),
          "second car is pushed forward (hand value 5 + 2.2362, 0.2492)");
    check(a.yaw == 0.0 && b.yaw == 0.0, "no spin for a purely normal approach");
    check(!a.grip && !b.grip && a.geometry_dirty && b.geometry_dirty,
          "victims lose grip and need a refresh");
    check(out.effect.has_value() && out.effect->event_id == 0x170 &&
              out.effect->intensity == 369 && out.effect->x == static_cast<float>(a.pos_x) &&
              out.effect->y == static_cast<float>(a.pos_y),
          "spark uses event 0x170 at the first car, intensity trunc(1.45 * 255)");
}

void test_ram_booster_source_flag() {
    // Only the source flag changes the impulse: it removes the -0.3 offset and
    // triples the clamped value. The attacker's flag affects damage it deals.
    auto a = unit_box(0.0, 0.0, 10.0, 0.0, 1);
    auto b = unit_box(0.9, 0.05, 0.0, 0.0, 2);
    a.ram_booster = true;
    const auto out = resolve_vehicle_collision(a, b);
    check(out.damage_count == 2U && out.damage[1].amount == 45 &&
              out.damage[0].amount == 15,
          "flagged first car deals 45 to the second and takes 15");
    check(near(out.max_impulse, 4.5, 1e-6) && out.effect.has_value() &&
              out.effect->intensity == 1058,
          "max impulse 4.5 gives intensity trunc(4.15 * 255)");
    check(near(b.last_impulse, 4.5, 1e-6) && near(a.last_impulse, 1.5, 1e-6),
          "last impulse is stored per victim (+0xb7c)");
}

void test_stationary_overlap() {
    // Zero relative speed gives c = 0 / 0 (NaN): the impulse clamps to zero, the
    // zero-amount damage calls still happen and no spark is raised.
    auto a = unit_box(0.0, 0.0, 0.0, 0.0, 1);
    auto b = unit_box(0.9, 0.05, 0.0, 0.0, 2);
    a.ram_booster = true;
    const auto out = resolve_vehicle_collision(a, b);
    check(out.contact && out.damage_count == 2U && out.damage[0].amount == 0 &&
              out.damage[1].amount == 0,
          "stationary overlap still makes both zero-amount damage calls");
    check(out.max_impulse == 0.0F && !out.effect.has_value(),
          "no spark when the maximum impulse is zero");
}

void test_protection_interaction() {
    // FUN_0040ef00 blocks only 15 < amount < 1000 while the protection byte is set.
    mcr::simulation::OriginalVehicleState car;
    car.current_health = 100;
    FunRefillState armor{};
    armor.special_remaining = 1U;
    const bool applied_small = apply_fun_projectile_damage(car, armor, 15);
    check(applied_small && car.current_health == 85 && armor.special_remaining == 1U,
          "amount 15 is applied and keeps the protection charge");
    const bool applied_large = apply_fun_projectile_damage(car, armor, 45);
    check(!applied_large && car.current_health == 85 && armor.special_remaining == 0U,
          "amount 45 is blocked and consumes the protection charge");
}

void test_loadout_ram_booster() {
    mcr::app::VehicleLoadout ram{};
    ram.special = {0U, 1U};
    mcr::app::VehicleLoadout armor{};
    armor.special = {1U, 1U};
    mcr::app::VehicleLoadout none{};
    mcr::app::VehicleLoadout unpaid{};
    unpaid.special = {0U, 0U};
    check(mcr::app::fun_ram_booster_equipped(ram), "special cell 0 with level 1 is Ram-Booster");
    check(!mcr::app::fun_ram_booster_equipped(armor), "special cell 1 is Active armor, not Ram-Booster");
    check(!mcr::app::fun_ram_booster_equipped(none), "empty loadout has no Ram-Booster");
    check(!mcr::app::fun_ram_booster_equipped(unpaid), "level 0 is not equipped");
    // The helper must not change the existing refill mapping.
    const auto ram_refill = mcr::app::fun_front_refill_state(ram);
    check(ram_refill.special_capacity == 0U, "Ram-Booster adds no protection charge");
    const auto armor_refill = mcr::app::fun_front_refill_state(armor);
    check(armor_refill.special_capacity == 1U, "Active armor still provides one charge");
}

}  // namespace

int main() {
    test_geometry();
    test_dirty_latch_and_separation();
    test_height_gate();
    test_head_on_contact();
    test_ram_booster_source_flag();
    test_stationary_overlap();
    test_protection_interaction();
    test_loadout_ram_booster();
    if (failures != 0) {
        std::cerr << failures << " vehicle collision check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "vehicle collision tests passed\n";
    return EXIT_SUCCESS;
}
