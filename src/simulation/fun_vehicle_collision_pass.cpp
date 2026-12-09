#include "mcr/simulation/fun_vehicle_collision_pass.hpp"

#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/vehicle_collision.hpp"

#include <algorithm>
#include <numeric>
#include <set>
#include <stdexcept>

namespace mcr::simulation {
namespace {

// Same mapping as CombatScenario's collision_body(): the forward unit vector
// stands in for the cos/sin heading, and the alive flag is the car_active gate.
VehicleCollisionBody collision_body(const FunCollisionMember& member) {
    const OriginalVehicleState& car = *member.car;
    VehicleCollisionBody body;
    body.pos_x = car.pos_x;
    body.pos_y = car.pos_y;
    body.pos_z = car.pos_z;
    body.vel_x = car.vel_x;
    body.vel_y = car.vel_y;
    body.yaw = car.yaw;
    body.cos_yaw = car.forward_x;
    body.sin_yaw = car.forward_y;
    body.extents = member.inputs.extents;
    body.nominal_mass = member.inputs.mass;
    body.participant = static_cast<std::int32_t>(member.id);
    body.alive = car.car_active;
    body.grip = car.grip_state != 0U;
    body.ram_booster = car.fun_ram_booster_source;
    body.geometry_dirty = true;
    return body;
}

void write_back(OriginalVehicleState& car, const VehicleCollisionBody& body) {
    car.pos_x = body.pos_x;
    car.pos_y = body.pos_y;
    car.vel_x = body.vel_x;
    car.vel_y = body.vel_y;
    car.yaw = body.yaw;
    if (!body.grip) car.grip_state = 0U;
}

} // namespace

FunVehicleCollisionReport resolve_fun_vehicle_collisions(std::span<FunCollisionMember> members,
                                                         FunCombatAttribution& combat) {
    std::set<std::uint8_t> seen;
    for (const auto& member : members) {
        if (member.car == nullptr || member.equipment == nullptr)
            throw std::invalid_argument("fun collision pass: member needs a car and equipment");
        if (!seen.insert(member.id).second)
            throw std::invalid_argument("fun collision pass: participant ids must be unique");
        if (!member.inputs.valid())
            throw std::invalid_argument("fun collision pass: collision inputs need mass > 0 and min < max");
    }

    // Pair order follows the participant ids, as the coordinator's pair loop does.
    std::vector<std::size_t> order(members.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::sort(order.begin(), order.end(),
              [&](std::size_t a, std::size_t b) { return members[a].id < members[b].id; });

    FunVehicleCollisionReport report;
    for (std::size_t i = 1; i < order.size(); ++i) {
        for (std::size_t j = 0; j < i; ++j) {
            auto& first = members[order[i]];   // `this`: the higher id
            auto& second = members[order[j]];  // the other car
            ++report.pairs_tested;

            VehicleCollisionBody first_body = collision_body(first);
            VehicleCollisionBody second_body = collision_body(second);
            const VehicleCollisionResult result = resolve_vehicle_collision(first_body, second_body);
            write_back(*first.car, first_body);
            write_back(*second.car, second_body);
            if (!result.contact) continue;
            ++report.contacts;

            for (std::size_t k = 0; k < result.damage_count; ++k) {
                const auto& request = result.damage[k];
                FunCollisionMember& victim = request.victim == 0U ? first : second;
                const FunCollisionMember& source = request.victim == 0U ? second : first;
                const bool applied = apply_fun_projectile_damage(*victim.car, *victim.equipment,
                                                                 request.amount, false);
                report.damage.push_back({victim.id, source.id, request.amount, !applied});
                if (!applied)
                    report.cues.push_back({FunVehicleCollisionCue::Kind::shield,
                        {static_cast<float>(victim.car->pos_x), static_cast<float>(victim.car->pos_y)}, 0});
                if (applied) {
                    record_fun_damage_penalty(*victim.car, static_cast<std::int32_t>(source.id),
                                              static_cast<std::int32_t>(victim.id));
                    combat.observe_attacker(victim.id, source.id);
                }
            }

            if (result.effect) {
                report.sparks.push_back({{result.effect->x, result.effect->y}, result.effect->intensity});
                report.cues.push_back({FunVehicleCollisionCue::Kind::spark,
                    {result.effect->x, result.effect->y}, result.effect->intensity});
            }
        }
    }
    return report;
}

} // namespace mcr::simulation
