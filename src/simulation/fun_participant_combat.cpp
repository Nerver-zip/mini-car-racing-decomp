#include "mcr/simulation/fun_participant_combat.hpp"

#include <stdexcept>
#include <utility>

namespace mcr::simulation {

void validate_extra_front_layout(std::span<const FunExtraFrontSpec> specs,
                                 std::size_t qa_count, std::size_t participants) {
    if (participants != 1U + qa_count + specs.size())
        throw std::invalid_argument("extra front layout: participant count must be 1 + qa + hosted");
    for (const auto& spec : specs) {
        if (spec.id <= qa_count || spec.id >= participants)
            throw std::invalid_argument(
                "extra front layout: hosted ids must follow the owner and the QA participants");
    }
}

FunExtraFrontHost::Hosted::Hosted(const CourseCollisionWorld& course, FunExtraFrontSpec source)
    : spec(std::move(source)),
      car(spec.car),
      equipment(spec.equipment),
      lifecycle(spec.car, course),
      front(course) {
    // A hosted specification may have been copied from a car at another pose.
    car.wheel_positions_valid = false;
    car.fun_self_index = spec.id;
    front.reset(spec.front_weapon_ids, spec.id);
}

FunExtraFrontHost::FunExtraFrontHost(const CourseCollisionWorld& course,
                                     std::vector<FunExtraFrontSpec> specs)
    : course_(course) {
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
        if (spec.rear_weapon_id < -1 || spec.rear_weapon_id > 4)
            throw std::invalid_argument("extra front host: rear weapon id must be -1 or 0..4");
        if (spec.live_fire && !spec.fire_script.empty())
            throw std::invalid_argument("extra front host: a live-fire spec takes no fire script");
    }
    hosted_.reserve(specs.size());
    for (auto& spec : specs) hosted_.emplace_back(course, std::move(spec));
}

bool FunExtraFrontHost::hosts(std::uint8_t id) const noexcept {
    for (const auto& hosted : hosted_)
        if (hosted.spec.id == id) return true;
    return false;
}

std::size_t FunExtraFrontHost::pre_step(FunCombatAttribution& combat) {
    std::size_t respawned = 0U;
    for (auto& hosted : hosted_) {
        const bool was_active = hosted.car.car_active;
        (void)hosted.lifecycle.pre_step(hosted.car);
        if (!was_active && hosted.car.car_active) {
            combat.clear(hosted.spec.id);
            hosted.low_health.clear();
            hosted.car.wheel_positions_valid = false;
            ++respawned;
        }
    }
    return respawned;
}

void FunExtraFrontHost::append_vehicle_updates(std::vector<FunVehicleUpdate>& out) {
    const auto index = vehicle_updates_++;
    for (auto& hosted : hosted_) {
        const auto& spec = hosted.spec;
        OriginalVehicleInput input{};
        if (inputs_enabled_ && index < spec.drive_script.size())
            input = spec.drive_script[static_cast<std::size_t>(index)];
        const auto motion = spec.drive_script.empty() ? FunMotion::fixed :
            hosted.car.car_active ? FunMotion::drive : FunMotion::inactive;
        out.push_back({{spec.id, &hosted.car, &hosted.equipment, spec.collision.value_or(FunCollisionInputs{})},
                       spec.params, input, motion, nullptr, nullptr, true});
    }
}

void FunExtraFrontHost::step_vehicle_motion() {
    const std::uint64_t index = vehicle_updates_++;
    for (auto& hosted : hosted_) {
        hosted.vehicle_phase = Hosted::VehiclePhase::none;
        if (hosted.spec.drive_script.empty()) continue;
        OriginalVehicleInput input{};
        if (inputs_enabled_ && index < hosted.spec.drive_script.size())
            input = hosted.spec.drive_script[static_cast<std::size_t>(index)];
        if (hosted.car.car_active) {
            if (!step_original_vehicle_motion(hosted.car, input, hosted.spec.params, course_, true,
                                              &hosted.equipment.special_remaining))
                throw std::runtime_error("extra front host: original physics rejected a fixed step");
            hosted.vehicle_phase = Hosted::VehiclePhase::stepped;
        } else {
            hosted.vehicle_phase = Hosted::VehiclePhase::inactive;
        }
    }
}

