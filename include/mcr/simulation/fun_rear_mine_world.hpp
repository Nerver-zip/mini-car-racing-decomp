#pragma once

#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/original_object_contact.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <cstddef>
#include <cstdint>
#include <cmath>
#include <array>
#include <vector>

namespace mcr::simulation {

// FUN_00447f50 samples buttons on the six-tick grid. FUN_0040aef0
// detects current & ~previous and copies the current buttons on exit.
class FunRearActionSampler {
public:
    void reset() noexcept { sampled_held_ = false; }
    [[nodiscard]] bool step(std::uint64_t tick, bool held) noexcept {
        if (tick % 6U != 0U) return false;
        const bool pressed = held && !sampled_held_;
        sampled_held_ = held;
        return pressed;
    }
private:
    bool sampled_held_{};
};

// Bounded standard-mine/oil/glue/EMP/cluster placement and owner-separation path from FUN_0040aef0,
// FUN_0040f630, FUN_0040f900 and FUN_0040fcd0. Only the owner's contact is
// represented; the shared object-pool eviction policy is left to the caller.
class FunRearMineWorld {
public:
    struct Mine {
        float x{};
        float y{};
        float z{};
        std::int32_t lifetime{0x40000000};
        bool owner_separated{};
        std::int32_t definition{};
    };
    struct Update {
        bool charge_consumed{};
        bool mine_created{};
        std::size_t owner_contacts{};
        std::size_t owner_hits{};
        std::size_t blocked_contacts{};
        std::vector<std::array<float, 2U>> impact_positions;
        std::vector<std::array<float, 2U>> oil_contact_positions;
        std::vector<std::array<float, 2U>> glue_contact_positions;
        std::vector<std::array<float, 3U>> cluster_expirations;
    };

    void reset() noexcept { mines_.clear(); }
    [[nodiscard]] const std::vector<Mine>& mines() const noexcept { return mines_; }

    // `pressed` is the original action edge after input sampling, not a raw
    // held key. A full shared pool may reject creation after charge consumption.
    // `participant` is the owner vehicle's index; mine damage is self-inflicted,
    // so the penalty source and victim are both that index.
    Update step(OriginalVehicleState& owner, const OriginalVehicleParameters& params,
                FunRefillState& equipment, std::int32_t rear_id, bool pressed,
                bool object_slot_available = true, std::uint8_t participant = 0U) {
        Update result{};
        if (pressed && owner.car_active && owner.emp.mask == 0U &&
            owner.contact_state != GroundContactState::airborne &&
            rear_id >= 0 && rear_id <= 4 && equipment.rear_remaining > 0U) {
            --equipment.rear_remaining;
            result.charge_consumed = true;
            if (object_slot_available && mines_.size() < 600U) {
                mines_.push_back({static_cast<float>(owner.pos_x), static_cast<float>(owner.pos_y),
                                  static_cast<float>(owner.pos_z)});
                mines_.back().definition = rear_id;
                if (rear_id == 4) {
                    mines_.back().lifetime = 108;
                    // FUN_0040f630 adds the descriptor's vertical offset.
                    mines_.back().z += 0.01F;
                }
                result.mine_created = true;
            }
        }
        const auto recovery_before_objects = owner.recovery_timer;
        for (auto it = mines_.begin(); it != mines_.end();) {
            const bool contact = original_object_contact(owner, params, it->x, it->y, it->z,
                                                         (it->definition == 0 || it->definition == 3)
                                                             ? static_cast<double>(0.01F) : 0.0);
            if (!contact) it->owner_separated = true;
            if (contact && it->owner_separated) {
                ++result.owner_contacts;
                if (it->definition == 1) {
                    if (recovery_before_objects == 0)
                        result.oil_contact_positions.push_back({it->x, it->y});
                    owner.recovery_timer = 3 * static_cast<std::int32_t>(kOriginalIntegrationDivisor) / 2;
                    --it->lifetime;
                    if (it->lifetime < 0) it = mines_.erase(it);
                    else ++it;
                    continue;
                }
                if (it->definition == 2) {
                    if (!owner.glue_prev)
                        result.glue_contact_positions.push_back({it->x, it->y});
                    owner.glue_active = true;
                    --it->lifetime;
                    if (it->lifetime < 0) it = mines_.erase(it);
                    else ++it;
                    continue;
                }
                if (it->definition == 3) {
                    if (apply_fun_projectile_damage(owner, equipment, 10)) {
                        ++result.owner_hits;
                        record_fun_damage_penalty(owner, participant, participant);
                        if (equipment.special_remaining != 0U) {
                            equipment.special_remaining = 0U;
                            owner.fun_shield_block_position = std::array<float, 2U>{
                                static_cast<float>(owner.pos_x), static_cast<float>(owner.pos_y)};
                        } else if (const auto effect = fun_emp_effect_index(owner.forward_x, owner.vel_y)) {
                            (void)owner.emp.activate(*effect, 360);
                        }
                    } else {
                        ++result.blocked_contacts;
                    }
                    it = mines_.erase(it);
                    continue;
                }
                if (apply_fun_projectile_damage(owner, equipment, it->definition == 4 ? 40 : 30)) {
                    ++result.owner_hits;
                    result.impact_positions.push_back({it->x, it->y});
                    record_fun_damage_penalty(owner, participant, participant);
                    const float sine = static_cast<float>(std::sin(owner.pitch));
                    const float forward_speed = static_cast<float>(
                        owner.forward_x * owner.vel_x + owner.forward_y * owner.vel_y);
                    const float vertical_component = forward_speed * sine;
                    owner.vel_z = static_cast<double>(vertical_component) +
                                  static_cast<double>(0.55F);
                    if (owner.current_health >= 0) {
                        apply_fun_impact_impulse(owner, {it->x, it->y, it->z}, 1.0F);
                    }
                } else {
                    ++result.blocked_contacts;
                }
                it = mines_.erase(it);
                continue;
            }
            --it->lifetime;
            if (it->lifetime < 0) {
                if (it->definition == 4)
                    result.cluster_expirations.push_back({it->x, it->y, it->z});
                it = mines_.erase(it);
            }
            else ++it;
        }
        return result;
    }
private:
    std::vector<Mine> mines_;
};

} // namespace mcr::simulation
