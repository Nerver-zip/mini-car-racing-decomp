// Deterministic checks for the native port of FUN_0040d850 / FUN_0040d9b0.
// Expected values are derived by hand from the x86 decode in
// analysis/evidence/MCR-13-CAR-COLLISION-RAM-BOOSTER.md, not copied from the
// implementation output. Tolerances cover float32 store rounding only.

#include "mcr/app/fun_loadout.hpp"
#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/vehicle_collision.hpp"

#include <array>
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
// degenerate edge crossings. Hand-derived values (yaw 0, mass 2):
//   normal n = (0.99846, 0.05547), c = -0.99846, so x = c and
//   e = 0.95 + 0.5 * c = 0.45077 (the earlier two-value step gave 0.45; see the
//   captured contact test below);
//   each victim's impulse before the clamp is about 2.70, so it clamps to 1.5
//   and damage = trunc(10 * 1.5 + 0.5) = 15 each way;
//   with the first car flagged as Ram-Booster the second car takes 45;
//   velocities after the contact: first (5 - 4.96926 e, -0.55386 e) =
//   (2.7600, -0.2497), second (7.2400, 0.2497).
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
    check(near(a.vel_x, 2.7600, 0.0005) && near(a.vel_y, -0.2497, 0.0005),
          "first car rebounds with restitution 0.95 + 0.5c = 0.45077 (hand value 5 - 4.96926e, -0.55386e)");
    check(near(b.vel_x, 7.2400, 0.0005) && near(b.vel_y, 0.2497, 0.0005),
          "second car is pushed forward (hand value 5 + 4.96926e, 0.55386e)");
    check(a.yaw == 0.0 && b.yaw == 0.0, "no spin for a purely normal approach");
    check(!a.grip && !b.grip && a.geometry_dirty && b.geometry_dirty,
          "victims lose grip and need a refresh");
    check(out.effect.has_value() && out.effect->event_id == 0x170 &&
              out.effect->intensity == 369 && out.effect->x == static_cast<float>(a.pos_x) &&
              out.effect->y == static_cast<float>(a.pos_y),
          "spark uses event 0x170 at the first car, intensity trunc(1.45 * 255)");
}

// Captured original contact (MCR-13 run fun-duel-contact-b, tick 468, no prepared
// state; analysis/evidence/MCR-13-CAR-COLLISION-RAM-BOOSTER.md). Inputs are the
// pre-call bytes of the two cars; the expectations are the original post-call bytes
// and the health drops (first car 60 -> 56, second car 50 -> 48). The original
// restitution fits 0.95 + 0.5c with c = -0.729268, i.e. e = 0.585366.
void test_captured_original_contact() {
    const std::array<float, 4> extents{-0.04513867571949959F, 0.04537500441074371F,
                                       -0.08921387046575546F, 0.08921387046575546F};
    VehicleCollisionBody a;
    a.pos_x = 5.584540348734546;
    a.pos_y = -3.2034472452095004;
    a.pos_z = -0.00020833334161175622;
    a.vel_x = 0.40556607153485974;
    a.vel_y = -0.32072848243061386;
    a.yaw = 2.472476331087196;
    a.cos_yaw = -0.7843701111147462;
    a.sin_yaw = 0.6202930990989991;
    a.extents = extents;
    a.nominal_mass = 2.2477452754974365F;
    a.participant = 1;
    a.grip = true;
    a.geometry_dirty = true;

    VehicleCollisionBody b;
    b.pos_x = 5.696297225103147;
    b.pos_y = -3.116316586711312;
    b.pos_z = -0.00020833334161175622;
    b.vel_x = -1.4708374081441478;
    b.vel_y = -0.1488619798432248;
    b.yaw = 3.3225677811068484;
    b.cos_yaw = -0.9836686483968774;
    b.sin_yaw = -0.17998886121385516;
    b.extents = extents;
    b.nominal_mass = 2.2477452754974365F;
    b.participant = 0;
    b.grip = false;
    b.geometry_dirty = true;

    const auto out = resolve_vehicle_collision(a, b);
    check(out.contact && out.damage_count == 2U, "captured contact charges both cars");
    check(out.damage[0].victim == 0U && out.damage[0].amount == 4 && out.damage[0].cause == 0,
          "captured first car takes 4 from participant 0 (health 60 -> 56)");
    check(out.damage[1].victim == 1U && out.damage[1].amount == 2 && out.damage[1].cause == 1,
          "captured second car takes 2 from participant 1 (health 50 -> 48)");
    check(a.vel_x != static_cast<double>(static_cast<float>(a.vel_x)) ||
          a.vel_y != static_cast<double>(static_cast<float>(a.vel_y)),
          "0x40e29b retains the sum of two float components in a double");
    check(near(a.vel_x, -0.6178003326058388, 1e-5) && near(a.vel_y, -0.779669776558876, 1e-5),
          "captured first-car velocity matches the original (restitution 0.585366)");
    check(near(b.vel_x, -0.4474710375070572, 1e-5) && near(b.vel_y, 0.3100792020559311, 1e-5),
          "captured second-car velocity matches the original");
    check(near(a.pos_x, 5.582190957154918, 1e-5) && near(a.pos_y, -3.2052789358739036, 1e-5),
          "captured first-car position split matches the original");
    check(near(b.pos_x, 5.698646616682775, 1e-5) && near(b.pos_y, -3.1144848960469087, 1e-5),
          "captured second-car position split matches the original");
    check(near(a.yaw, 2.456752096804226, 1e-6) && near(b.yaw, 3.3605215900105425, 1e-6),
          "captured spin terms match the original yaw");
}

