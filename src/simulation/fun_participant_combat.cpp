#include "mcr/simulation/fun_participant_combat.hpp"

#include <stdexcept>
#include <utility>

namespace mcr::simulation {

FunExtraFrontHost::Hosted::Hosted(const CourseCollisionWorld& course, FunExtraFrontSpec source)
    : spec(std::move(source)),
      car(spec.car),
      equipment(spec.equipment),
      front(course) {
    front.reset(spec.front_weapon_ids, spec.id);
}

FunExtraFrontHost::FunExtraFrontHost(const CourseCollisionWorld& course,
                                     std::vector<FunExtraFrontSpec> specs) {
    for (std::size_t i = 0; i < specs.size(); ++i) {
        const auto& spec = specs[i];
        if (spec.id == 0U)
            throw std::invalid_argument("extra front host: participant id 0 is the local car");
        for (std::size_t j = 0; j < i; ++j) {
            if (specs[j].id == spec.id)
                throw std::invalid_argument("extra front host: participant ids must be unique");
        }
        bool any_front = false;
        for (const auto weapon_id : spec.front_weapon_ids) {
            if (weapon_id < 0) continue;
            if (!fun_front_weapon_definition(weapon_id))
                throw std::invalid_argument("extra front host: unknown front weapon id");
            any_front = true;
        }
        if (any_front && !(spec.muzzle_half_extent > 0.0F))
            throw std::invalid_argument("extra front host: muzzle_half_extent must be set for shooters");
    }
    hosted_.reserve(specs.size());
    for (auto& spec : specs) hosted_.emplace_back(course, std::move(spec));
}

void FunExtraFrontHost::step(std::span<const FunFrontProjectileWorld::Target> local_targets) {
    for (std::size_t i = 0; i < hosted_.size(); ++i) {
        auto& shooter = hosted_[i];
        std::array<bool, 3U> held{};
        if (updates_ < shooter.spec.fire_script.size())
            held = shooter.spec.fire_script[static_cast<std::size_t>(updates_)];

        std::vector<FunFrontProjectileWorld::Target> targets(local_targets.begin(), local_targets.end());
        for (std::size_t j = 0; j < hosted_.size(); ++j) {
            if (j == i) continue;
            auto& other = hosted_[j];
            if (!other.car.car_active) continue;
            targets.push_back({&other.car, &other.spec.params, &other.equipment, other.spec.id});
        }
        shooter.front.update_scripted(shooter.car, shooter.spec.params,
                                      shooter.spec.muzzle_half_extent, shooter.equipment, held,
                                      targets);
    }
    ++updates_;
}

const FunExtraFrontSpec& FunExtraFrontHost::spec(std::size_t index) const {
    return hosted_.at(index).spec;
}

const OriginalVehicleState& FunExtraFrontHost::car(std::size_t index) const {
    return hosted_.at(index).car;
}

const FunRefillState& FunExtraFrontHost::equipment(std::size_t index) const {
    return hosted_.at(index).equipment;
}

const FunParticipantFrontCombat& FunExtraFrontHost::front(std::size_t index) const {
    return hosted_.at(index).front;
}

std::span<const FunFrontProjectileWorld::Hit> FunExtraFrontHost::hits(std::size_t index) const {
    return hosted_.at(index).front.world().hits();
}

} // namespace mcr::simulation
