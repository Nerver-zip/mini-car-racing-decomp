// The opt-in car-to-car pass of the Fun drive loop (MCR-13) and the hosted-car
// sequencing it runs with: pair order and equivalence with the production routine,
// the Ram-Booster flag from a purchased loadout, protection, the collision spark
// request, three hosted shooters with attribution, scripted hosted physics, and a
// loop-order run that is deterministic. No SDL, no assets.

#include "mcr/app/fun_loadout.hpp"
#include "mcr/simulation/combat_scenario.hpp"
#include "mcr/simulation/fun_participant_combat.hpp"
#include "mcr/simulation/fun_vehicle_collision_pass.hpp"
#include "mcr/simulation/vehicle_collision.hpp"

#include "combat_test_model.hpp"

#include "mcr/simulation/race_driver.hpp"
#include "mcr/simulation/original_vehicle_replay.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <optional>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace mcr::simulation;

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

// Flat square whose x = -half_extent edge is a road barrier (neighbor -1, as in the course data).
CourseCollisionWorld barrier_course(float half_extent) {
    std::vector<mcr::formats::AsphaltDuellCoursePoint> verts{
        {-half_extent, -half_extent, 0.0F},
        {half_extent, -half_extent, 0.0F},
        {half_extent, half_extent, 0.0F},
        {-half_extent, half_extent, 0.0F},
    };
    CourseTriangleFace tri0{};
    tri0.vertices = {0, 3, 2};
    tri0.neighbors = {-1, 0, 1};
    tri0.face_id = 0;
    CourseTriangleFace tri1{};
    tri1.vertices = {0, 2, 1};
    tri1.neighbors = {0, 0, 0};
    tri1.face_id = 1;
    return CourseCollisionWorld::from_triangles(std::move(verts), {tri0, tri1}, half_extent);
}

CourseCollisionWorld ground_course(float half_extent) {
    std::vector<mcr::formats::AsphaltDuellCoursePoint> verts{
        {-half_extent, -half_extent, 0.0F},
        {half_extent, -half_extent, 0.0F},
        {half_extent, half_extent, 0.0F},
        {-half_extent, half_extent, 0.0F},
    };
    CourseTriangleFace tri0{};
    tri0.vertices = {0, 3, 2};
    tri0.neighbors = {0, 0, 1};
    tri0.face_id = 0;
    CourseTriangleFace tri1{};
    tri1.vertices = {0, 2, 1};
    tri1.neighbors = {0, 0, 0};
    tri1.face_id = 1;
    return CourseCollisionWorld::from_triangles(std::move(verts), {tri0, tri1}, half_extent);
}

OriginalVehicleParameters fixture_params() {
    std::array<std::byte, 64U> encoded{};
    const auto model = combat_test::make_combat_test_model(encoded);
    auto params = OriginalVehicleParameters::from_model_index(2U);
    const auto ellipse = combat_collision_ellipse(model);
    if (ellipse) {
        params.bounding_radius = ellipse->bounding_radius;
        params.aspect_scale = ellipse->aspect_scale;
        params.wheel_radius = ellipse->wheel_radius;
    }
    return params;
}

OriginalVehicleState car_at(double x, double y, double yaw, double health = 80.0) {
    OriginalVehicleState car{};
    car.pos_x = x;
    car.pos_y = y;
    car.pos_z = 0.0;
    car.yaw = yaw;
    car.forward_x = std::cos(yaw);
    car.forward_y = std::sin(yaw);
    car.face_id = 0;
    car.max_health = 80;
    car.current_health = static_cast<std::int32_t>(health);
    car.car_active = true;
    return car;
}

FunRefillState ammo(std::uint32_t rounds) {
    FunRefillState state{};
    state.front[0] = {1U, 1U, rounds};
    return state;
}

// Box for a car of the fixture size, used by every collision test.
FunCollisionInputs box_inputs() {
    // Model scale: the fixture cars are about 0.09 wide and 0.2 long (see vehicle_collision_test).
    return {{-0.045F, 0.045F, -0.1F, 0.1F}, 2.25F};
}

FunCollisionMember member(std::uint8_t id, OriginalVehicleState& car, FunRefillState& equipment) {
    FunCollisionMember m;
    m.id = id;
    m.car = &car;
    m.equipment = &equipment;
    m.inputs = box_inputs();
    return m;
}

// Head-on pair: car 0 at x=0 moving +x, car 1 at x=0.15 facing -x and moving -x.
// The boxes overlap by 0.05 (half-length 0.1 each).
void head_on(OriginalVehicleState& a, OriginalVehicleState& b, double speed) {
    a = car_at(0.0, 0.0, 0.0);
    b = car_at(0.15, 0.0, 3.14159265358979323846);
    a.vel_x = speed;
    b.vel_x = -speed;
}

void test_inputs_are_validated() {
    OriginalVehicleState a = car_at(0.0, 0.0, 0.0);
    OriginalVehicleState b = car_at(1.2, 0.0, 0.0);
    FunRefillState ea{}, eb{};
    auto rejects = [](std::vector<FunCollisionMember> members) {
        FunCombatAttribution combat(8U);
        try {
            (void)resolve_fun_vehicle_collisions(members, combat);
        } catch (const std::invalid_argument&) {
            return true;
        }
        return false;
    };
    check(!rejects({member(0U, a, ea), member(1U, b, eb)}), "two valid members are accepted");
    auto zero_mass = member(1U, b, eb);
    zero_mass.inputs.mass = 0.0F;
    check(rejects({member(0U, a, ea), zero_mass}), "zero mass is rejected");
    auto flat = member(1U, b, eb);
    flat.inputs.extents = {0.4F, -0.4F, -0.9F, 0.9F};
    check(rejects({member(0U, a, ea), flat}), "inverted lateral extents are rejected");
    check(rejects({member(1U, a, ea), member(1U, b, eb)}), "duplicate ids are rejected");
    FunCollisionMember no_car = member(1U, b, eb);
    no_car.car = nullptr;
    check(rejects({member(0U, a, ea), no_car}), "a null car is rejected");
    check(!rejects({}), "an empty member list is a no-op");
}

void test_pass_matches_production_routine() {
    // The pass must reproduce resolve_vehicle_collision on the same bodies, then the
    // same damage calls, bit for bit.
    OriginalVehicleState a{}, b{};
    head_on(a, b, 2.0);
    FunRefillState ea{}, eb{};
    OriginalVehicleState a_ref = a, b_ref = b;

    VehicleCollisionBody ba{};
    ba.pos_x = a_ref.pos_x; ba.pos_y = a_ref.pos_y; ba.pos_z = a_ref.pos_z;
    ba.vel_x = a_ref.vel_x; ba.vel_y = a_ref.vel_y; ba.yaw = a_ref.yaw;
    ba.cos_yaw = a_ref.forward_x; ba.sin_yaw = a_ref.forward_y;
    ba.extents = box_inputs().extents; ba.nominal_mass = box_inputs().mass; ba.participant = 0;
    VehicleCollisionBody bb = ba;
    bb.pos_x = b_ref.pos_x; bb.pos_y = b_ref.pos_y; bb.vel_x = b_ref.vel_x; bb.vel_y = b_ref.vel_y;
    bb.yaw = b_ref.yaw; bb.cos_yaw = b_ref.forward_x; bb.sin_yaw = b_ref.forward_y; bb.participant = 1;
    bb.grip = true; ba.grip = true; ba.geometry_dirty = true; bb.geometry_dirty = true;
    const auto direct = resolve_vehicle_collision(bb, ba);  // this = higher id (car 1)

    FunCombatAttribution combat(2U);
    std::vector<FunCollisionMember> members{member(0U, a, ea), member(1U, b, eb)};
    const auto report = resolve_fun_vehicle_collisions(members, combat);

    check(report.pairs_tested == 1U && report.contacts == 1U, "head-on pair is one contact");
    check(direct.contact, "production routine reports contact for the head-on pair");
    check(b.vel_x == bb.vel_x && b.vel_y == bb.vel_y && b.pos_x == bb.pos_x,
          "the pass writes the production velocity and position back to car 1");
    check(a.vel_x == ba.vel_x && a.vel_y == ba.vel_y && a.pos_x == ba.pos_x,
          "the pass writes the production velocity and position back to car 0");
    check(report.damage.size() == direct.damage_count, "one damage request per production request");
    for (std::size_t k = 0; k < report.damage.size() && k < direct.damage_count; ++k) {
        check(report.damage[k].amount == direct.damage[k].amount, "damage amount matches the routine");
    }
}

