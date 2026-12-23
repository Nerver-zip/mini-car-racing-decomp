#pragma once

#include "mcr/simulation/binding.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_initial_pickups.hpp"
#include "mcr/simulation/fun_low_health_latch.hpp"
#include "mcr/simulation/fun_object_buckets.hpp"
#include "mcr/simulation/original_object_contact.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace mcr::simulation {

// Definition 9 (Armor Up) contact, 0x410034..0x410081: the latch is cleared,
// health becomes the upgraded maximum (+0x904 -> +0x908, equal to max_health
// in this model) without comparing with the current health. The caller
// consumes the object.
inline void fun_armor_up_pickup(OriginalVehicleState& car) noexcept {
    car.low_health.clear();
    car.current_health = car.max_health;
}

// Definitions 9 and 10 / interaction kinds 21 and 22.
// The caller owns the course and RNG and decides when the session is active.
class FunRefillWorld {
public:
    struct Collected {
        std::size_t armor{};
        std::size_t ammo{};
        std::vector<FunInitialPickup> contacts;
        std::vector<std::uint8_t> participants;
        std::size_t event_zero{};
        [[nodiscard]] std::size_t total() const noexcept { return armor + ammo + event_zero; }
    };
    struct Target {
        std::uint8_t participant;
        OriginalVehicleState& car;
        const OriginalVehicleParameters& params;
        FunRefillState& equipment;
    };
    explicit FunRefillWorld(const CourseCollisionWorld& course, FunObjectClock* clock = nullptr)
        : course_(&course), clock_(clock ? clock : &local_clock_) {}

    void reset() {
        for (const auto& item : objects_) clock_->release(item.pool_slot, item.creation_order);
        objects_.clear(); armor_collected_ = 0U;
    }

    // QA replay only: restore captured pickup positions without invoking the RNG placer.
    void probe_set_objects(std::vector<FunInitialPickup> objects) {
        reset();
        for (auto& item : objects) add_item(std::move(item));
    }

    void initialize(std::size_t count, std::span<const formats::AsphaltDuellCoursePoint> cars,
                    std::uint32_t& rng) {
        reset();
        if (count > 600U) count = 600U;
        for (std::size_t i = 0; i < count; ++i) {
            if (auto item = place_fun_refill(*course_, cars, rng))
                add_item({*item, 10U});
        }
    }

    void initialize_original(std::span<const formats::AsphaltDuellCoursePoint> cars,
                             std::uint32_t& rng, bool keep_flag, PickupObserver observer = {}) {
        reset();
        auto initial = initial_fun_pickups(*course_, cars, rng, keep_flag, observer);
        for (auto& item : initial) add_item(std::move(item));
    }

    // Versus uses definitions 5 and 9. Replacements at 0x42077e and
    // 0x42079e are confined to the Fun branch of the coordinator.
    void initialize_versus(std::span<const formats::AsphaltDuellCoursePoint> cars,
                           std::uint32_t& rng, PickupObserver observer = {}) {
        reset();
        auto initial = initial_fun_pickups(*course_, cars, rng, false, observer, true);
        for (auto& item : initial) add_item(std::move(item));
    }

    // Contact primitive for a shared rear/pickup pass. The caller owns the
    // consumed bitmap and supplies candidates in bucket and creation order.
    void begin_contacts() noexcept { armor_collected_ = 0U; }
    bool collect_item(std::size_t index, Target& target, Collected& collected) {
        const auto& item = objects_.at(index);
        const auto& p = item.placement.position;
        const float z = p.z + (item.definition == 10U ? 0.01F : 0.0F);
        const float radius = item.definition == 5U ? 0.04F : 0.05F;
        // FUN_0040f900 supplies the definition row's +0x1c contact mode.
        // Versus event zero (5), Armor Up (9) and Ammo Up (10) use mode 0.
        // All pickup nodes have owner -1.
        const std::int32_t mode = 0;
        if (!original_object_contact(target.car, target.params, p.x, p.y, z, radius,
                                     true, mode, -1)) return false;
        if (item.definition == 5U) {
            ++collected.event_zero; // 0x40fe04 calls 0x40eb50(0)
        } else if (item.definition == 9U) {
            fun_armor_up_pickup(target.car);
            ++armor_collected_;
            ++collected.armor;
        } else {
            refill_fun_equipment(target.equipment);
            ++collected.ammo;
        }
        collected.contacts.push_back(item);
        collected.participants.push_back(target.participant);
        return true;
    }
    void remove_collected(const std::vector<bool>& consumed) {
        std::size_t index = 0U;
        std::erase_if(objects_, [&](const FunInitialPickup& item) {
            if (!consumed[index++]) return false;
            clock_->release(item.pool_slot, item.creation_order);
            return true;
        });
    }

