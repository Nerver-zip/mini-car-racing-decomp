// Per-participant front combat state (MCR-13): the shared trigger edge rule, the
// equivalence of FunParticipantFrontCombat with a direct FunFrontProjectileWorld
// run, and the extra-participant host (empty by default, hosted fire and hits).
// No assets: the model ellipse comes from the in-memory fixture payload.

#include "mcr/audio/combat_cues.hpp"
#include "mcr/simulation/combat_cues.hpp"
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

// Two-way hosted participants (MCR-13). The local car is participant 0 and is passed
// to the host as an external target, exactly as the drive loop does. Fixture
// placements are fixed; the only scripted inputs are the fire and rear levels.

FunExtraFrontSpec hosted_spec(std::uint8_t id, double x, double y, FunRefillState equipment) {
    FunExtraFrontSpec spec;
    spec.id = id;
    spec.params = fixture_params();
    spec.car = car_at(x, y, 0.0);
    spec.car.max_health = 80;
    spec.car.current_health = 80;
    spec.muzzle_half_extent = 0.09F;
    spec.equipment = equipment;
    return spec;
}

OriginalVehicleState local_car(double x, double y) {
    OriginalVehicleState car = car_at(x, y, 0.0);
    car.max_health = 80;
    car.current_health = 80;
    return car;
}

FunRefillState protection(std::uint32_t rounds) {
    FunRefillState state = ammo(rounds);
    state.special_remaining = 1U;
    return state;
}

FunModeSessionConfig duel(std::size_t participants) {
    FunModeSessionConfig config;
    config.participants = participants;
    return config;
}

// Runs the hosted host against the local car for `ticks` updates and returns the
// local hits (victim 0). Attribution follows the drive loop: unblocked hits only.
std::size_t run_hosted_against_local(FunExtraFrontHost& host, OriginalVehicleState& local,
                                     const OriginalVehicleParameters& params, FunRefillState& local_eq,
                                     FunCombatAttribution& combat, std::size_t ticks,
                                     std::size_t& blocked_hits) {
    std::size_t hits = 0U;
    for (std::size_t tick = 0; tick < ticks; ++tick) {
        std::vector<FunFrontProjectileWorld::Target> external{{&local, &params, &local_eq, 0U}};
        host.step(external);
        for (const auto& hit : host.hits(0U)) {
            if (hit.victim != 0U) continue;
            ++hits;
            if (hit.blocked) ++blocked_hits;
        }
        combat.observe(host.hits(0U));
    }
    return hits;
}

void test_default_session_is_unchanged() {
    // The layout check accepts only the owner-plus-QA-plus-hosted numbering.
    const std::vector<FunExtraFrontSpec> none;
    bool layout_ok = true;
    try {
        validate_extra_front_layout(none, 0U, 1U);
        validate_extra_front_layout(none, 3U, 4U);
    } catch (const std::invalid_argument&) {
        layout_ok = false;
    }
    check(layout_ok, "default layout (no hosted, no QA) is accepted");
    auto rejects_layout = [&](std::span<const FunExtraFrontSpec> specs, std::size_t qa, std::size_t participants) {
        try {
            validate_extra_front_layout(specs, qa, participants);
        } catch (const std::invalid_argument&) {
            return true;
        }
        return false;
    };
    check(rejects_layout(none, 0U, 2U), "participant count without hosted specs is rejected");
    FunExtraFrontSpec hosted = hosted_spec(1U, 0.0, 0.0, ammo(0U));
    std::vector<FunExtraFrontSpec> one{hosted};
    check(!rejects_layout(one, 0U, 2U), "one hosted participant follows the owner");
    check(rejects_layout(one, 1U, 3U), "hosted id may not reuse a QA participant id");
    check(rejects_layout(one, 0U, 3U), "participant count must match the hosted count");

    // An empty host is inert: no targets, no rear objects, no clusters, no destruction.
    const auto course = ground_course(40.0F);
    FunExtraFrontHost host(course, {});
    FunCombatAttribution combat(2U);
    FunModeSession session(duel(2U));
    std::vector<FunFrontProjectileWorld::Target> targets;
    host.append_targets(targets);
    std::vector<RearContactTarget> rear_targets;
    host.append_rear_targets(rear_targets);
    FunRearMineWorld rear;
    FunRearMineWorld::Update update{};
    host.deploy_rear(rear, update);
    check(targets.empty() && rear_targets.empty() && rear.mines().empty() &&
              !update.charge_consumed && !update.mine_created,
          "empty host adds no targets, rear objects or charges");
    check(host.pre_step(combat) == 0U && host.post_step(session, combat) == 0U,
          "empty host has no respawn and no destruction");
    check(!host.queue_cluster(1U, {0.0F, 0.0F, 0.0F}), "empty host does not own a cluster deployer");
    check(!host.hosts(1U) && !host.hosts(0U), "empty host hosts no id");
    host.step();
    check(host.updates() == 1U && session.combat_result(0U, 1U) == 0, "empty host steps without credit");
}

