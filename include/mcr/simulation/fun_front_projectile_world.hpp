#pragma once

#include "mcr/simulation/fun_projectile.hpp"
#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_weapon_trigger.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace mcr::simulation {

// ID-4 Laser and ID-0 machine gun share the non-homing projectile path. The
// world is kept separate from presentation. This bounded solo path handles the
// local owner as a target after its launch-immunity window. Explicit extra
// targets are a test adaptation; moving-target parity, sound and effects remain open.
class FunFrontProjectileWorld {
public:
    struct Target {
        OriginalVehicleState* car;
        const OriginalVehicleParameters* params;
        FunRefillState* equipment;
        std::uint8_t participant;
    };
    struct Hit {
        std::uint8_t attacker;
        std::uint8_t victim;
        bool blocked;
        bool crossed_death_threshold;
    };

    explicit FunFrontProjectileWorld(const CourseCollisionWorld& course) : course_(course) {}

    void reset(const std::array<std::int32_t, 3U>& weapon_ids) {
        shots_.clear();
        hits_.clear();
        triggers_ = {};
        for (std::size_t i = 0; i < triggers_.size(); ++i) {
            triggers_[i].weapon_id = (weapon_ids[i] == 4 || weapon_ids[i] == 0)
                ? weapon_ids[i] : -1;
            triggers_[i].interval = weapon_ids[i] == 0 ? 24 : -1;
        }
    }

    void update(OriginalVehicleState& car, const OriginalVehicleParameters& params,
                float half_extent, FunRefillState& equipment, const std::array<bool, 3U>& held,
                const std::array<bool, 3U>& pressed,
                std::span<const Target> extra_targets = {}) {
        hits_.clear();
        if (car.car_active) {
            for (std::size_t i = 0; i < triggers_.size(); ++i) {
                const auto weapon_id = triggers_[i].weapon_id;
                if (weapon_id < 0) continue;
                if (triggers_[i].update(held[i], pressed[i], equipment.front[i]) !=
                    FunWeaponTriggerResult::fired) continue;
                const auto muzzle = fun_weapon_muzzle(car, half_extent);
                const auto spawned = spawn_fun_straight_projectiles(
                    muzzle.origin, muzzle.lateral_reference, muzzle.direction,
                    weapon_id == 4 ? 0.06F : 0.0F, weapon_id == 4 ? 6.0F : 9.0F,
                    weapon_id == 4 ? 2U : 1U);
                for (const auto& motion : spawned) {
                    if (shots_.size() >= 500U) break;
                    shots_.push_back({motion, static_cast<std::int16_t>(32767),
                                      0, static_cast<float>(car.ground_z), 1U,
                                      static_cast<std::int32_t>(weapon_id == 4 ? 20 : 6)});
                }
            }
        }
        for (auto& shot : shots_) {
            const auto previous = shot.motion.position;
            advance_fun_projectile(shot.motion);
            --shot.lifetime;
            const auto& p = shot.motion.position;
            if (std::abs(p.x) > course_.world_half_extent() ||
                std::abs(p.y) > course_.world_half_extent()) {
                shot.lifetime = -1;
                continue;
            }
            const auto hit = find_fun_projectile_edge_contact(course_, previous, p, shot.layer);
            if (hit && ((hit->face_flags & 2U) != 0U ||
                        p.z - shot.ground_height < 0.05)) {
                shot.motion.position = hit->position;
                shot.lifetime = -1;
            } else {
                const auto ground = original_projectile_ground(course_, previous, p);
                shot.ground_height = ground.height;
                if (ground.layer) shot.layer = *ground.layer;
                if (ground.below_ground) shot.lifetime = -1;
            }
            // The original proceeds to participant checks even when the edge
            // or ground routine has marked the projectile for removal.
            const auto hit_target = [&](const Target& target) {
                if (!target.car || !target.params || !target.equipment || target.participant >= 8U)
                    return false;
                const bool contact = original_projectile_vehicle_contact(
                    *target.car, *target.params, previous, p);
                if (target.participant == 0U && shot.owner_immunity > 0U) {
                    if (!contact) --shot.owner_immunity;
                    return false;
                }
                if (!contact) return false;
                const auto before = target.car->current_health;
                const bool applied = apply_fun_projectile_damage(*target.car, *target.equipment, shot.damage);
                hits_.push_back({0U, target.participant, !applied,
                    applied && before >= 0 && target.car->current_health < 0});
                // Both weapon definitions remove the shot after a target hit.
                shot.lifetime = -1;
                return true;
            };
            if (!hit_target({&car, &params, &equipment, 0U})) {
                // Original walks participant IDs in ascending order. Extra
                // targets are explicit test fixtures and can arrive unsorted.
                bool found = false;
                for (std::uint8_t id = 1U; id < 8U && !found; ++id) {
                    for (const auto& target : extra_targets) {
                        if (target.participant == id && hit_target(target)) {
                            found = true;
                            break;
                        }
                    }
                }
            }
        }
        std::erase_if(shots_, [](const auto& shot) { return shot.lifetime < 0; });
    }

    struct Shot {
        FunProjectileMotion motion;
        std::int16_t lifetime;
        std::int8_t layer;
        float ground_height;
        std::uint8_t owner_immunity;
        std::int32_t damage;
    };
    [[nodiscard]] std::span<const Shot> shots() const noexcept { return shots_; }
    [[nodiscard]] std::span<const Hit> hits() const noexcept { return hits_; }

private:
    const CourseCollisionWorld& course_;
    std::array<FunWeaponTrigger, 3U> triggers_{};
    std::vector<Shot> shots_;
    std::vector<Hit> hits_;
};

} // namespace mcr::simulation