    // Money uses radius 0.04, armor and ammo 0.05. The world-41 ammo
    // object is raised by 0.01 after placement; other themes remain unverified.
    Collected collect(std::span<Target> targets) {
        prune_evicted();
        Collected collected{};
        armor_collected_ = 0;
        // FUN_0040f900 visits cars in order, then buckets ascending and each
        // bucket's head-linked objects newest first. Keep the backing vector in
        // creation order, so later replacement retains the same chain order.
        std::vector<std::size_t> ordered;
        ordered.reserve(objects_.size());
        for (std::size_t i = objects_.size(); i > 0; --i) ordered.push_back(i - 1U);
        const float half_extent = course_->world_half_extent();
        std::stable_sort(ordered.begin(), ordered.end(), [&](std::size_t a, std::size_t b) {
            return fun_object_bucket_index(objects_[a].placement.position.x, half_extent) <
                   fun_object_bucket_index(objects_[b].placement.position.x, half_extent);
        });
        std::vector<bool> consumed(objects_.size(), false);
        for (auto& target : targets) {
            const auto window = fun_object_candidate_window(target.car, target.params, half_extent);
            for (const auto index : ordered) {
                if (consumed[index]) continue;
                const auto& item = objects_[index];
                const int bucket = fun_object_bucket_index(item.placement.position.x, half_extent);
                if (bucket < window[0] || bucket > window[1]) continue;
                consumed[index] = collect_item(index, target, collected);
            }
        }
        remove_collected(consumed);
        return collected;
    }

    Collected collect(OriginalVehicleState& car, const OriginalVehicleParameters& params,
                      FunRefillState& equipment) {
        Target target{0U, car, params, equipment};
        return collect(std::span<Target>(&target, 1U));
    }

    std::vector<FunRefillPlacement> replace(std::span<const formats::AsphaltDuellCoursePoint> cars,
                                             const Collected& collected, std::uint32_t& rng,
                                             PickupObserver observer = {}) {
        std::vector<FunRefillPlacement> spawned;
        for (const auto [definition, count] :
             {std::pair{std::uint8_t{9}, collected.armor},
              std::pair{std::uint8_t{10}, collected.ammo}}) {
            for (std::size_t i = 0; i < count; ++i) {
                if (auto item = place_fun_refill(*course_, cars, rng, observer)) {
                    if (add_item({*item, definition})) spawned.push_back(*item);
                }
            }
        }
        return spawned;
    }

    std::vector<FunRefillPlacement> replace(const OriginalVehicleState& car, const Collected& collected,
                                             std::uint32_t& rng) {
        const formats::AsphaltDuellCoursePoint position{
            static_cast<float>(car.pos_x), static_cast<float>(car.pos_y), static_cast<float>(car.pos_z)};
        return replace(std::span<const formats::AsphaltDuellCoursePoint>(&position, 1U), collected, rng);
    }

    std::size_t update(OriginalVehicleState& car, const OriginalVehicleParameters& params,
                       FunRefillState& equipment, std::uint32_t& rng) {
        const auto collected = collect(car, params, equipment);
        replace(car, collected, rng);
        return collected.total();
    }

    [[nodiscard]] const std::vector<FunInitialPickup>& objects() const noexcept {
        prune_evicted();
        return objects_;
    }
    [[nodiscard]] std::size_t armor_collected() const noexcept { return armor_collected_; }

private:
    void prune_evicted() const noexcept {
        std::erase_if(objects_, [this](const FunInitialPickup& item) {
            return !clock_->owns(item.pool_slot, item.creation_order);
        });
    }
    bool add_item(FunInitialPickup item) {
        const auto& p = item.placement.position;
        const auto handle = clock_->allocate({item.definition, p.x, p.y, p.z, FunRearObjectPool::pickup_lifetime});
        if (!handle) return false;
        item.pool_slot = handle->slot;
        item.creation_order = handle->order;
        prune_evicted();
        objects_.push_back(std::move(item));
        return true;
    }
    Binding<const CourseCollisionWorld> course_;
    FunObjectClock local_clock_{};
    Binding<FunObjectClock> clock_;
    mutable std::vector<FunInitialPickup> objects_;
    std::size_t armor_collected_{};
};

// FUN_0041fce0 at 0x4200b9: the initial pickup pass runs unless the coordinator is in mode 1
// (Time Trial). The static course objects are still allocated in that case (MCR-13-REAR-POOL-LIMITS.md,
// section 22). The native Fun session rejects Time Trial, so this is a structural mirror.
[[nodiscard]] constexpr bool fun_initial_pickup_pass_runs(bool time_trial) noexcept {
    return !time_trial;
}

} // namespace mcr::simulation
