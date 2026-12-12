#pragma once

#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/fun_flag_world.hpp"
#include "mcr/simulation/fun_gameplay_rng.hpp"
#include "mcr/simulation/fun_rear_pool.hpp"
#include "mcr/simulation/fun_course_objects.hpp"
#include "mcr/simulation/fun_object_buckets.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_refill_world.hpp"
#include "mcr/simulation/original_object_contact.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <array>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation {

// FUN_00447f50 latches the buttons on the six-tick grid (+0x89c, through
// FUN_0040d2b0). FUN_0040aef0 runs on every body tick: it detects
// latched & ~previous and copies the latched buttons to previous (+0x8a0) on
// exit. While EMP is active (+0xa1c != 0) FUN_0040aef0 returns before both the
// edge and the copy, so a press latched during EMP is still an edge on the first
// body tick after EMP clears, if it is still held (MCR-13-SPECIAL-ACTIVATION.md
// section 6.1). `emp_active` is the car's EMP mask being nonzero at the body tick.
class FunRearActionSampler {
public:
    [[nodiscard]] bool latched() const noexcept { return latched_; }
    void reset() noexcept {
        latched_ = false;
        previous_ = false;
    }
    [[nodiscard]] bool step(std::uint64_t tick, bool held, bool emp_active = false) noexcept {
        if (tick % 6U == 0U) latched_ = held;
        if (emp_active) return false;
        const bool pressed = latched_ && !previous_;
        previous_ = latched_;
        return pressed;
    }
private:
    bool latched_{};
    bool previous_{};
};

// Shared object-pool capacity: FUN_0040f630 scans 0x258 (600) records of 0x20
// bytes. Slot choice follows FunRearObjectPool (MCR-13-REAR-POOL-LIMITS.md):
// first free slot in index order, else evict the first oil/glue, else the first
// object that is not kind 11, else refuse. Native rear kinds are 0..4, so only
// kind 11 objects are not yet registered by the native flag path (section 8).
inline constexpr std::size_t kFunRearPoolCapacity = FunRearObjectPool::capacity;

// FUN_0040f839..0x40f85a: the 15-bit draw is scaled by the ten-frame
// definition using the original signed multiply/shift division by 32767.
[[nodiscard]] constexpr std::uint8_t fun_rear_random_frame(std::uint32_t draw) noexcept {
    return static_cast<std::uint8_t>((draw * 10U) / 32767U);
}

