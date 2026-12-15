// Projectile ownership and attribution for front-weapon shots. Owner 0 is the
// original single-player flow; owner 1 exercises the generalized participant
// index without changing the captured definitions.

#include "mcr/simulation/fun_combat_attribution.hpp"
#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_laser_impact_effects.hpp"
#include "mcr/simulation/fun_emp_impact_effects.hpp"
#include "mcr/simulation/fun_projectile.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <bit>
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
    // Contact uses the movement-published up vector after landing changes
    // the current pose. The same swept XY segment exercises both height gates.
    {
        OriginalVehicleState car{};
        car.car_active = true;
        car.forward_x = 1.0;
        car.forward_y = 0.0;
        car.pitch = 0.5;
        car.original_contact_up = {0.0F, 0.0F, 1.0F};
        car.original_contact_up_valid = true;
        OriginalVehicleParameters params{};
        params.bounding_radius = 0.1F;
        params.aspect_scale = 1.0F;
        check(!original_projectile_vehicle_contact(
                  car, params, {-0.05F, 0.0F, 0.06F}, {0.08F, 0.0F, 0.06F}),
              "a shot above the stored contact plane misses after landing");
        check(original_projectile_vehicle_contact(
                  car, params, {-0.05F, 0.0F, 0.02F}, {0.08F, 0.0F, 0.02F}),
              "a shot within the stored contact plane hits after landing");
    }
    // Original r130 tick 596, first Laser contact: local point is produced
    // by the same accepted collision predicate used for damage.
    {
        OriginalVehicleState car{};
        car.car_active = true;
        car.pos_x = 5.482646; car.pos_y = -1.539214; car.pos_z = 0.0;
        car.forward_x = -2.0510342851735343e-10; car.forward_y = 1.0;
        OriginalVehicleParameters captured{};
        captured.bounding_radius = 0.0452568382024765F;
        captured.aspect_scale = 0.5072847604751587F;
        mcr::formats::AsphaltDuellCoursePoint previous{5.452646255493164F, -1.6500003337860107F, 0.04F};
        mcr::formats::AsphaltDuellCoursePoint current{5.452646255493164F, -1.6000003814697266F, 0.04F};
        mcr::formats::AsphaltDuellCoursePoint point{};
        check(original_projectile_vehicle_contact(car, captured, previous, current, &point),
              "captured Laser segment intersects target");
        check(std::bit_cast<std::uint32_t>(point.x) == std::bit_cast<std::uint32_t>(-0.06863360106945038F) &&
              std::bit_cast<std::uint32_t>(point.y) == std::bit_cast<std::uint32_t>(0.029999732971191406F) &&
              std::bit_cast<std::uint32_t>(point.z) == std::bit_cast<std::uint32_t>(0.03999999910593033F),
              "captured Laser local impact coordinates match");
    }
    // r115/r129: impact sprites first advance in the creation step, then
    // frame every six updates and disappear at the nine-frame boundary.
    {
        FunLaserImpactEffects effects;
        const std::array<FunFrontProjectileWorld::Hit, 3> hits{{
            {0, 1, false, false, 4, {}, {-0.0686336F, 0.03F, 0.04F}, 0},
            {0, 1, false, false, 4, {}, {-0.0686317F, -0.03F, 0.04F}, 0},
            {0, 1, true, false, 4, {}, {}, 0}}};
        effects.add(hits); effects.step();
        check(effects.effects().size() == 2 && effects.effects()[0].frame == 0 &&
              effects.effects()[0].countdown == 5, "impact creation matches original tick 596");
        for (int i = 0; i < 4; ++i) effects.step();
        check(effects.effects()[0].frame == 0 && effects.effects()[0].countdown == 1,
              "impact frame and delay match original tick 600");
        for (int i = 0; i < 5; ++i) effects.step();
        check(effects.effects()[0].frame == 1 && effects.effects()[0].countdown == 2,
              "impact frame and delay match original tick 605");
        for (int i = 0; i < 24; ++i) effects.step();
        check(effects.effects()[0].frame == 5 && effects.effects()[0].countdown == 2,
              "impact frame and delay match original tick 629");
        for (int i = 0; i < 20; ++i) effects.step();
        check(effects.effects().empty(), "impact retires after nine frames");
    }
    {
        FunEmpImpactEffects effects;
        const std::array<FunFrontProjectileWorld::Hit, 1> hits{{
            {0, 1, false, false, 6, {4.8859863F, -2.439214F},
             {0.0F, -0.0582878F, 0.03F}, 0, 0.03F, true}}};
        effects.add(hits); effects.step();
        check(effects.effects().size() == 3 && effects.effects()[0].effect_id == 15 &&
              effects.effects()[0].frame == 0 && effects.effects()[0].countdown == 7 &&
              effects.effects()[1].effect_id == 18 && effects.effects()[1].countdown == 1 &&
              !effects.effects()[2].attached,
              "EMP impact creates captured contact, attached and world effects");
        effects.step();
        check(effects.effects()[1].frame == 1 && effects.effects()[1].countdown == 2,
              "EMP attached animation advances on the next update");
        for (int i = 0; i < 69; ++i) effects.step();
        check(effects.effects().size() == 3 && effects.effects()[0].frame == 8 &&
              effects.effects()[1].frame == 5,
              "EMP effect animation matches captured update 600");
        effects.step();
        check(effects.effects().size() == 1 && effects.effects()[0].effect_id == 18,
              "EMP contact effects expire and looping effect remains");
        effects.remove_inactive_emp([](std::uint8_t) { return false; });
        check(effects.effects().empty(), "EMP attached effect retires when mask clears");
    }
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

    // A destroyed non-manager owner still loses immunity on the shared pool.
    {
        const auto course = CourseCollisionWorld::from_triangles(
            {{-10, -10, 0}, {10, -10, 0}, {0, 10, 0}},
            {{{0, 2, 1}, {-1, -1, -1}, 0, 0, 0, 0, 0}});
        FunFrontProjectileWorld manager(course);
        FunFrontProjectileWorld owner(course);
        manager.reset({-1, -1, -1}, 0U);
        owner.reset({6, -1, -1}, 1U);
        auto first_driver = vehicle_at(8.0, 8.0, 60);
        auto shooter = vehicle_at(0.0, 0.0, 60);
        FunRefillState first_driver_equipment{};
        FunRefillState shooter_equipment{};
        shooter_equipment.front[0] = {1U, 1U, 1U};
        owner.launch_into(manager, shooter, 0.09F, shooter_equipment,
                          {true, false, false}, {true, false, false});
        check(manager.shots().size() == 1U && manager.shots().front().owner_immunity == 6U,
              "ground-following shot starts with six updates of owner immunity");
        const float launch_height = manager.shots().empty() ? 0.0F : manager.shots().front().motion.position.z;

        shooter.car_active = false;
        shooter.current_health = -1;
        const std::array targets{FunFrontProjectileWorld::Target{
            &shooter, &params, &shooter_equipment, 1U}};
        for (unsigned remaining = 6U; remaining > 0U; --remaining) {
            manager.advance(first_driver, params, first_driver_equipment, targets);
            check(manager.shots().size() == 1U && manager.shots().front().owner_immunity == remaining - 1U,
                  "owner immunity counts down after the shooter is destroyed");
        }
        manager.advance(first_driver, params, first_driver_equipment, targets);
        check(manager.shots().size() == 1U && manager.shots().front().motion.position.z < launch_height,
              "shot descends after immunity expires even when the shooter is destroyed");
        check(shooter.current_health == -1 && manager.hits().empty(),
              "shot does not hit the destroyed shooter");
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

    // MCR-13 D-28 (analysis/evidence/MCR-13-PROJECTILE-SLOT-STATE.md sections 8.1 to 8.5): the
    // x87 control word is 53-bit, so the edge routine and the reflection use double intermediates
    // and float only at the decoded stores. Each input below is a float32 case where the earlier
    // arithmetic (long double, float products, or the segment from prev - cur) stores a different
    // value; the expected values are the double form's. Inputs found by a search of the two forms.
    {
        // Advance (FUN_00411b40 0x411d9a..0x411dc2): step = speed / 120 in double. The long double
        // form stored 0x1.eb93fep-8 here.
        FunProjectileMotion motion{{0x1.b92ep-5F, 0.0F, 0.0F}, {-0x1.636ep-1F, 0.0F, 0.0F},
                                   0x1.0069p+3F};
        advance_fun_projectile(motion);
        check(motion.position.x == 0x1.eb94p-8F, "advance uses a double step and sum (D-28)");
    }
    {
        // Height gate (FUN_00412ad0 0x412cd2): z - stored ground in double. The float difference
        // rounds up to 0.05 here (0x1.00004ap-7 is the stored ground); the exact one is below it.
        check(fun_projectile_height_gate_open(0x1.d999acp-5F, 0x1.00004ap-7F),
              "height gate subtracts in double (D-28)");
        // 0.1F - 0.05F is 0.05000000074 in both forms: the gate stays closed at the threshold.
        check(!fun_projectile_height_gate_open(0.1F, 0.05F),
              "height gate is closed at 0.05 or more (D-28)");
    }
    {
        // Reflection (FUN_00412ad0 0x412d19..0x412d83): f1, f2 and the normal's y component in
        // double, the reflected y stored as float. The long double form stored -0x1.eccd22p-27.
        const auto reflected = fun_projectile_reflect_direction(-0x1.d7569cp-2F, -0x1.1d7182p-1F,
            {0x1.22cdcp-3F, -0x1.79199ep-1F, 0.0F});
        check(reflected && reflected->x == -0x1.800b4cp-1F && reflected->y == -0x1.eccd24p-27F,
              "reflection uses double intermediates with float stores (D-28)");
        check(!fun_projectile_reflect_direction(0.0F, 0.0F, {1.0F, 0.0F, 0.0F}).has_value(),
              "reflection keeps the shot for a zero-length edge (D-28)");
    }
    {
        // Edge contact (FUN_00412ad0 0x412b0f..0x412c42, 0x412de5..0x412e33): the segment is
        // cur along P = -float(step * dir), with double products and the expiry point
        // cur - (rev * step) * dir. The segment from prev - cur (float) gives rev 0x1.3e1894p-1.
        const auto world = CourseCollisionWorld::from_triangles(
            {{0.0F, 0.0F, 0.0F}, {0.7F, 0.7F, 0.0F}, {-1.0F, 0.2F, 0.0F}},
            {CourseTriangleFace{{0, 1, 2}, {-1, 0, 0}, 2, 0U}}, 4.0F);
        const mcr::formats::AsphaltDuellCoursePoint direction{-0x1.efa27ep-5F, -0x1.ff0fep-1F, 0.0F};
        const mcr::formats::AsphaltDuellCoursePoint current{0x1.affd9p-2F, 0x1.8325c8p-2F, 0.04F};
        const mcr::formats::AsphaltDuellCoursePoint previous{0x1.b4a5d2p-2F, 0x1.cffba4p-2F, 0.04F};
        const auto hit = find_fun_projectile_edge_contact(world, previous, current, direction,
                                                          0x1.33e7dcp-4F, 2);
        check(hit && hit->face_index == 0U && hit->edge_index == 0U &&
              hit->reverse_fraction == 0x1.3e1882p-1F &&
              hit->position.x == 0x1.b2e24ap-2F && hit->position.y == 0x1.b2e24ap-2F,
              "edge contact uses the stepped segment and the double expiry point (D-28)");
    }

    // MCR-13 D-27 (MCR-13-PROJECTILE-SLOT-STATE.md sections 1, 2 and 6): a new shot's first-pass
    // edge gate reads the slot's stored ground. Spawn does not write it, so a never-used slot holds
    // 0 and a reused slot holds the value its last occupant stored; the car's ground is not the seed.
    // Synthetic course: a square floor at height 0.5 whose right edge (x = 10) is a boundary. The car
    // stands on the floor with its muzzle 0.04 above it, one plasma step (0.0375) short of the edge.
    {
        const auto course = CourseCollisionWorld::from_triangles(
            {{-10.0F, -10.0F, 0.5F}, {10.0F, -10.0F, 0.5F}, {10.0F, 10.0F, 0.5F}, {-10.0F, 10.0F, 0.5F}},
            {CourseTriangleFace{{0, 2, 1}, {1, -1, -1}, 0, 0U},
             CourseTriangleFace{{0, 3, 2}, {-1, -1, 0}, 0, 0U}});
        constexpr float half_extent = 0.0892138705F;
        // Plasma (ID 2) reflects from edges and fires straight from the muzzle.
        const auto first_pass_direction_x = [&](FunFrontProjectileWorld& world, float ground_z,
                                                 float pos_z) {
            OriginalVehicleState car{};
            car.car_active = true;
            car.forward_x = 1.0;
            car.forward_y = 0.0;
            car.ground_z = ground_z;
            car.pos_z = pos_z;
            car.pos_x = 0.0;
            const float offset_x = fun_weapon_muzzle(car, half_extent).origin.x;
            car.pos_x = 10.0 - 0.02 - offset_x;
            FunRefillState equipment{};
            equipment.front[0] = {1U, 1U, 1U};
            OriginalVehicleParameters params{};
            world.update(car, params, half_extent, equipment, {true, false, false},
                         {true, false, false});
            return world.shots().size() == 1U ? world.shots()[0].motion.direction.x : 0.0F;
        };
        {
            // Never-used slot 0: the seed is 0, so 0.54 - 0 >= 0.05 closes the gate and the
            // shot is not reflected, although the car's ground is 0.5.
            FunFrontProjectileWorld world(course);
            world.reset({2, -1, -1});
            check(first_pass_direction_x(world, 0.5F, 0.5F) > 0.0F,
                  "fresh slot seeds the edge gate with 0, not the car ground (D-27)");
        }
        {
            // Slot 0 reused: eight cluster fragments on the floor store 0.5 each tick, then expire
            // (lifetime 360) and are removed. The next shot in slot 0 seeds the gate with that
            // stored 0.5, so 0.54 - 0.5 < 0.05 opens it and the car's ground 0 is not used.
            FunFrontProjectileWorld world(course);
            world.reset({-1, -1, -1});
            world.spawn_cluster({-3.0F, 0.0F, 0.54F}, 0U);
            OriginalVehicleState parked{};
            parked.car_active = true;
            parked.forward_x = 1.0;
            parked.pos_x = -8.0;
            parked.pos_z = 0.5;
            parked.ground_z = 0.5;
            OriginalVehicleParameters params{};
            FunRefillState equipment{};
            for (int tick = 0; tick < 361; ++tick)
                world.update(parked, params, half_extent, equipment, {false, false, false},
                             {false, false, false});
            check(world.shots().empty(), "cluster fragments expire after 360 ticks (D-27 setup)");
            world.reset({2, -1, -1});
            check(first_pass_direction_x(world, 0.0F, 0.5F) < 0.0F,
                  "reused slot seeds the edge gate with the stored ground, not the car ground (D-27)");
        }
    }

    if (failures != 0) {
        std::cerr << failures << " projectile owner check(s) failed\n";
        return 1;
    }
    std::cout << "fun projectile owner tests passed\n";
    return 0;
}
