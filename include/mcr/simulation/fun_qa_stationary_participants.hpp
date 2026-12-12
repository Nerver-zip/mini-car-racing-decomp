#pragma once

#include "mcr/simulation/fun_combat_attribution.hpp"
#include "mcr/simulation/fun_destruction_effects.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_low_health_latch.hpp"
#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_refill_world.hpp"
#include "mcr/simulation/fun_vehicle_collision_pass.hpp"
#include "mcr/simulation/fun_vehicle_lifecycle.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

namespace mcr::simulation {

// QA/TEST-ONLY FIXTURE. NOT ORIGINAL GAME BEHAVIOUR.
//
// Stationary extra participants (IDs 1..7) for exercising the multi-participant
// Fun rules through the same combat attribution, damage, destruction, respawn,
// score, limit and standings code used for the owner (participant 0). They are
// never stepped by vehicle physics, never fire, and never steer. Their poses
// are fixed fixture placements ahead of the owner. They are not presented in
// the HUD and are not networked. Normal offline play never constructs this
// type; the drive loop builds it only when MCR_QA_FUN_CONTROLLED_PARTICIPANT
// is set.
//
// Projectile owners remain the local owner (participant 0): FunFrontProjectileWorld
// creates shots only for the owner, and its hits report attacker 0.
class FunQaStationaryParticipants {
public:
    // FUN_00411b40 scans participant IDs 1..7 for homing targets.
    static constexpr std::size_t maximum_count = 7U;

    struct Entry {
        std::uint8_t id;
        OriginalVehicleState initial;
        OriginalVehicleState car;
        OriginalVehicleParameters params;
        FunRefillState equipment;
        FunVehicleLifecycle lifecycle;
        FunLowHealthLatch low_health{};
        // The opt-in physics motion ran in this update's pre_step (contact_step follows).
        bool motion_ran{};
        // Render anchor stored at the end of the previous post_step (see run_fun_destroyed_pass).
        std::optional<std::array<double, 3U>> render_anchor{};
    };

    // Places `count` stationary targets along the owner's heading. Target i sits
    // first_distance + 1.5 * i metres ahead, on the owner's height and heading.
    FunQaStationaryParticipants(const CourseCollisionWorld& world,
                                const OriginalVehicleState& owner,
                                const OriginalVehicleParameters& params,
                                std::size_t count, double first_distance = 2.0,
                                bool run_vehicle_physics = false)
        : course_(world), run_vehicle_physics_(run_vehicle_physics), entries_() {
        if (count > maximum_count)
            throw std::invalid_argument("stationary Fun participants exceed the participant limit");
        if (!std::isfinite(first_distance) || first_distance < 0.5 || first_distance > 10.0)
            throw std::invalid_argument("QA stationary participant distance must be 0.5..10");
        entries_.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            OriginalVehicleState initial = owner;
            const double ahead = first_distance + 1.5 * static_cast<double>(i);
            initial.pos_x = owner.pos_x + owner.forward_x * ahead;
            initial.pos_y = owner.pos_y + owner.forward_y * ahead;
            initial.wheel_positions_valid = false;
            initial.vel_x = initial.vel_y = initial.vel_z = 0.0;
            initial.speed = initial.speed_2d = initial.signed_speed = 0.0;
            initial.current_health = initial.max_health;
            initial.fun_self_index = static_cast<std::int32_t>(i + 1U);  // original +0xaa4
            initial.fun_last_damage_source = -1;
            initial.fun_recent_damage_ticks = 0;
            initial.car_active = true;
            initial.respawn_timer = 0;
            initial.fun_self_damage_penalty = false;
            initial.finish_lock = false;
            initial.emp = {};
            // The garage Ram-Booster belongs to the local owner's loadout only.
            initial.fun_ram_booster_source = false;
            entries_.push_back(Entry{
                static_cast<std::uint8_t>(i + 1U), initial, initial, params, {},
                FunVehicleLifecycle(initial, world)});
        }
        targets_.reserve(entries_.size());
        rebuild_targets();
    }

    FunQaStationaryParticipants(const FunQaStationaryParticipants&) = delete;
    FunQaStationaryParticipants& operator=(const FunQaStationaryParticipants&) = delete;
    FunQaStationaryParticipants(FunQaStationaryParticipants&&) = delete;
    FunQaStationaryParticipants& operator=(FunQaStationaryParticipants&&) = delete;

