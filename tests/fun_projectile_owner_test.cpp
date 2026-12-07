// Projectile ownership and attribution for front-weapon shots. Owner 0 is the
// original single-player flow; owner 1 exercises the generalized participant
// index without changing the captured definitions.

#include "mcr/simulation/fun_combat_attribution.hpp"
#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_projectile.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <optional>
#include <span>

using namespace mcr::simulation;

namespace {

// Same contact fixture as the captured EMP hit in fun_mode_session_test.
CourseCollisionWorld contact_course() {
    return CourseCollisionWorld::from_triangles(
        {{-10, -10, 0}, {10, -10, 0}, {0, 10, 0}},
        {{{0, 1, 2}, {-1, -1, -1}, 0, 0, 0, 0, 0}});
}

OriginalVehicleParameters contact_params() {
    OriginalVehicleParameters params{};
    params.bounding_radius = 0.005F;
    params.aspect_scale = 1.0F;
    return params;
}

OriginalVehicleState vehicle_at(double x, double y, int health) {
    OriginalVehicleState car{};
    car.pos_x = x;
    car.pos_y = y;
    car.current_health = health;
    return car;
}

// Fires one weapon-6 shot from `shooter` and returns the XY midpoint of the
// shot's next step. A vehicle placed there is in contact on the next update.
std::array<double, 2> launch_and_aim(FunFrontProjectileWorld& world, OriginalVehicleState& shooter,
                                     const OriginalVehicleParameters& params,
                                     FunRefillState& ammo) {
    world.update(shooter, params, 0.09F, ammo, {true, false, false}, {true, false, false});
    auto next = world.shots()[0].motion;
    next.speed += 10.0F / fun_projectile_manager_rate;
    advance_fun_projectile(next);
    const auto& now = world.shots()[0].motion.position;
    return {(static_cast<double>(now.x) + next.position.x) * 0.5,
            (static_cast<double>(now.y) + next.position.y) * 0.5};
}

} // namespace

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) { std::cerr << label << "\n"; ++failures; }
    };
    const auto params = contact_params();

    // Owner 1 hits participant 0 and the hit is attributed to 1.
    {
        const auto course = contact_course();
        FunFrontProjectileWorld world(course);
        world.reset({6, -1, -1}, 1U);
        OriginalVehicleState shooter = vehicle_at(0.0, 0.0, 60);
        FunRefillState ammo{};
        ammo.front[0] = {1U, 1U, 1U};
        const auto aim = launch_and_aim(world, shooter, params, ammo);
        check(world.shots().size() == 1U && world.shots()[0].owner == 1U,
              "trigger shot from participant 1 records owner 1");

        OriginalVehicleState victim = vehicle_at(aim[0], aim[1], 60);
        FunRefillState victim_equipment{};
        const std::array targets{FunFrontProjectileWorld::Target{
            &victim, &params, &victim_equipment, 0U}};
        world.update(shooter, params, 0.09F, ammo, {false, false, false},
                     {false, false, false}, targets);
        check(victim.current_health == 50 && world.hits().size() == 1U,
              "owner 1 shot damages participant 0");
        if (world.hits().size() == 1U) {
            check(world.hits()[0].attacker == 1U && world.hits()[0].victim == 0U &&
                  !world.hits()[0].blocked,
                  "owner 1 hit record names attacker 1 and victim 0");
        }
        FunCombatAttribution attribution(2U);
        attribution.observe(world.hits());
        check(attribution.source(0U) == std::optional<std::size_t>{1U},
              "combat attribution for participant 0 names owner 1");
    }

    // Owner 1 is immune to its own shot. The shooter occupies the car slot,
    // which is participant 1, and sits on the shot's path.
    {
        const auto course = contact_course();
        FunFrontProjectileWorld world(course);
        world.reset({6, -1, -1}, 1U);
        OriginalVehicleState shooter = vehicle_at(0.0, 0.0, 60);
        FunRefillState ammo{};
        ammo.front[0] = {1U, 1U, 1U};
        const auto aim = launch_and_aim(world, shooter, params, ammo);

        shooter.pos_x = aim[0];
        shooter.pos_y = aim[1];
        world.update(shooter, params, 0.09F, ammo, {false, false, false},
                     {false, false, false});
        check(shooter.current_health == 60 && world.hits().empty() && world.shots().size() == 1U,
              "owner 1 is immune to its own shot");
    }

    // Owner 0 keeps the original flow: the owner is immune on its own path.
    {
        const auto course = contact_course();
        FunFrontProjectileWorld world(course);
        world.reset({6, -1, -1});
        OriginalVehicleState shooter = vehicle_at(0.0, 0.0, 60);
        FunRefillState ammo{};
        ammo.front[0] = {1U, 1U, 1U};
        const auto aim = launch_and_aim(world, shooter, params, ammo);

        shooter.pos_x = aim[0];
        shooter.pos_y = aim[1];
        world.update(shooter, params, 0.09F, ammo, {false, false, false},
                     {false, false, false});
        check(shooter.current_health == 60 && world.hits().empty(),
              "owner 0 remains immune to its own shot");
    }

    // Owner 0 hits a non-owner participant and attributes the hit to 0.
    {
        const auto course = contact_course();
        FunFrontProjectileWorld world(course);
        world.reset({6, -1, -1});
        OriginalVehicleState shooter = vehicle_at(0.0, 0.0, 60);
        FunRefillState ammo{};
        ammo.front[0] = {1U, 1U, 1U};
        const auto aim = launch_and_aim(world, shooter, params, ammo);

        OriginalVehicleState victim = vehicle_at(aim[0], aim[1], 60);
        FunRefillState victim_equipment{};
        const std::array targets{FunFrontProjectileWorld::Target{
            &victim, &params, &victim_equipment, 1U}};
        world.update(shooter, params, 0.09F, ammo, {false, false, false},
                     {false, false, false}, targets);
        check(victim.current_health == 50 && world.hits().size() == 1U &&
              world.hits()[0].attacker == 0U && world.hits()[0].victim == 1U,
              "owner 0 hit records attacker 0 and victim 1");
    }

    // Homing owned by participant 1 can steer toward participant 0. Owner 0
    // ignores a participant 0 target because that slot is its own.
    {
        const auto open_course = CourseCollisionWorld::flat_plane(20.0F);
        const auto homing_params = OriginalVehicleParameters{};
        const auto homing_motion = [&](std::uint8_t owner, bool with_target)
            -> std::optional<FunProjectileMotion> {
            FunFrontProjectileWorld homing(open_course);
            homing.reset({1, -1, -1}, owner);
            OriginalVehicleState car{};
            FunRefillState ammo{};
            ammo.front[0] = {1U, 1U, 1U};
            OriginalVehicleState target = vehicle_at(5.0, 2.0, 60);
            FunRefillState target_ammo{};
            const std::array targets{FunFrontProjectileWorld::Target{
                &target, &homing_params, &target_ammo, 0U}};
            homing.update(car, homing_params, 0.0892138705F, ammo,
                          {true, false, false}, {true, false, false},
                          with_target ? std::span<const FunFrontProjectileWorld::Target>(targets)
                                      : std::span<const FunFrontProjectileWorld::Target>{});
            if (homing.shots().size() != 1U) return std::nullopt;
            return homing.shots()[0].motion;
        };
        const auto unsteered = homing_motion(0U, false);
        const auto owner0_with_target = homing_motion(0U, true);
        const auto owner1_with_target = homing_motion(1U, true);
        check(unsteered && owner0_with_target && owner1_with_target,
              "homing shots are spawned for each ownership case");
        if (unsteered && owner0_with_target && owner1_with_target) {
            check(owner0_with_target->direction.y == unsteered->direction.y,
                  "owner 0 ignores its own participant 0 slot when homing");
            check(owner1_with_target->direction.y > unsteered->direction.y + 0.001F,
                  "homing owned by participant 1 turns toward participant 0");
        }
    }

    // Cluster fragments take the explicit owner, defaulting to participant 0.
    {
        const auto course = contact_course();
        FunFrontProjectileWorld clusters(course);
        clusters.spawn_cluster({0.0F, 0.0F, 0.0F});
        check(clusters.shots().size() == 8U && clusters.shots()[0].owner == 0U,
              "default cluster owner is participant 0");
        clusters.reset({-1, -1, -1});
        clusters.spawn_cluster({0.0F, 0.0F, 0.0F}, 1U);
        check(clusters.shots().size() == 8U && clusters.shots()[7].owner == 1U,
              "cluster fragments accept an explicit owner");
    }

    // D-29 (MCR-13): owner-contact predicate outcomes of the original Swarmer volley on
    // P1 (parked Micro, ellipse 0.0452568382 x 0.5072847605). Values are the
    // per-call predicate inputs and results of run mcr13-swarmer-m4-c
    // (FUN_CONTACT_PROBE, FUN_0040a680 at 0x4118f8). The original accepts slots 2 and 3
    // at tick 535 and slots 0, 1, 4 and 5 only at tick 536, after P1 moves. A symmetric
    // lateral divide accepts all four edge shots at tick 535.
    {
        OriginalVehicleState target{};
        target.car_active = true;
        target.pos_x = 4.8526463547602576;
        target.pos_y = -2.4392135366797447;
        target.pos_z = 0.0;
        target.forward_x = -2.0510342851735343e-10;
        target.forward_y = 1.0;
        OriginalVehicleParameters params{};
        params.bounding_radius = 0.0452568382F;
        params.aspect_scale = 0.5072847605F;
        struct ProbeCall {
            int tick;
            float px, py, cx, cy;
            double car_x;
            double car_y;
            bool hit;
        };
        const std::array<ProbeCall, 8> calls{{
            {535, 4.91798449F, -2.4820559F, 4.89863634F, -2.48399067F, 4.8526463547602576, -2.4392135366797447, false},
            {535, 4.91661978F, -2.46500111F, 4.89721012F, -2.46616578F, 4.8526463547602576, -2.4392135366797447, false},
            {535, 4.91593361F, -2.44782329F, 4.89649296F, -2.44821215F, 4.8526463547602576, -2.4392135366797447, true},
            {535, 4.91593361F, -2.4306047F, 4.89649296F, -2.43021584F, 4.8526463547602576, -2.4392135366797447, true},
            {535, 4.91661978F, -2.41342688F, 4.89721012F, -2.4122622F, 4.8526463547602576, -2.4392135366797447, false},
            {535, 4.91798449F, -2.39637232F, 4.89863634F, -2.39443755F, 4.8526463547602576, -2.4392135366797447, false},
            {536, 4.89863634F, -2.48399067F, 4.87894297F, -2.48596001F, 4.8500690835213653, -2.4392135081164912, true},
            {536, 4.89721012F, -2.46616578F, 4.8774538F, -2.4673512F, 4.8500690835213653, -2.4392135081164912, true},
        }};
        for (const auto& call : calls) {
            target.pos_x = call.car_x;
            target.pos_y = call.car_y;
            const bool hit = original_projectile_vehicle_contact(
                target, params, {call.px, call.py, 0.03F}, {call.cx, call.cy, 0.03F});
            check(hit == call.hit, "owner-contact predicate matches the original Swarmer volley");
        }
    }

    if (failures != 0) {
        std::cerr << failures << " projectile owner check(s) failed\n";
        return 1;
    }
    std::cout << "fun projectile owner tests passed\n";
    return 0;
}