// One active participant tested by the rear object pass. The references are
// not owned; the caller keeps the vehicle and equipment alive for the call.
struct RearContactTarget {
    std::uint8_t participant{};
    OriginalVehicleState& car;
    const OriginalVehicleParameters& params;
    FunRefillState& equipment;
    FunLowHealthLatch* latch{};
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
// Slot allocation and full-pool eviction follow FUN_0040f630 through the shared
// FunObjectClock pool (index-order scans; bucket lists are membership only, so
// bucket order cannot change the chosen slot). The candidate window uses the
// transformed wheel-anchor bounds and the original maximum object radius.
// Not modelled: the
// definition table at +0x1cc, and complete sound/spark ordering.
class FunRearMineWorld {
public:
    explicit FunRearMineWorld(float world_half_extent = 10.0F,
                              std::uint32_t* cosmetic_rng = nullptr,
                              FunObjectClock* clock = nullptr) noexcept
        : world_half_extent_(world_half_extent), cosmetic_rng_(cosmetic_rng),
          clock_(clock ? clock : &local_clock_) {}
    [[nodiscard]] FunObjectClock& object_clock() noexcept { return *clock_; }
    [[nodiscard]] const FunObjectClock& object_clock() const noexcept { return *clock_; }
    void set_cosmetic_rng(std::uint32_t* rng, FunCosmeticObserver observer = {}) noexcept {
        cosmetic_rng_ = rng;
        cosmetic_observer_ = observer;
    }
    struct Mine {
        float x{};
        float y{};
        float z{};
        std::int32_t lifetime{0x40000000};
        bool owner_separated{};
        std::int32_t definition{};
        // Deploying participant (+0x14). Owner-only callers keep the default 0.
        std::uint8_t deployer{};
        // Course layer of the object (+0x15 in the Original, read by the effect
        // spawns). Inferred from the deployer's layer at deployment; the captured
        // runs were all on layer 0.
        std::uint8_t layer{};
        // Pool slot (record index 0..599) of this object.
        std::size_t slot{};
        std::uint64_t creation_order{};
        // FUN_0040f900 +0x17/+0x18: animation is per object, not race time.
        std::uint8_t animation_frame{};
        std::uint8_t animation_countdown{8U};
    };
    // One eligible contact between an object and a participant.
    struct Contact {
        std::uint8_t victim{};
        std::uint8_t deployer{};
        bool damage_applied{};  // unblocked damage was applied to the victim
        bool blocked{};         // damage was requested and blocked by protection
        std::size_t object_slot{};  // pool slot, in original dispatch order
    };
    enum class ContactCueKind : std::uint8_t { armor, ammo, shield, impact, oil, glue, flag, event_zero };
    struct ContactCue {
        ContactCueKind kind;
        std::array<float, 2U> position;
        // The flag cue (key 421) is enqueued without a position (FUN_0040fcd0 at 0x4100f5).
        bool has_position{true};
    };
    // One world effect spawned by the object pass: the slot of the sprite object,
    // the object position (float32 copies of its x, y, z) and its layer.
    struct ImpactSpawn {
        std::uint8_t slot{};
        std::array<float, 3U> position{};
        std::uint8_t layer{};
    };
    // Attached EMP effect (slot 18) on the victim, spawned by an EMP-mine contact.
    struct EmpAttachment {
        std::uint8_t victim{};
        std::uint8_t layer{};
    };
    struct Update {
        bool charge_consumed{};
        bool mine_created{};
        // A full pool evicted an existing object to make room (pass 1 or 2).
        // The evicted object has no effect (no contact, no expiry hook).
        bool object_evicted{};
        // The pool was full and every object was protected: nothing created.
        // Unreachable with the native rear kinds 0..4 (see header note).
        bool pool_refused{};
        // Contacts where the victim is the deployer (the historic owner counts).
        std::size_t owner_contacts{};
        std::size_t owner_hits{};
        // Every blocked damage request, for any victim.
        std::size_t blocked_contacts{};
        // Contacts where the victim is another participant.
        std::size_t other_contacts{};
        std::size_t other_hits{};
        std::vector<Contact> contacts;
        bool ordered_contact_pass{};
        std::vector<ContactCue> ordered_contact_cues;
        // Positional shield requests from the object pass, in contact order.
        std::vector<std::array<float, 2U>> shield_positions;
        std::vector<std::array<float, 2U>> impact_positions;
        std::vector<std::array<float, 2U>> oil_contact_positions;
        std::vector<std::array<float, 2U>> glue_contact_positions;
        std::vector<std::array<float, 3U>> cluster_expirations;
        // Deployer of each entry of cluster_expirations (same index).
        std::vector<std::uint8_t> cluster_deployers;
        // World effect-pool spawns of this pass (FUN_00407850 with victim -1), in
        // Original order: contact effects of applied hits (slot 13 for the standard
        // and cluster mines, slot 12 for the EMP mine) and the cluster expiry (slot
        // 12, FUN_004101c0 before its fragments).
        std::vector<ImpactSpawn> impact_spawns;
        // EMP-mine contacts whose electronics activation started (the Original's
        // FUN_0040e5a0 returns true): the attached slot-18 effect on the victim.
        std::vector<EmpAttachment> emp_attachments;
    };

    void reset() noexcept {
        for (const auto& mine : mines_) clock_->release(mine.slot, mine.creation_order);
        mines_.clear();
    }
    [[nodiscard]] const std::vector<Mine>& mines() const noexcept {
        prune_evicted();
        return mines_;
    }

    // Placement (FUN_0040aef0 -> FUN_0040f630). A pressed use requires an
    // active, grounded, unjammed deployer with a rear charge. The charge is
    // consumed even when the object cannot be created (`object_slot_available`
    // false, or a refused allocation).
    //
    // With a free slot the object takes the lowest free index. With a full pool
    // the pool evicts the lowest-index oil/glue, then the lowest-index object
    // that is not kind 11 (MCR-13-REAR-POOL-LIMITS.md). An evicted object is
    // removed without contact or cluster expiry.
    Update deploy(const OriginalVehicleState& owner, FunRefillState& equipment,
                  std::uint8_t deployer, std::int32_t rear_id, bool pressed,
                  bool object_slot_available = true) {
        prune_evicted();
        Update result{};
        if (pressed && owner.car_active && owner.emp.mask == 0U &&
            owner.contact_state != GroundContactState::airborne &&
            rear_id >= 0 && rear_id <= 4 && equipment.rear_remaining > 0U) {
            --equipment.rear_remaining;
            result.charge_consumed = true;
            if (object_slot_available) {
                Mine mine{};
                mine.x = static_cast<float>(owner.pos_x);
                mine.y = static_cast<float>(owner.pos_y);
                mine.z = static_cast<float>(owner.pos_z);
                mine.definition = rear_id;
                mine.deployer = deployer;
                mine.layer = static_cast<std::uint8_t>(owner.current_layer);
                if (rear_id == 4) {
                    mine.lifetime = 108;
                    // FUN_0040f630 adds the descriptor's vertical offset.
                    mine.z += 0.01F;
                }
                const auto allocation = clock_->allocate(FunRearObjectPool::Placement{
                    static_cast<std::uint16_t>(rear_id), mine.x, mine.y, mine.z, mine.lifetime});
                if (!allocation) {
                    result.pool_refused = true;
                    return result;
                }
                if (allocation->evicted) {
                    erase_slot(allocation->slot);
                    result.object_evicted = true;
                }
                if (rear_id == 1 || rear_id == 2) {
                    auto& rng = cosmetic_rng_ ? *cosmetic_rng_ : local_cosmetic_rng_;
                    // Same allocation call site as course scenery (0x40f839).
                    const auto before = rng;
                    mine.animation_frame = fun_rear_random_frame(next_fun_cosmetic_random(rng));
                    cosmetic_observer_.observe(FunCosmeticDraw::course_object, before, rng);
                }
                mine.slot = allocation->slot;
                mine.creation_order = allocation->order;
                mines_.push_back(mine);
                result.mine_created = true;
            }
        }
        return result;
    }

