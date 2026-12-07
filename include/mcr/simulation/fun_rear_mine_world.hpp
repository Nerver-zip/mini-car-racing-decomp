#pragma once

#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/original_object_contact.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <cstddef>
#include <cstdint>
#include <cmath>
#include <array>
#include <span>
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

// Shared object-pool capacity: FUN_0040f630 scans 0x258 (600) records of 0x20
// bytes. The original's full-pool eviction (kind 1/2, then kind 11 records,
// FUN_0040f668..0x40f75b) is not modelled: a full pool rejects creation after
// the charge is consumed. See MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md.
inline constexpr std::size_t kFunRearPoolCapacity = 600U;

// One active participant tested by the rear object pass. The references are
// not owned; the caller keeps the vehicle and equipment alive for the call.
struct RearContactTarget {
    std::uint8_t participant{};
    OriginalVehicleState& car;
    const OriginalVehicleParameters& params;
    FunRefillState& equipment;
};

// Bounded standard-mine/oil/glue/EMP/cluster placement and contact path from
// FUN_0040aef0, FUN_0040f630, FUN_0040f900, FUN_0040fcd0 and FUN_004101c0.
//
// Contact rules (observed in the pinned image, see the rear-contact evidence):
// - FUN_0040f900 tests every participant against every live object. The
//   deployer must first leave contact once: its +0x16 latch is zeroed on
//   creation (0x40f7a6), set when the deployer is out of contact (0x40fa21) and
//   never cleared. Any other participant is eligible on every contact tick.
// - Each eligible contact is dispatched to the touched participant. Damage
//   cause and attribution are the deployer (+0x14 byte, 0x40fcff/0x40fe30/
//   0x40fef6), so kill credit and the self-damage penalty follow the deployer.
// - Mine, cluster and EMP hits consume the object (lifetime -1 at 0x40fee1 or
//   0x40ffc4, blocked hits too). Oil and glue persist.
// - Lifetimes decrement once per tick after all contacts. A cluster creates its
//   eight fragments only on natural expiry (lifetime reaching -1 at 0x4101c0);
//   a cluster consumed by a hit creates none.
//
// Not modelled: the original's full-pool eviction, the object-bucket broadphase
// (the native pass tests all objects and all targets), intra-tick object order
// (creation order here, bucket order in the original), and the sound/spark
// events.
class FunRearMineWorld {
public:
    struct Mine {
        float x{};
        float y{};
        float z{};
        std::int32_t lifetime{0x40000000};
        bool owner_separated{};
        std::int32_t definition{};
        // Deploying participant (+0x14). Owner-only callers keep the default 0.
        std::uint8_t deployer{};
    };
    // One eligible contact between an object and a participant.
    struct Contact {
        std::uint8_t victim{};
        std::uint8_t deployer{};
        bool damage_applied{};  // unblocked damage was applied to the victim
        bool blocked{};         // damage was requested and blocked by protection
    };
    struct Update {
        bool charge_consumed{};
        bool mine_created{};
        // Contacts where the victim is the deployer (the historic owner counts).
        std::size_t owner_contacts{};
        std::size_t owner_hits{};
        // Every blocked damage request, for any victim.
        std::size_t blocked_contacts{};
        // Contacts where the victim is another participant.
        std::size_t other_contacts{};
        std::size_t other_hits{};
        std::vector<Contact> contacts;
        std::vector<std::array<float, 2U>> impact_positions;
        std::vector<std::array<float, 2U>> oil_contact_positions;
        std::vector<std::array<float, 2U>> glue_contact_positions;
        std::vector<std::array<float, 3U>> cluster_expirations;
        // Deployer of each entry of cluster_expirations (same index).
        std::vector<std::uint8_t> cluster_deployers;
    };

    void reset() noexcept { mines_.clear(); }
    [[nodiscard]] const std::vector<Mine>& mines() const noexcept { return mines_; }

    // Placement (FUN_0040aef0 -> FUN_0040f630). A pressed use requires an
    // active, grounded, unjammed deployer with a rear charge. The charge is
    // consumed even when the object cannot be created (full pool or
    // `object_slot_available` false).
    Update deploy(const OriginalVehicleState& owner, FunRefillState& equipment,
                  std::uint8_t deployer, std::int32_t rear_id, bool pressed,
                  bool object_slot_available = true) {
        Update result{};
        if (pressed && owner.car_active && owner.emp.mask == 0U &&
            owner.contact_state != GroundContactState::airborne &&
            rear_id >= 0 && rear_id <= 4 && equipment.rear_remaining > 0U) {
            --equipment.rear_remaining;
            result.charge_consumed = true;
            if (object_slot_available && mines_.size() < kFunRearPoolCapacity) {
                Mine mine{};
                mine.x = static_cast<float>(owner.pos_x);
                mine.y = static_cast<float>(owner.pos_y);
                mine.z = static_cast<float>(owner.pos_z);
                mine.definition = rear_id;
                mine.deployer = deployer;
                if (rear_id == 4) {
                    mine.lifetime = 108;
                    // FUN_0040f630 adds the descriptor's vertical offset.
                    mine.z += 0.01F;
                }
                mines_.push_back(mine);
                result.mine_created = true;
            }
        }
        return result;
    }