void test_ram_booster_from_purchased_loadout() {
    // A purchased Ram-Booster (garage special cell 0) reaches the routine through the
    // source car's state flag. The victim of that car takes the tripled, unoffset
    // impulse; the flagged car takes its normal damage.
    mcr::app::VehicleLoadout loadout{};
    loadout.special.cell = 0U;
    loadout.special.level = 1U;

    auto run = [&](bool flagged, std::int32_t& damage_flagged_car, std::int32_t& damage_other) {
        OriginalVehicleState a{}, b{};
        head_on(a, b, 2.0);
        if (flagged) mcr::app::fun_apply_ram_booster(a, loadout);
        FunRefillState ea{}, eb{};
        FunCombatAttribution combat(2U);
        std::vector<FunCollisionMember> members{member(0U, a, ea), member(1U, b, eb)};
        const auto report = resolve_fun_vehicle_collisions(members, combat);
        damage_flagged_car = 0;
        damage_other = 0;
        for (const auto& d : report.damage) {
            if (d.victim == 0U) damage_flagged_car = d.amount;
            else damage_other = d.amount;
        }
        return report;
    };
    std::int32_t plain_a = 0, plain_b = 0, ram_a = 0, ram_b = 0;
    (void)run(false, plain_a, plain_b);
    (void)run(true, ram_a, ram_b);
    check(ram_b > plain_b, "a purchased Ram-Booster raises the damage its car deals (victim car 1)");
    check(ram_a == plain_a, "the flagged car's own damage is unchanged");

    // An empty special cell leaves the flag off.
    mcr::app::VehicleLoadout none{};
    OriginalVehicleState c = car_at(0.0, 0.0, 0.0);
    mcr::app::fun_apply_ram_booster(c, none);
    check(!c.fun_ram_booster_source, "no special installed: the flag stays off");
}

void test_inactive_human_poll() {
    const auto world = ground_course(10.0F);
    const auto params = OriginalVehicleParameters::from_model_index(0U);
    FunCombatAttribution credit(2);
    auto car = car_at(0., 0., 0., -1);
    auto equipment = ammo(0U);
    FunVehicleLifecycle life(car, world);
    car.tick = 1;
    car.ctrl_throttle = car.ctrl_throttle_target = 1.F;
    life.post_step(car);
    check(!car.car_active && car.ctrl_throttle == 1.F, "destruction preserves smoothed throttle");
    FunVehicleUpdate update{member(0, car, equipment), params, {}, FunMotion::inactive};
    update.advance_inactive_clock = true;
    for (unsigned tick = 1; tick < 120; ++tick) {
        check(!life.pre_step(car), "inactive until the reactivation update");
        update.input.throttle = tick == 6 ? -1.F : 0.F;
        (void)step_fun_vehicles(world, std::span(&update, 1), false, credit);
        check(car.tick == tick + 1, "inactive clock stays synchronized");
        check(car.ctrl_throttle_target == (tick < 6 ? 1.F : tick < 12 ? -1.F : 0.F),
              "inactive human samples only once per six updates");
    }
    check(life.pre_step(car) && car.tick == 120, "reactivation preserves the input phase");
}

void test_protection_blocks_collision_damage() {
    // Protection absorbs a request between 16 and 999 once, and the health stays.
    OriginalVehicleState a{}, b{};
    head_on(a, b, 2.0);
    mcr::app::VehicleLoadout loadout{};
    loadout.special.cell = 0U;
    loadout.special.level = 1U;
    mcr::app::fun_apply_ram_booster(a, loadout);  // tripled impulse on car 1
    FunRefillState ea{}, eb{};
    eb.special_remaining = 1U;
    const auto health_before = b.current_health;
    FunCombatAttribution combat(2U);
    std::vector<FunCollisionMember> members{member(0U, a, ea), member(1U, b, eb)};
    const auto report = resolve_fun_vehicle_collisions(members, combat);

    bool saw_block = false;
    for (const auto& d : report.damage) {
        if (d.victim != 1U || d.amount <= 15) continue;
        saw_block = saw_block || d.blocked;
        check(d.blocked, "a protected victim blocks a request above 15");
    }
    check(saw_block, "the tripled impulse exceeds the protection window");
    check(eb.special_remaining == 0U, "the block consumes the protection charge");
    check(b.current_health == health_before, "a blocked request leaves health unchanged");
    check(!combat.source(1U).has_value(), "a blocked request is not attributed");
    check(!b.fun_shield_block_position && !report.cues.empty() &&
              report.cues[0].kind == FunVehicleCollisionCue::Kind::shield &&
              report.cues[0].position[0] == static_cast<float>(b.pos_x) &&
              report.cues[0].position[1] == static_cast<float>(b.pos_y),
          "hosted victim emits one positioned shield request before the collision spark");
    OriginalVehicleState c{}, d{};
    head_on(c, d, 2.0);
    mcr::app::fun_apply_ram_booster(d, loadout);
    FunRefillState ec{}, ed{};
    ec.special_remaining = 1U;
    FunCombatAttribution reversed_combat(2U);
    std::vector<FunCollisionMember> reversed{member(0U, c, ec), member(1U, d, ed)};
    const auto reverse_report = resolve_fun_vehicle_collisions(reversed, reversed_combat);
    check(ec.special_remaining == 0U && !c.fun_shield_block_position &&
              !reverse_report.cues.empty() &&
              reverse_report.cues[0].kind == FunVehicleCollisionCue::Kind::shield &&
              reverse_report.cues[0].position[0] == static_cast<float>(c.pos_x),
          "local victim emits a shield request without a duplicate victim-state cue");
}

void test_spark_request_only_for_positive_impulse() {
    OriginalVehicleState a{}, b{};
    head_on(a, b, 2.0);
    FunRefillState ea{}, eb{};
    FunCombatAttribution combat(2U);
    std::vector<FunCollisionMember> members{member(0U, a, ea), member(1U, b, eb)};
    const auto moving = resolve_fun_vehicle_collisions(members, combat);
    check(moving.sparks.size() == 1U, "a head-on contact with positive impulse requests one spark");
    check(moving.sparks.size() == 1U && moving.sparks[0].intensity > 0,
          "the spark intensity is positive");

    // A stationary overlap has zero impulse: no damage and no spark.
    OriginalVehicleState c = car_at(0.0, 0.0, 0.0);
    OriginalVehicleState d = car_at(0.15, 0.0, 0.0);
    FunRefillState ec{}, ed{};
    FunCombatAttribution quiet(2U);
    std::vector<FunCollisionMember> still{member(0U, c, ec), member(1U, d, ed)};
    const auto rest = resolve_fun_vehicle_collisions(still, quiet);
    check(rest.sparks.empty(), "a stationary overlap requests no spark");
    bool all_zero = true;
    for (const auto& dmg : rest.damage) all_zero = all_zero && dmg.amount == 0;
    check(all_zero, "a stationary overlap deals no damage");

    // Far apart: no contact, no pair work beyond the test.
    OriginalVehicleState e = car_at(0.0, 0.0, 0.0);
    OriginalVehicleState f = car_at(30.0, 0.0, 0.0);
    FunRefillState ee{}, ef{};
    FunCombatAttribution far(2U);
    std::vector<FunCollisionMember> apart{member(0U, e, ee), member(1U, f, ef)};
    const auto none = resolve_fun_vehicle_collisions(apart, far);
    check(none.pairs_tested == 1U && none.contacts == 0U && none.sparks.empty(),
          "separated cars make no contact");
}