    [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }
    [[nodiscard]] std::uint8_t participant(std::size_t index) const { return entries_.at(index).id; }
    [[nodiscard]] const OriginalVehicleState& car(std::size_t index) const { return entries_.at(index).car; }
    // Prepared capture pose for the opt-in EMP impact comparison.
    void prepare_emp_impact_pose(bool same_model_capture = false) {
        auto& car = entries_.at(0).car;
        car.pos_x = same_model_capture ? 4.852646356815974 : 4.85264635;
        car.pos_y = same_model_capture ? -2.4862428307533264 : -2.43921354;
        car.pos_z = 0.0;
        car.yaw = 1.5707963267948966;
        car.forward_x = 0.0; car.forward_y = 1.0; car.forward_z = 0.0;
        car.vel_x = car.vel_y = car.vel_z = 0.0;
        car.wheel_positions_valid = false;
        rebuild_targets();
    }
    // QA-only (MCR_QA_FUN_TARGET_DROP, opt-in physics): lifts participant 1 to the
    // Original laser target's prepared height and clears its vertical speed. The
    // opt-in vehicle physics then falls it to the ground, as the Original does.
    void prepare_original_drop_height(double height) {
        auto& car = entries_.at(0).car;
        car.pos_z = height;
        car.vel_z = 0.0;
        car.wheel_positions_valid = false;
        rebuild_targets();
    }
    [[nodiscard]] const FunLowHealthLatch& low_health(std::size_t index) const { return entries_.at(index).low_health; }
    [[nodiscard]] const OriginalVehicleParameters& params(std::size_t index) const {
        return entries_.at(index).params;
    }
    // Hit candidates: active targets only. Destroyed targets are removed here
    // and return with respawn, matching the homing evidence that excludes
    // inactive cars. Spans are valid until the next pre_step/post_step/reset.
    [[nodiscard]] std::span<const FunFrontProjectileWorld::Target> targets() const noexcept {
        return targets_;
    }
    // Appends one rear-contact target per fixture participant (ascending ids),
    // for the same shared object pass the local owner uses. Fixtures never deploy.
    void append_rear_targets(std::vector<RearContactTarget>& out) {
        for (auto& entry : entries_)
            out.push_back({entry.id, entry.car, entry.params, entry.equipment, &entry.low_health});
    }
    void append_refill_targets(std::vector<FunRefillWorld::Target>& out) {
        for (auto& entry : entries_)
            out.push_back({entry.id, entry.car, entry.params, entry.equipment, &entry.low_health});
    }

    // Appends one car-to-car member per fixture (ascending ids). The fixtures are
    // copies of the owner's model, so they take the owner's collision inputs. They
    // are normally fixed, but an explicit QA option steps vehicle physics.
    void append_collision_members(std::vector<FunCollisionMember>& out,
                                  const FunCollisionInputs& inputs) {
        for (auto& entry : entries_)
            out.push_back({entry.id, &entry.car, &entry.equipment, inputs});
    }

    // The shared update takes ownership of the pending contact halves.
    void append_vehicle_updates(std::vector<FunVehicleUpdate>& out,
                                const FunCollisionInputs& inputs) {
        for (auto& entry : entries_) {
            out.push_back({{entry.id, &entry.car, &entry.equipment, inputs}, entry.params, {},
                           entry.motion_ran ? FunMotion::contact_only : FunMotion::fixed});
            entry.motion_ran = false;
        }
    }
    void refresh_targets() { rebuild_targets(); }

    // Restores the fixture poses, equipment and lifecycle. The caller resets
    // FunCombatAttribution with the rest of the session.
    void reset() {
        for (auto& entry : entries_) {
            entry.car = entry.initial;
            entry.equipment = {};
            entry.lifecycle.reset();
            entry.low_health = {};
            entry.render_anchor.reset();
        }
        rebuild_targets();
    }

    // Same order as the owner: respawn runs before physics. A respawned
    // participant starts with a clean attribution record. Returns the number
    // of participants respawned by this update. The opt-in physics runs its
    // motion here and its contact in contact_step(), after the car-to-car pass.
    std::size_t pre_step(FunCombatAttribution& combat) {
        std::size_t respawned = 0U;
        for (auto& entry : entries_) {
            const bool was_active = entry.car.car_active;
            (void)entry.lifecycle.pre_step(entry.car);
            if (!was_active && entry.car.car_active) {
                combat.clear(entry.id);
                entry.low_health.clear();
                entry.car.wheel_positions_valid = false;
                ++respawned;
            }
            entry.motion_ran = false;
            // By default the fixture publishes its fixed pose. The opt-in QA
            // path runs normal vehicle physics, including its pre-contact source.
            if (entry.car.car_active) {
                if (run_vehicle_physics_) {
                    if (!step_original_vehicle_motion(entry.car, {}, entry.params, course_, true,
                                                      &entry.equipment.special_remaining))
                        throw std::runtime_error("QA participant physics rejected a fixed step");
                    entry.motion_ran = true;
                } else {
                    record_original_low_health_emitter(entry.car, entry.params);
                }
            }
        }
        rebuild_targets();
        return respawned;
    }