    // Object pass (FUN_0040f900) followed by the lifetime pass. `targets` are
    // processed in the given order; the drive loop passes ascending participant
    // ids. Objects consumed for one target are not tested for later targets.
    void contact_pass(std::span<RearContactTarget> targets, Update& result,
                      FunRefillWorld* pickups = nullptr,
                      FunRefillWorld::Collected* collected = nullptr,
                      FunFlagWorld* flag = nullptr, const FunModeSession* session = nullptr,
                      std::span<const FunCourseObjectPassEntry> course = {}) {
        prune_evicted();
        result.ordered_contact_pass = true;
        if (flag) flag->begin_object_pass();
        // FUN_0040f900 walks buckets in ascending order, then each bucket's
        // head-linked records newest first. The vector retains creation order;
        // reverse it before a stable bucket sort to reconstruct those chains.
        std::vector<Mine*> ordered;
        ordered.reserve(mines_.size());
        for (auto it = mines_.rbegin(); it != mines_.rend(); ++it) ordered.push_back(&*it);
        std::stable_sort(ordered.begin(), ordered.end(), [this](const Mine* a, const Mine* b) {
            return fun_object_bucket_index(a->x, world_half_extent_) < fun_object_bucket_index(b->x, world_half_extent_);
        });
        std::array<bool, kFunRearPoolCapacity> removed{};
        struct Entry { int bucket; std::uint64_t order; Mine* mine; std::size_t pickup; bool flag{};
                       const FunCourseObjectPassEntry* course{}; };
        std::vector<Entry> combined;
        combined.reserve(ordered.size() + (pickups ? pickups->objects().size() : 0U));
        for (auto* mine : ordered)
            combined.push_back({fun_object_bucket_index(mine->x, world_half_extent_),
                                mine->creation_order, mine, 0U});
        if (pickups && collected) {
            pickups->begin_contacts();
            for (std::size_t i = 0; i < pickups->objects().size(); ++i) {
                const auto& item = pickups->objects()[i];
                combined.push_back({fun_object_bucket_index(item.placement.position.x, world_half_extent_),
                                    item.creation_order, nullptr, i});
            }
        }
        // The ground flag (definition 11, dispatch key 23) is one more entry of this pass; its
        // bucket and creation order place it among the rear items and pickups.
        if (flag && session && flag->pass_open(*session)) {
            const auto ground = flag->ground_flag();
            combined.push_back({fun_object_bucket_index(ground->position.x, world_half_extent_),
                                flag->pass_order(), nullptr, 0U, true});
        }
        // Static course objects (oil, glue, 20-damage and spin records) are pool objects of
        // this pass: FUN_0040f900 links them in the same buckets, creation order applies.
        for (const auto& record : course)
            combined.push_back({record.bucket, record.order, nullptr, 0U, false, &record});
        std::stable_sort(combined.begin(), combined.end(), fun_object_precedes<Entry>);
        std::vector<bool> pickup_consumed(pickups && collected ? pickups->objects().size() : 0U, false);
        for (auto& target : targets) {
            const auto recovery_before = target.car.recovery_timer;
            const auto window = fun_object_candidate_window(target.car, target.params, world_half_extent_);
            for (const auto& entry : combined) {
                if (entry.bucket < window[0] || entry.bucket > window[1]) continue;
                if (entry.flag) {
                    if (flag->pass_contact(*session, target.participant, target.car, target.params))
                        result.ordered_contact_cues.push_back({ContactCueKind::flag, {}, false});
                    continue;
                }
                if (entry.course) {
                    // Course objects have no deployer (owner -1), so every participant contacts
                    // them; the test is the car-box/circle test with the definition radius.
                    const auto& record = *entry.course;
                    if (original_object_contact(target.car, target.params, record.x, record.y, record.z,
                                                fun_course_object_radius(record.definition), false,
                                                1, -1)) {
                        const auto oils = result.oil_contact_positions.size();
                        const auto glues = result.glue_contact_positions.size();
                        dispatch_course_object(record, target, recovery_before, result);
                        if (result.oil_contact_positions.size() != oils)
                            result.ordered_contact_cues.push_back({ContactCueKind::oil, result.oil_contact_positions.back()});
                        if (result.glue_contact_positions.size() != glues)
                            result.ordered_contact_cues.push_back({ContactCueKind::glue, result.glue_contact_positions.back()});
                    }
                    continue;
                }
                if (!entry.mine) {
                    if (!pickup_consumed[entry.pickup]) {
                        FunRefillWorld::Target pickup_target{target.participant, target.car, target.params,
                                                            target.equipment, target.latch};
                        const auto& item = pickups->objects()[entry.pickup];
                        pickup_consumed[entry.pickup] = pickups->collect_item(entry.pickup, pickup_target, *collected);
                        if (pickup_consumed[entry.pickup])
                            result.ordered_contact_cues.push_back({
                                item.definition == 5U ? ContactCueKind::event_zero :
                                item.definition == 9U ? ContactCueKind::armor : ContactCueKind::ammo,
                                {item.placement.position.x, item.placement.position.y}});
                    }
                    continue;
                }
                Mine* mine = entry.mine;
                if (removed[mine->slot]) continue;
                const bool self = mine->deployer == target.participant;
                const bool contact = original_object_contact(
                    target.car, target.params, mine->x, mine->y, mine->z,
                    contact_radius(mine->definition), true, 1,
                    static_cast<std::int8_t>(mine->deployer));
                if (self && !contact) mine->owner_separated = true;
                if (!contact || (self && !mine->owner_separated)) continue;
                const auto shields = result.shield_positions.size();
                const auto impacts = result.impact_positions.size();
                const auto oils = result.oil_contact_positions.size();
                const auto glues = result.glue_contact_positions.size();
                if (dispatch(*mine, target, recovery_before, result)) removed[mine->slot] = true;
                if (result.shield_positions.size() != shields)
                    result.ordered_contact_cues.push_back({ContactCueKind::shield, result.shield_positions.back()});
                if (result.impact_positions.size() != impacts)
                    result.ordered_contact_cues.push_back({ContactCueKind::impact, result.impact_positions.back()});
                if (result.oil_contact_positions.size() != oils)
                    result.ordered_contact_cues.push_back({ContactCueKind::oil, result.oil_contact_positions.back()});
                if (result.glue_contact_positions.size() != glues)
                    result.ordered_contact_cues.push_back({ContactCueKind::glue, result.glue_contact_positions.back()});
            }
        }
        if (pickups && collected) pickups->remove_collected(pickup_consumed);
        for (Mine* mine : ordered) {
            if (removed[mine->slot]) continue;
            --mine->lifetime;
            if (mine->lifetime < 0) {
                if (mine->definition == 4) {
                    // FUN_004101c0: the slot-12 effect precedes the eight fragments.
                    result.impact_spawns.push_back({12U, {mine->x, mine->y, mine->z}, mine->layer});
                    result.cluster_expirations.push_back({mine->x, mine->y, mine->z});
                    result.cluster_deployers.push_back(mine->deployer);
                }
                removed[mine->slot] = true;
            } else if (mine->definition == 0 || mine->definition == 3) {
                // Both initialized definitions reload 8 and wrap at 10 frames.
                if (--mine->animation_countdown == 0U) {
                    mine->animation_countdown = 8U;
                    mine->animation_frame = static_cast<std::uint8_t>((mine->animation_frame + 1U) % 10U);
                }
            }
        }
        for (auto it = mines_.begin(); it != mines_.end();)
            if (removed[it->slot]) it = erase_mine(it);
            else ++it;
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
    // Consumed or expired object: free its pool slot (unlink and timer -1 in the
    // original) and remove it from the creation-ordered list.
    std::vector<Mine>::iterator erase_mine(std::vector<Mine>::iterator it) {
        clock_->release(it->slot, it->creation_order);
        return mines_.erase(it);
    }

    // Evicted object: the pool already reassigned its slot to the new object.
    void erase_slot(std::size_t slot) {
        for (auto it = mines_.begin(); it != mines_.end(); ++it) {
            if (it->slot == slot) {
                mines_.erase(it);
                return;
            }
        }
    }

    // FUN_0040cf60 radius term: mines (0, 3) use 0.01, the others 0.
    [[nodiscard]] static double contact_radius(std::int32_t definition) noexcept {
        return (definition == 0 || definition == 3) ? static_cast<double>(0.01F) : 0.0;
    }

    static void note(Update& result, const RearContactTarget& target, const Mine& mine,
                     bool damage_applied, bool blocked) {
        result.contacts.push_back({target.participant, mine.deployer, damage_applied, blocked, mine.slot});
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
                // FUN_0040fcd0 0x40fef2: slot 12 at the object, flag 0 (captured).
                result.impact_spawns.push_back({12U, {mine.x, mine.y, mine.z}, mine.layer});
                if (target.equipment.special_remaining != 0U) {
                    target.equipment.special_remaining = 0U;
                    result.shield_positions.push_back({
                        static_cast<float>(car.pos_x), static_cast<float>(car.pos_y)});
                } else if (const auto effect = fun_emp_effect_index(car.forward_x, car.vel_y)) {
                    // FUN_0040e5a0 returns true when the activation started (the
                    // mask was clear); only then is the slot-18 effect spawned.
                    if (car.emp.activate(*effect, 360))
                        result.emp_attachments.push_back({target.participant, mine.layer});
                }
            } else {
                note(result, target, mine, false, true);
            }
            return true;
        default:  // mine (0): 30 damage; cluster (4): 40 damage and impact kick
            if (apply_fun_projectile_damage(car, target.equipment, mine.definition == 4 ? 40 : 30,
                                            false)) {
                note(result, target, mine, true, false);
                result.impact_positions.push_back({mine.x, mine.y});
                // FUN_0040fcd0 0x40fcff / 0x40fe2c: slot 13 at the object, flag 1 (captured).
                result.impact_spawns.push_back({13U, {mine.x, mine.y, mine.z}, mine.layer});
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
                result.shield_positions.push_back({
                    static_cast<float>(car.pos_x), static_cast<float>(car.pos_y)});
                note(result, target, mine, false, true);
            }
            return true;
        }
    }