// Captured original car-to-car contact with a purchased Ram-Booster (MCR-13 runs
// mcr13-ram-buy-m4-a and mcr13-ram-control-m4-a, tick 598; analysis/evidence/
// MCR-13-CAR-COLLISION-RAM-BOOSTER.md). Participant 1 (parked Micro, car i = this) is
// the first car; participant 0 (model 4 with Ram-Booster, +0xb08 = 1 before the call)
// is the second. The original charges participant 1 31 (tripled impulse 3.0730 from
// the other car's flag) and participant 0 1 (its own flag is not read by its own
// impulse). The control, identical bodies with the flag clear, charges 7 and 1.
void test_captured_original_ram_booster_contact() {
    const std::array<float, 4> extents_p1{-0.04513867571949959F, 0.04537500441074371F,
                                          -0.08921387046575546F, 0.08921387046575546F};
    const std::array<float, 4> extents_p0{-0.05648242309689522F, 0.057664062827825546F,
                                          -0.13624316453933716F, 0.13624316453933716F};
    const auto run = [&](bool source_flag, std::int32_t expect_p1, std::int32_t expect_p0,
                         const std::string& label) {
        const auto expect = [&](bool ok, const char* what) {
            check(ok, (label + ": " + what).c_str());
        };
        VehicleCollisionBody a;  // participant 1, first car
        a.pos_x = 0x1.3691c2042fee5p+2;
        a.pos_y = -0x1.3838263000000p+1;
        a.pos_z = -0x1.b4e81c71c71c7p-13;
        a.vel_x = 0x0.0p+0;
        a.vel_y = 0x0.0p+0;
        a.yaw = 0x1.921fb54524550p+0;
        a.cos_yaw = -0x1.c306f72d00000p-33;
        a.sin_yaw = 0x1.0000000000000p+0;
        a.extents = extents_p1;
        a.nominal_mass = 0x1.1fb61e0000000p+1F;
        a.participant = 1;
        a.grip = true;
        a.geometry_dirty = true;

        VehicleCollisionBody b;  // participant 0, second car (source of the flag)
        b.pos_x = 0x1.3691cd9e5e506p+2;
        b.pos_y = -0x1.53173196c4bb1p+1;
        b.pos_z = -0x1.b4e81c71c71c7p-13;
        b.vel_x = 0x1.a9da58dd2b517p-19;
        b.vel_y = 0x1.eb2f7b6ec5421p+0;
        b.yaw = 0x1.921fb54524550p+0;
        b.cos_yaw = -0x1.c306f72d00000p-33;
        b.sin_yaw = 0x1.0000000000000p+0;
        b.extents = extents_p0;
        b.nominal_mass = 0x1.5f37d80000000p+1F;
        b.participant = 0;
        b.grip = true;
        b.geometry_dirty = true;
        b.ram_booster = source_flag;

        const auto out = resolve_vehicle_collision(a, b);
        expect(out.contact && out.damage_count == 2U, "contact charges both cars");
        expect(out.damage[0].victim == 0U && out.damage[0].amount == expect_p1 &&
                  out.damage[0].cause == 0,
              "participant 1 takes the expected damage from participant 0");
        expect(out.damage[1].victim == 1U && out.damage[1].amount == expect_p0 &&
                  out.damage[1].cause == 1,
              "participant 0 takes the expected damage from participant 1");
        if (source_flag) {
            // Damage 31 is trunc(10 * 3.0730 + 0.5): the impulse without the -0.3 offset, x3.
            expect(near(out.max_impulse, 3.0730, 1e-3), "tripled impulse 3.0730");
        } else {
            expect(near(out.max_impulse, 0.7243, 1e-3), "plain impulse 0.7243");
        }
        expect(near(a.vel_x, -0x1.6077990000000p-17, 1e-6) &&
                  near(a.vel_y, 0x1.641c068000000p+0, 1e-6),
              "participant 1 velocity matches the original");
        expect(near(b.vel_x, 0x1.caee2f0000000p-17, 1e-6) &&
                  near(b.vel_y, 0x1.0e26eb0000000p-1, 1e-6),
              "participant 0 velocity matches the original");
        expect(near(a.yaw, 0x1.921fb9b4e3afbp+0, 1e-6) && near(b.yaw, 0x1.921fb9b4e3e50p+0, 1e-6),
              "spin yaw matches the original");
    };
    run(true, 31, 1, "Ram-Booster run (tick 598)");
    run(false, 7, 1, "no-purchase control (tick 598)");
}