void test_hosted_shot_damages_local_and_credits_shooter() {
    const auto course = ground_course(40.0F);
    const auto params = fixture_params();

    // Phase 1: unprotected local car, 60 ticks of held machinegun fire (24-tick
    // cadence). Each unblocked hit removes 6 health and attributes the car to the shooter.
    {
        auto local = local_car(2.0, 5.0);
        auto local_eq = ammo(0U);
        auto shooter = hosted_spec(1U, 0.0, 5.0, ammo(20U));
        shooter.front_weapon_ids = {0, -1, -1};
        // Held machinegun fire follows the 24-tick cadence. A round needs about 25 ticks
        // to cover the 2 m gap, so 120 ticks let the rounds land.
        shooter.fire_script.assign(60U, std::array<bool, 3U>{true, false, false});
        FunExtraFrontHost host(course, {shooter});
        FunCombatAttribution combat(2U);
        std::size_t blocked = 0U;
        const auto hits = run_hosted_against_local(host, local, params, local_eq, combat, 120U, blocked);
        check(hits >= 2U, "hosted machinegun hits the local car");
        check(local.current_health == 80 - 6 * static_cast<std::int32_t>(hits),
              "hosted hits remove the production damage from the local car");
        check(blocked == 0U && combat.source(0U) == std::optional<std::size_t>{1U},
              "local car is attributed to the hosted shooter");
    }

    // Phase 2: a lethal hit. The owner's lifecycle destroys the car and the shooter is
    // credited through the same destroyed() call the drive loop makes.
    {
        auto local = local_car(2.0, 5.0);
        local.current_health = 5;
        auto local_eq = ammo(0U);
        auto shooter = hosted_spec(1U, 0.0, 5.0, ammo(20U));
        shooter.front_weapon_ids = {0, -1, -1};
        shooter.fire_script.assign(200U, std::array<bool, 3U>{true, false, false});
        FunExtraFrontHost host(course, {shooter});
        FunCombatAttribution combat(2U);
        FunModeSession session(duel(2U));
        FunVehicleLifecycle lifecycle(local, course);
        bool destroyed = false;
        std::size_t hits_after_death = 0U;
        for (std::size_t tick = 0; tick < 200U; ++tick) {
            std::vector<FunFrontProjectileWorld::Target> external{{&local, &params, &local_eq, 0U}};
            host.step(external);
            combat.observe(host.hits(0U));
            lifecycle.post_step(local, &local_eq.special_remaining);
            if (!local.car_active && !destroyed) {
                destroyed = true;
                combat.destroyed(0U, session, !local.finish_lock);
            } else if (destroyed) {
                for (const auto& hit : host.hits(0U)) hits_after_death += hit.victim == 0U;
            }
        }
        check(destroyed && local.respawn_timer == 120, "lethal hosted hit destroys the local car");
        check(session.combat_result(1U, 0U) == 1 && session.score(1U) == 1,
              "hosted shooter is credited with the local kill");
        check(session.combat_result(0U, 0U) == 0 && session.score(0U) == 0,
              "the local car is not credited for its own kill");
        check(hits_after_death == 0U, "an inactive local car takes no further hosted hits");
    }
}