void FunExtraFrontHost::step_vehicle_contact() {
    for (auto& hosted : hosted_) {
        const auto phase = hosted.vehicle_phase;
        hosted.vehicle_phase = Hosted::VehiclePhase::none;
        if (phase == Hosted::VehiclePhase::stepped) {
            step_original_vehicle_contact(hosted.car, hosted.spec.params, course_, nullptr, nullptr,
                                          &hosted.equipment.special_remaining);
        } else if (phase == Hosted::VehiclePhase::inactive &&
                   !step_inactive_original_barriers(hosted.car, hosted.spec.params, course_,
                                                    &hosted.equipment.special_remaining)) {
            throw std::runtime_error("extra front host: inactive barrier pass rejected state");
        }
    }
}

void FunExtraFrontHost::step_vehicles() {
    step_vehicle_motion();
    step_vehicle_contact();
}

void FunExtraFrontHost::append_collision_members(std::vector<FunCollisionMember>& out) {
    for (auto& hosted : hosted_) {
        FunCollisionMember member;
        member.id = hosted.spec.id;
        member.car = &hosted.car;
        member.equipment = &hosted.equipment;
        member.inputs = hosted.spec.collision.value_or(FunCollisionInputs{});
        out.push_back(member);
    }
}

void FunExtraFrontHost::append_targets(std::vector<FunFrontProjectileWorld::Target>& out) {
    for (auto& hosted : hosted_) {
        if (hosted.car.car_active)
            out.push_back({&hosted.car, &hosted.spec.params, &hosted.equipment, hosted.spec.id});
    }
}

void FunExtraFrontHost::deploy_rear(FunRearMineWorld& rear, FunRearMineWorld::Update& update) {
    for (auto& hosted : hosted_) {
        if (hosted.spec.rear_weapon_id < 0) continue;
        const bool held = inputs_enabled_ && updates_ < hosted.spec.rear_script.size() &&
                          hosted.spec.rear_script[static_cast<std::size_t>(updates_)];
        const bool pressed = hosted.rear_sampler.step(updates_, held, hosted.car.emp.mask != 0U);
        const auto deployed = rear.deploy(hosted.car, hosted.equipment, hosted.spec.id,
                                          hosted.spec.rear_weapon_id, pressed);
        update.charge_consumed = update.charge_consumed || deployed.charge_consumed;
        update.mine_created = update.mine_created || deployed.mine_created;
    }
}

void FunExtraFrontHost::append_rear_targets(std::vector<RearContactTarget>& out) {
    for (unsigned id = 1U; id < 8U; ++id)
        for (auto& hosted : hosted_)
            if (hosted.spec.id == id)
                out.push_back({hosted.spec.id, hosted.car, hosted.spec.params, hosted.equipment, &hosted.low_health});
}

void FunExtraFrontHost::append_refill_targets(std::vector<FunRefillWorld::Target>& out) {
    // Specifications need not be supplied in participant order.
    for (unsigned id = 1U; id < 8U; ++id)
        for (auto& hosted : hosted_)
            if (hosted.spec.id == id)
                out.push_back({hosted.spec.id, hosted.car, hosted.spec.params,
                               hosted.equipment, &hosted.low_health});
}

bool FunExtraFrontHost::queue_cluster(std::uint8_t deployer, const std::array<float, 3U>& position) {
    for (auto& hosted : hosted_) {
        if (hosted.spec.id != deployer) continue;
        hosted.pending_clusters.push_back(position);
        return true;
    }
    return false;
}

bool FunExtraFrontHost::spawn_cluster_after_update(std::uint8_t deployer,
                                                    const std::array<float, 3U>& position) {
    for (auto& hosted : hosted_) {
        if (hosted.spec.id != deployer) continue;
        hosted.front.world().spawn_cluster(position, deployer);
        return true;
    }
    return false;
}