void test_captured_original_cluster_overlap() {
    // MCR-13 round 4 (mcr13-cluster-m6-frag-a, tick 499): P0 is prepared 0.20 north of the parked
    // P1 and the original resolves the overlap in one call. Both cars move 0.0152182 apart, the
    // velocities stay zero, no damage is applied and both grips are cleared. The routine is
    // called once per unordered pair (FUN_004201b0 at 0x4202bd), so one call is the whole step.
    VehicleCollisionBody a;  // participant 1, first car (`this`)
    a.pos_x = 0x1.3691c2042fee5p+2;
    a.pos_y = -0x1.3838263000000p+1;
    a.pos_z = -0x1.b4e81c71c71c7p-13;
    a.vel_x = 0.0;
    a.vel_y = 0.0;
    a.yaw = 0x1.921fb54524550p+0;
    a.cos_yaw = -0x1.c306f72d00000p-33;
    a.sin_yaw = 0x1.0000000000000p+0;
    a.extents = {-0x1.71c6aa0000000p-5F, 0x1.73b6480000000p-5F,
                 -0x1.6d6b860000000p-4F, 0x1.6d6b860000000p-4F};
    a.nominal_mass = 0x1.1fb61e0000000p+1F;
    a.participant = 1;
    a.grip = true;
    a.geometry_dirty = true;

    VehicleCollisionBody b;  // participant 0, second car (prepared pose)
    b.pos_x = 0x1.3691c087442c8p+2;
    b.pos_y = -0x1.1e9e90795f677p+1;
    b.pos_z = -0x1.b4e81c71c71c7p-13;
    b.vel_x = 0.0;
    b.vel_y = 0.0;
    b.yaw = 0x1.92196cc64f407p+0;
    b.cos_yaw = 0x1.921f7cd9ef404p-14;
    b.sin_yaw = 0x1.ffffffd885918p-1;
    b.extents = {-0x1.0b2b020000000p-4F, 0x1.0c22d20000000p-4F,
                 -0x1.1d8f5e0000000p-3F, 0x1.1d8f5e0000000p-3F};
    b.nominal_mass = 0x1.a26a7c0000000p+1F;
    b.participant = 0;
    b.grip = true;
    b.geometry_dirty = true;

    const auto out = resolve_vehicle_collision(a, b);
    check(out.contact && out.crossings == 2U, "overlap is a contact with two edge crossings");
    check(near(out.best_depth, 0.030436467, 1e-8), "depth is 0.030436 (one call, both cars)");
    check(out.damage_count == 2U && out.damage[0].amount == 0 && out.damage[1].amount == 0,
          "zero collision damage on both cars (health unchanged)");
    check(near(a.pos_y, -0x1.3a2ad1fc00000p+1, 1e-8) && near(b.pos_y, -0x1.1cabe4ad5f677p+1, 1e-8),
          "post-call y matches the original (P1 -0.0152182 down, P0 +0.0152182 up)");
    check(near(a.pos_x, 0x1.3691c2212c093p+2, 1e-8) && near(b.pos_x, 0x1.3691c06a4811ap+2, 1e-8),
          "post-call x matches the original");
    check(near(a.vel_x, 0.0, 1e-12) && near(a.vel_y, 0.0, 1e-12) &&
              near(b.vel_x, 0.0, 1e-12) && near(b.vel_y, 0.0, 1e-12),
          "velocities stay zero (no approach)");
    check(!a.grip && !b.grip, "both grips are cleared by the contact");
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

void test_restitution_term() {
    // Round 13 decode of 0x40e1e2..0x40e22f: 0 for c > 0, c for -1 <= c <= 0, -1 for c < -1
    // (fcomp with -1.0 at 0x45c390) and for an unordered c.
    check(original_restitution_term(0.5F) == 0.0F, "separating c > 0 gives x = 0");
    check(original_restitution_term(0.0F) == 0.0F, "c = 0 gives x = 0");
    check(original_restitution_term(-0.5F) == -0.5F, "approaching -1 <= c < 0 gives x = c");
    check(original_restitution_term(-1.0F) == -1.0F, "c = -1 gives x = -1 (boundary)");
    check(original_restitution_term(-1.0000002F) == -1.0F,
          "c just below -1 (float rounding) clamps to x = -1");
    check(original_restitution_term(std::nanf("")) == -1.0F, "unordered c gives x = -1");
}

void test_separating_contact() {
    // c > 0: the first car moves away from the second (rel . N_v > 0). The impulse term
    // -w c |rel| is then negative, so both victims take zero damage with or without the
    // source flag, and no spark is raised. The velocity update has no separation test:
    // the normal component is still reflected with e = 0.95, so the pair approaches again.
    for (const bool flagged : {false, true}) {
        auto a = unit_box(0.0, 0.0, -10.0, 0.0, 1);
        auto b = unit_box(0.9, 0.05, 0.0, 0.0, 2);
        a.ram_booster = flagged;
        const auto out = resolve_vehicle_collision(a, b);
        check(out.contact && out.damage_count == 2U, "separating boxes still reach the damage stage");
        check(out.damage[0].amount == 0 && out.damage[1].amount == 0,
              flagged ? "flagged separating contact deals zero damage"
                      : "separating contact deals zero damage");
        check(out.max_impulse == 0.0F && !out.effect.has_value(),
              "no spark for a separating contact");
        if (flagged) continue;

        // Normal relative velocity about the pre-call average (-5, 0): the victim's
        // approach c |rel| is 5 n_x for the first car and 5 n_x for the second.
        const double nx = out.normal[0];
        const double ny = out.normal[1];
        const double before_a = 5.0 * nx;  // rel_a = (-5, 0), N_v_a = -n
        const double after_a = (a.vel_x + 5.0) * (-nx) + a.vel_y * (-ny);
        check(near(after_a, -0.95 * before_a, 1e-4),
              "first car's normal speed is reflected with e = 0.95 (c > 0)");
        check(after_a < 0.0, "the reflected first car moves back toward the second");
        const double before_b = 5.0 * nx;  // rel_b = (5, 0), N_v_b = +n
        const double after_b = (b.vel_x + 5.0) * nx + b.vel_y * ny;
        check(near(after_b, -0.95 * before_b, 1e-4),
              "second car's normal speed is reflected with e = 0.95 (c > 0)");
    }
}

void test_unequal_mass() {
    // +0xaa8 (nominal speed) is read once, from the victim (0x40e347), and divides only its
    // own impulse: J = 1.2 * K / (M_victim / 2) - 0.3, with K fixed by the geometry. The
    // source's mass does not enter, and the velocity update does not use the mass at all.
    // Closing speed 1.5 makes each victim's impulse unclamped:
    //   equal masses: first car J = 0.1504 (amount 2), second car J = 0.5986 (amount 6);
    //   second car mass 4: J = 0.1493 (amount 1); first car mass 4: J < 0 (amount 0).
    struct Run {
        VehicleCollisionResult out;
        VehicleCollisionBody a;
        VehicleCollisionBody b;
    };
    auto run = [](float mass_a, float mass_b) {
        Run r{{}, unit_box(0.0, 0.0, 1.5, 0.0, 1), unit_box(0.9, 0.05, 0.0, 0.0, 2)};
        r.a.nominal_mass = mass_a;
        r.b.nominal_mass = mass_b;
        r.out = resolve_vehicle_collision(r.a, r.b);
        return r;
    };
    const Run light = run(2.0F, 2.0F);
    const Run heavy_b = run(2.0F, 4.0F);
    const Run heavy_a = run(4.0F, 2.0F);

    check(light.out.damage_count == 2U && light.out.damage[0].amount == 2 &&
              light.out.damage[1].amount == 6,
          "equal masses: first car takes 2 and second car takes 6");
    // J + 0.3 = K / (M/2) for each victim, so doubling the second car's mass halves J + 0.3.
    check(near(light.b.last_impulse + 0.3, 2.0 * (heavy_b.b.last_impulse + 0.3), 1e-5),
          "second car's impulse follows J + 0.3 = K / (M/2) when its mass doubles");
    check(heavy_b.out.damage[1].amount == 1,
          "a heavier second car takes 1 instead of 6");
    check(heavy_b.a.last_impulse == light.a.last_impulse &&
              heavy_b.out.damage[0].amount == light.out.damage[0].amount,
          "the second car's mass does not change the first car's impulse or damage");
    check(heavy_a.out.damage[0].amount == 0 && heavy_a.a.last_impulse == 0.0F,
          "a heavier first car takes no damage (its impulse is clamped at zero)");
    check(heavy_a.out.damage[1].amount == light.out.damage[1].amount,
          "the first car's mass does not change the second car's impulse");
    // Velocities do not depend on the masses: the update uses e, c and the average only.
    check(near(light.a.vel_x, heavy_b.a.vel_x, 1e-12) && near(light.a.vel_y, heavy_b.a.vel_y, 1e-12) &&
              near(light.b.vel_x, heavy_b.b.vel_x, 1e-12) && near(light.b.vel_y, heavy_b.b.vel_y, 1e-12) &&
              near(light.a.vel_x, heavy_a.a.vel_x, 1e-12) && near(light.b.vel_x, heavy_a.b.vel_x, 1e-12),
          "the velocity update is independent of the nominal speed");
}

void test_spark_volume_byte() {
    // FUN_00443fc0 stores only the low byte of the intensity as the spark's volume.
    check(original_spark_volume_byte(369) == 113, "intensity 369 stores volume byte 113");
    check(original_spark_volume_byte(1058) == 34, "source-flag intensity 1058 stores byte 34");
    check(original_spark_volume_byte(255) == 255 && original_spark_volume_byte(256) == 0,
          "bytes wrap at 256");
    auto a = unit_box(0.0, 0.0, 10.0, 0.0, 1);
    auto b = unit_box(0.9, 0.05, 0.0, 0.0, 2);
    const auto out = resolve_vehicle_collision(a, b);
    check(out.effect.has_value() && out.effect->intensity == 369 &&
              original_spark_volume_byte(out.effect->intensity) == 113,
          "head-on spark: intensity 369, stored volume byte 113");
}

}  // namespace

int main() {
    test_geometry();
    test_dirty_latch_and_separation();
    test_height_gate();
    test_head_on_contact();
    test_captured_original_contact();
    test_captured_original_ram_booster_contact();
    test_captured_original_cluster_overlap();
    test_ram_booster_source_flag();
    test_stationary_overlap();
    test_protection_interaction();
    test_loadout_ram_booster();
    test_restitution_term();
    test_separating_contact();
    test_unequal_mass();
    test_spark_volume_byte();
    if (failures != 0) {
        std::cerr << failures << " vehicle collision check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "vehicle collision tests passed\n";
    return EXIT_SUCCESS;
}