void test_hosted_protection_and_emp_on_local() {
    const auto course = ground_course(40.0F);
    const auto params = fixture_params();

    // Protection blocks a 40-damage Missile once, spends the charge and attributes nothing.
    {
        auto local = local_car(2.0, 5.0);
        auto local_eq = protection(0U);
        auto shooter = hosted_spec(1U, 0.0, 5.0, ammo(1U));
        shooter.front_weapon_ids = {3, -1, -1};
        shooter.fire_script = {std::array<bool, 3U>{true, false, false}};
        FunExtraFrontHost host(course, {shooter});
        FunCombatAttribution combat(2U);
        std::size_t blocked = 0U;
        const auto hits = run_hosted_against_local(host, local, params, local_eq, combat, 240U, blocked);
        check(hits == 1U && blocked == 1U, "protected local car: the Missile hit is blocked");
        check(local.current_health == 80 && local_eq.special_remaining == 0U,
              "protected local car keeps health and spends the protection charge");
        check(!combat.source(0U).has_value(), "a blocked hosted hit does not attribute the local car");
    }

    // EMP-Missile on an unprotected car: 10 damage and the EMP effect, as the owner's shot.
    {
        auto local = local_car(2.0, 5.0);
        auto local_eq = ammo(0U);
        auto shooter = hosted_spec(1U, 0.0, 5.0, ammo(1U));
        shooter.front_weapon_ids = {6, -1, -1};
        shooter.fire_script = {std::array<bool, 3U>{true, false, false}};
        FunExtraFrontHost host(course, {shooter});
        FunCombatAttribution combat(2U);
        std::size_t blocked = 0U;
        const auto hits = run_hosted_against_local(host, local, params, local_eq, combat, 240U, blocked);
        check(hits == 1U && local.current_health == 70, "hosted EMP-Missile deals 10 to the local car");
        // The fixture must reach a valid EMP effect index, so the mask check is not vacuous.
        check(fun_emp_effect_index(local.forward_x, local.vel_y).has_value(),
              "hosted EMP fixture resolves a production EMP effect index");
        check(local.emp.mask != 0U,
              "hosted EMP-Missile sets the local car's EMP mask (production effect)");
        check(combat.source(0U) == std::optional<std::size_t>{1U}, "hosted EMP hit is attributed to the shooter");
    }

    // Protection absorbs the EMP-Missile's electronics effect (the damage still applies).
    {
        auto local = local_car(2.0, 5.0);
        auto local_eq = protection(0U);
        auto shooter = hosted_spec(1U, 0.0, 5.0, ammo(1U));
        shooter.front_weapon_ids = {6, -1, -1};
        shooter.fire_script = {std::array<bool, 3U>{true, false, false}};
        FunExtraFrontHost host(course, {shooter});
        FunCombatAttribution combat(2U);
        std::size_t blocked = 0U;
        const auto hits = run_hosted_against_local(host, local, params, local_eq, combat, 240U, blocked);
        check(hits == 1U && local.current_health == 70 && local.emp.mask == 0U && local_eq.special_remaining == 0U,
              "protected local car takes the EMP-Missile damage but no EMP effect");
    }
}