void test_pair_order_matches_coordinator() {
    // Three overlapping cars: the pass must equal the manual coordinator order
    // i = 1..2, j = 0..i-1, with this = car i, regardless of the member order given.
    auto make = [](OriginalVehicleState& c0, OriginalVehicleState& c1, OriginalVehicleState& c2) {
        c0 = car_at(0.0, 0.0, 0.0); c0.vel_x = 0.5;
        c1 = car_at(0.12, 0.0, 3.14159265358979323846); c1.vel_x = -0.2;
        c2 = car_at(0.24, 0.0, 3.14159265358979323846); c2.vel_x = -0.5;
    };
    OriginalVehicleState a0{}, a1{}, a2{};
    make(a0, a1, a2);
    FunRefillState e0{}, e1{}, e2{};
    FunCombatAttribution combat(3U);
    std::vector<FunCollisionMember> reversed{member(2U, a2, e2), member(0U, a0, e0), member(1U, a1, e1)};
    (void)resolve_fun_vehicle_collisions(reversed, combat);

    OriginalVehicleState m0{}, m1{}, m2{};
    make(m0, m1, m2);
    OriginalVehicleState* cars[3] = {&m0, &m1, &m2};
    for (std::size_t i = 1; i < 3; ++i) {
        for (std::size_t j = 0; j < i; ++j) {
            VehicleCollisionBody first{}, second{};
            auto fill = [](VehicleCollisionBody& body, const OriginalVehicleState& c, std::int32_t id) {
                body.pos_x = c.pos_x; body.pos_y = c.pos_y; body.pos_z = c.pos_z;
                body.vel_x = c.vel_x; body.vel_y = c.vel_y; body.yaw = c.yaw;
                body.cos_yaw = c.forward_x; body.sin_yaw = c.forward_y;
                body.extents = box_inputs().extents; body.nominal_mass = box_inputs().mass;
                body.participant = id; body.grip = true; body.geometry_dirty = true;
            };
            fill(first, *cars[i], static_cast<std::int32_t>(i));
            fill(second, *cars[j], static_cast<std::int32_t>(j));
            (void)resolve_vehicle_collision(first, second);
            cars[i]->pos_x = first.pos_x; cars[i]->pos_y = first.pos_y;
            cars[i]->vel_x = first.vel_x; cars[i]->vel_y = first.vel_y; cars[i]->yaw = first.yaw;
            cars[j]->pos_x = second.pos_x; cars[j]->pos_y = second.pos_y;
            cars[j]->vel_x = second.vel_x; cars[j]->vel_y = second.vel_y; cars[j]->yaw = second.yaw;
        }
    }
    check(a0.pos_x == m0.pos_x && a0.vel_x == m0.vel_x && a0.vel_y == m0.vel_y,
          "three-car pass matches the coordinator order for car 0");
    check(a1.pos_x == m1.pos_x && a1.vel_x == m1.vel_x && a1.vel_y == m1.vel_y,
          "three-car pass matches the coordinator order for car 1");
    check(a2.pos_x == m2.pos_x && a2.vel_x == m2.vel_x && a2.vel_y == m2.vel_y,
          "three-car pass matches the coordinator order for car 2");
}

// Hosted scenario helpers. The owner is a fixed external target (id 0).
FunExtraFrontSpec hosted_shooter(std::uint8_t id, double x, double y, double yaw, bool fire) {
    FunExtraFrontSpec spec;
    spec.id = id;
    spec.front_weapon_ids = {0, -1, -1};
    spec.muzzle_half_extent = 0.09F;
    spec.params = fixture_params();
    spec.car = car_at(x, y, yaw);
    spec.equipment = ammo(40U);
    if (fire) spec.fire_script.assign(200U, std::array<bool, 3U>{true, false, false});
    spec.collision = box_inputs();
    return spec;
}

void test_three_hosted_shooters_damage_each_other_and_owner() {
    // Owner at (-4,5) facing -x; hosted 1 at (0,5) faces -x (fires at the owner);
    // hosted 2 at (2,5) faces +x (fires at hosted 3); hosted 3 at (4,5) faces -x (fires
    // at hosted 2). Every victim is hit by a production shot, attributed to its shooter.
    const auto course = ground_course(40.0F);
    std::vector<FunExtraFrontSpec> specs{
        hosted_shooter(1U, 0.0, 5.0, 3.14159265358979323846, true),
        hosted_shooter(2U, 2.0, 5.0, 0.0, true),
        hosted_shooter(3U, 4.0, 5.0, 3.14159265358979323846, true),
    };
    FunExtraFrontHost host(course, specs);
    check(host.size() == 3U, "three hosted shooters are hosted");

    OriginalVehicleState owner = car_at(-4.0, 5.0, 3.14159265358979323846);
    FunRefillState owner_eq = ammo(0U);
    const auto params = fixture_params();
    FunCombatAttribution combat(4U);

    std::array<std::size_t, 4U> hits_on{};
    for (std::size_t tick = 0; tick < 150U; ++tick) {
        host.pre_step(combat);
        std::vector<FunFrontProjectileWorld::Target> external{{&owner, &params, &owner_eq, 0U}};
        host.step(external);
        for (std::size_t i = 0; i < host.size(); ++i) {
            for (const auto& hit : host.hits(i)) {
                if (hit.blocked) continue;
                ++hits_on[hit.victim];
                combat.observe(std::span<const FunFrontProjectileWorld::Hit>(&hit, 1U));
            }
        }
    }
    check(hits_on[0] > 0U, "the owner is hit by the shooter facing it");
    check(hits_on[2] > 0U && hits_on[3] > 0U, "the two facing hosted cars hit each other");
    check(combat.source(0U) == std::optional<std::size_t>{1U}, "the owner is attributed to hosted 1");
    check(combat.source(2U) == std::optional<std::size_t>{3U}, "hosted 2 is attributed to hosted 3");
    check(combat.source(3U) == std::optional<std::size_t>{2U}, "hosted 3 is attributed to hosted 2");
    check(owner.current_health < owner.max_health, "the owner lost health to hosted fire");
}

void test_hosted_drive_script_moves_only_scripted_cars() {
    const auto course = ground_course(40.0F);
    FunExtraFrontSpec driven;
    driven.id = 1U;
    driven.params = fixture_params();
    driven.car = car_at(0.0, 0.0, 0.0);
    driven.equipment = ammo(0U);
    driven.drive_script.assign(60U, OriginalVehicleInput{0.0F, 1.0F, 0U});
    FunExtraFrontSpec parked;
    parked.id = 2U;
    parked.params = fixture_params();
    parked.car = car_at(10.0, 0.0, 0.0);
    parked.equipment = ammo(0U);

    FunExtraFrontHost host(course, {driven, parked});
    FunCombatAttribution combat(3U);
    const double parked_x = host.car(1U).pos_x;
    const double parked_y = host.car(1U).pos_y;

    // Reference: the same physics on a copy, driven directly.
    OriginalVehicleState reference = car_at(0.0, 0.0, 0.0);
    FunRefillState reference_eq = ammo(0U);
    const auto& params = driven.params;
    for (std::size_t tick = 0; tick < 60U; ++tick) {
        host.pre_step(combat);
        host.step_vehicles();
        (void)step_original_vehicle(reference, OriginalVehicleInput{0.0F, 1.0F, 0U}, params, course,
                                    nullptr, nullptr, true, &reference_eq.special_remaining);
    }
    check(host.car(0U).pos_x > 0.1, "a driven hosted car moves forward under its script");
    check(host.car(0U).pos_x == reference.pos_x && host.car(0U).pos_y == reference.pos_y &&
              host.car(0U).vel_x == reference.vel_x,
          "the hosted drive matches the production physics step bit for bit");
    check(host.car(1U).pos_x == parked_x && host.car(1U).pos_y == parked_y,
          "a hosted car without a script keeps its fixed pose");
}

