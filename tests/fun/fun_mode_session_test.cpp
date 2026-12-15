#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_extra.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/fun_weapon_trigger.hpp"
#include "mcr/simulation/fun_projectile.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/fun_emp_state.hpp"
#include "mcr/simulation/fun_combat_attribution.hpp"
#include <cmath>
#include "mcr/app/fun_loadout.hpp"
#include "mcr/simulation/fun_vehicle_lifecycle.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <iostream>

using namespace mcr::simulation;

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) { std::cerr << label << "\n"; ++failures; }
    };
    {
        FunModeSession match({FunMode::deathmatch, FunLimitKind::score, 10, 2U});
        match.record_combat_result(0, 1);
        match.tick();
        check(match.score(0) == 1 && match.attack_bonus(0).ticks == 180 &&
                  match.attack_bonus(0).combo == 1 && match.attack_bonus(1).ticks == 0,
              "credited elimination starts attack bonus for attacker at 180");
        for (int i = 0; i < 4; ++i) match.tick();
        check(match.attack_bonus(0).ticks == 176, "attack bonus counts down once per update");
        match.record_combat_result(0, 1);
        match.tick();
        check(match.attack_bonus(0).ticks == 180 && match.attack_bonus(0).combo == 2,
              "another elimination during the window refreshes the combo");
        for (int i = 0; i < 180; ++i) match.tick();
        check(match.attack_bonus(0).ticks == 0, "attack bonus expires after 180 updates");
        match.record_combat_result(0, 1);
        match.tick();
        check(match.attack_bonus(0).combo == 1, "expired attack combo restarts at one");
        match.reset();
        match.record_combat_result(0, 0);
        check(match.attack_bonus(0).ticks == 0, "self destruction does not start attack bonus");
    }
    {
        mcr::app::VehicleLoadout loadout{};
        const auto stock = mcr::app::fun_vehicle_parameters(0U, loadout);
        const auto expected = OriginalVehicleParameters::from_model_index(0U, 0, 0, 0);
        check(stock.base_accel == expected.base_accel && stock.top_speed == expected.top_speed &&
              stock.max_health == expected.max_health, "Fun stock car uses zero garage upgrades");
        loadout.motor = 1U; loadout.tires = 2U; loadout.armor = 3U;
        const auto upgraded = mcr::app::fun_vehicle_parameters(0U, loadout);
        const auto upgraded_expected = OriginalVehicleParameters::from_model_index(0U, 1, 2, 3);
        check(upgraded.base_accel == upgraded_expected.base_accel &&
              upgraded.top_speed == upgraded_expected.top_speed &&
              upgraded.max_health == upgraded_expected.max_health,
              "Fun car uses selected garage upgrade levels");
        // Original world-41 bought-upgrade run 20261206T190810Z-1924040.
        loadout.tires = 1U; loadout.armor = 1U;
        const auto observed = mcr::app::fun_vehicle_parameters(0U, loadout);
        check(observed.base_accel == 9.409500122070312F &&
              observed.top_speed == 5.849999785423279 && observed.max_health == 80,
              "one of each upgrade matches original bought-car attributes");
    }
    {
        OriginalVehicleState car{};
        car.car_active = true;
        car.forward_x = 1.0;
        car.forward_y = 0.0;
        car.vel_x = 2.0;
        car.pitch = 0.25;
        FunRefillState ammo{};
        ammo.extra_remaining = 2U;
        check(!activate_fun_jumpjet(car, ammo, 1, true) &&
              !activate_fun_jumpjet(car, ammo, 0, false),
              "Jumpjet needs its ID and a sampled action edge");
        car.airborne_flag = 1U;
        check(!activate_fun_jumpjet(car, ammo, 0, true) && ammo.extra_remaining == 2U,
              "airborne Jumpjet does not consume a charge");
        car.airborne_flag = 0U;
        car.emp.mask = 1U;
        check(!activate_fun_jumpjet(car, ammo, 0, true), "EMP suppresses Jumpjet");
        car.emp.mask = 0U;
        const float product = 2.0F * static_cast<float>(std::sin(car.pitch));
        check(activate_fun_jumpjet(car, ammo, 0, true) && ammo.extra_remaining == 1U &&
              car.vel_z == static_cast<double>(product) + static_cast<double>(0.88F),
              "grounded Jumpjet consumes one charge and overwrites vertical velocity");
        car.car_active = false;
        check(!activate_fun_jumpjet(car, ammo, 0, true), "inactive car cannot use Jumpjet");
        car.car_active = true;
        ammo.extra_remaining = 0U;
        check(!activate_fun_jumpjet(car, ammo, 0, true), "empty Jumpjet cannot activate");
    }
    {
        mcr::app::VehicleLoadout loadout{};
        loadout.extra.cell = 3U;
        loadout.extra.level = 3U;
        auto ammo = mcr::app::fun_front_refill_state(loadout);
        OriginalVehicleState car{};
        car.car_active = true;
        check(ammo.extra_remaining == 3U, "nitro garage level initializes charges");
        check(!activate_fun_nitro(car, ammo, 0, true) &&
              !activate_fun_nitro(car, ammo, 1, false), "nitro needs its ID and action edge");
        check(activate_fun_nitro(car, ammo, 1, true) && ammo.extra_remaining == 2U &&
              car.booster_timer == 168 && car.booster_accel == 4.0F,
              "nitro arms the bounded boost and consumes one charge");
        check(!activate_fun_nitro(car, ammo, 1, true) && ammo.extra_remaining == 2U,
              "nitro does not consume charges during an active boost");
        car.booster_timer = 0;
        // FUN_0040aef0 0x40b364..0x40b3b8 (Nitro branch, extra id 1) tests no ground byte
        // +0x7a5; only the Jumpjet branch (0x40b250) requires ground contact.
        car.airborne_flag = 1U;
        check(activate_fun_nitro(car, ammo, 1, true) && ammo.extra_remaining == 1U &&
              car.booster_timer == 168, "airborne nitro activates (no ground gate)");
        car.airborne_flag = 0U;
        car.booster_timer = 0;
        car.emp.mask = 1U;
        check(!activate_fun_nitro(car, ammo, 1, true), "EMP suppresses nitro");
        car.emp.mask = 0U;
        car.car_active = false;
        check(!activate_fun_nitro(car, ammo, 1, true), "inactive vehicle cannot use nitro");
        car.car_active = true;
        ammo.extra_remaining = 0U;
        check(!activate_fun_nitro(car, ammo, 1, true), "empty nitro cannot activate");
        refill_fun_equipment(ammo);
        check(ammo.extra_remaining == 3U, "refill restores nitro capacity");
    }
    {
        // Prepared original 20261206T145849Z-1675683, fun_extra.bin:
        // press edges at 504, 522 and 702, with three initial charges.
        OriginalVehicleState car{};
        car.car_active = true;
        FunRefillState ammo{};
        ammo.extra_remaining = 3U;
        FunRearActionSampler sampler;
        for (std::uint64_t tick = 498; tick <= 702; ++tick) {
            if (car.booster_timer > 0) --car.booster_timer;
            else car.booster_accel = 0.0F;
            const bool held = (tick >= 500 && tick < 510) ||
                              (tick >= 520 && tick < 530) ||
                              (tick >= 700 && tick < 710);
            const bool pressed = sampler.step(tick, held);
            (void)activate_fun_nitro(car, ammo, 1, pressed);
            if (tick == 504 || tick == 522 || tick == 672 || tick == 673 || tick == 702) {
                const auto expected_ammo = tick < 702 ? 2U : 1U;
                const auto expected_timer = tick == 504 || tick == 702 ? 168 :
                                            tick == 522 ? 150 : 0;
                check(ammo.extra_remaining == expected_ammo && car.booster_timer == expected_timer &&
                      car.booster_accel == (tick == 673 ? 0.0F : 4.0F),
                      "nitro prepared original timing sample");
            }
        }
    }
    {
        FunRearActionSampler sampler;
        std::vector<std::uint64_t> fired;
        for (std::uint64_t tick = 498; tick <= 540; ++tick) {
            const bool held = (tick >= 500 && tick < 510) || (tick >= 520 && tick < 530);
            if (sampler.step(tick, held)) fired.push_back(tick);
        }
        check(fired == std::vector<std::uint64_t>{504, 522},
              "rear action samples original prepared input edges at 504 and 522");
        sampler.reset();
        bool fired_between_samples = false;
        for (std::uint64_t tick = 0; tick < 12; ++tick)
            fired_between_samples |= sampler.step(tick, tick >= 1 && tick < 6);
        check(!fired_between_samples, "rear press released between polls is not sampled");
    }
    {
        // MCR-13 round 15 (MCR-13-SPECIAL-ACTIVATION.md section 6.1). FUN_0040aef0 returns while
        // EMP is active, before its edge and before the copy of the latched buttons. A press
        // latched at the EMP polls 504, 510 and 516 (EMP ticks 500..519) is an edge on the
        // first body tick after EMP clears (520), if still held there.
        FunRearActionSampler sampler;
        std::vector<std::uint64_t> fired;
        for (std::uint64_t tick = 498; tick <= 540; ++tick) {
            const bool emp = tick >= 500 && tick < 520;
            const bool held = tick >= 502 && tick < 530;
            if (sampler.step(tick, held, emp)) fired.push_back(tick);
        }
        check(fired == std::vector<std::uint64_t>{520}, "press latched during EMP fires once EMP clears");

        FunRearActionSampler released;
        fired.clear();
        for (std::uint64_t tick = 498; tick <= 540; ++tick) {
            const bool emp = tick >= 500 && tick < 520;
            const bool held = tick >= 502 && tick < 512;
            if (released.step(tick, held, emp)) fired.push_back(tick);
        }
        check(fired.empty(), "press released before EMP clears does not fire");

        FunRearActionSampler before;
        fired.clear();
        for (std::uint64_t tick = 478; tick <= 540; ++tick) {
            const bool emp = tick >= 500 && tick < 520;
            const bool held = tick >= 480 && tick < 530;
            if (before.step(tick, held, emp)) fired.push_back(tick);
        }
        check(fired == std::vector<std::uint64_t>{480}, "press held through EMP is not a new edge at EMP clear");

        // The activation sees the same edge: one Nitro charge, at the first body tick after EMP.
        FunRearActionSampler nitro_sampler;
        OriginalVehicleState car{};
        car.car_active = true;
        FunRefillState ammo{};
        ammo.extra_remaining = 1U;
        std::uint64_t activated_at = 0;
        for (std::uint64_t tick = 498; tick <= 540; ++tick) {
            const bool emp = tick >= 500 && tick < 520;
            car.emp.mask = emp ? 1U : 0U;
            const bool pressed = nitro_sampler.step(tick, tick >= 502 && tick < 530, emp);
            if (activate_fun_nitro(car, ammo, 1, pressed) && activated_at == 0) activated_at = tick;
        }
        check(activated_at == 520 && ammo.extra_remaining == 0U && car.booster_timer == 168,
              "Nitro latched during EMP activates at the first body tick after EMP clears");
    }
    {
        // Original prepared rear ID-0 run 20261206T073234Z-1217302.
        FunRearMineWorld mines;
        OriginalVehicleState owner{};
        owner.pos_x = 5.482646469201176;
        owner.pos_y = -2.4392135366797447;
        owner.contact_state = GroundContactState::on_ground;
        OriginalVehicleParameters params{};
        params.bounding_radius = 0.0452568382F;
        params.aspect_scale = 0.5072847605F;
        FunRefillState equipment{};
        equipment.rear_remaining = 2U;
        const auto first = mines.step(owner, params, equipment, 0, true);
        check(first.charge_consumed && first.mine_created && equipment.rear_remaining == 1U &&
              mines.mines().size() == 1U && mines.mines()[0].lifetime == 0x3fffffff &&
              std::abs(mines.mines()[0].x - 5.482646465F) < 0.000001F &&
              std::abs(mines.mines()[0].y - (-2.439213514F)) < 0.000001F &&
              !mines.mines()[0].owner_separated,
              "rear mine first prepared placement matches original state");
        for (int tick = 505; tick <= 521; ++tick)
            (void)mines.step(owner, params, equipment, 0, false);
        check(mines.mines().size() == 1U && equipment.rear_remaining == 1U,
              "held input without a new sampled edge does not repeat placement");
        const auto second = mines.step(owner, params, equipment, 0, true);
        check(second.mine_created && equipment.rear_remaining == 0U && mines.mines().size() == 2U &&
              mines.mines()[0].lifetime == 1073741805 &&
              mines.mines()[1].lifetime == 1073741823,
              "second rear action matches original charge and object lifetimes");
        check(!mines.step(owner, params, equipment, 0, true).charge_consumed,
              "empty rear slot cannot create another mine");
        owner.pos_x += 0.2;
        (void)mines.step(owner, params, equipment, 0, false);
        check(mines.mines()[0].owner_separated && mines.mines()[1].owner_separated,
              "owner separation arms both mines");
        owner.pos_x -= 0.2;
        const auto contact = mines.step(owner, params, equipment, 0, false);
        check(contact.owner_contacts == 2U && mines.mines().empty(),
              "owner return reports contact after separation");
        mines.reset();
        equipment.rear_remaining = 1U;
        owner.contact_state = GroundContactState::airborne;
        check(!mines.step(owner, params, equipment, 0, true).charge_consumed,
              "airborne driver cannot drop a mine");
        owner.contact_state = GroundContactState::on_ground;
        const auto full = mines.step(owner, params, equipment, 0, true, false);
        check(full.charge_consumed && !full.mine_created && equipment.rear_remaining == 0U,
              "charge consumption precedes a failed object allocation");
    }
    {
        // Prepared original cluster-mine owner contact, 20261206T134842Z-1577076.
        FunRearMineWorld world;
        OriginalVehicleState owner{};
        owner.pos_x = 5.482646469201176;
        owner.pos_y = -2.4392135366797447;
        owner.current_health = 60;
        owner.contact_state = GroundContactState::on_ground;
        OriginalVehicleParameters params{};
        params.bounding_radius = 0.0452568382F;
        params.aspect_scale = 0.5072847605F;
        FunRefillState equipment{};
        equipment.rear_remaining = 2U;
        const auto placed = world.step(owner, params, equipment, 4, true);
        check(placed.mine_created && equipment.rear_remaining == 1U &&
              world.mines()[0].lifetime == 107 && world.mines()[0].z == 0.01F,
              "cluster placement starts the original 108-update countdown");
        for (int tick = 505; tick <= 524; ++tick)
            (void)world.step(owner, params, equipment, 4, false);
        owner.pos_x = static_cast<double>(world.mines()[0].x) + 0.2;
        owner.pos_y = world.mines()[0].y;
        for (int tick = 525; tick <= 539; ++tick)
            (void)world.step(owner, params, equipment, 4, false);
        owner.pos_x = world.mines()[0].x;
        const auto hit = world.step(owner, params, equipment, 4, false);
        check(hit.owner_hits == 1U && owner.current_health == 20 && world.mines().empty() &&
              hit.cluster_expirations.empty(),
              "cluster owner contact applies 40 damage without splitting");
        equipment.rear_remaining = 1U;
        (void)world.step(owner, params, equipment, 4, true);
        for (int tick = 505; tick <= 611; ++tick)
            (void)world.step(owner, params, equipment, 4, false);
        check(world.mines().size() == 1U && world.mines()[0].lifetime == 0,
              "cluster remains active through tick 611");
        const auto expired = world.step(owner, params, equipment, 4, false);
        check(world.mines().empty() && expired.cluster_expirations.size() == 1U,
              "cluster expiration occurs at tick 612");
        const auto course = CourseCollisionWorld::flat_plane(20.0F);
        FunFrontProjectileWorld projectiles(course);
        projectiles.reset({-1, -1, -1});
        projectiles.spawn_cluster(expired.cluster_expirations[0]);
        const auto shots = projectiles.shots();
        check(shots.size() == 8U && shots[0].lifetime == 360 &&
              shots[0].weapon_id == 9 && shots[0].motion.speed == 0.2F &&
              std::abs(shots[0].motion.direction.x - 1.0F) < 1e-7F &&
              std::abs(shots[1].motion.direction.x - 0.70710683F) < 1e-7F &&
              std::abs(shots[2].motion.direction.x - 7.54979e-8F) < 1e-7F &&
              std::abs(shots[6].motion.direction.y + 1.0F) < 1e-7F,
              "cluster emits eight radial ID-9 projectiles at the captured initial speed");
        constexpr std::array<std::array<float, 2U>, 8U> captured_directions{{
            {1.0F, 0.0F}, {0.707106829F, 0.707106769F},
            {7.54979013e-8F, 1.0F}, {-0.707106709F, 0.707106888F},
            {-1.0F, 1.50995803e-7F}, {-0.707106888F, -0.70710665F},
            {-2.26493697e-7F, -1.0F}, {0.70710659F, -0.707106948F}}};
        for (std::size_t i = 0; i < shots.size(); ++i) {
            check(std::abs(shots[i].motion.direction.x - captured_directions[i][0]) < 1e-7F &&
                  std::abs(shots[i].motion.direction.y - captured_directions[i][1]) < 1e-7F &&
                  shots[i].motion.speed == 0.2F && shots[i].lifetime == 360,
                  "cluster direction, speed and lifetime match the original slot at tick 612");
        }
        const auto initial_x = shots[0].motion.position.x;
        owner.pos_x = -10.0;
        owner.pos_y = -10.0;
        projectiles.update(owner, params, 0.09F, equipment,
                           {false, false, false}, {false, false, false});
        check(projectiles.shots().size() == 8U && projectiles.shots()[0].lifetime == 359 &&
              std::abs(projectiles.shots()[0].motion.position.x -
                       (initial_x + 0.2F / 120.0F)) < 1e-6F,
              "cluster projectiles first advance on the next update");
        constexpr std::array<std::array<float, 2U>, 8U> captured_xy{{
            {5.48431301F, -2.43921351F}, {5.48382521F, -2.43803501F},
            {5.48264647F, -2.43754673F}, {5.48146772F, -2.43803501F},
            {5.48097992F, -2.43921351F}, {5.48146772F, -2.44039202F},
            {5.48264647F, -2.44088030F}, {5.48382521F, -2.44039202F}}};
        for (std::size_t i = 0; i < projectiles.shots().size(); ++i) {
            check(std::abs(projectiles.shots()[i].motion.position.x - captured_xy[i][0]) < 1e-6F &&
                  std::abs(projectiles.shots()[i].motion.position.y - captured_xy[i][1]) < 1e-6F &&
                  projectiles.shots()[i].lifetime == 359,
                  "cluster first-step XY and lifetime match the original slot at tick 613");
        }
    }
    {
        // Prepared original EMP-mine run 20261206T133326Z-1559580.
        FunRearMineWorld world;
        OriginalVehicleState owner{};
        owner.pos_x = 5.482646469201176;
        owner.pos_y = -2.4392135366797447;
        owner.forward_x = -2.0510342851735343e-10;
        owner.forward_y = 1.0;
        owner.current_health = 60;
        owner.contact_state = GroundContactState::on_ground;
        OriginalVehicleParameters params{};
        params.bounding_radius = 0.0452568382F;
        params.aspect_scale = 0.5072847605F;
        FunRefillState equipment{};
        equipment.rear_remaining = 2U;
        const auto placed = world.step(owner, params, equipment, 3, true);
        check(placed.mine_created && equipment.rear_remaining == 1U &&
              world.mines()[0].lifetime == 1073741823,
              "prepared EMP mine placement matches original");
        owner.pos_x = static_cast<double>(world.mines()[0].x) + 0.2;
        owner.pos_y = world.mines()[0].y;
        (void)world.step(owner, params, equipment, 3, false);
        owner.pos_x = world.mines()[0].x;
        const auto hit = world.step(owner, params, equipment, 3, false);
        check(hit.owner_hits == 1U && owner.current_health == 50 && world.mines().empty() &&
              owner.emp.mask == 1U && owner.emp.remaining[0] == 360,
              "prepared EMP mine return matches health, removal and electronics");
        check(!world.step(owner, params, equipment, 3, true).charge_consumed &&
              equipment.rear_remaining == 1U, "EMP effect suppresses rear actions");
        owner.emp = {};
        owner.current_health = 60;
        equipment.rear_remaining = 1U;
        equipment.special_remaining = 1U;
        (void)world.step(owner, params, equipment, 3, true);
        owner.pos_x += 0.2;
        (void)world.step(owner, params, equipment, 3, false);
        owner.pos_x = world.mines()[0].x;
        const auto protected_hit = world.step(owner, params, equipment, 3, false);
        check(owner.current_health == 50 && equipment.special_remaining == 0U &&
              owner.emp.mask == 0U && protected_hit.shield_positions.size() == 1U &&
              !owner.fun_shield_block_position,
              "EMP mine damage precedes electronics protection");
    }
    {
        // Prepared original glue run 20261206T085226Z-1329163.
        FunRearMineWorld world;
        OriginalVehicleState owner{};
        owner.pos_x = 5.482646469201176;
        owner.pos_y = -2.4392135366797447;
        owner.current_health = 60;
        owner.contact_state = GroundContactState::on_ground;
        OriginalVehicleParameters params{};
        params.bounding_radius = 0.0452568382F;
        params.aspect_scale = 0.5072847605F;
        FunRefillState equipment{};
        equipment.rear_remaining = 1U;
        const auto placed = world.step(owner, params, equipment, 2, true);
        check(placed.mine_created && equipment.rear_remaining == 0U &&
              world.mines().size() == 1U && world.mines()[0].definition == 2 &&
              world.mines()[0].lifetime == 1073741823,
              "glue action creates one persistent object");
        for (int tick = 505; tick <= 524; ++tick)
            (void)world.step(owner, params, equipment, 2, false);
        owner.pos_x = static_cast<double>(world.mines()[0].x) + 0.2;
        owner.pos_y = world.mines()[0].y;
        (void)world.step(owner, params, equipment, 2, false);
        for (int tick = 526; tick <= 539; ++tick)
            (void)world.step(owner, params, equipment, 2, false);
        owner.pos_x = world.mines()[0].x;
        const auto hit = world.step(owner, params, equipment, 2, false);
        check(hit.owner_contacts == 1U && hit.glue_contact_positions.size() == 1U &&
              owner.glue_active && owner.current_health == 60 && world.mines().size() == 1U &&
              world.mines()[0].lifetime == 1073741787,
              "glue contact sets flag without damage or consumption");
        owner.glue_prev = owner.glue_active;
        owner.glue_active = false;
        const auto overlap = world.step(owner, params, equipment, 2, false);
        check(owner.glue_active && overlap.glue_contact_positions.empty(),
              "continuous glue contact does not repeat sound");
    }
    {
        // Prepared original oil run 20261206T083600Z-1306852.
        FunRearMineWorld world;
        OriginalVehicleState owner{};
        owner.pos_x = 5.482646469201176;
        owner.pos_y = -2.4392135366797447;
        owner.current_health = 60;
        owner.contact_state = GroundContactState::on_ground;
        OriginalVehicleParameters params{};
        params.bounding_radius = 0.0452568382F;
        params.aspect_scale = 0.5072847605F;
        FunRefillState equipment{};
        equipment.rear_remaining = 2U;
        const auto placed = world.step(owner, params, equipment, 1, true);
        check(placed.mine_created && equipment.rear_remaining == 1U &&
              world.mines().size() == 1U && world.mines()[0].definition == 1 &&
              world.mines()[0].lifetime == 1073741823,
              "prepared oil placement matches original count and lifetime");
        for (int tick = 505; tick <= 524; ++tick)
            (void)world.step(owner, params, equipment, 1, false);
        owner.pos_x = static_cast<double>(world.mines()[0].x) + 0.2;
        owner.pos_y = world.mines()[0].y;
        (void)world.step(owner, params, equipment, 1, false);
        for (int tick = 526; tick <= 539; ++tick)
            (void)world.step(owner, params, equipment, 1, false);
        owner.pos_x = world.mines()[0].x;
        const auto contact = world.step(owner, params, equipment, 1, false);
        check(contact.owner_contacts == 1U && contact.owner_hits == 0U &&
              contact.oil_contact_positions.size() == 1U && owner.current_health == 60 &&
              owner.recovery_timer == 180 && world.mines().size() == 1U &&
              world.mines()[0].lifetime == 1073741787,
              "prepared oil return matches recovery, health and persistent object");
        owner.recovery_timer = 179;
        const auto overlap = world.step(owner, params, equipment, 1, false);
        check(owner.recovery_timer == 180 && overlap.oil_contact_positions.empty() &&
              world.mines().size() == 1U, "oil refreshes recovery without repeating sound");
        world.reset();
        equipment.rear_remaining = 2U;
        owner.recovery_timer = 0;
        (void)world.step(owner, params, equipment, 1, true);
        (void)world.step(owner, params, equipment, 1, true);
        owner.pos_x += 0.2;
        (void)world.step(owner, params, equipment, 1, false);
        owner.pos_x = world.mines()[0].x;
        const auto two = world.step(owner, params, equipment, 1, false);
        check(two.oil_contact_positions.size() == 2U && owner.recovery_timer == 180,
              "oil contacts share the previous recovery snapshot");
    }
    {
        // Prepared original self-contact run 20261206T080103Z-1258959.
        FunRearMineWorld mines;
        OriginalVehicleState owner{};
        owner.pos_x = 5.482646469201176;
        owner.pos_y = -2.4392135366797447;
        owner.current_health = 60;
        owner.contact_state = GroundContactState::on_ground;
        OriginalVehicleParameters params{};
        params.bounding_radius = 0.0452568382F;
        params.aspect_scale = 0.5072847605F;
        FunRefillState equipment{};
        equipment.rear_remaining = 1U;
        (void)mines.step(owner, params, equipment, 0, true);
        owner.pos_x = static_cast<double>(mines.mines()[0].x) + 0.2;
        owner.pos_y = mines.mines()[0].y;
        (void)mines.step(owner, params, equipment, 0, false);
        owner.pos_x = mines.mines()[0].x;
        const auto hit = mines.step(owner, params, equipment, 0, false);
        check(hit.owner_contacts == 1U && hit.owner_hits == 1U &&
              owner.current_health == 30 && mines.mines().empty() &&
              std::abs(owner.vel_z - static_cast<double>(0.55F)) < 1e-7,
              "prepared owner return damages and removes standard mine");
        owner.current_health = 60;
        owner.vel_z = 0.0;
        equipment.rear_remaining = 1U;
        equipment.special_remaining = 1U;
        (void)mines.step(owner, params, equipment, 0, true);
        owner.pos_x += 0.2;
        (void)mines.step(owner, params, equipment, 0, false);
        owner.pos_x = mines.mines()[0].x;
        const auto blocked = mines.step(owner, params, equipment, 0, false);
        check(blocked.owner_contacts == 1U && blocked.owner_hits == 0U &&
              blocked.blocked_contacts == 1U && owner.current_health == 60 &&
              equipment.special_remaining == 0U && mines.mines().empty(),
              "protection consumes the mine without applying damage");
    }
    {
        FunModeSession keep_sounds({FunMode::keep_flag, FunLimitKind::score, 10, 1});
        keep_sounds.flag_acquired(0U);
        check(keep_sounds.take_score_events().empty(), "Keep pickup is not a periodic score event");
        for (int i = 0; i < 240; ++i) keep_sounds.tick();
        check(keep_sounds.take_score_events().empty(), "Keep zero counter has no periodic event yet");
        keep_sounds.tick();
        const auto periodic = keep_sounds.take_score_events();
        check(periodic.size() == 1 && periodic[0] == FunScoreEvent::keep_periodic &&
              keep_sounds.take_score_events().empty(), "Keep periodic event is emitted once");
        for (int i = 0; i < 240; ++i) keep_sounds.tick();
        keep_sounds.flag_lost_after_carrier_update();
        const auto loss = keep_sounds.take_score_events();
        check(loss.size() == 1 && loss[0] == FunScoreEvent::keep_periodic,
              "Keep periodic event is retained when loss follows the award");
        keep_sounds.reset();
        check(keep_sounds.take_score_events().empty(), "reset clears pending score events");

        FunModeSession capture_sounds({FunMode::capture_flag, FunLimitKind::score, 10, 1});
        capture_sounds.flag_acquired(0U);
        capture_sounds.flag_captured(0U);
        capture_sounds.flag_captured(0U);
        const auto capture = capture_sounds.take_score_events();
        check(capture.size() == 1 && capture[0] == FunScoreEvent::capture,
              "only a successful capture emits a capture event");
    }
    // Static x86 counter semantics: expiry happens on the update after zero.
    FunEmpState emp;
    check(emp.activate(1U, 360) && !emp.activate(2U, 360), "EMP activation reports only first active bit");
    float throttle = 0.75F, steer = 0.5F;
    emp.apply_controls(throttle, steer);
    check(throttle == -0.75F && steer == -0.5F, "EMP applies control bits in instruction order");
    for (int i = 0; i < 360; ++i) emp.tick();
    check(emp.mask == 6U && emp.remaining[1] == 0, "EMP retains bits at zero");
    emp.tick();
    check(emp.mask == 0U, "EMP clears bits after zero");
    // Original prepared EMP self-hit run 20261205T014719Z-3789477:
    // tick 520 selected bit 1 and initialized its counter to 360.
    check(fun_emp_effect_index(-2.0510342851735343e-10, 0.39949778725014623) == 1U,
          "observed post-hit EMP input maps to bit 1");
    FunEmpState observed_emp;
    (void)observed_emp.activate(1U, 360);
    for (int i = 0; i < 360; ++i) observed_emp.tick();
    check(observed_emp.mask == 2U && observed_emp.remaining[1] == 0,
          "original tick 880 retains bit with zero counter");
    observed_emp.tick();
    check(observed_emp.mask == 0U, "original tick 881 clears EMP bit");
    // Original prepared-state observation: 3 * 4 restores 12 at contact.
    FunRefillState refill{};
    refill.front[0] = {3U, 4U, 0U};
    refill.front[1] = {0xffffffffU, 2U, 7U};
    refill.rear_factor = 3U; refill.rear_multiplier = 5U;
    refill.extra_capacity = 9U; refill.special_capacity = 6U;
    refill_fun_equipment(refill);
    check(refill.front[0].remaining == 12U && refill.front[1].remaining == 0xfffffffeU &&
          refill.front[2].remaining == 0U && refill.rear_remaining == 15U &&
          refill.extra_remaining == 9U && refill.special_remaining == 6U,
          "refill uses original 32-bit arithmetic and copies capacities");
    FunRefillSlot laser_ammo{1U, 1U, 1U};
    FunWeaponTrigger laser{4, -1, 0U};
    check(laser.update(true, true, laser_ammo) == FunWeaponTriggerResult::fired &&
          laser_ammo.remaining == 0U, "laser press consumes original unit");
    check(laser.update(true, false, laser_ammo) == FunWeaponTriggerResult::idle,
          "edge-triggered laser does not repeat while held");
    check(laser.update(true, true, laser_ammo) == FunWeaponTriggerResult::empty,
          "empty laser does not fire");
    FunRefillSlot automatic_ammo{1U, 10U, 2U};
    FunWeaponTrigger automatic{0, 2, 0U};
    check(automatic.update(true, true, automatic_ammo) == FunWeaponTriggerResult::idle &&
          automatic.update(true, false, automatic_ammo) == FunWeaponTriggerResult::fired &&
          automatic.update(true, false, automatic_ammo) == FunWeaponTriggerResult::idle &&
          automatic.update(true, false, automatic_ammo) == FunWeaponTriggerResult::fired,
          "held weapon waits its interval between shots");
    FunProjectileMotion laser_shot{{5.45265F, -2.3F, 0.04F}, {0.0F, 1.0F, 0.0F}, 6.0F};
    for (int i = 0; i < 6; ++i) advance_fun_projectile(laser_shot);
    check(std::abs(laser_shot.position.y - (-2.0F)) < 0.00001F,
          "observed laser movement over six updates");
    // World 41 original Laser: car snapshot and post-update tick 504.
    OriginalVehicleState launch_car{};
    launch_car.pos_x = 5.482646469201176;
    launch_car.pos_y = -2.4392135366797447;
    launch_car.yaw = 1.5707963705062866;
    const auto muzzle = fun_weapon_muzzle(launch_car, 0.0892138705F);
    auto launched = spawn_fun_straight_projectiles(
        muzzle.origin, muzzle.lateral_reference, muzzle.direction, 0.06F, 6.0F, 2U);
    check(launched.size() == 2U, "Laser emits two projectiles");
    if (launched.size() == 2U) {
        advance_fun_projectile(launched[0]);
        advance_fun_projectile(launched[1]);
        check(std::abs(launched[0].position.x - 5.4526463F) < 0.00001F &&
              std::abs(launched[1].position.x - 5.5126467F) < 0.00001F &&
              std::abs(launched[0].position.y + 2.3F) < 0.00001F &&
              std::abs(launched[1].position.y + 2.3F) < 0.00001F,
              "observed Laser launch and first movement");
    }
    check(spawn_fun_straight_projectiles({}, {}, {}, 0.06F, 6.0F, 2U).empty(),
          "projectile launch rejects zero direction");
    const auto* swarmer_definition = fun_front_weapon_definition(5);
    check(swarmer_definition && swarmer_definition->projectile_count == 6U &&
          swarmer_definition->damage == 20 && swarmer_definition->directional_spread &&
          swarmer_definition->maximum_speed == 4.0F && swarmer_definition->acceleration == 5.0F,
          "Swarmer definition follows captured ID-5 fields");
    const auto fan = spawn_fun_straight_projectiles(
        {2.0F, 3.0F, 0.0F}, {2.0F, 4.0F, 0.0F}, {1.0F, 0.0F, 0.0F},
        0.2F, 1.0F, 6U, true);
    check(fan.size() == 6U, "Swarmer creates six projectiles");
    if (fan.size() == 6U) {
        for (std::size_t i = 0; i < fan.size(); ++i) {
            const auto& shot = fan[i];
            const float offset = 0.1F - static_cast<float>(i) * 0.04F;
            check(shot.position.x == 2.0F && shot.position.y == 3.0F &&
                  std::abs(shot.direction.y / shot.direction.x - offset) < 0.000001F &&
                  std::abs(std::hypot(shot.direction.x, shot.direction.y) - 1.0F) < 0.000001F,
                  "Swarmer uses a common origin and six normalized fan directions");
        }
    }
    {
        const auto open_course = CourseCollisionWorld::flat_plane(20.0F);
        FunFrontProjectileWorld swarmer(open_course);
        swarmer.reset({5, -1, -1});
        OriginalVehicleState owner{};
        OriginalVehicleParameters parameters{};
        FunRefillState ammunition{};
        ammunition.front[0] = {1U, 1U, 1U};
        swarmer.update(owner, parameters, 0.0892138705F, ammunition,
                       {true, false, false}, {true, false, false});
        check(ammunition.front[0].remaining == 0U && swarmer.shots().size() == 6U,
              "Swarmer consumes one round and advances six projectiles");
        if (swarmer.shots().size() == 6U) {
            check(swarmer.shots().front().motion.direction.y > 0.0F &&
                  swarmer.shots().back().motion.direction.y < 0.0F &&
                  std::abs(swarmer.shots().front().motion.speed - (1.0F + 5.0F / 120.0F)) < 0.000001F,
                  "Swarmer fan and first acceleration step reach the world simulation");
        }
    }
    const auto* missile_definition = fun_front_weapon_definition(3);
    const auto* homing_definition = fun_front_weapon_definition(1);
    check(homing_definition && homing_definition->maximum_speed == 4.5F &&
          homing_definition->acceleration == 4.5F && homing_definition->damage == 40,
          "homing missile uses captured ID-1 definition");
    {
        const auto open_course = CourseCollisionWorld::flat_plane(20.0F);
        FunFrontProjectileWorld homing(open_course);
        homing.reset({1, -1, -1});
        OriginalVehicleState owner{}, far{}, near{}, behind{};
        far.pos_x = 10.0; far.pos_y = -3.0;
        near.pos_x = 5.0; near.pos_y = 2.0;
        behind.pos_x = -1.0; behind.pos_y = -0.1;
        OriginalVehicleParameters params{};
        FunRefillState ammo{}, target_ammo{};
        ammo.front[0] = {1U, 1U, 1U};
        const std::array targets{
            FunFrontProjectileWorld::Target{&far, &params, &target_ammo, 1U},
            FunFrontProjectileWorld::Target{&near, &params, &target_ammo, 2U},
            FunFrontProjectileWorld::Target{&behind, &params, &target_ammo, 3U}};
        homing.update(owner, params, 0.0892138705F, ammo,
                      {true, false, false}, {true, false, false}, targets);
        check(homing.shots().size() == 1U && homing.shots()[0].motion.direction.y > 0.0F &&
              std::abs(homing.shots()[0].motion.direction.y - std::sin(0.6283184886F / 120.0F)) < 0.000001F,
              "homing missile turns toward nearest active forward target using pre-acceleration speed");
        near.car_active = false;
        homing.update(owner, params, 0.0892138705F, ammo,
                      {false, false, false}, {false, false, false}, targets);
        check(homing.shots().size() == 1U && homing.shots()[0].motion.direction.y < 0.0F,
              "homing ignores inactive and rearward targets and turns toward the remaining target");
    }
    const auto* quantum_definition = fun_front_weapon_definition(7);
    check(quantum_definition && quantum_definition->maximum_speed == 7.0F &&
          quantum_definition->acceleration == 5.0F && quantum_definition->damage == 100 &&
          quantum_definition->lifetime == 720 && quantum_definition->reflects_from_edges &&
          quantum_definition->removes_after_vehicle_hit,
          "Quantumtorpedo preserves the captured ID-7 definition");
    check(missile_definition && missile_definition->maximum_speed == 7.5F &&
          missile_definition->acceleration == 10.0F &&
          missile_definition->projectile_count == 1U && missile_definition->damage == 40 &&
          missile_definition->lifetime == 32767 && missile_definition->spread == 0.0F,
          "Missile definition preserves the captured ID-3 row");
    OriginalVehicleState missile_car{};
    missile_car.yaw = std::atan2(0.8, 0.6);
    missile_car.forward_x = 0.6;
    missile_car.forward_y = 0.8;
    missile_car.vel_x = 0.6;
    missile_car.vel_y = 0.8;
    const auto missile_muzzle = fun_weapon_muzzle(missile_car, 0.0892138705F);
    const auto missile_direction_shot = spawn_fun_straight_projectiles(
        missile_muzzle.origin, missile_muzzle.lateral_reference, missile_muzzle.direction,
        missile_definition->spread, 2.0F, missile_definition->projectile_count);
    check(missile_direction_shot.size() == 1U &&
          std::abs(missile_direction_shot[0].position.x - missile_muzzle.origin.x) < 0.000001F &&
          std::abs(missile_direction_shot[0].position.y - missile_muzzle.origin.y) < 0.000001F &&
          std::abs(missile_direction_shot[0].direction.x - missile_muzzle.direction.x) < 0.000001F &&
          std::abs(missile_direction_shot[0].direction.y - missile_muzzle.direction.y) < 0.000001F,
          "Missile uses the zero-spread straight launch branch");
    // Pinned x86 constructor stores, 0x411425..0x411586, with 53-bit precision.
    // These directions distinguish endpoint spills and the unspilled fan norm.
    const auto precise_fan = spawn_fun_straight_projectiles(
        {-2.5888671875F, 9.003708839416504F, 0.04F},
        {-1.6377204656600952F, 8.694969177246094F, 0.04F},
        {-0.3087393343448639F, -0.95114666223526F, 0.0F},
        0.2F, 3.0F, 6U, true);
    constexpr std::array<std::array<std::uint32_t, 3U>, 6U> precise_directions{{
        {0xbe59aa7bU, 0xbf7a264fU, 0x00000000U},
        {0xbe809fbcU, 0xbf77ca49U, 0x00000000U},
        {0xbe944e1dU, 0xbf75067aU, 0x00000000U},
        {0xbea7c7dfU, 0xbf71dd4cU, 0x00000000U},
        {0xbebaf525U, 0xbf6e529dU, 0x00000000U},
        {0xbecdbf46U, 0xbf6a6baeU, 0x00000000U},
    }};
    check(precise_fan.size() == precise_directions.size(), "Swarmer preserves all six shots");
    if (precise_fan.size() == precise_directions.size()) {
        for (std::size_t i = 0; i < precise_fan.size(); ++i) {
            const auto& shot = precise_fan[i];
            check(std::bit_cast<std::uint32_t>(shot.direction.x) == precise_directions[i][0] &&
                  std::bit_cast<std::uint32_t>(shot.direction.y) == precise_directions[i][1] &&
                  std::bit_cast<std::uint32_t>(shot.direction.z) == precise_directions[i][2],
                  "Swarmer fan matches the original direction bits");
            check(shot.position.x == -2.5888671875F && shot.position.y == 9.003708839416504F &&
                  shot.position.z == 0.04F, "Swarmer fan retains the muzzle origin");
        }
    }
    const auto* disruptor_definition = fun_front_weapon_definition(8);
    check(disruptor_definition && disruptor_definition->maximum_speed == 7.5F &&
          disruptor_definition->acceleration == 10.0F &&
          disruptor_definition->projectile_count == 2U &&
          disruptor_definition->damage == 20 && disruptor_definition->spread == 0.06F &&
          !disruptor_definition->removes_after_vehicle_hit,
          "Disruptor definition preserves the captured ID-8 row and pass-through flag");
    if (disruptor_definition) {
        const auto world = CourseCollisionWorld::flat_plane(20.0F);
        FunFrontProjectileWorld disruptor(world);
        disruptor.reset({8, -1, -1});
        OriginalVehicleState owner{};
        owner.pos_y = -4.0;
        owner.yaw = 1.5707963267948966;
        owner.forward_x = std::cos(owner.yaw);
        owner.forward_y = std::sin(owner.yaw);
        owner.current_health = owner.max_health = 60;
        OriginalVehicleParameters params{};
        params.bounding_radius = 0.005F;
        params.aspect_scale = 1.0F;
        FunRefillState owner_equipment{};
        owner_equipment.front[0] = {1U, 1U, 1U};
        disruptor.update(owner, params, 0.0892138705F, owner_equipment,
                         {true, false, false}, {true, false, false});
        check(owner_equipment.front[0].remaining == 0U && disruptor.shots().size() == 2U &&
              std::abs(disruptor.shots()[0].motion.speed - 1.0833333F) < 0.00001F &&
              disruptor.shots()[0].lifetime == 32766,
              "Disruptor fires two accelerated projectiles and consumes one round");

        OriginalVehicleState first_target = owner;
        first_target.current_health = first_target.max_health = 60;
        OriginalVehicleState second_target = first_target;
        FunRefillState first_equipment{}, second_equipment{};
        const auto prepare_target_on_first_shot = [&](OriginalVehicleState& target) {
            auto next = disruptor.shots()[0].motion;
            next.speed += disruptor.shots()[0].acceleration / fun_projectile_manager_rate;
            if (disruptor.shots()[0].maximum_speed < next.speed)
                next.speed = disruptor.shots()[0].maximum_speed;
            advance_fun_projectile(next);
            const auto& previous = disruptor.shots()[0].motion.position;
            target.pos_x = (previous.x + next.position.x) * 0.5;
            target.pos_y = (previous.y + next.position.y) * 0.5;
            target.pos_z = 0.0;
        };
        prepare_target_on_first_shot(first_target);
        std::array first_targets{FunFrontProjectileWorld::Target{
            &first_target, &params, &first_equipment, 1U}};
        disruptor.update(owner, params, 0.0892138705F, owner_equipment,
                         {false, false, false}, {false, false, false}, first_targets);
        check(first_target.current_health == 40 && disruptor.hits().size() == 1U &&
              disruptor.hits()[0].victim == 1U && disruptor.shots().size() == 2U &&
              (disruptor.shots()[0].hit_participant_mask & 0x02U) != 0U &&
              !disruptor.shots()[0].removes_after_vehicle_hit,
              "Disruptor damages a participant and survives the vehicle hit");

        prepare_target_on_first_shot(first_target);
        first_targets[0].car = &first_target;
        disruptor.update(owner, params, 0.0892138705F, owner_equipment,
                         {false, false, false}, {false, false, false}, first_targets);
        check(first_target.current_health == 40 && disruptor.hits().empty() &&
              disruptor.shots().size() == 2U,
              "Disruptor hit mask prevents repeat damage to the same participant");

        prepare_target_on_first_shot(first_target);
        prepare_target_on_first_shot(second_target);
        std::array next_targets{
            FunFrontProjectileWorld::Target{&second_target, &params, &second_equipment, 2U},
            FunFrontProjectileWorld::Target{&first_target, &params, &first_equipment, 1U}};
        disruptor.update(owner, params, 0.0892138705F, owner_equipment,
                         {false, false, false}, {false, false, false}, next_targets);
        check(first_target.current_health == 40 && second_target.current_health == 40 &&
              disruptor.hits().size() == 1U && disruptor.hits()[0].victim == 2U &&
              (disruptor.shots()[0].hit_participant_mask & 0x06U) == 0x06U &&
              disruptor.shots().size() == 2U,
              "Disruptor passes its prior target and records the next participant hit");
    }
    // Prepared original EMP self-hit: position is shot tick 520; the car XY
    // was placed at tick-519 shot Y + 0.06. Z is the observed 0.03 plane.
    OriginalVehicleState impulse_sample{};
    impulse_sample.pos_x = 5.482646465301514;
    impulse_sample.pos_y = -2.1222217082977295 + 0.06;
    impulse_sample.pos_z = 0.0;
    impulse_sample.forward_x = -2.0510342851735343e-10;
    impulse_sample.grip_state = 1U;
    apply_fun_impact_impulse(impulse_sample,
        {5.482646465301514F, -2.1020827293395996F, 0.029999999329447746F}, 0.5F);
    check(std::abs(impulse_sample.vel_x) < 1e-5 &&
          std::abs(impulse_sample.vel_y - 0.39949778725014623) < 1e-5 &&
          std::abs(impulse_sample.vel_z + 0.30066842847343783) < 1e-5 &&
          impulse_sample.grip_state == 0U &&
          fun_emp_effect_index(impulse_sample.forward_x, impulse_sample.vel_y) == 1U,
          "prepared original EMP impulse matches XYZ velocity and clears grip before bit selection");
    check(fun_emp_effect_index(0.0, 0.0) == 0U &&
          fun_emp_effect_index(0.0, 0.5) == 1U &&
          fun_emp_effect_index(0.0, -0.25) == 2U,
          "EMP index follows truncated low-word selection");
    for (bool shielded : {false, true}) {
        const auto course = CourseCollisionWorld::from_triangles(
            {{-10, -10, 0}, {10, -10, 0}, {0, 10, 0}},
            {{{0, 1, 2}, {-1, -1, -1}, 0, 0, 0, 0, 0}});
        FunFrontProjectileWorld emp_world(course);
        emp_world.reset({6, -1, -1});
        OriginalVehicleState shooter{};
        shooter.pos_z = 0.0; shooter.current_health = 60;
        OriginalVehicleParameters params{};
        params.bounding_radius = 0.005F; params.aspect_scale = 1.0F;
        FunRefillState shooter_equipment{};
        shooter_equipment.front[0] = {1U, 1U, 1U};
        emp_world.update(shooter, params, 0.09F, shooter_equipment,
                         {true, false, false}, {true, false, false});
        check(emp_world.shots().size() == 1U, "EMP launches one shot");
        if (emp_world.shots().empty()) continue;
        auto next = emp_world.shots()[0].motion;
        next.speed += 10.0F / fun_projectile_manager_rate;
        advance_fun_projectile(next);
        OriginalVehicleState victim{};
        victim.current_health = 60;
        victim.pos_x = (emp_world.shots()[0].motion.position.x + next.position.x) * 0.5;
        victim.pos_y = (emp_world.shots()[0].motion.position.y + next.position.y) * 0.5;
        FunRefillState victim_equipment{};
        victim_equipment.special_remaining = shielded ? 1U : 0U;
        std::array targets{FunFrontProjectileWorld::Target{&victim, &params, &victim_equipment, 1U}};
        emp_world.update(shooter, params, 0.09F, shooter_equipment,
                         {false, false, false}, {false, false, false}, targets);
        check(victim.current_health == 50 && victim_equipment.special_remaining == 0U &&
              victim.emp.mask == (shielded ? 0U : 1U),
              "EMP hit applies damage then separately checks electronics protection");
    }
    OriginalVehicleState protected_car{};
    protected_car.current_health = 60;
    protected_car.pos_x = 1.25; protected_car.pos_y = -2.5;
    protected_car.fun_self_damage_penalty = true;
    FunRefillState armor{};
    armor.special_remaining = 1U;
    check(!apply_fun_projectile_damage(protected_car, armor, 20) &&
          protected_car.current_health == 60 && armor.special_remaining == 0U &&
          protected_car.fun_self_damage_penalty && protected_car.fun_shield_block_position &&
          (*protected_car.fun_shield_block_position)[0] == 1.25F &&
          (*protected_car.fun_shield_block_position)[1] == -2.5F,
          "active protection blocks qualifying damage once and records its sound position");
    protected_car.fun_shield_block_position.reset();
    check(apply_fun_projectile_damage(protected_car, armor, 20) &&
          protected_car.current_health == 40 && !protected_car.fun_shield_block_position,
          "subsequent projectile damage reduces health without a shield event");
    armor.special_remaining = 1U;
    check(apply_fun_projectile_damage(protected_car, armor, 15) &&
          protected_car.current_health == 25 && armor.special_remaining == 1U &&
          !protected_car.fun_shield_block_position,
          "damage at lower threshold does not consume protection");
    check(apply_fun_projectile_damage(protected_car, armor, 1000) &&
          protected_car.current_health == -975 && armor.special_remaining == 1U &&
          !protected_car.fun_shield_block_position,
          "damage at upper threshold does not consume protection");
    OriginalVehicleState target{};
    OriginalVehicleParameters target_params{};
    check(original_projectile_vehicle_contact(target, target_params,
        {-0.2F, 0.0F, 0.04F}, {0.2F, 0.0F, 0.04F}),
          "projectile swept segment crosses active vehicle ellipse");
    check(!original_projectile_vehicle_contact(target, target_params,
        {-0.2F, 0.3F, 0.04F}, {0.2F, 0.3F, 0.04F}),
          "projectile swept segment misses vehicle ellipse");
    check(!original_projectile_vehicle_contact(target, target_params,
        {-0.2F, 0.0F, 0.06F}, {0.2F, 0.0F, 0.06F}),
          "projectile above vehicle plane misses");
    target.car_active = false;
    check(!original_projectile_vehicle_contact(target, target_params,
        {-0.2F, 0.0F, 0.04F}, {0.2F, 0.0F, 0.04F}),
          "projectile ignores inactive vehicle");
    // Prepared original self-hit run, post-update tick 520: car XY was
    // injected into its own projectiles, whose previous tick was 519.
    OriginalVehicleState prepared_target{};
    prepared_target.pos_x = 5.482646255493164;
    prepared_target.pos_y = -1.4900004291534423;
    prepared_target.yaw = 1.570796327;
    prepared_target.forward_x = -2.0510342851735343e-10;
    prepared_target.forward_y = 1.0;
    OriginalVehicleParameters prepared_params{};
    prepared_params.bounding_radius = 0.0452568382F;
    prepared_params.aspect_scale = 0.5072847605F;
    for (const float x : {5.4526462555F, 5.5126466751F}) {
        check(original_projectile_vehicle_contact(prepared_target, prepared_params,
            {x, -1.5500004292F, 0.04F}, {x, -1.5000004768F, 0.04F}),
              "prepared original Laser self-hit contact");
    }
    // Machine-gun cadence and damage are statically recovered from the ID-0
    // definition; the original-runtime trajectory comparison is separate.
    const auto gun_world = CourseCollisionWorld::flat_plane(20.0F);
    FunFrontProjectileWorld gun(gun_world);
    gun.reset({0, -1, -1});
    OriginalVehicleState gun_car{};
    OriginalVehicleParameters gun_params{};
    gun_params.bounding_radius = 0.0452568382F;
    gun_params.aspect_scale = 0.5072847605F;
    FunRefillState gun_ammo{};
    gun_ammo.front[0] = {1U, 10U, 10U};
    for (int tick = 1; tick <= 48; ++tick) {
        gun.update(gun_car, gun_params, 0.0892138705F, gun_ammo,
                   {true, false, false}, {tick == 1, false, false});
        if ((tick == 23 && gun_ammo.front[0].remaining != 10U) ||
            (tick == 24 && gun_ammo.front[0].remaining != 9U) ||
            (tick == 47 && gun_ammo.front[0].remaining != 9U) ||
            (tick == 48 && gun_ammo.front[0].remaining != 8U))
            check(false, "machine gun cadence and ammunition");
    }
    check(!gun.shots().empty() && gun.shots().front().damage == 6,
          "machine gun projectile uses definition damage");
    CourseTriangleFace boundary{};
    boundary.vertices = {0, 1, 2};
    boundary.neighbors = {-1, 0, 0};
    boundary.layer = 2;
    const auto edge_world = CourseCollisionWorld::from_triangles(
        {{0.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F}},
        {boundary});
    const auto edge_hit = find_fun_projectile_edge_contact(
        edge_world, {0.5F, -0.1F, 0.04F}, {0.5F, 0.1F, 0.04F}, 2);
    check(edge_hit && std::abs(edge_hit->position.y) < 0.000001F &&
          edge_hit->edge_index == 0U &&
          std::abs(edge_hit->reverse_fraction - 0.5F) < 0.000001F,
          "projectile swept boundary intersection");
    check(!find_fun_projectile_edge_contact(
        edge_world, {0.5F, -0.1F, 0.04F}, {0.5F, 0.1F, 0.04F}, 1),
          "projectile ignores different terrain layer");
    check(!find_fun_projectile_edge_contact(
        edge_world, {0.5F, 0.3F, 0.04F}, {0.5F, 0.6F, 0.04F}, 2),
          "projectile ignores neighboring face edge");
    const auto plasma_world = CourseCollisionWorld::from_triangles(
        {{0.25F, -1.0F, 0.0F}, {0.25F, 1.0F, 0.0F}, {1.0F, 0.0F, 0.0F}},
        {CourseTriangleFace{{0, 1, 2}, {-1, 0, 0}, 0, 0U}}, 4.0F);
    FunFrontProjectileWorld plasma(plasma_world);
    plasma.reset({2, -1, -1});
    OriginalVehicleState plasma_car{};
    OriginalVehicleParameters plasma_params{};
    FunRefillState plasma_ammo{};
    plasma_ammo.front[0] = {1U, 1U, 1U};
    for (int tick = 1; tick <= 6; ++tick) {
        plasma.update(plasma_car, plasma_params, 0.0892138705F, plasma_ammo,
                      {true, false, false}, {tick == 1, false, false});
    }
    check(plasma_ammo.front[0].remaining == 0U && plasma.shots().size() == 1U &&
          plasma.shots()[0].damage == 30 && plasma.shots()[0].reflects_from_edges &&
          plasma.shots()[0].lifetime == 474 &&
          plasma.shots()[0].motion.direction.x < -0.99F &&
          plasma.shots()[0].motion.position.x < 0.25F,
          "Plasma consumes one round and reflects from a boundary edge");
    const auto missile_world = CourseCollisionWorld::flat_plane(20.0F);
    FunFrontProjectileWorld missile(missile_world);
    missile.reset({3, -1, -1});
    OriginalVehicleParameters missile_params{};
    FunRefillState missile_ammo{};
    missile_ammo.front[0] = {1U, 1U, 1U};
    for (int tick = 1; tick <= 6; ++tick) {
        missile.update(missile_car, missile_params, 0.0892138705F, missile_ammo,
                       {true, false, false}, {tick == 1, false, false});
    }
    check(missile_ammo.front[0].remaining == 0U && missile.shots().size() == 1U &&
          std::abs(missile.shots()[0].motion.speed - 2.5F) < 0.00001F &&
          std::abs(missile.shots()[0].motion.direction.x - missile_muzzle.direction.x) < 0.000001F &&
          std::abs(missile.shots()[0].motion.direction.y - missile_muzzle.direction.y) < 0.000001F &&
          missile.shots()[0].maximum_speed == 7.5F &&
          missile.shots()[0].acceleration == 10.0F &&
          missile.shots()[0].damage == 40 && missile.shots()[0].lifetime == 32761,
          "Missile inherits horizontal velocity magnitude, accelerates at 10 per second, and stays bounded");
    for (int tick = 7; tick <= 70; ++tick) {
        missile.update(missile_car, missile_params, 0.0892138705F, missile_ammo,
                       {false, false, false}, {false, false, false});
    }
    check(missile.shots().size() == 1U && missile.shots()[0].motion.speed == 7.5F &&
          missile.shots()[0].lifetime == 32697,
          "Missile acceleration clamps at its captured maximum speed");
    FunFrontProjectileWorld original_missile_trace(missile_world);
    original_missile_trace.reset({3, -1, -1});
    OriginalVehicleState original_missile_car{};
    original_missile_car.pos_x = 5.482646469201176;
    original_missile_car.pos_y = -2.4392135366797447;
    original_missile_car.yaw = 1.5707963705062866;
    original_missile_car.forward_x = std::cos(original_missile_car.yaw);
    original_missile_car.forward_y = std::sin(original_missile_car.yaw);
    // Original +0x738/+0x740 are planar velocity; this captured launch had
    // both zero while its +0x750/+0x758 orientation vector pointed +Y.
    original_missile_car.vel_x = 0.0;
    original_missile_car.vel_y = 0.0;
    {
        FunFrontProjectileWorld solo_homing(missile_world);
        solo_homing.reset({1, -1, -1});
        auto owner = original_missile_car;
        FunRefillState ammo{};
        ammo.front[0] = {1U, 1U, 1U};
        constexpr std::array<float, 7U> expected_y{
            -2.341353893F, -2.332395554F, -2.323124647F, -2.313541412F,
            -2.303645611F, -2.293437243F, -2.282916307F};
        for (std::size_t i = 0; i < expected_y.size(); ++i) {
            solo_homing.update(owner, missile_params, 0.0892138705F, ammo,
                               {true, false, false}, {i == 0U, false, false});
            check(solo_homing.shots().size() == 1U, "solo homing prepared launch count");
            if (solo_homing.shots().size() != 1U) break;
            const auto& shot = solo_homing.shots()[0];
            check(std::abs(shot.motion.position.x - 5.482646465F) < 0.00001F &&
                  std::abs(shot.motion.position.y - expected_y[i]) < 0.00001F &&
                  std::abs(shot.motion.direction.y - 1.0F) < 0.000001F &&
                  std::abs(shot.motion.speed - (1.0375F + static_cast<float>(i) * 0.0375F)) < 0.00001F &&
                  shot.lifetime == 32766 - static_cast<int>(i),
                  "solo homing projectile matches prepared original ticks 504 through 510");
        }
    }
    {
        // Original run 20261205T201519Z-530399 temporarily substitutes these
        // participants only during FUN_00411b40; it is not a natural race.
        FunFrontProjectileWorld guided_homing(missile_world);
        guided_homing.reset({1, -1, -1});
        auto owner = original_missile_car;
        OriginalVehicleState far{}, near{}, behind{};
        far.pos_x = 5.1; far.pos_y = -1.2;
        near.pos_x = 5.8; near.pos_y = -1.8;
        behind.pos_x = 5.48; behind.pos_y = -3.0;
        FunRefillState ammo{}, target_ammo{};
        ammo.front[0] = {1U, 1U, 1U};
        const std::array targets{
            FunFrontProjectileWorld::Target{&far, &missile_params, &target_ammo, 1U},
            FunFrontProjectileWorld::Target{&near, &missile_params, &target_ammo, 2U},
            FunFrontProjectileWorld::Target{&behind, &missile_params, &target_ammo, 3U}};
        // Each row is the original post-call x, y, direction x, direction y,
        // and speed, captured at coordinator ticks 504 through 510.
        constexpr std::array<std::array<float, 5U>, 7U> expected{{
            {5.482691765F, -2.341353893F, 0.005235920F, 0.999986291F, 1.037500024F},
            {5.482787132F, -2.332396030F, 0.010668078F, 0.999943078F, 1.075000048F},
            {5.482938290F, -2.323126316F, 0.016296247F, 0.999867201F, 1.112500072F},
            {5.483150482F, -2.313545227F, 0.022120200F, 0.999755323F, 1.150000095F},
            {5.483428955F, -2.303653240F, 0.028139675F, 0.999603987F, 1.187500119F},
            {5.483779430F, -2.293450832F, 0.034354366F, 0.999409735F, 1.225000143F},
            {5.484208107F, -2.282938719F, 0.040763915F, 0.999168813F, 1.262500167F}}};
        for (std::size_t i = 0; i < expected.size(); ++i) {
            guided_homing.update(owner, missile_params, 0.0892138705F, ammo,
                                 {true, false, false}, {i == 0U, false, false}, targets);
            check(guided_homing.shots().size() == 1U, "synthetic-target homing launch count");
            if (guided_homing.shots().size() != 1U) break;
            const auto& motion = guided_homing.shots()[0].motion;
            check(std::abs(motion.position.x - expected[i][0]) < 0.00001F &&
                  std::abs(motion.position.y - expected[i][1]) < 0.00001F &&
                  std::abs(motion.direction.x - expected[i][2]) < 0.000001F &&
                  std::abs(motion.direction.y - expected[i][3]) < 0.000001F &&
                  std::abs(motion.speed - expected[i][4]) < 0.00001F,
                  "homing matches original synthetic-target ticks 504 through 510");
        }
    }
    {
        FunFrontProjectileWorld original_swarmer_trace(missile_world);
        original_swarmer_trace.reset({5, -1, -1});
        auto owner = original_missile_car;
        FunRefillState ammo{};
        ammo.front[0] = {1U, 1U, 1U};
        constexpr std::array<float, 6U> dx{
            -0.099503666F, -0.059892278F, -0.019996025F,
             0.019995939F, 0.059892189F, 0.099503584F};
        constexpr std::array<float, 6U> dy{
            0.995037198F, 0.998204827F, 0.999800086F,
            0.999800086F, 0.998204827F, 0.995037198F};
        constexpr std::array<float, 6U> x504{
            5.481782913F, 5.482126713F, 5.482472897F,
            5.482820034F, 5.483166218F, 5.483510017F};
        constexpr std::array<float, 6U> y504{
            -2.341362238F, -2.341334581F, -2.341320753F,
            -2.341320753F, -2.341334581F, -2.341362238F};
        constexpr std::array<float, 6U> x510{
            5.475874901F, 5.478570461F, 5.481285572F,
            5.484007359F, 5.486722469F, 5.489418030F};
        constexpr std::array<float, 6U> y510{
            -2.282281876F, -2.282066345F, -2.281957388F,
            -2.281957388F, -2.282066345F, -2.282281876F};
        for (int step = 0; step <= 6; ++step) {
            original_swarmer_trace.update(owner, missile_params, 0.0892138705F, ammo,
                                          {true, false, false}, {step == 0, false, false});
            check(original_swarmer_trace.shots().size() == 6U, "captured Swarmer shot count");
            if (original_swarmer_trace.shots().size() != 6U) break;
            if (step != 0 && step != 6) continue;
            for (std::size_t i = 0; i < 6U; ++i) {
                const auto& shot = original_swarmer_trace.shots()[i];
                check(std::abs(shot.motion.position.x - (step == 0 ? x504[i] : x510[i])) < 0.00001F &&
                      std::abs(shot.motion.position.y - (step == 0 ? y504[i] : y510[i])) < 0.00001F &&
                      std::abs(shot.motion.direction.x - dx[i]) < 0.000001F &&
                      std::abs(shot.motion.direction.y - dy[i]) < 0.000001F &&
                      std::abs(shot.motion.speed - (step == 0 ? 1.041666627F : 1.291666389F)) < 0.00001F &&
                      shot.lifetime == 32766 - step,
                      "prepared original Swarmer samples match native fan and motion");
            }
        }
    }
    {
        FunFrontProjectileWorld swarmer_impact(missile_world);
        swarmer_impact.reset({5, -1, -1});
        auto owner = original_missile_car;
        owner.current_health = 60;
        auto params = missile_params;
        params.bounding_radius = 0.0452568382F;
        params.aspect_scale = 0.5072847605F;
        FunRefillState ammo{};
        ammo.front[0] = {1U, 1U, 1U};
        for (int step = 0; step < 16; ++step)
            swarmer_impact.update(owner, params, 0.0892138705F, ammo,
                                  {true, false, false}, {step == 0, false, false});
        check(swarmer_impact.shots().size() == 6U, "Swarmer prepared impact has six shots");
        if (swarmer_impact.shots().size() == 6U) {
            const auto first = swarmer_impact.shots().front().motion.position;
            owner.pos_x = static_cast<double>(first.x) + 0.03;
            owner.pos_y = static_cast<double>(first.y) + 0.06;
            swarmer_impact.update(owner, params, 0.0892138705F, ammo,
                                  {true, false, false}, {false, false, false});
            FunCombatAttribution attribution(1U);
            attribution.observe(swarmer_impact.hits());
            check(owner.current_health == -60 && swarmer_impact.hits().size() == 6U &&
                  swarmer_impact.shots().empty() && attribution.source(0U) == 0U &&
                  owner.fun_self_damage_penalty,
                  "prepared Swarmer self-hit matches original health, removal and attribution");
        }
    }
    {
        // Original prepared Disruptor self-hit, run 20261206T031102Z-981710.
        FunFrontProjectileWorld disruptor_impact(missile_world);
        disruptor_impact.reset({8, -1, -1});
        auto owner = original_missile_car;
        owner.current_health = 60;
        auto params = missile_params;
        params.bounding_radius = 0.0452568382F;
        params.aspect_scale = 0.5072847605F;
        FunRefillState ammo{};
        ammo.front[0] = {1U, 1U, 1U};
        for (int step = 0; step < 16; ++step)
            disruptor_impact.update(owner, params, 0.0892138705F, ammo,
                                    {true, false, false}, {step == 0, false, false});
        check(disruptor_impact.shots().size() == 2U, "Disruptor prepared impact has two shots");
        if (disruptor_impact.shots().size() == 2U) {
            const auto first = disruptor_impact.shots().front().motion.position;
            owner.pos_x = static_cast<double>(first.x) + 0.03;
            owner.pos_y = static_cast<double>(first.y) + 0.06;
            disruptor_impact.update(owner, params, 0.0892138705F, ammo,
                                    {true, false, false}, {false, false, false});
            FunCombatAttribution attribution(1U);
            attribution.observe(disruptor_impact.hits());
            check(owner.current_health == 20 && disruptor_impact.hits().size() == 2U &&
                  disruptor_impact.shots().size() == 2U && attribution.source(0U) == 0U &&
                  (disruptor_impact.shots()[0].hit_participant_mask & 1U) &&
                  (disruptor_impact.shots()[1].hit_participant_mask & 1U),
                  "prepared Disruptor self-hit matches original health, persistence and attribution");
            disruptor_impact.update(owner, params, 0.0892138705F, ammo,
                                    {true, false, false}, {false, false, false});
            check(owner.current_health == 20 && disruptor_impact.hits().empty() &&
                  disruptor_impact.shots().size() == 2U,
                  "prepared Disruptor shots do not damage the same vehicle twice");
        }
    }
    {
        // Original prepared Missile self-hit, run 20261206T032112Z-993654.
        FunFrontProjectileWorld missile_impact(missile_world);
        missile_impact.reset({3, -1, -1});
        auto owner = original_missile_car;
        owner.current_health = 60;
        auto params = missile_params;
        params.bounding_radius = 0.0452568382F;
        params.aspect_scale = 0.5072847605F;
        FunRefillState ammo{};
        ammo.front[0] = {1U, 1U, 1U};
        for (int step = 0; step < 16; ++step)
            missile_impact.update(owner, params, 0.0892138705F, ammo,
                                  {true, false, false}, {step == 0, false, false});
        check(missile_impact.shots().size() == 1U, "Missile prepared impact has one shot");
        if (missile_impact.shots().size() == 1U) {
            const auto first = missile_impact.shots().front().motion.position;
            owner.pos_x = static_cast<double>(first.x);
            owner.pos_y = static_cast<double>(first.y) + 0.06;
            missile_impact.update(owner, params, 0.0892138705F, ammo,
                                  {true, false, false}, {false, false, false});
            FunCombatAttribution attribution(1U);
            attribution.observe(missile_impact.hits());
            check(owner.current_health == 20 && missile_impact.hits().size() == 1U &&
                  missile_impact.shots().empty() && attribution.source(0U) == 0U,
                  "prepared Missile self-hit matches original damage, removal and source");
        }
    }
    {
        FunFrontProjectileWorld quantum_impact(missile_world);
        quantum_impact.reset({7, -1, -1});
        auto owner = original_missile_car;
        owner.current_health = 60;
        auto params = missile_params;
        params.bounding_radius = 0.0452568382F;
        params.aspect_scale = 0.5072847605F;
        FunRefillState ammo{};
        ammo.front[0] = {1U, 1U, 1U};
        for (int step = 0; step < 16; ++step)
            quantum_impact.update(owner, params, 0.0892138705F, ammo,
                                  {true, false, false}, {step == 0, false, false});
        check(quantum_impact.shots().size() == 1U, "Quantumtorpedo prepared impact has one shot");
        if (quantum_impact.shots().size() == 1U) {
            const auto first = quantum_impact.shots().front().motion.position;
            owner.pos_x = static_cast<double>(first.x);
            owner.pos_y = static_cast<double>(first.y) + 0.06;
            quantum_impact.update(owner, params, 0.0892138705F, ammo,
                                  {true, false, false}, {false, false, false});
            FunCombatAttribution attribution(1U);
            attribution.observe(quantum_impact.hits());
            check(owner.current_health == -40 && quantum_impact.hits().size() == 1U &&
                  quantum_impact.shots().empty() && attribution.source(0U) == 0U &&
                  owner.fun_self_damage_penalty,
                  "prepared Quantumtorpedo self-hit matches original health, removal and source");
        }
    }
    FunRefillState original_missile_ammo{};
    original_missile_ammo.front[0] = {1U, 1U, 1U};
    constexpr std::array<float, 7U> original_missile_y{
        -2.340971947F, -2.331249714F, -2.320832968F, -2.309721947F,
        -2.297916412F, -2.285416365F, -2.272221804F};
    constexpr std::array<float, 7U> original_missile_speed{
        1.083333373F, 1.166666746F, 1.250000119F, 1.333333492F,
        1.416666865F, 1.500000238F, 1.583333611F};
    for (std::size_t sample = 0; sample < original_missile_y.size(); ++sample) {
        const bool fire = sample == 0U;
        original_missile_trace.update(
            original_missile_car, missile_params, 0.0892138705F,
            original_missile_ammo, {true, false, false}, {fire, false, false});
        if (original_missile_trace.shots().size() != 1U) break;
        const auto& shot = original_missile_trace.shots()[0];
        check(std::abs(shot.motion.position.x - 5.482646465F) < 0.00001F &&
              std::abs(shot.motion.position.y - original_missile_y[sample]) < 0.00001F &&
              std::abs(shot.motion.position.z - 0.039999999F) < 0.00001F &&
              std::abs(shot.motion.direction.x - (-4.371138829e-8F)) < 0.000001F &&
              std::abs(shot.motion.direction.y - 1.0F) < 0.000001F &&
              std::abs(shot.motion.speed - original_missile_speed[sample]) < 0.00001F &&
              shot.lifetime == static_cast<std::int16_t>(32766 - sample),
              "ID-3 native samples match original world-41 trace ticks 504-510");
    }
    check(original_missile_ammo.front[0].remaining == 0U,
          "captured ID-3 trace consumes one round on its first sample");
    // Original Streetcruiser ID-8 run 20261205T001501Z-3665569, ticks 504-510.
    FunFrontProjectileWorld original_disruptor_trace(missile_world);
    original_disruptor_trace.reset({8, -1, -1});
    OriginalVehicleState original_disruptor_car{};
    original_disruptor_car.pos_x = 5.482646471856046;
    original_disruptor_car.pos_y = -2.499949872493744;
    original_disruptor_car.yaw = 1.570796327;
    original_disruptor_car.forward_x = -2.0510342851735343e-10;
    original_disruptor_car.forward_y = 1.0;
    FunRefillState original_disruptor_ammo{};
    original_disruptor_ammo.front[0] = {1U, 1U, 1U};
    for (std::size_t sample = 0; sample < original_missile_y.size(); ++sample) {
        original_disruptor_trace.update(
            original_disruptor_car, missile_params, 0.14995020627975464F,
            original_disruptor_ammo, {true, false, false}, {sample == 0U, false, false});
        if (original_disruptor_trace.shots().size() != 2U) {
            check(false, "original ID-8 trace keeps both projectiles");
            break;
        }
        constexpr std::array<float, 2U> original_x{5.452646255F, 5.512646675F};
        for (std::size_t slot = 0; slot < original_x.size(); ++slot) {
            const auto& shot = original_disruptor_trace.shots()[slot];
            check(std::abs(shot.motion.position.x - original_x[slot]) < 0.00001F &&
                  std::abs(shot.motion.position.y - original_missile_y[sample]) < 0.00001F &&
                  std::abs(shot.motion.position.z - 0.04F) < 0.00001F &&
                  std::abs(shot.motion.direction.x - (-4.371138829e-8F)) < 0.000001F &&
                  std::abs(shot.motion.direction.y - 1.0F) < 0.000001F &&
                  std::abs(shot.motion.speed - original_missile_speed[sample]) < 0.00001F &&
                  shot.lifetime == static_cast<std::int16_t>(32766 - sample),
                  "ID-8 native launch samples match both original projectile slots");
        }
    }
    check(original_disruptor_ammo.front[0].remaining == 0U,
          "captured ID-8 trace consumes one round");
    const auto missile_boundary_world = CourseCollisionWorld::from_triangles(
        {{0.25F, -1.0F, 0.0F}, {0.25F, 1.0F, 0.0F}, {1.0F, 0.0F, 0.0F}},
        {CourseTriangleFace{{0, 1, 2}, {-1, 0, 0}, 0, 0U}}, 4.0F);
    FunFrontProjectileWorld boundary_missile(missile_boundary_world);
    boundary_missile.reset({3, -1, -1});
    OriginalVehicleState boundary_missile_car{};
    OriginalVehicleParameters boundary_missile_params{};
    FunRefillState boundary_missile_ammo{};
    boundary_missile_ammo.front[0] = {1U, 1U, 1U};
    int boundary_missile_ticks = 0;
    for (int tick = 1; tick <= 120; ++tick) {
        boundary_missile_ticks = tick;
        boundary_missile.update(
            boundary_missile_car, boundary_missile_params, 0.0892138705F,
            boundary_missile_ammo, {true, false, false},
            {tick == 1, false, false});
        if (boundary_missile.shots().empty()) break;
    }
    check(boundary_missile_ammo.front[0].remaining == 0U &&
          boundary_missile.shots().empty() && boundary_missile_ticks == 13,
          "non-reflecting ID-3 missile expires on first synthetic boundary contact");
    CourseTriangleFace lower{};
    lower.vertices = {0, 1, 2}; lower.layer = 0;
    CourseTriangleFace upper{};
    upper.vertices = {3, 4, 5}; upper.layer = 2;
    const auto layered = CourseCollisionWorld::from_triangles(
        {{0, 0, 0}, {0, 2, 0}, {2, 0, 0},
         {0, 0, 1}, {0, 2, 1}, {2, 0, 1}}, {lower, upper}, 4.0F);
    const auto upper_ground = original_projectile_ground(
        layered, {0.4F, 0.4F, 1.5F}, {0.5F, 0.4F, 1.5F});
    check(upper_ground.layer == 2 && std::abs(upper_ground.height - 1.0F) < 0.00001F &&
          !upper_ground.below_ground, "projectile selects containing upper layer");
    const auto lower_ground = original_projectile_ground(
        layered, {0.4F, 0.4F, 0.5F}, {0.5F, 0.4F, 0.5F});
    check(lower_ground.layer == 0 && std::abs(lower_ground.height) < 0.00001F &&
          !lower_ground.below_ground, "projectile stays below upper layer");
    const auto buried = original_projectile_ground(
        layered, {0.4F, 0.4F, -0.1F}, {0.5F, 0.4F, -0.1F});
    check(buried.layer == 0 && buried.below_ground, "projectile below mesh ground expires");
    const auto fallback = original_projectile_ground(
        layered, {-1.0F, -1.0F, -0.1F}, {-0.9F, -1.0F, -0.1F});
    check(!fallback.layer && fallback.below_ground, "projectile heightfield fallback below ground");
    CourseTriangleFace ramp{};
    ramp.vertices = {0, 1, 2}; ramp.layer = 3;
    const auto ramp_world = CourseCollisionWorld::from_triangles(
        {{0, 0, 0}, {0, 2, 2}, {2, 0, 2}}, {ramp}, 4.0F);
    const auto ramp_ground = original_projectile_ground(
        ramp_world, {0.4F, 0.4F, 1.5F}, {0.5F, 0.4F, 1.5F});
    check(ramp_ground.layer == 3 && std::abs(ramp_ground.height - 0.9F) < 0.00001F &&
          !ramp_ground.below_ground, "projectile interpolates ramp height");
    mcr::app::VehicleLoadout equipped{};
    equipped.front[0] = {0U, 1U}; // Laser, original ID 4.
    equipped.front[1] = {1U, 3U}; // Original ID 0.
    equipped.back = {0U, 3U}; // Standard mine, three charges.
    equipped.special = {1U, 1U}; // Active armor.
    const auto equipment = mcr::app::fun_front_refill_state(equipped);
    check(equipment.front[0].factor == 1U && equipment.front[0].multiplier == 1U &&
          equipment.front[0].remaining == 1U && equipment.front[1].remaining == 30U &&
          equipment.front[2].remaining == 0U && equipment.rear_remaining == 3U &&
          equipment.special_capacity == 1U &&
          equipment.special_remaining == 1U, "loadout maps front ammunition and Active armor");
    auto depleted = equipment;
    depleted.rear_remaining = 0U;
    refill_fun_equipment(depleted);
    check(depleted.rear_remaining == 3U, "Ammo Up restores standard mine charges");
    equipped.back = {1U, 3U};
    check(mcr::app::fun_front_refill_state(equipped).rear_remaining == 3U,
          "loadout maps oil charges");
    equipped.back = {2U, 3U};
    check(mcr::app::fun_front_refill_state(equipped).rear_remaining == 3U,
          "loadout maps glue charges");
    equipped.back = {3U, 3U};
    check(mcr::app::fun_front_refill_state(equipped).rear_remaining == 3U,
          "loadout maps EMP mine charges");
    equipped.back = {4U, 3U};
    check(mcr::app::fun_front_refill_state(equipped).rear_remaining == 3U,
          "loadout maps cluster mine charges");
    {
        const auto course = CourseCollisionWorld::from_triangles(
            {{-10, -10, 0}, {10, -10, 0}, {0, 10, 0}},
            {{{0, 1, 2}, {-1, -1, -1}, 0, 0, 0, 0, 0}});
        FunFrontProjectileWorld weapons(course);
        weapons.reset({4, -1, -1});
        OriginalVehicleState owner{};
        owner.emp.mask = 1U;
        OriginalVehicleParameters params{};
        FunRefillState ammo{};
        ammo.front[0] = {1U, 1U, 1U};
        weapons.update(owner, params, 0.09F, ammo, {true, false, false}, {true, false, false});
        check(ammo.front[0].remaining == 1U && weapons.shots().empty(),
              "active EMP suppresses front actions");
    }
    mcr::app::VehicleLoadout swarmer_loadout{};
    swarmer_loadout.front[0] = {6U, 1U}; // Seventh garage cell, original ID 5.
    const auto swarmer_ids = mcr::app::fun_front_weapon_ids(swarmer_loadout);
    check(swarmer_ids[0] == 5, "Swarmer garage cell reaches the ID-5 projectile path");
    mcr::app::VehicleLoadout homing_loadout{};
    homing_loadout.front[0] = {7U, 1U}; // Eighth garage cell, original ID 1.
    check(mcr::app::fun_front_weapon_ids(homing_loadout)[0] == 1,
          "homing garage cell reaches the ID-1 projectile path");
    FunCombatAttribution attribution(2U);
    OriginalVehicleState penalty_car{};
    penalty_car.current_health = -1;
    record_fun_damage_penalty(penalty_car, 0U, 0U);
    check(penalty_car.fun_self_damage_penalty, "lethal self damage sets penalty latch");
    record_fun_damage_penalty(penalty_car, 1U, 0U);
    check(!penalty_car.fun_self_damage_penalty, "later accepted other-source damage clears penalty latch");
    penalty_car.current_health = 0;
    record_fun_damage_penalty(penalty_car, 0U, 0U);
    check(!penalty_car.fun_self_damage_penalty, "zero health does not set penalty latch");
    FunModeSession combat_match({FunMode::deathmatch, FunLimitKind::score, 10, 2});
    const std::array accepted_hits{FunFrontProjectileWorld::Hit{0U, 1U, false, false}};
    attribution.observe(accepted_hits);
    const std::array blocked_hits{FunFrontProjectileWorld::Hit{1U, 1U, true, false}};
    attribution.observe(blocked_hits);
    check(attribution.source(1U) == 0U, "blocked hit keeps prior damage attribution");
    attribution.observe_self_source(1U);
    check(attribution.source(1U) == 1U, "environmental self source replaces earlier attacker");
    attribution.observe(accepted_hits);
    check(attribution.source(1U) == 0U, "later accepted projectile replaces environmental source");
    attribution.destroyed(1U, combat_match, false);
    check(combat_match.score(0) == 0, "unverified destruction guards cannot award a point");
    attribution.destroyed(1U, combat_match, true);
    check(combat_match.score(0) == 1 && combat_match.combat_result(0, 1) == 1,
          "eligible attributed destruction records the matrix and awards a point");
    const std::array self_hit{FunFrontProjectileWorld::Hit{0U, 0U, false, true}};
    attribution.observe(self_hit);
    check(!combat_match.green() && attribution.self_source_eligible(0U, false) &&
          !attribution.self_source_eligible(0U, true),
          "prepared self destruction is eligible before green unless finish locked");
    attribution.destroyed(0U, combat_match, attribution.self_source_eligible(0U, false));
    check(combat_match.score(0) == 1 && combat_match.combat_result(0, 0) == 1,
          "self destruction records the diagonal without scoring");
    attribution.clear(1U);
    attribution.destroyed(1U, combat_match, true);
    check(!attribution.source(1U) && combat_match.score(0) == 1,
          "respawn clears damage attribution");
    combat_match.reset();
    check(combat_match.combat_result(0, 0) == 0 && combat_match.combat_result(0, 1) == 0,
          "reset clears the combat results matrix");
    FunModeSession timed({FunMode::capture_flag, FunLimitKind::minutes, 1, 1});
    for (int i = 0; i < 359; ++i) timed.tick();
    check(!timed.green() && timed.remaining_ticks() == 7200, "countdown excludes time");
    // The 360th native update corresponds to original coordinator tick 359.
    timed.tick();
    check(timed.green() && timed.remaining_ticks() == 7199, "green starts timer");
    for (int i = 0; i < 7199; ++i) timed.tick();
    check(!timed.finished() && timed.ticks() == 7559 && timed.remaining_ticks() == 0,
          "timer reaches zero at original coordinator tick 7558");
    timed.tick();
    check(timed.finished() && timed.ticks() == 7560 && timed.remaining_ticks() == -1 &&
          timed.score(0) == 0 &&
          timed.finish_runout_remaining() == 600U,
          "natural expiry matches original negative-time tick and starts the result runout");
    for (int i = 0; i < 599; ++i) timed.tick();
    check(!timed.ready_for_results() && timed.finish_runout_remaining() == 1U,
          "timed result runout retains its last update");
    timed.tick();
    check(timed.ready_for_results(), "timed result runout ends after 600 updates");
    timed.credited_elimination(0, 1);
    timed.flagged_destruction_penalty(0);
    timed.tick();
    check(timed.score(0) == 0 && timed.remaining_ticks() == -1, "finished state freezes");
    timed.reset();
    check(!timed.finished() && !timed.green() && timed.ticks() == 0 &&
          timed.remaining_ticks() == 7200, "reset restores timer and countdown");

    FunModeSession native_tie({FunMode::deathmatch, FunLimitKind::minutes, 1, 2});
    for (int i = 0; i < 7560; ++i) native_tie.tick();
    check(native_tie.finished() && native_tie.score(0) == 0 &&
          native_tie.score(1) == 0,
          "native two-participant timer preserves the zero-score tie");

    FunModeSession death({FunMode::deathmatch, FunLimitKind::score, 1, 2});
    death.credited_elimination(0, 0);
    death.tick();
    check(death.score(0) == 0 && !death.finished(), "self attribution does not score");
    death.credited_elimination(0, 1);
    death.tick();
    check(death.score(0) == 1 && death.finished() && !death.ready_for_results() &&
          death.finish_runout_remaining() == 600U, "validated elimination starts original runout");
    death.credited_elimination(0, 1);
    check(death.score(0) == 1, "no score after finish");
    for (int i = 0; i < 599; ++i) death.tick();
    check(!death.ready_for_results() && death.finish_runout_remaining() == 1U,
          "original finish runout remains active before final update");
    death.tick();
    check(death.ready_for_results(), "original finish runout ends after 600 updates");
    death.reset();
    check(!death.finished() && death.score(0) == 0, "score reset");

    FunModeSession capture({FunMode::capture_flag, FunLimitKind::score, 1, 1});
    capture.flag_captured(0);
    capture.tick();
    check(capture.score(0) == 0 && !capture.finished(), "capture needs validated possession");
    capture.flag_acquired(0);
    capture.flag_captured(0);
    capture.tick();
    check(capture.score(0) == 1 && capture.finished() && !capture.carrier(), "capture ends session");
    capture.flag_acquired(0);
    check(!capture.carrier(), "no new carrier after finish");

    FunModeSession keep({FunMode::keep_flag, FunLimitKind::score, 1, 1});
    keep.flag_acquired(0);
    check(keep.score(0) == 1 && keep.carrier() == 0, "keep pickup scores");
    for (int i = 0; i < 240; ++i) keep.tick();
    check(keep.score(0) == 1, "keep waits through 240 updates");
    keep.tick();
    check(keep.score(0) == 2, "keep awards after counter negative");
    // In the drive loop acquisition occurs before tick() in the same update.
    // Prepared original run 20261203T131859Z-1430464 scored at ticks
    // 500, 740, 981. Natural target-guided run
    // 20261203T233211Z-2383912 scored at ticks 829 and 1069; its counter was
    // 239 on pickup, zero at tick 1068, then 240 after the tick-1069 point.
    FunModeSession observed_keep({FunMode::keep_flag, FunLimitKind::score, 10, 1});
    observed_keep.flag_acquired(0);
    observed_keep.tick();
    for (int i = 0; i < 239; ++i) observed_keep.tick();
    check(observed_keep.ticks() == 240U && observed_keep.score(0) == 1,
          "natural Keep trace maps tick 1068 to counter zero without another point");
    observed_keep.tick();
    check(observed_keep.ticks() == 241U && observed_keep.score(0) == 2,
          "natural Keep trace maps tick 1069 to the periodic point");
    for (int i = 0; i < 240; ++i) observed_keep.tick();
    check(observed_keep.score(0) == 2, "keep recurring counter waits 240 updates");
    observed_keep.tick();
    check(observed_keep.score(0) == 3, "keep recurring point after 241 updates");
    keep.flag_lost();
    for (int i = 0; i < 300; ++i) keep.tick();
    check(keep.score(0) == 2 && !keep.carrier(), "loss stops possession scoring");
    keep.reset();
    check(keep.score(0) == 0 && !keep.carrier(), "possession reset");
    // Destruction is the common health<0 branch; no combat event is invented.
    const auto world = CourseCollisionWorld::from_triangles(
        {{0, 0, 0}, {4, 0, 0}, {0, 4, 0}},
        {{{0, 1, 2}, {0, -1, -1}, 0, 0, 7, 0, 0}});
    OriginalVehicleState car;
    car.max_health = car.current_health = 80;
    car.face_id = 7; car.pos_x = 1; car.pos_y = 1; car.yaw = 0.5;
    FunVehicleLifecycle lifecycle(car, world);
    lifecycle.post_step(car);
    // The natural Keep trace 20261204T033223Z-2684979 clears activity at tick
    // 4367 and restores health/activity at tick 4487. This checks the native
    // 120-update timer separately; it does not compare the respawn pose.
    (void)car.emp.activate(1U, 360);
    std::uint8_t protection = 1U;
    car.current_health = -1; car.vel_x = 9;
    lifecycle.post_step(car, &protection);
    check(!car.car_active && car.respawn_timer == 120 && car.emp.mask == 0U &&
          protection == 0U, "destruction clears protection and electronics mask");
    protection = 1U;
    lifecycle.post_step(car, &protection);
    check(protection == 1U, "inactive car does not repeat destruction cleanup");
    for (int i = 0; i < 119; ++i)
        check(!lifecycle.pre_step(car), "destroyed waits for timer");
    check(lifecycle.pre_step(car) && car.car_active && car.current_health == 80 &&
          car.pos_x == 1 && car.pos_y == 1 && car.pos_z == static_cast<double>(0.2F) &&
          car.vel_x == 0 && car.yaw == 0.5 && car.emp.mask == 0U,
          "valid face respawns in place and clears electronics mask");
    car.face_id = -1; car.current_health = -1; lifecycle.post_step(car);
    for (int i = 0; i < 120; ++i) (void)lifecycle.pre_step(car);
    check(car.car_active && car.pos_x == 2 && car.pos_y == 0 &&
          car.pos_z == static_cast<double>(0.2F), "lost face respawns at reachable edge midpoint");
    {
        // Natural original Keep run 20261204T033223Z-2684979. The trace
        // reports the same XY and face 6 at inactive tick 4486 and the
        // active tick 4487; Z at 4487 already includes a physics update.
        OriginalVehicleState observed;
        observed.pos_x = -1.3385523914709043;
        observed.pos_y = 1.4387597289789884;
        observed.pos_z = 0.0;
        observed.face_id = 6;
        observed.car_active = false;
        observed.respawn_timer = 1;
        observed.max_health = 60;
        observed.current_health = -7;
        FunVehicleLifecycle sampled_lifecycle(observed, world);
        check(sampled_lifecycle.pre_step(observed) && observed.car_active &&
              observed.current_health == 60 && observed.face_id == 6 &&
              observed.pos_x == -1.3385523914709043 &&
              observed.pos_y == 1.4387597289789884 &&
              observed.pos_z == static_cast<double>(0.2F),
              "sampled Keep respawn preserves observed XY and applies static lift");
    }
    {
        // Natural two-participant Deathmatch Missile kill from isolated original
        // run 20261206T204933Z-2050161 (world 41, zero state injection):
        // Shot #1 at t=558 hits P1 at t=569 (hp 60 -> 20, source 0);
        // Shot #2 at t=576 hits P1 at t=581 (hp 20 -> -20, active 0, score 0 -> 1);
        // P1 respawns 120 updates later at t=701 (hp 60, active 1).
        const auto flat_world = CourseCollisionWorld::from_triangles(
            {{3.0, -4.0, 0.0}, {7.0, -4.0, 0.0}, {7.0, 0.0, 0.0}, {3.0, 0.0, 0.0}},
            {{{0, 1, 2}, {-1, -1, 1}, 0, 0, 0, 0, 0},
             {{0, 2, 3}, {0, -1, -1}, 0, 0, 0, 0, 0}});
        FunFrontProjectileWorld duel_proj(flat_world);
        duel_proj.reset({3, -1, -1});
        FunModeSession duel_session({FunMode::deathmatch, FunLimitKind::score, 10, 2});
        FunCombatAttribution duel_attr(2U);
        OriginalVehicleParameters p_params = OriginalVehicleParameters::from_model_index(0U, 0U, 0U, 0U);
        OriginalVehicleState p0{};
        p0.car_active = true;
        p0.max_health = p0.current_health = 60;
        p0.pos_x = 5.277206556;
        p0.pos_y = -2.642268910;
        p0.yaw = 2.793570763;
        p0.forward_x = -0.940049164;
        p0.forward_y = 0.341038956;
        p0.speed = 1.784020066;
        p0.vel_x = p0.forward_x * p0.speed;
        p0.vel_y = p0.forward_y * p0.speed;
        OriginalVehicleState p1{};
        p1.car_active = true;
        p1.max_health = p1.current_health = 60;
        p1.face_id = 0;
        p1.pos_x = 4.852646355;
        p1.pos_y = -2.439213537;
        p1.yaw = 1.570796327;
        p1.forward_x = -2.0510342851735343e-10;
        p1.forward_y = 1.0;
        FunVehicleLifecycle p1_lifecycle(p1, flat_world);
        p1_lifecycle.post_step(p1);
        FunRefillState p0_ammo{};
        p0_ammo.front[0] = {2U, 1U, 2U};
        FunRefillState p1_ammo{};
        const float model0_extent = 0.0892138705F;
        std::array targets{FunFrontProjectileWorld::Target{&p1, &p_params, &p1_ammo, 1U}};
        for (int step = 0; step < 12; ++step) {
            duel_proj.update(
                p0, p_params, model0_extent, p0_ammo, {step == 0, false, false},
                {step == 0, false, false}, targets);
            duel_attr.observe(duel_proj.hits());
            if (step == 0) {
                check(p0_ammo.front[0].remaining == 1U && duel_proj.shots().size() == 1U &&
                      std::abs(duel_proj.shots()[0].motion.speed - 2.8673534F) < 0.001F,
                      "natural duel shot #1 launches with expected Missile speed");
            }
            if (duel_proj.shots().empty()) break;
        }
        check(p1.current_health == 20 && p1.car_active && duel_attr.source(1U) == 0U &&
              duel_session.score(0) == 0,
              "natural duel shot #1 reduces P1 health 60 -> 20 with source 0");
        p0.pos_x = 5.056843133;
        p0.pos_y = -2.563407366;
        p0.yaw = 2.748893572;
        p0.forward_x = -0.923879533;
        p0.forward_y = 0.382683432;
        p0.speed = 1.401652336;
        p0.vel_x = p0.forward_x * p0.speed;
        p0.vel_y = p0.forward_y * p0.speed;
        p1.pos_x = 4.843250703;
        p1.pos_y = -2.399091452;
        // Advance past weapon cooldown before shot #2.
        for (int cd = 0; cd < 8; ++cd) {
            duel_proj.update(p0, p_params, model0_extent, p0_ammo,
                             {false, false, false}, {false, false, false}, targets);
        }
        for (int step = 0; step < 8; ++step) {
            duel_proj.update(
                p0, p_params, model0_extent, p0_ammo, {step == 0, false, false},
                {step == 0, false, false}, targets);
            duel_attr.observe(duel_proj.hits());
            if (p1.current_health <= 0) break;
        }
        p1_lifecycle.post_step(p1);
        duel_attr.destroyed(1U, duel_session, true);
        check(p1.current_health == -20 && !p1.car_active && p1.respawn_timer == 120 &&
              duel_attr.source(1U) == 0U && duel_session.score(0) == 1 &&
              duel_session.combat_result(0, 1) == 1,
              "natural duel shot #2 destroys P1 (-20 HP), attributes source 0, and scores 1");
        for (int i = 0; i < 119; ++i)
            check(!p1_lifecycle.pre_step(p1), "natural duel victim waits 120 updates before respawn");
        check(p1_lifecycle.pre_step(p1) && p1.car_active && p1.current_health == 60 &&
              p1.pos_z == static_cast<double>(0.2F),
              "natural duel victim respawns at update 120 with full health");
    }
    {
        // Natural 2P Deathmatch ID-4 Laser kill regression (Capture #5, run 20261207T010353Z-2318028):
        // Level-3 Laser fires twin 20-damage parallel beams per trigger pull; two aligned shots
        // step P1 health 60 -> 20 -> -20, credit P0 score 1 and combat[0][1]=1, and respawn in 120 updates.
        const auto flat_world = CourseCollisionWorld::from_triangles(
            {{3.0, -4.0, 0.0}, {7.0, -4.0, 0.0}, {7.0, 0.0, 0.0}, {3.0, 0.0, 0.0}},
            {{{0, 1, 2}, {-1, -1, 1}, 0, 0, 0, 0, 0},
             {{0, 2, 3}, {0, -1, -1}, 0, 0, 0, 0, 0}});
        const auto p_params = OriginalVehicleParameters::from_model_index(0U, 0U, 0U, 0U);
        const float model0_extent = 0.09F;
        OriginalVehicleState p0{};
        p0.car_active = true;
        p0.pos_x = 5.360;
        p0.pos_y = -2.677;
        p0.pos_z = 0.0;
        p0.forward_x = -0.906;
        p0.forward_y = 0.423;
        p0.yaw = std::atan2(p0.forward_y, p0.forward_x);
        OriginalVehicleState p1{};
        p1.car_active = true;
        p1.max_health = p1.current_health = 60;
        p1.face_id = 0;
        p1.pos_x = 4.853;
        p1.pos_y = -2.439;
        p1.pos_z = 0.0;
        p1.forward_x = 0.0;
        p1.forward_y = 1.0;
        p1.yaw = std::atan2(p1.forward_y, p1.forward_x);

        FunModeSession duel_session({FunMode::deathmatch, FunLimitKind::score, 5, 2});
        FunCombatAttribution duel_attr(2U);
        FunVehicleLifecycle p1_lifecycle(p1, flat_world);
        FunFrontProjectileWorld duel_proj(flat_world);
        duel_proj.reset({4, -1, -1});
        FunRefillState p0_ammo{};
        p0_ammo.front[0] = {3U, 1U, 3U};
        FunRefillState p1_ammo{};
        std::array targets{FunFrontProjectileWorld::Target{&p1, &p_params, &p1_ammo, 1U}};

        duel_attr.clear(1U);
        // Trigger pull #1: twin 20-damage beams step P1 60 -> 20 HP.
        for (int step = 0; step < 18 && p1.current_health > 20; ++step) {
            duel_proj.update(
                p0, p_params, model0_extent, p0_ammo, {step == 0, false, false},
                {step == 0, false, false}, targets);
            duel_attr.observe(duel_proj.hits());
        }
        check(p1.current_health == 20 && p1.car_active && duel_attr.source(1U) == 0U &&
              p0_ammo.front[0].remaining == 2U,
              "natural Laser shot #1 steps P1 health 60 -> 20 and consumes 1 round");

        // Advance past weapon cooldown (matches 18-tick interval in original capture).
        for (int cd = 0; cd < 18; ++cd) {
            duel_proj.update(p0, p_params, model0_extent, p0_ammo,
                             {false, false, false}, {false, false, false}, targets);
        }
        // Trigger pull #2: twin 20-damage beams step P1 20 -> -20 HP and trigger destruction.
        for (int step = 0; step < 18 && p1.current_health >= 0; ++step) {
            duel_proj.update(
                p0, p_params, model0_extent, p0_ammo, {step == 0, false, false},
                {step == 0, false, false}, targets);
            duel_attr.observe(duel_proj.hits());
        }
        p1_lifecycle.post_step(p1);
        duel_attr.destroyed(1U, duel_session, true);
        check(p1.current_health == -20 && !p1.car_active && p1.respawn_timer == 120 &&
              duel_attr.source(1U) == 0U && duel_session.score(0) == 1 &&
              duel_session.combat_result(0, 1) == 1 && p0_ammo.front[0].remaining == 1U,
              "natural Laser shot #2 destroys P1 (-20 HP), attributes source 0, and scores 1");
        for (int i = 0; i < 119; ++i)
            check(!p1_lifecycle.pre_step(p1), "natural Laser victim waits 120 updates before respawn");
        check(p1_lifecycle.pre_step(p1) && p1.car_active && p1.current_health == 60 &&
              p1.pos_z == static_cast<double>(0.2F),
              "natural Laser victim respawns at update 120 with full health");
    }
    {
        // Consecutive-session and mode-switch cleanup: Deathmatch -> CTF -> Keep -> Restart
        // must leave zero stale score, combat matrix, carrier, projectile, rear mine, or attribution state.
        const auto flat_world = CourseCollisionWorld::from_triangles(
            {{3.0, -4.0, 0.0}, {7.0, -4.0, 0.0}, {7.0, 0.0, 0.0}, {3.0, 0.0, 0.0}},
            {{{0, 1, 2}, {-1, -1, 1}, 0, 0, 0, 0, 0},
             {{0, 2, 3}, {0, -1, -1}, 0, 0, 0, 0, 0}});
        FunModeSession session({FunMode::deathmatch, FunLimitKind::score, 5, 2});
        FunCombatAttribution attr(2U);
        FunFrontProjectileWorld proj(flat_world);
        FunRearMineWorld mines;
        proj.reset({3, -1, -1});
        mines.reset();

        attr.observe_self_source(1U);
        attr.destroyed(1U, session, true);
        OriginalVehicleState car{};
        car.car_active = true;
        car.pos_x = 5.0;
        car.pos_y = -2.0;
        car.forward_x = 1.0;
        const auto params = OriginalVehicleParameters::from_model_index(0U, 0U, 0U, 0U);
        FunRefillState ammo{};
        ammo.front[0] = {1U, 1U, 2U};
        ammo.rear_factor = 1U;
        ammo.rear_multiplier = 1U;
        ammo.rear_remaining = 1U;
        proj.update(car, params, 0.09F, ammo, {true, false, false}, {true, false, false});
        (void)mines.step(car, params, ammo, 0, true);
        check(!proj.shots().empty() && !mines.mines().empty() && session.score(1) == 0 &&
              session.combat_result(1, 1) == 1 && attr.source(1U) == 1U,
              "consecutive-session fixture populates DM combat, projectile, and mine state");

        // Switch to CTF (1 participant, minutes limit).
        session = FunModeSession({FunMode::capture_flag, FunLimitKind::minutes, 1, 1});
        attr.clear(0U);
        attr.clear(1U);
        proj.reset({-1, -1, -1});
        mines.reset();
        check(session.mode() == FunMode::capture_flag && session.score(0) == 0 &&
              session.combat_result(0, 0) == 0 && !session.carrier() && !session.finished() &&
              session.remaining_ticks() == 7200 && proj.shots().empty() && mines.mines().empty() &&
              !attr.source(1U),
              "switching Deathmatch -> CTF clears all prior session, projectile, mine, and attribution state");

        // Score in Keep, then restart Keep cleanly.
        session = FunModeSession({FunMode::keep_flag, FunLimitKind::score, 10, 1});
        session.flag_acquired(0U);
        for (int i = 0; i < 241; ++i) session.tick();
        check(session.score(0) == 2 && session.carrier() == std::optional<std::size_t>{0U},
              "Keep session accumulates carrier points before restart");
        session.reset();
        check(session.score(0) == 0 && !session.carrier() && session.ticks() == 0U &&
              !session.finished(),
              "restarting Keep session clears score, carrier, and tick state");
    }
    {
        // Two-participant Deathmatch cycle through the session rules, validated
        // attribution (FunCombatAttribution) and the vehicle destroy/respawn path
        // (FunVehicleLifecycle). Hits are direct fixtures, not projectile physics.
        // Score limit 2. Result: P0 = 2 points, 3 eliminations, 2 self-destructions;
        // P1 = 1 point, 1 elimination, 0 self-destructions.
        const auto world = CourseCollisionWorld::flat_plane(20.0F);
        FunModeSession dm({FunMode::deathmatch, FunLimitKind::score, 2, 2});
        FunCombatAttribution attr(2U);
        OriginalVehicleState car0{}, car1{};
        car0.car_active = car1.car_active = true;
        car0.max_health = car0.current_health = 60;
        car1.max_health = car1.current_health = 60;
        FunVehicleLifecycle life0(car0, world);
        FunVehicleLifecycle life1(car1, world);
        for (int i = 0; i < 360; ++i) dm.tick();
        check(dm.green(), "two-participant Deathmatch reaches green before combat");

        // Destroys `car` with a validated attacker and records the elimination.
        const auto kill = [&](std::uint8_t attacker, std::uint8_t victim,
                              FunVehicleLifecycle& life, OriginalVehicleState& car) {
            const std::array hit{FunFrontProjectileWorld::Hit{attacker, victim, false, false}};
            attr.observe(hit);
            car.current_health = -20;
            life.post_step(car);
            attr.destroyed(victim, dm, true);
            attr.clear(victim);
        };
        // Respawn takes 120 updates: 119 inactive updates, then active at full health.
        const auto wait_respawn = [&](FunVehicleLifecycle& life, OriginalVehicleState& car) {
            for (int i = 0; i < 120; ++i) {
                dm.tick();
                check(life.pre_step(car) == (i == 119), "Deathmatch respawn takes 120 updates");
            }
            check(car.car_active && car.current_health == 60, "respawned car has full health");
        };

        // A: P0 eliminates P1. Only the attacker scores.
        kill(0U, 1U, life1, car1);
        dm.tick();
        check(dm.score(0) == 1 && dm.score(1) == 0 && dm.combat_result(0, 1) == 1 &&
              !dm.finished(), "kill credits the attacker only");
        wait_respawn(life1, car1);

        // B: P1 eliminates P0.
        kill(1U, 0U, life0, car0);
        dm.tick();
        check(dm.score(0) == 1 && dm.score(1) == 1 && dm.combat_result(1, 0) == 1,
              "reverse kill credits participant 1");
        wait_respawn(life0, car0);

        // C: P0 self-destructs with the penalty latch set. The drive loop applies
        // the penalty before recording the self-result, so the point is removed
        // and no point is awarded for the self-destruction.
        attr.observe_self_source(0U);
        car0.fun_self_damage_penalty = true;
        car0.current_health = -1;
        life0.post_step(car0);
        attr.finalize_destruction(0U, car0, dm, attr.self_source_eligible(0U, false));
        check(!car0.fun_self_damage_penalty, "the destruction pass consumes the penalty latch");
        attr.clear(0U);
        dm.tick();
        check(dm.score(0) == 0 && dm.combat_result(0, 0) == 1 && dm.score(1) == 1,
              "self-destruction with penalty removes one point and scores nothing");
        wait_respawn(life0, car0);

        // D: self-destruction at zero score. The penalty floor holds at zero.
        attr.observe_self_source(0U);
        car0.current_health = -1;
        life0.post_step(car0);
        car0.fun_self_damage_penalty = true;
        attr.finalize_destruction(0U, car0, dm, attr.self_source_eligible(0U, false));
        attr.clear(0U);
        dm.tick();
        check(dm.score(0) == 0 && dm.combat_result(0, 0) == 2 && dm.score(1) == 1,
              "penalty floor keeps a zero score at zero");
        wait_respawn(life0, car0);

        // E: P0 reaches the score limit with two more kills.
        kill(0U, 1U, life1, car1);
        dm.tick();
        check(dm.score(0) == 1 && !dm.finished(), "second P0 kill is below the limit");
        wait_respawn(life1, car1);
        kill(0U, 1U, life1, car1);
        check(dm.score(0) == 2 && !dm.finished(), "limit is evaluated on the update, not at the kill");
        dm.tick();
        check(dm.finished() && !dm.ready_for_results() && dm.finish_runout_remaining() == 600U,
              "score limit ends the match and starts the 600-update runout");
        dm.record_combat_result(0U, 1U);
        dm.credited_elimination(1U, 0U);
        check(dm.score(0) == 2 && dm.score(1) == 1 && dm.combat_result(0, 1) == 3,
              "events after the finish do not score or enter the matrix");

        const auto order = dm.standings();
        check(order.size() == 2U && order[0].participant == 0U && order[0].rank == 1U &&
              order[0].score == 2 && order[0].eliminations == 3 &&
              order[0].self_destructions == 2 && order[1].participant == 1U &&
              order[1].rank == 2U && order[1].score == 1 && order[1].eliminations == 1 &&
              order[1].self_destructions == 0,
              "standings rank the two-participant duel by score with attributed counts");

        for (int i = 0; i < 599; ++i) dm.tick();
        check(!dm.ready_for_results() && dm.finish_runout_remaining() == 1U,
              "Deathmatch runout keeps its last update before results");
        dm.tick();
        check(dm.ready_for_results(), "Deathmatch runout ends after 600 updates");
    }
    {
        // Tie handling. Equal scores keep participant order and receive distinct
        // positional ranks; this is the implemented rule, NOT verified against
        // original tie behaviour (see FunModeSession::standings).
        FunModeSession tie({FunMode::deathmatch, FunLimitKind::score, 2, 2});
        tie.record_combat_result(0U, 1U);
        tie.record_combat_result(1U, 0U);
        tie.record_combat_result(0U, 1U);
        tie.record_combat_result(1U, 0U);
        tie.tick();
        const auto order = tie.standings();
        check(tie.finished() && tie.score(0) == 2 && tie.score(1) == 2,
              "simultaneous equal scores reach the limit in one update");
        check(order[0].participant == 0U && order[0].rank == 1U &&
              order[1].participant == 1U && order[1].rank == 2U,
              "equal-score tie keeps participant index order (inferred, unverified)");

        // Three participants: strict ordering by score, equal keys stay in index order.
        FunModeSession three({FunMode::deathmatch, FunLimitKind::score, 10, 3});
        three.record_combat_result(0U, 2U);
        three.record_combat_result(1U, 0U);
        three.record_combat_result(2U, 1U);
        three.record_combat_result(2U, 0U);
        three.tick();
        const auto ranked = three.standings();
        check(ranked.at(0).eliminations_by_rank == std::vector<int>{0, 1, 1} &&
                  ranked.at(1).eliminations_by_rank == std::vector<int>{1, 0, 0} &&
                  ranked.at(2).eliminations_by_rank == std::vector<int>{0, 1, 0},
              "Deathmatch matrix uses the same order on both axes");
        // Scores are P0=1, P1=1, P2=2; P2 eliminated twice.
        check(ranked.size() == 3U && ranked[0].participant == 2U && ranked[0].score == 2 &&
              ranked[0].eliminations == 2 && ranked[1].participant == 0U &&
              ranked[2].participant == 1U && ranked[0].rank == 1U && ranked[1].rank == 2U &&
              ranked[2].rank == 3U && ranked[1].score == 1 && ranked[2].score == 1,
              "three-participant standings order by score with index order for equal scores");

        // Timed zero-point finish: both participants score zero.
        FunModeSession timed_zero({FunMode::deathmatch, FunLimitKind::minutes, 1, 2});
        for (int i = 0; i < 7560; ++i) timed_zero.tick();
        const auto zero_order = timed_zero.standings();
        check(timed_zero.finished() && zero_order[0].participant == 0U &&
              zero_order[0].score == 0 && zero_order[1].score == 0,
              "zero-point timed finish produces ordered standings");

        // Solo: one row, rank 1, with the self-result on the diagonal.
        FunModeSession solo({FunMode::deathmatch, FunLimitKind::score, 5, 1});
        solo.record_combat_result(0U, 0U);
        const auto solo_rows = solo.standings();
        check(solo_rows.size() == 1U && solo_rows[0].rank == 1U &&
                  solo_rows[0].eliminations_by_rank == std::vector<int>{-1} &&
                  solo_rows[0].total() == -1 && solo_rows[0].self_destructions == 1 &&
                  solo_rows[0].eliminations == 0 && solo_rows[0].score == 0,
              "solo standings contain one row with rank 1");
    }
    return failures == 0 ? 0 : 1;
}