void test_hosted_rear_mine_damages_local() {
    const auto course = ground_course(40.0F);
    const auto params = fixture_params();

    // One pressed standard-mine use by hosted participant 1, placed on the local car.
    // The deployer is not in contact with its own object, so the hit is the local car's.
    auto run_once = [&](OriginalVehicleState& local, FunRefillState& local_eq, FunExtraFrontHost& host,
                        FunCombatAttribution& combat, FunRearMineWorld& rear) {
        FunRearMineWorld::Update update{};
        (void)rear.deploy(local, local_eq, 0U, -1, false);
        host.deploy_rear(rear, update);
        std::vector<RearContactTarget> rear_targets;
        rear_targets.push_back({0U, local, params, local_eq});
        host.append_rear_targets(rear_targets);
        rear.contact_pass(rear_targets, update);
        for (const auto& contact : update.contacts)
            if (contact.damage_applied) combat.observe_attacker(contact.victim, contact.deployer);
        return update;
    };
    auto mine_host = [&](FunRefillState shooter_equipment) {
        auto shooter = hosted_spec(1U, 0.0, 5.0, shooter_equipment);
        shooter.rear_weapon_id = 0;
        shooter.rear_script = {true};
        return shooter;
    };
    FunRefillState mine_charge = ammo(0U);
    mine_charge.rear_remaining = 1U;

    // Unprotected: 30 damage, consumed object, attribution to the hosted deployer.
    {
        auto local = local_car(0.0, 5.0);
        auto local_eq = ammo(0U);
        FunExtraFrontHost host(course, {mine_host(mine_charge)});
        FunCombatAttribution combat(2U);
        FunRearMineWorld rear;
        const auto update = run_once(local, local_eq, host, combat, rear);
        bool local_contact = false;
        for (const auto& contact : update.contacts)
            local_contact = local_contact || (contact.victim == 0U && contact.deployer == 1U && contact.damage_applied);
        check(local_contact, "hosted mine: the local car is contacted by the hosted deployer's object");
        check(local.current_health == 50, "hosted mine deals 30 to the local car");
        check(rear.mines().empty(), "hosted mine is consumed by the local car's hit");
        check(combat.source(0U) == std::optional<std::size_t>{1U}, "hosted mine attributes the local car");
        check(host.car(0U).current_health == 80, "the deployer is not hit by its own object");
    }

    // Protected: the mine is blocked, the charge is spent, nothing attributes.
    {
        auto local = local_car(0.0, 5.0);
        auto local_eq = protection(0U);
        FunExtraFrontHost host(course, {mine_host(mine_charge)});
        FunCombatAttribution combat(2U);
        FunRearMineWorld rear;
        (void)run_once(local, local_eq, host, combat, rear);
        check(local.current_health == 80 && local_eq.special_remaining == 0U && rear.mines().empty(),
              "protected local car blocks the hosted mine and spends the charge");
        check(!combat.source(0U).has_value(), "a blocked hosted mine does not attribute the local car");
    }

    // Kill credit: 20 health, 30 damage, destruction credited to the hosted deployer.
    {
        auto local = local_car(0.0, 5.0);
        local.current_health = 20;
        auto local_eq = ammo(0U);
        FunExtraFrontHost host(course, {mine_host(mine_charge)});
        FunCombatAttribution combat(2U);
        FunRearMineWorld rear;
        FunModeSession session(duel(2U));
        FunVehicleLifecycle lifecycle(local, course);
        (void)run_once(local, local_eq, host, combat, rear);
        lifecycle.post_step(local, &local_eq.special_remaining);
        check(!local.car_active, "hosted mine destroys the local car at 20 health");
        combat.destroyed(0U, session, !local.finish_lock);
        check(session.combat_result(1U, 0U) == 1 && session.score(1U) == 1,
              "hosted mine kill is credited to the hosted deployer");
    }
}