void test_loop_order_is_deterministic_with_collisions() {
    // One owner (fixed, collision member) and three hosted cars, two of them driven
    // head-on with scripts, one shooting. The order follows the drive loop:
    // pre_step -> step_vehicle_motion -> collision pass -> step_vehicle_contact -> step (front).
    // Run twice: identical state and attribution, and collisions must occur.
    const auto course = ground_course(60.0F);
    auto build = [&](std::vector<FunExtraFrontSpec>& specs) {
        FunExtraFrontSpec left;
        left.id = 1U;
        left.params = fixture_params();
        left.car = car_at(-0.3, 0.0, 0.0);
        left.equipment = ammo(0U);
        left.drive_script.assign(400U, OriginalVehicleInput{0.0F, 1.0F, 0U});
        left.collision = box_inputs();
        FunExtraFrontSpec right = left;
        right.id = 2U;
        right.car = car_at(0.3, 0.0, 3.14159265358979323846);
        right.drive_script.assign(400U, OriginalVehicleInput{0.0F, 1.0F, 0U});
        FunExtraFrontSpec gun = hosted_shooter(3U, 0.0, 12.0, 0.0, true);
        gun.drive_script.clear();
        specs = {left, right, gun};
    };

    struct Outcome {
        std::array<double, 4U> pos_x{};
        std::array<std::int32_t, 4U> health{};
        std::array<std::optional<std::size_t>, 4U> source{};
        std::size_t contacts{};
        std::size_t damage_requests{};
    };
    Outcome first{};
    Outcome second{};
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<FunExtraFrontSpec> specs;
        build(specs);
        FunExtraFrontHost host(course, specs);
        OriginalVehicleState owner = car_at(0.0, 20.0, 0.0);
        FunRefillState owner_eq = ammo(0U);
        const auto params = fixture_params();
        FunCombatAttribution combat(4U);
        std::size_t contacts = 0U;
        std::size_t requests = 0U;
        for (std::size_t tick = 0; tick < 300U; ++tick) {
            host.pre_step(combat);
            FunVehicleCollisionReport report;
            if (pass == 0) {
                host.step_vehicle_motion();
                std::vector<FunCollisionMember> members;
                members.push_back({0U, &owner, &owner_eq, box_inputs()});
                host.append_collision_members(members);
                report = resolve_fun_vehicle_collisions(members, combat);
                host.step_vehicle_contact();
            } else {
                std::vector<FunVehicleUpdate> drivers{
                    {{0U, &owner, &owner_eq, box_inputs()}, params, {}, FunMotion::fixed}};
                host.append_vehicle_updates(drivers);
                report = step_fun_vehicles(course, drivers, true, combat);
            }
            contacts += report.contacts;
            requests += report.damage.size();
            std::vector<FunFrontProjectileWorld::Target> external{{&owner, &params, &owner_eq, 0U}};
            host.step(external);
        }
        Outcome& out = pass == 0 ? first : second;
        out.contacts = contacts;
        out.damage_requests = requests;
        out.pos_x = {owner.pos_x, host.car(0U).pos_x, host.car(1U).pos_x, host.car(2U).pos_x};
        out.health = {owner.current_health, host.car(0U).current_health, host.car(1U).current_health,
                      host.car(2U).current_health};
        for (std::size_t id = 0; id < 4U; ++id) out.source[id] = combat.source(id);
    }
    check(first.contacts > 0U, "the two driven hosted cars collide head-on");
    check(first.contacts == second.contacts && first.damage_requests == second.damage_requests,
          "two runs give the same contact and damage counts");
    bool same = first.pos_x == second.pos_x && first.health == second.health;
    for (std::size_t id = 0; id < 4U; ++id) same = same && first.source[id] == second.source[id];
    check(same, "two runs give identical positions, health and attribution");
}

void test_eight_driver_phases_and_locked_input() {
    const auto course = ground_course(40.0F);
    FunCombatAttribution combat(8);
    const auto params = fixture_params();
    OriginalVehicleState local = car_at(0., 0., 0.);
    FunRefillState inventory{};
    std::vector<FunExtraFrontSpec> specs;
    for (std::uint8_t i = 1; i < 8; ++i) {
        FunExtraFrontSpec spec;
        spec.id = i;
        spec.params = params;
        spec.car = car_at(i * 2., 0., 0.);
        spec.collision = box_inputs();
        spec.drive_script.assign(13, original_input_from_drive_keys(false, i == 1, false, true));
        specs.push_back(spec);
    }
    FunExtraFrontHost host(course, specs);
    const auto observe = [](void* context, FunVehiclePhase phase, std::uint8_t id,
                            const OriginalVehicleState&) {
        auto& seen = *static_cast<unsigned*>(context);
        check(seen == static_cast<unsigned>(phase) * 8 + id, "all motions precede pairs and contact");
        ++seen;
    };
    for (unsigned t = 0; t <= 12; ++t) {
        host.set_inputs_enabled(t < 1);
        std::vector<FunVehicleUpdate> drivers{
            {{0, &local, &inventory, box_inputs()}, params, original_input_from_drive_keys(true, false, true, false)}};
        host.append_vehicle_updates(drivers);
        unsigned seen = 0;
        const auto report = step_fun_vehicles(course, drivers, true, combat, observe, &seen);
        check(seen == 24 && report.pairs_tested == 28, "eight drivers visit all phases and pairs once");
        check(local.ctrl_throttle_target == 1 && local.ctrl_steer_target == -1,
              "local throttle and steer are independent of the host");
        check(host.car(0).ctrl_throttle_target == (t < 6 ? -1 : 0) &&
              host.car(0).ctrl_steer_target == (t < 6 ? 1 : 0),
              "host brake and steering release on the first poll after input lock");
        if (t == 12) {
            drivers.push_back(drivers.back());
            try {
                (void)step_fun_vehicles(course, drivers, true, combat);
                check(false, "ninth driver rejected before motion");
            } catch (const std::invalid_argument&) {
                check(local.tick == 13, "invalid roster cannot partially advance a car");
            }
        }
    }
}

void test_barrier_contact_follows_the_pair_pass() {
    // The loop's order is motion, car-to-car pass, then contact (the Original's order).
    // Hosted car 1 is driven left into the barrier at x = -40 and turned right by its
    // contact. Parked car 2 sits 0.205 to its right (the boxes are apart at spawn; they
    // overlap below 0.2). The pair pass runs before the contact, so it sees car 1 still
    // moving away and finds no contact. Running the contact first would make the same
    // pair an approach, so the test also checks that the order is observable.
    const auto course = barrier_course(40.0F);
    const auto specs = [] {
        FunExtraFrontSpec driven;
        driven.id = 1U;
        driven.params = fixture_params();
        driven.car = car_at(-39.9, 0.0, 3.14159265358979323846);
        driven.car.vel_x = -1.0;
        driven.equipment = ammo(0U);
        driven.drive_script.assign(1U, OriginalVehicleInput{0.0F, 0.0F, 0U});
        driven.collision = box_inputs();
        FunExtraFrontSpec parked;
        parked.id = 2U;
        parked.params = fixture_params();
        parked.car = car_at(-39.695, 0.0, 0.0);
        parked.equipment = ammo(0U);
        parked.collision = box_inputs();
        return std::vector<FunExtraFrontSpec>{driven, parked};
    };
    check(specs()[1].car.pos_x - specs()[0].car.pos_x >= 0.2,
          "the two cars start with their boxes apart (no overlap at spawn)");

    // Loop order: motion, pair pass, contact.
    FunExtraFrontHost loop_host(course, specs());
    FunCombatAttribution loop_combat(3U);
    loop_host.pre_step(loop_combat);
    loop_host.step_vehicle_motion();
    std::vector<FunCollisionMember> loop_members;
    loop_host.append_collision_members(loop_members);
    const auto loop_pairs = resolve_fun_vehicle_collisions(loop_members, loop_combat);
    loop_host.step_vehicle_contact();

    // Contact first: the same physics with the pair pass after the barrier.
    FunExtraFrontHost late_host(course, specs());
    FunCombatAttribution late_combat(3U);
    late_host.pre_step(late_combat);
    late_host.step_vehicles();
    std::vector<FunCollisionMember> late_members;
    late_host.append_collision_members(late_members);
    const auto late_pairs = resolve_fun_vehicle_collisions(late_members, late_combat);

    // Reference for the car alone: the production step (motion then contact) with no pair.
    OriginalVehicleState reference = car_at(-39.9, 0.0, 3.14159265358979323846);
    reference.vel_x = -1.0;
    FunRefillState reference_eq = ammo(0U);
    check(step_original_vehicle(reference, OriginalVehicleInput{0.0F, 0.0F, 0U}, fixture_params(), course,
                                nullptr, nullptr, true, &reference_eq.special_remaining),
          "the reference step is accepted");

    check(loop_pairs.contacts == 0U,
          "the loop order: the pair pass sees the car still moving away, so no contact");
    check(late_pairs.contacts >= 1U,
          "contact first would give a car-to-car contact (the order changes the outcome)");
    check(loop_host.car(0U).vel_x > 0.0,
          "the barrier turns the driven car to the right after the pair pass");
    check(loop_host.car(0U).pos_x == reference.pos_x && loop_host.car(0U).vel_x == reference.vel_x &&
              loop_host.car(0U).pos_y == reference.pos_y,
          "with no pair in the tick, the split steps match the production step bit for bit");
    check(loop_host.car(0U).current_health == 80 && loop_host.car(1U).current_health == 80,
          "no collision damage in the boundary tick");
}

} // namespace