    // Contact half of the opt-in physics, after the car-to-car pass (the owner's
    // order). Only fixtures whose motion ran in pre_step take it. Refreshes the
    // targets, which pre_step built before the contact moved the cars.
    void contact_step() {
        for (auto& entry : entries_) {
            if (!entry.motion_ran) continue;
            step_original_vehicle_contact(entry.car, entry.params, course_, nullptr, nullptr,
                                          &entry.equipment.special_remaining);
            entry.motion_ran = false;
        }
        rebuild_targets();
    }

    // Runs after the owner's hits were observed. Returns the number of
    // participants destroyed by this update. `impact_effects` with `cosmetic_rng` enables the
    // destroyed burst and explosion of each fixture (FUN_004201b0 destroyed pass); `coordinator_tick`
    // is the tick index of the coordinator (state.tick - 1 in the Fun drive loop).
    std::size_t post_step(FunModeSession& session, FunCombatAttribution& combat,
                          std::uint32_t* cosmetic_rng = nullptr,
                          std::uint64_t coordinator_tick = 0U,
                          FunProjectileImpactEffects* impact_effects = nullptr) {
        std::size_t destroyed = 0U;
        for (auto& entry : entries_) {
            const bool was_active = entry.car.car_active;
            entry.lifecycle.post_step(entry.car, &entry.equipment.special_remaining);
            run_fun_destroyed_pass(was_active, entry.car, entry.params, entry.render_anchor,
                                   coordinator_tick, cosmetic_rng, impact_effects);
            if (was_active && !entry.car.car_active) {
                // Attribution decides whether a credit exists; the finish lock
                // is the only destruction guard that applies to these targets.
                combat.observe_vehicle_self_damage(entry.id, entry.car);
                combat.finalize_destruction(entry.id, entry.car, session, !entry.car.finish_lock);
                ++destroyed;
            }
            if (session.finished()) entry.car.finish_lock = true;
            entry.low_health.tick(entry.car.current_health, entry.car.car_active, cosmetic_rng,
                                  static_cast<std::uint8_t>(entry.car.current_layer));
        }
        rebuild_targets();
        return destroyed;
    }

private:
    void rebuild_targets() {
        targets_.clear();
        for (auto& entry : entries_) {
            if (entry.car.car_active)
                targets_.push_back({&entry.car, &entry.params, &entry.equipment, entry.id});
        }
    }

    const CourseCollisionWorld& course_;
    bool run_vehicle_physics_{};
    std::vector<Entry> entries_;
    std::vector<FunFrontProjectileWorld::Target> targets_;
};

// QA/TEST-ONLY env parsing. An unset or empty value means no fixture. These
// are pure functions so that the production default (no fixture) is testable.
// MCR_QA_FUN_CONTROLLED_PARTICIPANT=<0..7>: stationary participants to add.
[[nodiscard]] inline std::size_t parse_qa_stationary_count(const char* text) {
    if (text == nullptr || *text == '\0') return 0U;
    char* end = nullptr;
    const auto value = std::strtoul(text, &end, 10);
    if (end == text || *end != '\0' ||
        value > FunQaStationaryParticipants::maximum_count) {
        throw std::invalid_argument("MCR_QA_FUN_CONTROLLED_PARTICIPANT must be 0..7");
    }
    return static_cast<std::size_t>(value);
}

// MCR_QA_FUN_CONTROLLED_ROUNDS=<0..99>: rounds for the owner's first slot, used
// only when `qa_stationary_count` is nonzero.
[[nodiscard]] inline std::uint32_t parse_qa_controlled_rounds(const char* text,
                                                              std::size_t qa_stationary_count) {
    if (qa_stationary_count == 0U || text == nullptr || *text == '\0') return 0U;
    char* end = nullptr;
    const auto value = std::strtoul(text, &end, 10);
    if (end == text || *end != '\0' || value > 99U) {
        throw std::invalid_argument("MCR_QA_FUN_CONTROLLED_ROUNDS must be 0..99");
    }
    return static_cast<std::uint32_t>(value);
}

} // namespace mcr::simulation
