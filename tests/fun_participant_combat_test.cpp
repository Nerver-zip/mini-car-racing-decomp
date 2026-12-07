// Per-participant front combat state (MCR-13): the shared trigger edge rule, the
// equivalence of FunParticipantFrontCombat with a direct FunFrontProjectileWorld
// run, and the extra-participant host (empty by default, hosted fire and hits).
// No assets: the model ellipse comes from the in-memory fixture payload.

#include "mcr/simulation/combat_scenario.hpp"
#include "mcr/simulation/fun_participant_combat.hpp"

#include "combat_test_model.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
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

// Cruiser parameters with the collision ellipse of the fixture model (as the viewer sets it).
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

OriginalVehicleState car_at(double x, double y, double yaw) {
    OriginalVehicleState car{};
    car.pos_x = x;
    car.pos_y = y;
    car.pos_z = 0.0;
    car.yaw = yaw;
    car.forward_x = std::cos(yaw);
    car.forward_y = std::sin(yaw);
    car.face_id = 0;
    return car;
}

FunRefillState ammo(std::uint32_t rounds) {
    FunRefillState state{};
    state.front[0] = {1U, 1U, rounds};
    return state;
}

bool same_shots(std::span<const FunFrontProjectileWorld::Shot> a,
                std::span<const FunFrontProjectileWorld::Shot> b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].owner != b[i].owner || a[i].weapon_id != b[i].weapon_id ||
            a[i].motion.position.x != b[i].motion.position.x ||
            a[i].motion.position.y != b[i].motion.position.y ||
            a[i].motion.position.z != b[i].motion.position.z)
            return false;
    }
    return true;
}

void test_trigger_edges() {
    FunFrontTriggerEdges edges;
    const std::array<bool, 3U> first{true, false, false};
    check(edges.advance(first) == std::array<bool, 3U>{true, false, false}, "rising level is pressed");
    check(edges.advance(first) == std::array<bool, 3U>{false, false, false}, "held level is not pressed again");
    check(edges.advance({false, false, false}) == std::array<bool, 3U>{false, false, false},
          "release is not a press");
    check(edges.advance(first) == std::array<bool, 3U>{true, false, false}, "press after release");
    edges.reset();
    check(edges.advance(first) == std::array<bool, 3U>{true, false, false}, "reset clears the held state");
}

void test_wrapper_matches_direct_world() {
    // The CombatScenario rule (edges, then update) on a wrapper must reproduce the
    // direct world update bit for bit, including ammunition and projectile state.
    const auto course = ground_course(40.0F);
    const auto params = fixture_params();
    const std::array<std::int32_t, 3U> weapons{0, -1, -1};

    FunFrontProjectileWorld direct(course);
    direct.reset(weapons, 0U);
    FunParticipantFrontCombat wrapped(course);
    wrapped.reset(weapons, 0U);

    OriginalVehicleState car_direct = car_at(0.0, 0.0, 0.0);
    OriginalVehicleState car_wrapped = car_at(0.0, 0.0, 0.0);
    auto eq_direct = ammo(30U);
    auto eq_wrapped = ammo(30U);
    std::array<bool, 3U> previous{};
    bool same_each_tick = true;
    for (std::size_t tick = 0; tick < 120U; ++tick) {
        // Trigger held for the first 70 ticks, released, then pressed again.
        std::array<bool, 3U> held{};
        held[0] = tick < 70U || (tick >= 90U && tick < 100U);
        std::array<bool, 3U> pressed{};
        for (std::size_t i = 0; i < pressed.size(); ++i) pressed[i] = held[i] && !previous[i];
        previous = held;
        direct.update(car_direct, params, 0.09F, eq_direct, held, pressed);
        wrapped.update_scripted(car_wrapped, params, 0.09F, eq_wrapped, held);
        same_each_tick = same_each_tick && same_shots(direct.shots(), wrapped.world().shots()) &&
                         eq_direct.front[0].remaining == eq_wrapped.front[0].remaining;
    }
    check(same_each_tick, "wrapper projectile state and ammunition match the direct world each tick");
    check(!direct.shots().empty(), "fixture fires at least one projectile");
    check(eq_direct.front[0].remaining < 30U, "ammunition decreases while the trigger is held");
}

void test_host_is_empty_by_default() {
    const auto course = ground_course(40.0F);
    FunExtraFrontHost host(course, {});
    check(host.empty() && host.size() == 0U, "host without specs is empty");
    host.step();
    host.step();
    check(host.updates() == 2U, "empty host still counts updates");
}