// One solo car has no pair: the pass writes nothing, so enabling it by default leaves a
// single-player Fun session unchanged.
void test_single_member_is_a_no_op() {
    OriginalVehicleState a = car_at(0.0, 0.0, 0.0);
    a.vel_x = 2.0;
    const OriginalVehicleState before = a;
    FunRefillState equipment{};
    FunCombatAttribution combat(1U);
    std::vector<FunCollisionMember> solo{member(0U, a, equipment)};
    const auto report = resolve_fun_vehicle_collisions(solo, combat);
    check(report.pairs_tested == 0U && report.contacts == 0U && report.damage.empty() &&
              report.sparks.empty(),
          "a solo car has no pair: no test, contact, damage or spark");
    check(a.pos_x == before.pos_x && a.pos_y == before.pos_y && a.vel_x == before.vel_x &&
              a.vel_y == before.vel_y && a.yaw == before.yaw &&
              a.current_health == before.current_health && a.grip_state == before.grip_state,
          "a solo car's state is untouched by the pass");
}

CombatParticipantSpec pair_spec(std::uint8_t id, double x, double yaw, double vx, bool ram_booster) {
    std::array<std::byte, 64U> encoded{};
    const auto model = combat_test::make_combat_test_model(encoded);
    auto spec = production_participant(id, 2U, model);
    spec.initial.pos_x = x;
    spec.initial.pos_y = 0.0;
    spec.initial.pos_z = 0.0;
    spec.initial.yaw = yaw;
    spec.initial.forward_x = std::cos(yaw);
    spec.initial.forward_y = std::sin(yaw);
    spec.initial.vel_x = vx;
    spec.initial.face_id = 0;
    spec.muzzle_half_extent = 0.09F;
    spec.ram_booster = ram_booster;
    spec.collision_extents = {-0.2F, 0.2F, -0.2F, 0.2F};
    spec.collision_mass = 2.0F;
    return spec;
}

// The pair path of CombatScenario and the pass must agree exactly on the same post-physics
// state: damage requests in order, attribution, positions, velocities and health. The
// Ram-Booster flag of the source car (the other car's +0xb08) must raise the victim's damage
// through both paths.
void test_two_participants_match_combat_scenario_pair() {
    const auto course = ground_course(40.0F);
    constexpr double kPiLocal = 3.14159265358979323846;
    const double speed = 1.2;
    std::int32_t victim_damage_plain = -1;
    std::int32_t victim_damage_boosted = -1;
    for (const bool boosted : {false, true}) {
        CombatScenarioConfig base;
        base.participants = {pair_spec(0U, 0.0, 0.0, speed, boosted),
                             pair_spec(1U, 0.15, kPiLocal, -speed, false)};
        base.vehicle_collisions = false;
        CombatScenario before(course, base);
        (void)before.step();  // post-physics state, no collision pass
        OriginalVehicleState a = before.car(0U);
        OriginalVehicleState b = before.car(1U);
        FunRefillState ea = before.equipment(0U);
        FunRefillState eb = before.equipment(1U);

        const FunCollisionInputs inputs{{-0.2F, 0.2F, -0.2F, 0.2F}, 2.0F};
        FunCombatAttribution combat(2U);
        std::vector<FunCollisionMember> members{{0U, &a, &ea, inputs}, {1U, &b, &eb, inputs}};
        const auto report = resolve_fun_vehicle_collisions(members, combat);

        CombatScenarioConfig with = base;
        with.vehicle_collisions = true;
        CombatScenario after(course, with);
        const auto& record = after.step();
        std::vector<std::array<std::int32_t, 4U>> scenario_damage;
        for (const auto& e : record.events) {
            if (e.kind != CombatEventKind::vehicle_collision) continue;
            scenario_damage.push_back({static_cast<std::int32_t>(e.participant),
                                       static_cast<std::int32_t>(e.source.value_or(255U)),
                                       static_cast<std::int32_t>(e.count),
                                       static_cast<std::int32_t>(e.blocked)});
        }
        std::vector<std::array<std::int32_t, 4U>> pass_damage;
        for (const auto& d : report.damage)
            pass_damage.push_back({d.victim, d.source, d.amount, d.blocked ? 1 : 0});

        check(report.contacts == 1U && !pass_damage.empty(), "the head-on pair is one contact with damage");
        check(scenario_damage == pass_damage,
              "the pass damage requests (victim, source, amount, blocked) equal the scenario's");
        check(after.car(0U).pos_x == a.pos_x && after.car(0U).pos_y == a.pos_y &&
                  after.car(0U).vel_x == a.vel_x && after.car(0U).vel_y == a.vel_y,
              "car 0 position and velocity equal the scenario's after the pair");
        check(after.car(1U).pos_x == b.pos_x && after.car(1U).pos_y == b.pos_y &&
                  after.car(1U).vel_x == b.vel_x && after.car(1U).vel_y == b.vel_y,
              "car 1 position and velocity equal the scenario's after the pair");
        check(after.car(0U).current_health == a.current_health &&
                  after.car(1U).current_health == b.current_health,
              "health after the pair equals the scenario's (damage applied through the same path)");
        bool unblocked_to_car1 = false;
        for (const auto& d : report.damage)
            unblocked_to_car1 = unblocked_to_car1 || (d.victim == 1U && !d.blocked);
        check(combat.source(1U).has_value() == unblocked_to_car1 &&
                  (!unblocked_to_car1 || *combat.source(1U) == 0U),
              "car 1 is attributed to car 0 only for an unblocked request");

        std::int32_t to_car1 = 0;
        for (const auto& d : report.damage)
            if (d.victim == 1U) to_car1 = d.amount;
        (boosted ? victim_damage_boosted : victim_damage_plain) = to_car1;
    }
    check(victim_damage_boosted > victim_damage_plain,
          "a Ram-Booster source raises the victim's damage in both paths");
}

void test_viewer_default_policy() {
    // MCR_FUN_VEHICLE_COLLISIONS: unset is on (including the QA stationary fixture, which is
    // now live-tested by default), "1" is on, "0" and any other value are off.
    check(fun_vehicle_collisions_requested(nullptr), "unset environment enables the pass");
    check(fun_vehicle_collisions_requested("1"), "=1 enables the pass");
    check(!fun_vehicle_collisions_requested("0"), "=0 disables the pass");
    check(!fun_vehicle_collisions_requested(""), "an empty value disables the pass");
    check(!fun_vehicle_collisions_requested("yes"), "a non-1 value disables the pass");
}

