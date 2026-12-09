// Round-77 mixed-object diagnostic: a newer repair pickup and an older mine
// share a position. This synthetic fixture exercises the live shared contact
// pass; it is not a full replay of the prepared original race capture.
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
    owner.car_active = victim.car_active = true;
    victim.current_health = 20;
    victim.max_health = 60;
    OriginalVehicleParameters params{};
    FunRefillState owner_equipment{}, victim_equipment{};
    owner_equipment.rear_remaining = 1U;
    FunObjectClock clock;
    FunRearMineWorld rear(15.0F, nullptr, &clock);
    FunRefillWorld refill(course, &clock);
    auto update = rear.deploy(owner, owner_equipment, 0U, 0, true);
    refill.probe_set_objects({{{{0, 0, 0}, 0U, 0}, 9U}});
    RearContactTarget target{1U, victim, params, victim_equipment};
    FunRefillWorld::Collected collected;
    rear.contact_pass(std::span<RearContactTarget>(&target, 1U), update, &refill, &collected);
    std::printf("health=%d mine_contacts=%zu pickups=%zu\n",
                victim.current_health, update.contacts.size(), collected.total());
    return victim.current_health == 30 && update.contacts.size() == 1U && collected.armor == 1U ? 0 : 1;
}
