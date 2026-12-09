// Diagnostic for the known round-77 mixed-object ordering divergence.
// Synthetic flat course, prepared mine and repair pickup at the same point.
// This mirrors the live loop's separate rear-then-refill calls; it is not a
// complete replay of the original capture. See MCR-13-REAR-POOL-LIMITS.md.
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/fun_refill_world.hpp"

#include <cstdio>
#include <span>

using namespace mcr::simulation;

int main() {
    const auto course = CourseCollisionWorld::from_triangles(
        {{-10, -10, 0}, {10, -10, 0}, {0, 10, 0}},
        {{{0, 1, 2}, {-1, -1, -1}, 0, 0, 0, 0, 0}}, 15.0F);
    OriginalVehicleState owner{}, victim{};
    owner.car_active = true;
    victim.car_active = true;
    victim.current_health = 20;
    victim.max_health = 60;
    OriginalVehicleParameters params{};
    FunRefillState owner_equipment{}, victim_equipment{};
    owner_equipment.rear_remaining = 1U;

    FunRearMineWorld rear(15.0F);
    auto update = rear.deploy(owner, owner_equipment, 0U, 0, true);
    RearContactTarget target{1U, victim, params, victim_equipment};
    rear.contact_pass(std::span<RearContactTarget>(&target, 1U), update);
    const auto health_after_mine = victim.current_health;

    FunRefillWorld refill(course);
    refill.probe_set_objects({{{{0, 0, 0}, 0U, 0}, 9U}});
    const auto collected = refill.collect(victim, params, victim_equipment);
    std::printf("after_mine=%d contacts=%zu after_armor=%d pickups=%zu\n",
                health_after_mine, update.contacts.size(), victim.current_health, collected.total());
    return update.contacts.size() == 1U && collected.total() == 1U ? 0 : 1;
}