void test_substitution() {
    const auto world = ground_course(40.0F);
    std::array<RaceDriverSetup, 2> grid{};
    for (unsigned i = 0; i < 2; ++i) {
        auto& spec = grid[i];
        spec.car = car_at(i ? 0.5 : -0.5, i ? 0.03 : 0.0, i ? 3.141592653589793 : 0.0);
        spec.parameters = fixture_params();
        spec.route.start_stage = 3;
        spec.collision = box_inputs();
        spec.computer_controlled = i == 1;
    }
    struct Replay final : RaceCommandSource {
        std::vector<OriginalVehicleInput> tape;
        int next = -1;
        bool perturb{};
        double forward{};
        int checkpoint{};
        OriginalVehicleInput command(RaceObservation o) override {
            check(o.driver == 1 && o.tick == next && o.refresh == (next < 0 || next % 4 == 0),
                  "one decision per tick with the original refresh cadence");
            check(o.active && o.forward_x == forward && o.checkpoint == checkpoint,
                  "the decision sees the pre-motion observation");
            auto input = tape.at(next + 1);
            if (perturb && next == 8) input.throttle = 0.0F;
            ++next;
            return input;
        }
    } replay;
    const auto events = [](const FunVehicleCollisionReport& r) {
        std::vector<std::uint32_t> out{static_cast<unsigned>(r.pairs_tested),
            static_cast<unsigned>(r.contacts), static_cast<unsigned>(r.damage.size())};
        for (const auto& d : r.damage)
            out.insert(out.end(), {d.victim, d.source, static_cast<unsigned>(d.amount), d.blocked});
        for (const auto& c : r.cues)
            out.insert(out.end(), {static_cast<unsigned>(c.kind), static_cast<unsigned>(c.intensity),
                std::bit_cast<unsigned>(c.position[0]), std::bit_cast<unsigned>(c.position[1])});
        return out;
    };
    RaceDrivers direct(world, grid);
    std::vector<std::array<std::uint64_t, 2>> states;
    std::vector<std::vector<std::uint32_t>> timeline;
    bool contact = false;
    for (int t = -1; t <= 180; ++t) {
        std::array<RaceRequest, 2> requests{};
        requests[0].input.throttle = t >= 0;
        requests[1].input.throttle = t >= 0 && t < 120;
        replay.tape.push_back(requests[1].input);
        auto report = direct.step(requests);
        contact |= !report.damage.empty();
        timeline.push_back(events(report));
        states.push_back({original_vehicle_state_digest(direct.car(0)),
                          original_vehicle_state_digest(direct.car(1))});
    }
    check(contact, "scripted race includes a moving interaction");
    for (bool perturb : {false, true}) {
        RaceDrivers race(world, grid);
        replay.perturb = perturb;
        replay.next = -1;
        for (int t = -1; t <= (perturb ? 8 : 180); ++t) {
            std::array<RaceRequest, 2> requests{};
            requests[0].input.throttle = t >= 0;
            requests[1].source = &replay;
            replay.forward = race.car(1).forward_x;
            replay.checkpoint = race.session(1).driver().checkpoint_progress;
            auto report = race.step(requests);
            check(events(report) == timeline[t+1], "ordered contact and cue payloads replay exactly");
            for (int i = 0; i < 2; ++i)
                check((original_vehicle_state_digest(race.car(i)) != states[t+1][i]) ==
                      (perturb && i == 1 && t == 8), "only the changed command diverges at tick 8");
        }
    }
}

void test_remote_barrier_audio() {
    const auto world = barrier_course(40.F);
    std::array<RaceDriverSetup, 2> grid{};
    for (unsigned i = 0; i < grid.size(); ++i) {
        auto& spec = grid[i];
        spec.car = car_at(-35., i ? 1. : -1., 3.14159265358979323846);
        spec.parameters = fixture_params();
        spec.collision = box_inputs();
        spec.route.start_stage = 3;
        spec.computer_controlled = i == 1;
    }
    RaceDrivers race(world, grid);
    std::array<RaceRequest, 2> requests{};
    requests[1].input.throttle = 1.F;
    unsigned voices = 0;
    for (int t = -1; t < 1200 && !voices; ++t) {
        (void)race.step(requests);
        for (const auto& cue : race.cues()) {
            if (cue.cue != mcr::audio::CombatCue::collision_barrier) continue;
            ++voices;
            check(race.car(1).barrier_sound_this_tick && cue.source_participant == 1 &&
                  cue.has_position && cue.position[1] > 0 &&
                  cue.volume == race.car(1).barrier_sound_level,
                  "remote wall sound retains the contact position and level");
        }
    }
    check(voices == 1, "one remote wall impact reaches the fleet audio channel");
}

void test_versus_finish_audio() {
    // Two separate lanes, start, checkpoint, finish. The lap limit is one
    // while the participant count is two.
    const auto world = ground_course(40.0F);
    std::array<RaceDriverSetup, 2> grid{};
    for (unsigned i = 0; i < grid.size(); ++i) {
        auto& spec = grid[i];
        spec.car = car_at(-0.5, i ? 1.0 : -1.0, 0.0);
        spec.parameters = fixture_params();
        spec.route.start_stage = 3;
        spec.route.probe_half_extent = 0.05F;
        spec.route.required_checkpoints = 1;
        spec.route.segments = {{0, 2, 0, -2, 0, 2, 0}, {1, 2, 1, -2, 1, 1, 0},
                               {2, 2, 2, -2, 0, 2, 0}};
        spec.collision = box_inputs();
        spec.computer_controlled = i == 1;
    }
    grid[0].inventory.front[0].multiplier = 1; // missing ID
    grid[0].rear_id = 0; // zero capacity
    grid[0].inventory.extra_capacity = 1;
    grid[1].front_ids[2] = 0;
    grid[1].inventory.front[2] = {1, 10, 0};
    grid[0].car.oil_spin_dir = -1.0F;
    grid[1].car.oil_spin_dir = 0.0625F;
    RaceDrivers race(world, grid);
    std::array<RaceRequest, 2> requests{};
    unsigned first = 0, last = 0, refills = 0;
    for (int tick = -1; tick < 500; ++tick) {
        for (auto& request : requests) request.input.throttle = tick >= 0;
        (void)race.step(requests);
        for (const auto& cue : race.cues()) {
            if (cue.cue == mcr::audio::CombatCue::ammo_pickup) {
                ++refills;
                check(cue.has_position && cue.position[1] > 0 && !race.session(1).finished(),
                      "only the equipped driver requests 419 on the initial crossing");
            }
            if (cue.cue == mcr::audio::CombatCue::segment_362) {
                ++first;
                check(cue.has_position && cue.position[1] < 0 && cue.volume == 255 &&
                      race.session(0).finished(), "key 362 follows first driver at finish only");
            }
            if (cue.cue == mcr::audio::CombatCue::finish) {
                ++last;
                check(cue.has_position && cue.position[1] > 0 && !cue.volume &&
                      race.session(1).finished(), "last driver receives positional key 363");
            }
        }
    }
    check(refills == 1, "lap refill cue excludes the finish and runout");
    check(first == 1 && last == 1, "finish cues occur once through the runout");
    VersusGridState next;
    (void)race.circuit_results(next);
    check(next.drivers[0].oil_spin_dir == -1.0F && next.drivers[1].oil_spin_dir == 0.0625F,
          "a new race retains each car's spin increment independently of grid order");
    // 0x408521 clears +0x89c at the lock, even on the CPU hold path.
    // Exercise both a sixth-tick human poll and a CPU-only tick.
    for (auto& spec : grid) {
        spec.front_ids = {2, -1, -1};
        spec.inventory = ammo(1);
        spec.inventory.extra_capacity = spec.inventory.extra_remaining = 1;
        spec.extra_id = 1;
    }
    RaceDrivers locked(world, grid);
    requests = {};
    for (int tick = -1; tick < 500; ++tick) {
        for (auto& request : requests) request.input.throttle = tick >= 0;
        (void)locked.step(requests);
    }
    for (auto& request : requests) request.input.buttons = 9;
    for (int tick = 500; tick <= 505; ++tick) (void)locked.step(requests);
    for (unsigned i = 0; i < 2; ++i) {
        const auto& car = locked.car(i);
        check(car.finish_lock && car.ctrl_buttons_target == 9 && !car.ctrl_buttons &&
              !car.previous_action_buttons && !car.booster_timer &&
              locked.inventory(i).front[0].remaining == 1 && locked.inventory(i).extra_remaining == 1 &&
              locked.projectiles().shots().empty(), "finish lock suppresses actions and preserves ammunition");
    }
}

void test_versus_stuck_damage() {
    const auto world = ground_course(4.F);
    std::array<RaceDriverSetup, 2> grid{};
    for (unsigned i = 0; i < 2; ++i) {
        grid[i].car = car_at(i ? 1.5 : -1.5, 0., 0., 60);
        grid[i].route.start_stage = 3;
        grid[i].parameters = fixture_params();
        grid[i].collision = box_inputs();
    }
    auto& cpu = grid[1];
    cpu.parameters.model_contact_anchors.emplace();
    cpu.computer_controlled = true;
    cpu.controller = original_cpu_parameters(24, CpuDifficulty::easy);
    cpu.inventory.special_remaining = 1;
    cpu.car.barrier_seconds = 6.F;
    cpu.car.barrier_longitudinal = -1.F;
    cpu.car.fun_last_damage_source = 0;
    OpponentCourseNavigation course;
    course.links.resize(1);
    RaceDrivers race(world, grid, course);
    std::array<RaceRequest, 2> requests{};
    (void)race.step(requests);
    const auto& car = race.car(1);
    check(car.current_health == 59 && car.fun_last_damage_source == -1 &&
          car.fun_recent_damage_ticks == 39 && race.inventory(1).special_remaining == 1,
          "recovery damage precedes the motion countdown and retains protection");
}