    // Object pass (FUN_0040f900) followed by the lifetime pass. `targets` are
    // processed in the given order; the drive loop passes ascending participant
    // ids. Objects consumed for one target are not tested for later targets.
    void contact_pass(std::span<RearContactTarget> targets, Update& result) {
        for (auto& target : targets) {
            const auto recovery_before = target.car.recovery_timer;
            for (auto it = mines_.begin(); it != mines_.end();) {
                const bool self = it->deployer == target.participant;
                const bool contact = original_object_contact(
                    target.car, target.params, it->x, it->y, it->z, contact_radius(it->definition));
                if (self && !contact) it->owner_separated = true;
                if (!contact || (self && !it->owner_separated)) {
                    ++it;
                    continue;
                }
                if (dispatch(*it, target, recovery_before, result)) it = mines_.erase(it);
                else ++it;
            }
        }
        for (auto it = mines_.begin(); it != mines_.end();) {
            --it->lifetime;
            if (it->lifetime < 0) {
                if (it->definition == 4) {
                    result.cluster_expirations.push_back({it->x, it->y, it->z});
                    result.cluster_deployers.push_back(it->deployer);
                }
                it = mines_.erase(it);
            } else {
                ++it;
            }
        }
    }

    // Owner-only convenience: deploy for `participant` and test that one
    // vehicle. Results match the single-owner behaviour of earlier releases.
    // `participant` is the owner's index; mine damage is self-inflicted, so the
    // penalty source and victim are both that index.
    Update step(OriginalVehicleState& owner, const OriginalVehicleParameters& params,
                FunRefillState& equipment, std::int32_t rear_id, bool pressed,
                bool object_slot_available = true, std::uint8_t participant = 0U) {
        Update result = deploy(owner, equipment, participant, rear_id, pressed, object_slot_available);
        RearContactTarget target{participant, owner, params, equipment};
        contact_pass(std::span<RearContactTarget>(&target, 1U), result);
        return result;
    }

private:
    // FUN_0040cf60 radius term: mines (0, 3) use 0.01, the others 0.
    [[nodiscard]] static double contact_radius(std::int32_t definition) noexcept {
        return (definition == 0 || definition == 3) ? static_cast<double>(0.01F) : 0.0;
    }

    static void note(Update& result, const RearContactTarget& target, const Mine& mine,
                     bool damage_applied, bool blocked) {
        result.contacts.push_back({target.participant, mine.deployer, damage_applied, blocked});
        if (mine.deployer == target.participant) {
            ++result.owner_contacts;
            if (damage_applied) ++result.owner_hits;
        } else {
            ++result.other_contacts;
            if (damage_applied) ++result.other_hits;
        }
        if (blocked) ++result.blocked_contacts;
    }

    // Dispatch for one eligible contact. Returns true when the object is consumed.
    bool dispatch(const Mine& mine, RearContactTarget& target, std::int32_t recovery_before,
                  Update& result) {
        OriginalVehicleState& car = target.car;
        switch (mine.definition) {
        case 1:  // oil: persists, recovery timer 180
            if (recovery_before == 0) result.oil_contact_positions.push_back({mine.x, mine.y});
            car.recovery_timer = 3 * static_cast<std::int32_t>(kOriginalIntegrationDivisor) / 2;
            note(result, target, mine, false, false);
            return false;
        case 2:  // glue: persists, sets the glue flag
            if (!car.glue_prev) result.glue_contact_positions.push_back({mine.x, mine.y});
            car.glue_active = true;
            note(result, target, mine, false, false);
            return false;
        case 3:  // EMP mine: 10 damage, then shield or EMP effect on the victim
            if (apply_fun_projectile_damage(car, target.equipment, 10)) {
                note(result, target, mine, true, false);
                record_fun_damage_penalty(car, mine.deployer, target.participant);
                if (target.equipment.special_remaining != 0U) {
                    target.equipment.special_remaining = 0U;
                    car.fun_shield_block_position = std::array<float, 2U>{
                        static_cast<float>(car.pos_x), static_cast<float>(car.pos_y)};
                } else if (const auto effect = fun_emp_effect_index(car.forward_x, car.vel_y)) {
                    (void)car.emp.activate(*effect, 360);
                }
            } else {
                note(result, target, mine, false, true);
            }
            return true;
        default:  // mine (0): 30 damage; cluster (4): 40 damage and impact kick
            if (apply_fun_projectile_damage(car, target.equipment, mine.definition == 4 ? 40 : 30)) {
                note(result, target, mine, true, false);
                result.impact_positions.push_back({mine.x, mine.y});
                record_fun_damage_penalty(car, mine.deployer, target.participant);
                const float sine = static_cast<float>(std::sin(car.pitch));
                const float forward_speed = static_cast<float>(
                    car.forward_x * car.vel_x + car.forward_y * car.vel_y);
                const float vertical_component = forward_speed * sine;
                car.vel_z = static_cast<double>(vertical_component) + static_cast<double>(0.55F);
                if (car.current_health >= 0) {
                    apply_fun_impact_impulse(car, {mine.x, mine.y, mine.z}, 1.0F);
                }
            } else {
                note(result, target, mine, false, true);
            }
            return true;
        }
    }

    std::vector<Mine> mines_;
};

} // namespace mcr::simulation