    // Course-object effects (FUN_0040fcd0 cases 3 to 6, dispatch keys 10, 11, 12, 13). Keys 10
    // and 11 are shared with the rear oil and glue, so they use the same effects.
    void dispatch_course_object(const FunCourseObjectPassEntry& record, RearContactTarget& target,
                                std::int32_t recovery_before, Update& result) {
        OriginalVehicleState& car = target.car;
        switch (record.definition) {
        case 6:  // oil, case 3 (0x40fd60): recovery 180, no damage, object persists
            if (recovery_before == 0) result.oil_contact_positions.push_back({record.x, record.y});
            car.recovery_timer = 3 * static_cast<std::int32_t>(kOriginalIntegrationDivisor) / 2;
            return;
        case 7:  // glue, case 4 (0x40fda1): glue flag, object persists
            if (!car.glue_prev) result.glue_contact_positions.push_back({record.x, record.y});
            car.glue_active = true;
            return;
        case 8:  // 20 damage on a cooldown, case 5 (0x40fdd5 -> FUN_0040e550)
            if (car.hazard_cooldown != 0) return;
            // FUN_0040e550 pushes +0xaa4 at 0x40e55d..0x40e563 even
            // during a recent hit by a different participant.
            if (apply_fun_projectile_damage(car, target.equipment, 20)) {
                record_fun_damage_penalty(car, target.participant, target.participant);
                car.fun_self_source_this_tick = true;
            }
            car.hazard_cooldown = static_cast<std::int32_t>(kOriginalIntegrationDivisor) / 5;
            return;
        default:  // 12: oil spin, case 6 (0x4100ba -> FUN_0040efd0)
            apply_course_oil_spin_contact(car);
            return;
        }
    }

    void prune_evicted() const noexcept {
        std::erase_if(mines_, [this](const Mine& mine) {
            return !clock_->owns(mine.slot, mine.creation_order);
        });
    }
    mutable std::vector<Mine> mines_;  // creation order; slots are shared with pickups
    float world_half_extent_;
    std::uint32_t* cosmetic_rng_{};
    FunCosmeticObserver cosmetic_observer_{};
    std::uint32_t local_cosmetic_rng_{};
    FunObjectClock local_clock_{};
    FunObjectClock* clock_;
};

} // namespace mcr::simulation