void test_render_anchors_follow_local_owners() {
    // The fourth driver in the local destruction capture remains a
    // camera subject. Put a CPU in row zero to exercise both directions.
    std::array<RaceDriverSetup, 4> grid{};
    for (std::size_t i = 0; i < grid.size(); ++i) {
        auto& driver = grid[i];
        driver.car = car_at(1.0 + 0x1.8p-25, static_cast<double>(i), 0.0);
        driver.car.car_active = i == 2;
        driver.computer_controlled = i == 0 || i == 2;
        driver.parameters = fixture_params();
        driver.parameters.model_contact_anchors.emplace();
        driver.parameters.model_contact_anchors->center_offset = 0.125F;
        driver.collision = box_inputs();
        driver.previous_render_anchor = {-2., -2., -2.};
    }
    RaceDrivers race(ground_course(5.F), grid);
    check(race.render_anchor(3)[0] == -2., "attached effects see the previous frame first");
    race.publish_render_anchors();
    check(race.render_anchor(0) == grid[0].previous_render_anchor,
          "an inactive computer retains its anchor even in row zero");
    check(race.render_anchor(2)[0] == 0.875, "the active mesh uses float inputs");
    for (auto i : {1U, 3U}) {
        check(race.render_anchor(i)[0] == std::nextafter(0.875F, 1.F) &&
              race.render_anchor(i)[1] == i, "each inactive local camera publishes its own anchor");
    }
}

void test_network_commands_and_surrender() {
    const auto world = ground_course(8.F);
    std::array<RaceDriverSetup, 3> grid{};
    std::array<RaceRequest, 3> requests{};
    for (unsigned i = 0; i < grid.size(); ++i) {
        auto &spec = grid[i];
        spec.car = car_at(double(i) * 3. - 3., 0., 0., 60);
        spec.parameters = fixture_params();
        spec.route.start_stage = 3;
        spec.route.laps = 4;
        spec.collision = box_inputs();
        spec.computer_controlled = i == 2;
        requests[i].network = i != 2;
    }
    RaceDrivers race(world, grid);
    (void)race.step(requests);
    for (int tick = 0; tick < 8; ++tick) {
        requests[0].input.steering = tick % 4 == 0 ? .25F : -.25F;
        requests[1].input.steering = tick == 4 ? -.5F : 0.F;
        (void)race.step(requests);
        check(race.car(0).ctrl_steer_target == .25F &&
                  race.car(1).ctrl_steer_target == (tick < 4 ? 0.F : -.5F),
              "independent commands at 0 and 4 only");
    }
    requests[0].retire = requests[1].retire = true;
    const auto hp = race.car(0).current_health;
    (void)race.step(requests);
    check(race.results().place(0) == 2 && race.results().place(1) == 1 && !race.results().place(2),
          "simultaneous retirement uses the last two free places");
    check(!race.car(0).car_active && race.car(0).current_health == hp - 1'000'000 &&
              race.session(0).controls_locked(),
          "surrender retires the vehicle without attribution");
    for (unsigned t = 1; t < kVersusPostFinishTicks; ++t) {
        check(!race.results().race_finished(), "inclusive network runout");
        (void)race.step(requests);
    }
    check(race.results().race_finished() && !race.car(0).car_active &&
              race.car(0).respawn_timer > 120 && race.car(0).current_health == hp - 1'000'000 &&
              race.results().result_rows(false)[0].participant == 2,
          "no respawn or repeated damage and remaining CPU first");
}

void test_versus_destruction_cause() {
    const auto world = ground_course(4.F);
    std::array<RaceDriverSetup, 2> grid{};
    for (unsigned i = 0; i < grid.size(); ++i) {
        auto& spec = grid[i];
        spec.car = car_at(i ? 1.5 : -1.5, 0., 0.);
        spec.parameters = fixture_params();
        spec.route.start_stage = 3;
        spec.collision = box_inputs();
        spec.computer_controlled = i == 1;
    }
    std::array<RaceRequest, 2> requests{};
    for (int cause : {-1, 0, 1}) {
        grid[1].car.current_health = -1;
        grid[1].car.fun_last_damage_source = cause;
        grid[1].car.vel_x = 0.5;
        grid[1].parameters.model_contact_anchors.emplace();
        grid[1].parameters.model_contact_anchors->center_offset = 0.125F;
        FunCosmeticRng shared;
        RaceDrivers race(world, grid, {}, &shared);
        (void)race.step(requests);
        race.publish_render_anchors();
        const auto previous_x = static_cast<float>(race.car(1).pos_x);
        (void)race.step(requests);
        check(shared.state_value() != 0 && shared.state_value() == race.cosmetic_state(),
              "the explosion advances the session cosmetic stream");
        auto next = grid;
        next[1].previous_render_anchor = race.render_anchor(1);
        RaceDrivers rematch(world, next, {}, &shared);
        check(rematch.cosmetic_state() == race.cosmetic_state() &&
              rematch.render_anchor(1) == race.render_anchor(1),
              "the next grid keeps the stream and last published anchor until render");
        const auto& results = race.results();
        check(!race.car(1).car_active &&
              results.award({0, 0, false}, 0).kills == (cause == 0) &&
              results.award({1, 1, true}, 0).accidents == (cause == 1),
              "Versus uses the last published damage cause including self and uncredited damage");
        check(race.attack_bonus(0).count == (cause == 0) && race.attack_bonus(1).count == 0 &&
              (cause != 0 || race.attack_bonus(0).timer == 180),
              "only another driver earns a timed attack bonus");
        const auto effects = race.impacts();
        check(effects.size() == 1 && effects[0].slot == 24 && effects[0].frame == 0 &&
              effects[0].countdown == 3 && effects[0].position.x == previous_x - 0.125F &&
              !effects[0].attached && race.car(1).pos_x > previous_x,
              "the even-tick CPU explosion uses the previous render anchor and ages once");
        check(race.debris(1).size() == 14 && race.debris(1).back().active &&
              race.debris(1).back().x == static_cast<float>(race.car(1).pos_x) &&
              race.debris(1).back().angle_x == 0 && !race.debris(0).back().active,
              "only the destroyed CPU gets debris, at its new physics position");
        check(race.render_anchor(1)[0] == effects[0].position.x,
              "physics ticks leave the render anchor untouched");
        race.publish_render_anchors();
        check(race.render_anchor(1)[0] == effects[0].position.x,
              "the next render skips the inactive CPU");
        const auto stopped_timer = race.last_lap_timer(1);
        (void)race.step(requests);
        check(race.last_lap_timer(1) == stopped_timer && race.last_lap_timer(0) < stopped_timer,
              "the inactive CPU's HUD countdown pauses");
        check(race.debris(1).back().angle_x == race.debris(1).back().omega_x,
              "fragments start moving on the tick after destruction");
        for (int tick = 2; tick < 99; ++tick) (void)race.step(requests);
        check(race.impacts().size() == 1 && race.impacts()[0].frame == 24,
              "the explosion persists through the last frame");
        (void)race.step(requests);
        check(race.impacts().empty() && !race.car(1).car_active,
              "the explosion ends before the respawn");
    }
}