void test_local_shot_hits_hosted_and_credits_owner() {
    // Two-way in the other direction: the local shots test hosted cars, and the
    // hosted car's destruction and 120-update respawn follow the owner's rules.
    const auto course = ground_course(40.0F);
    const auto params = fixture_params();
    auto target = hosted_spec(1U, 2.0, 5.0, ammo(0U));
    target.car.current_health = 5;
    FunExtraFrontHost host(course, {target});
    FunCombatAttribution combat(2U);
    FunModeSession session(duel(2U));

    OriginalVehicleState owner = car_at(0.0, 5.0, 0.0);
    owner.max_health = 80;
    owner.current_health = 80;
    FunRefillState owner_eq = ammo(20U);
    FunParticipantFrontCombat owner_front(course);
    owner_front.reset({0, -1, -1}, 0U);

    bool destroyed = false;
    std::size_t hits_on_target = 0U;
    for (std::size_t tick = 0; tick < 60U && !destroyed; ++tick) {
        const std::array<bool, 3U> held{true, false, false};
        std::vector<FunFrontProjectileWorld::Target> targets;
        host.append_targets(targets);
        owner_front.update_scripted(owner, params, 0.09F, owner_eq, held, targets);
        for (const auto& hit : owner_front.world().hits()) hits_on_target += hit.victim == 1U;
        combat.observe(owner_front.world().hits());
        if (host.post_step(session, combat) > 0U) destroyed = true;
    }
    check(hits_on_target == 1U && destroyed, "a local shot destroys the hosted car at 5 health");
    check(!host.car(0U).car_active && session.combat_result(0U, 1U) == 1 && session.score(0U) == 1,
          "the owner is credited with the hosted kill");
    check(combat.source(1U) == std::optional<std::size_t>{0U}, "the hosted car is attributed to the owner");

    // Respawn: 120 pre-steps, then the hosted car is back at full health and clears its attribution.
    std::size_t respawned_at = 0U;
    for (std::size_t step = 1; step <= 120U; ++step) {
        if (host.pre_step(combat) > 0U) {
            respawned_at = step;
            break;
        }
    }
    check(respawned_at == 120U && host.car(0U).car_active && host.car(0U).current_health == 80,
          "hosted car respawns 120 updates after its destruction at full health");
    check(!combat.source(1U).has_value() && host.car(0U).fun_last_damage_source == -1 &&
              host.car(0U).fun_recent_damage_ticks == -80 && host.car(0U).fun_self_index == 1,
          "parked hosted car ages the damage clock and clears the source on respawn");
    session.credited_elimination(1U, 0U);
    std::vector<FunFrontProjectileWorld::Target> targets;
    host.append_targets(targets);
    auto& victim = *targets.front().car;
    victim.current_health = -10;
    record_fun_damage_penalty(victim, 1, 1);
    victim.fun_self_source_this_tick = true;
    check(host.post_step(session, combat) == 1 && !victim.fun_self_damage_penalty &&
              session.combat_result(1U, 1U) == 1 && session.score(1U) == 0,
          "a hosted self-destruction consumes the penalty and records one diagonal result");
}

