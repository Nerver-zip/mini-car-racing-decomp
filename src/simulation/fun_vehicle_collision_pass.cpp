#include "mcr/simulation/fun_vehicle_collision_pass.hpp"

#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/vehicle_collision.hpp"

#include <algorithm>
#include <numeric>
#include <set>
#include <stdexcept>

namespace mcr::simulation {
namespace {

// The forward unit vector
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
    body.alive = car.car_active && car.barrier_pose == BarrierPose::valid;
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

FunVehicleCollisionReport step_fun_vehicles(
    const CourseCollisionWorld& world, std::span<const FunVehicleUpdate> drivers,
    bool collisions, FunCombatAttribution& combat, FunVehicleObserver observer, void* context,
    std::uint32_t* cosmetic_rng, FunCosmeticObserver cosmetics) {
    std::array<FunCollisionMember, 8> members{};
    if (drivers.empty() || drivers.size() > members.size())
        throw std::invalid_argument("Fun vehicle count outside 1..8");
    for (std::size_t i = 0; i < drivers.size(); ++i) {
        const auto& member = drivers[i].member;
        if (!member.car || member.id != i ||
            (collisions && (!member.equipment || !member.inputs.valid())))
            throw std::invalid_argument("invalid Fun vehicle roster or collision body");
        members[i] = member;
    }
    const auto observe = [&](FunVehiclePhase phase, const FunCollisionMember& member) {
        if (observer) observer(context, phase, member.id, *member.car);
    };
    const auto protection = [](const FunCollisionMember& m) {
        return m.equipment ? &m.equipment->special_remaining : nullptr;
    };

    // FUN_004201b0: all dynamics precede the pair pass at 0x4202a0,
    // followed by ground and barrier responses at 0x420306.
    for (const auto& d : drivers) {
        if (d.motion == FunMotion::inactive && d.advance_inactive_clock) {
            if (sample_controls(d.poll, d.member.car->tick))
                latch_original_vehicle_controls(*d.member.car, d.input);
            apply_original_finish_lock(*d.member.car);
        }
        if (d.motion == FunMotion::drive &&
            !step_original_vehicle_motion(*d.member.car, d.input, d.parameters, world, d.poll,
                                          protection(d.member)))
            throw std::runtime_error("Fun vehicle motion rejected state");
        observe(FunVehiclePhase::motion, d.member);
    }
    FunVehicleCollisionReport report;
    if (collisions)
        report = resolve_fun_vehicle_collisions(std::span(members).first(drivers.size()), combat);
    if (observer)
        for (const auto& d : drivers) observe(FunVehiclePhase::pairs, d.member);

    for (const auto& d : drivers) {
        // When a shared cosmetic stream is supplied, the barrier pass uses it
        // for the cooldown at 0x409b50. The solo path retains its local stream.
        auto& spark_rng = d.member.car->collision_spark_rng;
        if (cosmetic_rng) spark_rng = *cosmetic_rng;
        if (d.motion == FunMotion::drive || d.motion == FunMotion::contact_only) {
            step_original_vehicle_contact(*d.member.car, d.parameters, world, d.skid_marks, d.smoke,
                                          protection(d.member), 4U * d.member.id, d.wheels);
        } else if (d.motion == FunMotion::inactive) {
            if (!step_inactive_original_barriers(*d.member.car, d.parameters, world, protection(d.member)))
                throw std::runtime_error("inactive Fun barrier pass rejected state");
            if (d.advance_inactive_clock) ++d.member.car->tick;
        }
        if (cosmetic_rng && *cosmetic_rng != spark_rng) {
            cosmetics.observe(FunCosmeticDraw::barrier_spark, *cosmetic_rng, spark_rng);
            *cosmetic_rng = spark_rng;
        }
        observe(FunVehiclePhase::contact, d.member);
    }
    return report;
}

} // namespace mcr::simulation