void test_versus_smoke_order() {
    // V14. The 12 emissions at 544..555 leave three ribbon quads at
    // 560. Projectiles write before aging, unlike the wheel trails.
    OriginalSmokePool smoke;
    smoke.start_versus(8);
    const auto emitter = smoke.allocate_dynamic();
    check(emitter == 32U, "full grid reserves the first 32 emitters");
    if (!emitter) return;
    OriginalSmokePuff puff{};
    puff.kind = 0;
    puff.lifetime = original_smoke_initial_lifetime(0, 0);
    for (int t = 0; t <= 560; ++t) {
        if (t >= 544 && t <= 555) smoke.emit_projectile(*emitter, puff);
        smoke.step_lifetimes();
        check(smoke.cursor_gate() == static_cast<unsigned>((561 - t) % 3),
              "Versus gate phase follows the original coordinator clock");
    }
    const auto trail = smoke.wheel_trail_puffs(*emitter);
    check(trail.size() == 4 && trail[0].sequence == 11 && trail[0].lifetime == 18 &&
          trail[1].sequence == 8 && trail[1].lifetime == 15 &&
          trail[2].sequence == 5 && trail[2].lifetime == 12 &&
          trail[3].sequence == 2 && trail[3].lifetime == 9,
          "original four surviving points at 560");

    const auto world = ground_course(4.F);
    std::array<RaceDriverSetup, 2> grid{};
    for (std::size_t i = 0; i < grid.size(); ++i) {
        auto& d = grid[i];
        d.car = car_at(i ? 1.5 : -1.5, 0., 0.);
        d.car.smoke_suppress_ticks = 72;
        d.route.start_stage = 3;
        d.parameters = fixture_params();
        d.collision = box_inputs();
        d.computer_controlled = i == 1;
    }
    grid[0].car.current_health = -1;
    RaceDrivers race(world, grid);
    std::array<RaceRequest, 2> requests{};
    (void)race.step(requests);
    for (int t = 0; t <= 3; ++t) {
        (void)race.step(requests, nullptr, &smoke);
        check(smoke.reserved_emitters() == 8U && smoke.wheel_trail_puffs(32).empty(),
              "new grid clears all old emitters and reserves four per driver");
        check(!race.car(0).car_active && smoke.wheel_trail_puffs(0).empty(),
              "destruction precedes wheel emission on the same tick");
        check(smoke.cursor_gate() == static_cast<unsigned>((3 - t) % 3),
              "the shared gate still advances once while P0 is inactive");
    }
    const auto cpu = smoke.wheel_trail_puffs(4);
    check(cpu.size() == 2 && cpu[0].sequence == 3 && cpu[1].sequence == 2,
          "CPU wheels use the post-aging gate on every tick");
}

void test_driver_damage_smoke() {
    const auto world = ground_course(4.0F);
    std::array<RaceDriverSetup, 2> grid{};
    for (unsigned i = 0; i < 2; ++i) {
        auto& spec = grid[i];
        spec.car = car_at(i ? 1.5 : -1.5, 0.0, 0.0);
        spec.parameters = fixture_params();
        spec.route.start_stage = 3;
        spec.collision = box_inputs();
        spec.computer_controlled = i == 1;
    }
    for (unsigned damaged = 0; damaged < 2; ++damaged) {
        grid[damaged].car.current_health = 29;
        grid[1 - damaged].car.current_health = 30;
        RaceDrivers race(world, grid);
        std::array<RaceRequest, 2> requests{};
        (void)race.step(requests); // neutral setup
        (void)race.step(requests);
        const auto& smoke = race.car(damaged).low_health;
        check(smoke.latched() && smoke.particle_cursor() == 0,
              "damage latches before the first smoke particle");
        (void)race.step(requests);
        const auto& first = smoke.particles()[0];
        check(first.active && first.age == 1 && first.velocity_known,
              "a damaged driver emits a renderable particle on the next tick");
        for (int tick = 0; tick < 4; ++tick) (void)race.step(requests);
        check(first.age == 5 && smoke.particle_cursor() == 2 &&
              !race.car(1 - damaged).low_health.latched(),
              "one smoke update per tick, independent of driver and controller");
    }
}

void test_versus_equipment() {
    const auto world = ground_course(4.0F);
    std::array<RaceDriverSetup, 2> grid{};
    for (unsigned i = 0; i < 2; ++i) {
        auto& spec = grid[i];
        spec.car = car_at(i ? 1.5 : -1.5, 0.0, 0.0);
        spec.parameters = fixture_params();
        spec.route.start_stage = 3;
        spec.collision = box_inputs();
        spec.computer_controlled = i == 1;
        spec.front_ids = {0, 1, 7};
        spec.rear_id = 0;
        spec.extra_id = 1;
        for (auto& slot : spec.inventory.front) slot = {1, 1, 1};
        spec.inventory.rear_remaining = 2;
        spec.inventory.extra_remaining = 1;
    }
    RaceDrivers race(world, grid);
    std::uint32_t rng = 0x12345678U;
    unsigned draws = 0;
    race.initialize_objects(rng, {[](void* p, PickupDraw, std::uint32_t, std::uint32_t,
                                    std::uint32_t) noexcept { ++*static_cast<unsigned*>(p); }, &draws});
    const auto& pickups = race.pickups().objects();
    check(pickups.size() == 15 && pickups[0].definition == 5 && pickups[8].definition == 5 &&
          pickups[9].definition == 9 && draws >= 60 && draws % 4 == 0,
          "Versus allocates event-zero objects before repairs with four draws per attempt");
    const auto o = race.observe_cpu(1);
    check(o.front[0].automatic && o.front[1].flag_1 && o.front[1].flag_3 &&
          o.front[2].flag_2 && o.front[2].flag_3 && !o.front[2].automatic,
          "CPU derives slot flags from the equipped definition");
    std::array<RaceRequest, 2> requests{};
    const auto& pool = race.rear_world().object_clock().pool;
    check(pool.at(0).timer == 0x40000000, "initial pool timer before neutral update");
    (void)race.step(requests); // init
    check(pool.at(0).timer == 0x3fffffff, "neutral update ages initial objects");
    (void)race.step(requests); // tick 0, human poll
    check(pool.at(0).timer == 0x3ffffffe, "first human poll is the second pool update");
    for (auto& r : requests) r.input.buttons = 24;
    (void)race.step(requests); // tick 1
    check(pool.at(15).timer == 0x3fffffff, "new rear object ages once on deployment");
    check(race.inventory(1).rear_remaining == 1 && race.inventory(1).extra_remaining == 0 &&
          race.car(1).booster_timer == 168 && race.observe_cpu(1).tactics.vehicle_field_a38,
          "computer input bypasses human poll and publishes successful rear action");
    check(!race.cues().empty() && race.cues().front().source_participant == 1 &&
          race.cues().front().cue == mcr::audio::CombatCue::rear_drop_mine,
          "rear cue records the computer that deployed it");
    check(race.inventory(0).rear_remaining == 2 && race.inventory(0).extra_remaining == 1,
          "human special actions wait for the next poll");
    for (unsigned i = 2; i <= 6; ++i) (void)race.step(requests);
    check(race.inventory(0).rear_remaining == 1 && race.inventory(1).rear_remaining == 1 &&
          race.rear_world().mines().size() == 2 && race.rear_world().mines()[0].deployer == 1,
          "held action is consumed once with one shared ordered object pool");
    check(race.inventory(0).extra_remaining == 0 && race.car(0).booster_timer == 168,
          "human Nitro activates on the sixth tick");
    check(!race.observe_cpu(1).tactics.vehicle_field_a38,
          "refresh consumes rear acknowledgement even during scripted substitution");
    VersusPickupEvent event;
    event.collect();
    event.collect();
    check(event.count == 2 && event.combo == 2 && event.timer == 180,
          "event total and combo accumulate on repeated contacts");
    event.timer = 0;
    event.collect();
    check(event.count == 3 && event.combo == 1 && event.timer == 180, "expired combo resets");
    requests[1].input.buttons = 32;
    try {
        (void)race.step(requests);
        check(false, "unknown button accepted");
    } catch (const std::invalid_argument&) {}
}

int main() {
    test_remote_barrier_audio();
    test_versus_finish_audio();
    test_versus_stuck_damage();
    test_render_anchors_follow_local_owners();
    test_network_commands_and_surrender();
    test_versus_destruction_cause();
    test_versus_smoke_order();
    test_driver_damage_smoke();
    test_versus_equipment();
    test_substitution();
    test_inputs_are_validated();
    test_pass_matches_production_routine();
    test_ram_booster_from_purchased_loadout();
    test_inactive_human_poll();
    test_protection_blocks_collision_damage();
    test_spark_request_only_for_positive_impulse();
    test_pair_order_matches_coordinator();
    test_three_hosted_shooters_damage_each_other_and_owner();
    test_hosted_drive_script_moves_only_scripted_cars();
    test_loop_order_is_deterministic_with_collisions();
    test_eight_driver_phases_and_locked_input();
    test_barrier_contact_follows_the_pair_pass();
    test_single_member_is_a_no_op();
    test_two_participants_match_combat_scenario_pair();
    test_viewer_default_policy();
    if (failures != 0) {
        std::cerr << failures << " fun vehicle collision pass check(s) failed\n";
        return 1;
    }
    std::cout << "fun vehicle collision pass tests passed\n";
    return 0;
}