void FunExtraFrontHost::set_live_fire(std::size_t index, const std::array<bool, 3U>& held) {
    if (index >= hosted_.size() || !hosted_[index].spec.live_fire)
        throw std::invalid_argument("extra front host: set_live_fire needs a live-fire spec");
    hosted_[index].live_held = held;
}

bool FunExtraFrontHost::is_live_fire(std::size_t index) const {
    return index < hosted_.size() && hosted_[index].spec.live_fire;
}

std::array<bool, 3U> FunExtraFrontHost::fire_input(const Hosted& shooter) const {
    if (!inputs_enabled_) return {};
    if (shooter.spec.live_fire) return shooter.live_held;
    if (updates_ < shooter.spec.fire_script.size())
        return shooter.spec.fire_script[static_cast<std::size_t>(updates_)];
    return {};
}

void FunExtraFrontHost::launch_into(FunFrontProjectileWorld& manager, OriginalSmokePool* smoke) {
    for (std::uint8_t id = 1; id < 8; ++id) {
        for (auto& shooter : hosted_) {
            if (shooter.spec.id != id) continue;
            const auto requested = fire_input(shooter);
            const auto held = shooter.spec.live_fire
                ? shooter.front.trigger().sample(updates_, requested) : requested;
            shooter.front.world().launch_into(manager, shooter.car, shooter.spec.muzzle_half_extent,
                shooter.equipment, held, shooter.front.trigger().advance(held), smoke);
        }
    }
    ++updates_;
}

void FunExtraFrontHost::step(std::span<const FunFrontProjectileWorld::Target> external_targets) {
    for (std::size_t i = 0; i < hosted_.size(); ++i) {
        auto& shooter = hosted_[i];
        const auto held = fire_input(shooter);
        std::vector<FunFrontProjectileWorld::Target> targets(external_targets.begin(),
                                                             external_targets.end());
        for (std::size_t j = 0; j < hosted_.size(); ++j) {
            if (j == i) continue;
            auto& other = hosted_[j];
            if (!other.car.car_active) continue;
            targets.push_back({&other.car, &other.spec.params, &other.equipment, other.spec.id});
        }
        shooter.front.update_scripted(shooter.car, shooter.spec.params,
                                      shooter.spec.muzzle_half_extent, shooter.equipment, held,
                                      targets);
        for (const auto& position : shooter.pending_clusters)
            shooter.front.world().spawn_cluster(position, shooter.spec.id);
        shooter.pending_clusters.clear();
    }
    ++updates_;
}

std::size_t FunExtraFrontHost::post_step(FunModeSession& session, FunCombatAttribution& combat,
                                        std::uint32_t* cosmetic_rng,
                                        std::uint64_t coordinator_tick,
                                        FunProjectileImpactEffects* impact_effects) {
    std::size_t destroyed = 0U;
    for (auto& hosted : hosted_) {
        const bool was_active = hosted.car.car_active;
        hosted.lifecycle.post_step(hosted.car, &hosted.equipment.special_remaining);
        run_fun_destroyed_pass(was_active, hosted.car, hosted.spec.params, hosted.render_anchor,
                               coordinator_tick, cosmetic_rng, impact_effects);
        if (was_active && !hosted.car.car_active) {
            combat.observe_vehicle_self_damage(hosted.spec.id, hosted.car);
            combat.finalize_destruction(hosted.spec.id, hosted.car, session, !hosted.car.finish_lock);
            ++destroyed;
        }
        if (session.finished()) hosted.car.finish_lock = true;
        hosted.low_health.tick(hosted.car.current_health, hosted.car.car_active, cosmetic_rng, static_cast<std::uint8_t>(hosted.car.current_layer));
    }
    return destroyed;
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

std::span<const FunProjectileExpiryEvent> FunExtraFrontHost::expired(std::size_t index) const {
    return hosted_.at(index).front.world().expired();
}

} // namespace mcr::simulation