void test_host_matches_direct_and_reports_hits() {
    const auto course = ground_course(40.0F);
    const auto params = fixture_params();

    // Hosted shooter (id 1) fires its machinegun at a hosted target (id 2) two metres
    // ahead. The target is fixed and has no script.
    FunExtraFrontSpec shooter;
    shooter.id = 1U;
    shooter.front_weapon_ids = {0, -1, -1};
    shooter.muzzle_half_extent = 0.09F;
    shooter.params = params;
    shooter.car = car_at(0.0, 5.0, 0.0);
    shooter.equipment = ammo(20U);
    shooter.fire_script.assign(60U, std::array<bool, 3U>{true, false, false});

    FunExtraFrontSpec target;
    target.id = 2U;
    target.params = params;
    target.car = car_at(2.0, 5.0, 0.0);
    target.equipment = ammo(0U);
    target.car.current_health = 80;

    FunExtraFrontHost host(course, {shooter, target});
    check(host.size() == 2U && !host.empty(), "host hosts both participants");

    // Direct reference: the same shooter in a plain world against the same target.
    FunFrontProjectileWorld direct(course);
    direct.reset(shooter.front_weapon_ids, 1U);
    OriginalVehicleState direct_shooter = car_at(0.0, 5.0, 0.0);
    OriginalVehicleState direct_target = car_at(2.0, 5.0, 0.0);
    direct_target.current_health = 80;
    auto direct_target_eq = ammo(0U);
    auto direct_eq = ammo(20U);
    std::array<bool, 3U> previous{};
    std::size_t direct_hits = 0U;
    std::size_t host_hits = 0U;
    bool shots_match = true;
    for (std::size_t tick = 0; tick < 60U; ++tick) {
        const std::array<bool, 3U> held{true, false, false};
        std::array<bool, 3U> pressed{};
        for (std::size_t i = 0; i < pressed.size(); ++i) pressed[i] = held[i] && !previous[i];
        previous = held;
        std::vector<FunFrontProjectileWorld::Target> targets{
            {&direct_target, &params, &direct_target_eq, 2U}};
        direct.update(direct_shooter, params, 0.09F, direct_eq, held, pressed, targets);
        direct_hits += direct.hits().size();

        host.step();
        host_hits += host.hits(0U).size();
        shots_match = shots_match && same_shots(direct.shots(), host.front(0U).world().shots());
    }
    check(shots_match, "hosted shooter projectiles match the direct world each tick");
    check(host_hits > 0U && host_hits == direct_hits, "hosted hits match the direct run");
    check(host.car(1U).current_health == direct_target.current_health,
          "hosted target health matches the direct run");
    check(host.car(1U).current_health < 80, "hosted shot damages the hosted target");
    check(host.equipment(0U).front[0].remaining == direct_eq.front[0].remaining,
          "hosted shooter ammunition matches the direct run");
}

void test_host_validation() {
    const auto course = ground_course(40.0F);
    const auto params = fixture_params();
    auto make = [&](std::uint8_t id, std::int32_t weapon, float muzzle) {
        FunExtraFrontSpec spec;
        spec.id = id;
        spec.front_weapon_ids = {weapon, -1, -1};
        spec.muzzle_half_extent = muzzle;
        spec.params = params;
        spec.car = car_at(0.0, 0.0, 0.0);
        return spec;
    };
    auto rejects = [&](std::vector<FunExtraFrontSpec> specs) {
        try {
            FunExtraFrontHost host(course, std::move(specs));
        } catch (const std::invalid_argument&) {
            return true;
        }
        return false;
    };
    check(rejects({make(0U, 0, 0.09F)}), "host rejects id 0 (the local car)");
    check(rejects({make(1U, 0, 0.09F), make(1U, 4, 0.09F)}), "host rejects duplicate ids");
    check(rejects({make(1U, 42, 0.09F)}), "host rejects unknown weapon ids");
    check(rejects({make(1U, 0, 0.0F)}), "host rejects a shooter without a muzzle extent");
    check(!rejects({make(1U, -1, 0.0F)}), "a non-shooting hosted car needs no muzzle extent");
}

} // namespace

int main() {
    test_trigger_edges();
    test_wrapper_matches_direct_world();
    test_host_is_empty_by_default();
    test_host_matches_direct_and_reports_hits();
    test_host_validation();
    if (failures != 0) {
        std::cerr << failures << " fun participant combat check(s) failed\n";
        return 1;
    }
    std::cout << "fun participant combat tests passed\n";
    return 0;
}
