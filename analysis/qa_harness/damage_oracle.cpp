// Controlled, two-driver Deathmatch trials. No position, hit outcome,
// attribution or score is imported from the original execution.
#include "mcr/simulation/fun_combat_attribution.hpp"
#include "mcr/simulation/fun_course_objects.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/fun_vehicle_lifecycle.hpp"

#include <array>
#include <iostream>
#include <stdexcept>

using namespace mcr::simulation;

namespace {

void hit_hazard(OriginalVehicleState& car, FunRefillState& inventory) {
    FunObjectClock clock;
    FunRearMineWorld rear(10.0F, nullptr, &clock);
    std::array<CourseHazard, 1> hazards{};
    hazards.front().record_type = 2;
    hazards.front().x = -9.0F;
    car.pos_x = -9.0;
    car.pos_y = car.pos_z = 0.0;
    FunCourseObjectRegistry objects;
    std::uint32_t seed = 1;
    if (!objects.allocate(hazards, clock, seed)) throw std::runtime_error("hazard setup failed");
    const auto entries = objects.pass_entries(clock, 10.0F);
    OriginalVehicleParameters params{};
    std::array<RearContactTarget, 1> targets{{{0, car, params, inventory}}};
    FunRearMineWorld::Update update;
    rear.contact_pass(targets, update, nullptr, nullptr, nullptr, nullptr, entries);
}

void trial(int delay, int amount, int health, int charge, int hazard) {
    OriginalVehicleState car{};
    car.fun_self_index = 0;
    car.car_active = true;
    car.current_health = health;
    FunCombatAttribution credit(2);
    FunModeSession session({FunMode::deathmatch, FunLimitKind::score, 10, 2});
    session.probe_set_deathmatch_point(0);
    FunRefillState inventory{};
    inventory.special_remaining = static_cast<std::uint8_t>(charge);
    const auto hit = [&](int points, int source) {
        if (apply_fun_projectile_damage(car, inventory, points)) {
            record_fun_damage_penalty(car, source, car.fun_self_index);
            credit.observe_attacker(0, source);
        }
    };
    hit(1, 1);
    for (int i = 0; i < delay; ++i) advance_fun_damage_clock(car);
    const int before = car.fun_recent_damage_ticks;
    if (hazard) {
        hit_hazard(car, inventory);
        credit.observe_vehicle_self_damage(0, car);
    } else {
        hit(amount, fun_barrier_damage_source(car));
    }
    const bool penalty = car.fun_self_damage_penalty;
    const auto world = CourseCollisionWorld::from_triangles({}, {});
    FunVehicleLifecycle lifecycle(car, world);
    lifecycle.post_step(car, &inventory.special_remaining);
    if (!car.car_active) credit.finalize_destruction(0, car, session, true);
    std::cout << delay << ' ' << amount << ' ' << health << ' ' << charge << ' ' << hazard
              << ' ' << before << ' ' << car.current_health << ' ' << car.fun_last_damage_source
              << ' ' << car.fun_recent_damage_ticks << ' ' << +inventory.special_remaining
              << ' ' << penalty << ' ' << car.hazard_cooldown << ' ' << !car.car_active
              << ' ' << session.score(0) << ' ' << session.score(1)
              << ' ' << session.combat_result(0, 0) << ' ' << session.combat_result(1, 0) << '\n';
}

} // namespace

int main() try {
    int delay, amount, health, charge, hazard;
    while (std::cin >> delay) {
        if (!(std::cin >> amount >> health >> charge >> hazard) || delay < 1 || delay > 41 ||
            amount < 1 || amount > 1000 || health < 1 || health > 1001 ||
            (charge != 0 && charge != 1) || (hazard != 0 && (hazard != 1 || amount != 20)))
            throw std::runtime_error("invalid damage trial");
        trial(delay, amount, health, charge, hazard);
    }
    return std::cin.eof() && std::cout ? 0 : 2;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 2;
}