// The hosted pipeline (host shots against the local car) reproduces the hits and
// ammunition of the production CombatScenario for the same fixture. Both sides use
// the same model ellipse; the scenario also steps the stationary cars (zero input),
// so the comparison is on hits and health loss, not on the car pose.
void test_host_matches_combat_scenario() {
    const auto course = ground_course(40.0F);
    const auto params = fixture_params();
    std::array<std::byte, 64U> encoded{};
    const auto model = combat_test::make_combat_test_model(encoded);

    // CombatScenario reference: owner (id 0) stationary, shooter (id 1) firing the MG.
    auto owner_spec = production_participant(0U, 2U, model);
    owner_spec.initial = local_car(2.0, 5.0);
    owner_spec.initial.max_health = owner_spec.initial.current_health = 80;
    owner_spec.muzzle_half_extent = 0.09F;
    auto shooter_spec = production_participant(1U, 2U, model);
    shooter_spec.initial = car_at(0.0, 5.0, 0.0);
    shooter_spec.initial.fun_self_index = 1;
    shooter_spec.initial.max_health = shooter_spec.initial.current_health = 80;
    shooter_spec.muzzle_half_extent = 0.09F;
    shooter_spec.front_weapon_ids = {0, -1, -1};
    shooter_spec.equipment = ammo(20U);
    shooter_spec.script.assign(120U, CombatScriptInput{});
    for (std::size_t t = 0; t < 60U; ++t) shooter_spec.script[t].fire_held[0] = true;
    CombatScenarioConfig cfg;
    cfg.participants = {owner_spec, shooter_spec};
    CombatScenario reference(course, cfg);
    reference.run_until({}, 120U);

    // Hosted pipeline with the same fixture.
    auto local = local_car(2.0, 5.0);
    auto local_eq = ammo(0U);
    auto shooter = hosted_spec(1U, 0.0, 5.0, ammo(20U));
    shooter.front_weapon_ids = {0, -1, -1};
    shooter.fire_script.assign(60U, std::array<bool, 3U>{true, false, false});
    FunExtraFrontHost host(course, {shooter});
    FunCombatAttribution combat(2U);
    std::size_t blocked = 0U;
    const auto hosted_hits = run_hosted_against_local(host, local, params, local_eq, combat, 120U, blocked);

    std::size_t reference_hits = 0U;
    for (const auto& hit : reference.hits_received(0U)) reference_hits += hit.victim == 0U;
    const auto reference_loss = owner_spec.initial.current_health - reference.car(0U).current_health;
    check(reference_hits >= 2U && hosted_hits == reference_hits,
          "hosted shots hit the local car as many times as the production scenario");
    check(local.current_health == 80 - 6 * static_cast<std::int32_t>(hosted_hits) &&
              reference_loss == 6 * static_cast<std::int32_t>(reference_hits),
          "hosted and production health loss agree (6 per unprotected machinegun hit)");
    check(reference.attribution().source(0U) == combat.source(0U) &&
              combat.source(0U) == std::optional<std::size_t>{1U},
          "hosted and production attribution of the owner agree");
    check(reference.equipment(1U).front[0].remaining < 20U &&
              host.equipment(0U).front[0].remaining == reference.equipment(1U).front[0].remaining,
          "hosted and production shooter ammunition agree (both fire from the same trigger)");
}

// The opt-in terrain cue sink of CombatScenario (MCR-13) is read-only: the same fixture with and
// without a sink gives the same hits, ammunition and health. With a sink, the weapon-6 shot removed
// by the course bound records a lifetime terrain event. The evidence note marks the sweep's
// behaviour for bound removals as open, so this pins the native model only.
void test_scenario_terrain_cue_sink_is_read_only() {
    const auto course = ground_course(40.0F);
    std::array<std::byte, 64U> encoded{};
    const auto model = combat_test::make_combat_test_model(encoded);

    const auto make_cfg = [&]() {
        auto owner = production_participant(0U, 2U, model);
        owner.initial = car_at(0.0, -30.0, 0.0);
        owner.initial.fun_self_index = 0;
        owner.initial.max_health = owner.initial.current_health = 80;
        owner.muzzle_half_extent = 0.09F;
        auto shooter = production_participant(1U, 2U, model);
        shooter.initial = car_at(-30.0, 0.0, 0.0);
        shooter.initial.fun_self_index = 1;
        shooter.initial.max_health = shooter.initial.current_health = 80;
        shooter.muzzle_half_extent = 0.09F;
        shooter.front_weapon_ids = {6, -1, -1};
        shooter.equipment = ammo(4U);
        shooter.script.assign(120U, CombatScriptInput{});
        for (std::size_t t = 0; t < 12U; ++t) shooter.script[t].fire_held[0] = true;
        CombatScenarioConfig cfg;
        cfg.participants = {owner, shooter};
        return cfg;
    };

    CombatScenario without(course, make_cfg());
    without.run_until({}, 1400U);

    CombatCueLog log;
    CombatScenario with(course, make_cfg());
    with.set_cue_sink(&log);
    with.run_until({}, 1400U);

    check(without.equipment(1U).front[0].remaining == with.equipment(1U).front[0].remaining &&
              without.car(0U).current_health == with.car(0U).current_health &&
              without.hits_received(0U).size() == with.hits_received(0U).size(),
          "terrain cue sink leaves ammunition, health and hits unchanged");
    // The EMP-missile reaches the far bound at tick 1228 (fixture), the only removal in the run.
    check(log.events().size() == 1U && log.dropped() == 0U,
          "a fired weapon-6 shot that leaves the course records one terrain event");
    if (log.events().size() == 1U) {
        const auto& event = log.events().front();
        check(event.cue == mcr::audio::CombatCue::terrain_impact && event.weapon_id == 6 &&
                  event.terrain_reason == mcr::audio::TerrainExpiry::lifetime,
              "the bound removal of weapon 6 gives the lifetime sweep event (open caveat)");
        check(event.tick == 1228U && event.position[0] > 40.0F,
              "the event is stamped with the removal tick and the bound position");
    }
    CombatCueLog resolved;
    std::uint32_t cosmetic_rng = 0U;
    CombatScenario traced(course, make_cfg());
    traced.set_cosmetic_trace(&cosmetic_rng, &resolved);
    traced.run_until({}, 1400U);
    check(resolved.events().size() == 1U && resolved.events()[0].source_participant == 1U &&
              sound_for_cue_event(resolved.events()[0]).has_value(),
          "seeded projectile trace retains the hosted shooter's participant ID");
}

} // namespace

