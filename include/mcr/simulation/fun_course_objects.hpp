#pragma once

#include "mcr/simulation/fun_gameplay_rng.hpp"
#include "mcr/simulation/fun_object_buckets.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation {

// Static course records as world objects. FUN_0041fce0 walks the record table
// (`[coord+0x83dc]`, count `[+0x83e4]`, stride 0x1c) at 0x4200d9..0x42018a after
// the initial pickup pass (0x4200c4 -> FUN_00421920). Each record whose type word
// (+0x18) is 0, 1, 2 or 5 is allocated through FUN_0040f630 in record order with
// owner -1 and audio off. Types 3 and 4 are booster arrows and are not allocated.
//
// Definition and dispatch key (MCR-13-REAR-POOL-LIMITS.md, section 21):
//   type 0 -> definition 6, key 10 (oil recovery, case 3 at 0x40fd60)
//   type 1 -> definition 7, key 11 (glue, case 4 at 0x40fda1)
//   type 2 -> definition 8, key 12 (20 damage, case 5 at 0x40fdd5)
//   type 5 -> definition 12, key 13 (oil spin, case 6 at 0x4100ba)
// Their definitions have a zero timer float (lifetime 0x40000000), an animated
// flag of 0 (one cosmetic draw per creation at 0x40f839) and no protection, so
// they are evicted only by the pass-2 rule (any object except definition 11).
// Contact radius added to the car's bounding radius by the object pass: the float at
// record +0x10 of the definition's dispatch row. The initializer stores 0.14f for
// definition 12 (stack entry 0x214, MCR-13-REAR-POOL-LIMITS.md section 22) and zero for
// definitions 6, 7 and 8.
[[nodiscard]] constexpr float fun_course_object_radius(std::uint16_t definition) noexcept {
    return definition == 12U ? 0.14F : 0.0F;
}

// One course object as an entry of the unified object pass. The bucket and creation order
// use the same keys as rear items and pickups, so FUN_0040f900 interleaves them.
struct FunCourseObjectPassEntry {
    int bucket{};
    std::uint64_t order{};
    std::uint16_t definition{};
    std::size_t hazard_index{};
    float x{};
    float y{};
    float z{};
};

struct FunCourseObjectSpec {
    std::size_t hazard_index{};  // index into CourseCollisionWorld::hazards()
    std::uint16_t record_type{};
    std::uint16_t definition{};
    std::uint16_t dispatch_key{};
    float x{};
    float y{};
    float z{};
};

[[nodiscard]] constexpr std::optional<std::uint16_t> fun_course_object_definition(
    std::uint16_t record_type) noexcept {
    switch (record_type) {
    case 0U: return std::uint16_t{6U};
    case 1U: return std::uint16_t{7U};
    case 2U: return std::uint16_t{8U};
    case 5U: return std::uint16_t{12U};
    default: return std::nullopt;
    }
}

// Dword at manager+0x20*definition (initializer FUN_0040f060; the 32-byte
// records are copied at 0x40f4f8..0x40f5d5 from stack entries stored at
// 0x40f0c5..0x40f204). Returns 0 for definitions outside the course set; the
// full table is in MCR-13-REAR-POOL-LIMITS.md, section 21.
[[nodiscard]] constexpr std::uint16_t fun_course_object_dispatch_key(std::uint16_t definition) noexcept {
    switch (definition) {
    case 6U: return 10U;
    case 7U: return 11U;
    case 8U: return 12U;
    case 12U: return 13U;
    default: return 0U;
    }
}

[[nodiscard]] inline std::vector<FunCourseObjectSpec> fun_course_object_plan(
    std::span<const CourseHazard> hazards) {
    std::vector<FunCourseObjectSpec> plan;
    for (std::size_t i = 0; i < hazards.size(); ++i) {
        const auto definition = fun_course_object_definition(hazards[i].record_type);
        if (!definition) continue;
        plan.push_back({i, hazards[i].record_type, *definition,
                        fun_course_object_dispatch_key(*definition),
                        hazards[i].x, hazards[i].y, hazards[i].z});
    }
    return plan;
}

// Pool occupancy of the static course objects, shared with pickups, rear items
// and the flag through one FunObjectClock (the original's single 600-slot pool).
class FunCourseObjectRegistry {
public:
    struct Entry {
        std::size_t hazard_index{};
        FunObjectClock::Handle handle{};
        std::uint16_t definition{};
        float x{};
        float y{};
        float z{};
    };

    // Allocates in record order. A successful creation draws once from the
    // cosmetic stream (FUN_0040f839, animated flag 0). Returns false at the first
    // refusal; the original then fails the whole setup (0x4200cd returns 0),
    // which this caller reports instead of aborting.
    [[nodiscard]] bool allocate(std::span<const CourseHazard> hazards, FunObjectClock& clock,
                                std::uint32_t& cosmetic_rng, FunCosmeticObserver observer = {}) {
        release(clock);
        for (const auto& spec : fun_course_object_plan(hazards)) {
            const auto handle = clock.allocate({spec.definition, spec.x, spec.y, spec.z, 0x40000000});
            if (!handle) return false;
            observer.draw(FunCosmeticDraw::course_object, cosmetic_rng);
            entries_.push_back({spec.hazard_index, *handle, spec.definition, spec.x, spec.y, spec.z});
        }
        return true;
    }

    void release(FunObjectClock& clock) noexcept {
        for (const auto& entry : entries_) clock.release(entry.handle.slot, entry.handle.order);
        entries_.clear();
    }

    // Writes each course hazard's pool state. Registered records are contacted by the
    // object pass (the vehicle pre-pass skips them); an evicted record is not linked into
    // that pass, so it stops contacting cars.
    void apply(CourseCollisionWorld& world, const FunObjectClock& clock) const {
        for (const auto& entry : entries_) {
            world.set_hazard_object_pass(entry.hazard_index, true);
            world.set_hazard_pool_active(entry.hazard_index,
                                         clock.owns(entry.handle.slot, entry.handle.order));
        }
    }

    // Pass entries for the live course objects, in creation order with their bucket on
    // the X axis (FUN_0040f630 bucket formula, see fun_object_bucket_index).
    [[nodiscard]] std::vector<FunCourseObjectPassEntry> pass_entries(
        const FunObjectClock& clock, float world_half_extent) const {
        std::vector<FunCourseObjectPassEntry> out;
        for (const auto& entry : entries_) {
            if (!clock.owns(entry.handle.slot, entry.handle.order)) continue;
            out.push_back({fun_object_bucket_index(entry.x, world_half_extent), entry.handle.order,
                           entry.definition, entry.hazard_index, entry.x, entry.y, entry.z});
        }
        return out;
    }

    [[nodiscard]] bool active(std::size_t entry, const FunObjectClock& clock) const noexcept {
        return entry < entries_.size() &&
               clock.owns(entries_[entry].handle.slot, entries_[entry].handle.order);
    }

    [[nodiscard]] const std::vector<Entry>& entries() const noexcept { return entries_; }

private:
    std::vector<Entry> entries_;
};

} // namespace mcr::simulation