// Live-fire hosted shooter (MCR-13 local second participant). Its levels are set per
// tick by the caller, so the same levels must give the same shots and hits as a
// scripted spec; released levels must not fire; the spec validation must reject a
// script mixed with live fire and live levels set on a scripted spec.
void test_live_fire_matches_script_and_validates() {
    const auto course = ground_course(40.0F);
    const auto params = fixture_params();
    auto live_local = local_car(2.0, 5.0);
    auto live_local_eq = ammo(0U);
    auto live_shooter = hosted_spec(1U, 0.0, 5.0, ammo(20U));
    live_shooter.front_weapon_ids = {0, -1, -1};
    live_shooter.live_fire = true;
    FunExtraFrontHost live(course, {live_shooter});

    auto script_local = local_car(2.0, 5.0);
    auto script_local_eq = ammo(0U);
    auto scripted = hosted_spec(1U, 0.0, 5.0, ammo(20U));
    scripted.front_weapon_ids = {0, -1, -1};
    scripted.fire_script.assign(60U, std::array<bool, 3U>{true, false, false});
    FunExtraFrontHost script(course, {scripted});

    check(live.is_live_fire(0U) && !script.is_live_fire(0U) && !live.is_live_fire(5U),
          "live-fire flag is reported per spec index");
    std::size_t live_hits = 0U;
    std::size_t script_hits = 0U;
    std::size_t live_fire_cues = 0U;
    for (std::size_t tick = 0; tick < 120U; ++tick) {
        const std::array<bool, 3U> held = tick < 60U ? std::array<bool, 3U>{true, false, false}
                                                     : std::array<bool, 3U>{};
        live.set_live_fire(0U, held);
        std::vector<FunFrontProjectileWorld::Target> live_ext{{&live_local, &params, &live_local_eq, 0U}};
        const auto before = live.equipment(0U).front;
        live.step(live_ext);
        CombatCueLog fire_cues;
        emit_front_fire_cues(&fire_cues, before, live.equipment(0U).front,
                             live.spec(0U).front_weapon_ids, tick);
        if (tick >= 60U)
            check(fire_cues.events().empty(), "released hosted fire emits no cue");
        for (const auto& cue : fire_cues.events()) {
            check(cue.cue == mcr::audio::CombatCue::front_fire && cue.weapon_id == 0,
                  "hosted fire cue identifies the actual weapon");
            ++live_fire_cues;
        }
        std::vector<FunFrontProjectileWorld::Target> script_ext{{&script_local, &params, &script_local_eq, 0U}};
        script.step(script_ext);
        for (const auto& hit : live.hits(0U)) live_hits += hit.victim == 0U;
        for (const auto& hit : script.hits(0U)) script_hits += hit.victim == 0U;
    }
    check(live_hits >= 2U && live_hits == script_hits,
          "live levels reproduce the scripted hits on the local car");
    check(live_fire_cues > 1U && live_fire_cues ==
              20U - live.equipment(0U).front[0].remaining,
          "hosted fire cues follow ammunition consumption across firing and release");
    check(live_local.current_health == script_local.current_health,
          "live levels reproduce the scripted damage");
    check(live.front(0U).world().shots().size() == script.front(0U).world().shots().size(),
          "live levels reproduce the scripted shot count");

    // Released levels: a live shooter that never receives held levels does not fire.
    auto idle_local = local_car(2.0, 5.0);
    auto idle_local_eq = ammo(0U);
    auto idle_shooter = hosted_spec(1U, 0.0, 5.0, ammo(20U));
    idle_shooter.front_weapon_ids = {0, -1, -1};
    idle_shooter.live_fire = true;
    FunExtraFrontHost idle(course, {idle_shooter});
    std::size_t idle_hits = 0U;
    for (std::size_t tick = 0; tick < 120U; ++tick) {
        std::vector<FunFrontProjectileWorld::Target> ext{{&idle_local, &params, &idle_local_eq, 0U}};
        idle.step(ext);
        for (const auto& hit : idle.hits(0U)) idle_hits += hit.victim == 0U;
    }
    check(idle_hits == 0U && idle.front(0U).world().shots().empty(),
          "a live shooter with no held levels never fires");

    // Inputs disabled (session finished) release live levels too.
    idle.set_inputs_enabled(false);
    idle.set_live_fire(0U, {true, false, false});
    idle.step({});
    check(idle.front(0U).world().shots().empty(), "disabled inputs release live fire");

    bool threw = false;
    try {
        auto both = hosted_spec(2U, 0.0, 9.0, ammo(5U));
        both.front_weapon_ids = {0, -1, -1};
        both.live_fire = true;
        both.fire_script.assign(1U, std::array<bool, 3U>{true, false, false});
        FunExtraFrontHost rejected(course, {both});
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    check(threw, "a live-fire spec with a fire script is rejected");

    threw = false;
    try {
        script.set_live_fire(0U, {true, false, false});
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    check(threw, "set_live_fire on a scripted spec is rejected");
}

void test_hosted_pickup_order_and_refill() {
    const auto course = ground_course(10.0F);
    auto first = hosted_spec(1U, 0.0, 0.0, ammo(0U));
    auto second = hosted_spec(2U, 0.0, 0.0, ammo(0U));
    FunExtraFrontHost host(course, {second, first});
    FunRefillWorld world(course);
    world.probe_set_objects({FunInitialPickup{{{0.0F, 0.0F, 0.0F}, 0U, 0}, 10U}});
    std::vector<FunRefillWorld::Target> targets;
    host.append_refill_targets(targets);
    const auto result = world.collect(targets);
    check(result.participants == std::vector<std::uint8_t>{1U},
          "hosted pickup contention follows participant ID rather than spec order");
    check(host.equipment(1U).front[0].remaining == 1U &&
              host.equipment(0U).front[0].remaining == 0U,
          "hosted pickup refills only the first collecting car");
}

int main() {
    test_trigger_edges();
    test_wrapper_matches_direct_world();
    test_host_is_empty_by_default();
    test_host_matches_direct_and_reports_hits();
    test_host_validation();
    test_default_session_is_unchanged();
    test_hosted_shot_damages_local_and_credits_shooter();
    test_hosted_protection_and_emp_on_local();
    test_hosted_rear_mine_damages_local();
    test_local_shot_hits_hosted_and_credits_owner();
    test_host_matches_combat_scenario();
    test_live_fire_matches_script_and_validates();
    test_scenario_terrain_cue_sink_is_read_only();
    test_hosted_pickup_order_and_refill();
    if (failures != 0) {
        std::cerr << failures << " fun participant combat check(s) failed\n";
        return 1;
    }
    std::cout << "fun participant combat tests passed\n";
    return 0;
}
