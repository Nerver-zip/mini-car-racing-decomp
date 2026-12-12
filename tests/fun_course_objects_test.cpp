// Static course objects in the shared 600-slot pool (MCR-13-REAR-POOL-LIMITS.md, section 21).
// Mapping, record order, pass-2 evictability, refusal, release and the physics gate are
// checked here; the canonical DAT census is in fun_course_objects_asset_test.cpp.

#include "mcr/simulation/fun_course_object_rng.hpp"
#include "mcr/simulation/fun_course_objects.hpp"
#include "mcr/simulation/fun_refill_world.hpp"

#include <cstdint>
#include <iostream>
#include <optional>
#include <vector>

using namespace mcr::simulation;

namespace {

CourseHazard hazard(std::uint16_t type, float x) { return CourseHazard{type, x, 0.0F, 0.0F}; }

} // namespace

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) { std::cerr << "FAIL: " << label << "\n"; ++failures; }
    };

    // Record type -> definition (0x42010d..0x42017d) and definition -> dispatch key.
    check(fun_course_object_definition(0U) == std::optional<std::uint16_t>{6U} &&
              fun_course_object_definition(1U) == std::optional<std::uint16_t>{7U} &&
              fun_course_object_definition(2U) == std::optional<std::uint16_t>{8U} &&
              fun_course_object_definition(5U) == std::optional<std::uint16_t>{12U},
          "types 0, 1, 2 and 5 map to definitions 6, 7, 8 and 12");
    check(!fun_course_object_definition(3U) && !fun_course_object_definition(4U),
          "booster records (types 3 and 4) are not allocated");
    check(fun_course_object_dispatch_key(6U) == 10U && fun_course_object_dispatch_key(7U) == 11U &&
              fun_course_object_dispatch_key(8U) == 12U && fun_course_object_dispatch_key(12U) == 13U,
          "dispatch keys 10, 11, 12 and 13 select the oil, glue, damage and spin cases");

    // Plan keeps record order and skips boosters (census order for world-41 style records).
    const std::vector<CourseHazard> hazards{hazard(3U, 0.0F), hazard(0U, 1.0F), hazard(1U, 2.0F),
                                            hazard(2U, 3.0F), hazard(5U, 4.0F), hazard(4U, 5.0F),
                                            hazard(5U, 6.0F)};
    const auto plan = fun_course_object_plan(hazards);
    check(plan.size() == 5U && plan[0].hazard_index == 1U && plan[0].definition == 6U &&
              plan[1].hazard_index == 2U && plan[1].definition == 7U &&
              plan[2].hazard_index == 3U && plan[2].definition == 8U &&
              plan[3].hazard_index == 4U && plan[3].definition == 12U && plan[3].dispatch_key == 13U &&
              plan[4].hazard_index == 6U && plan[4].x == 6.0F,
          "plan is the type 0/1/2/5 records in record order");

    // Allocation after the 22 initial pickups: course objects take the next free slots in
    // record order, with one cosmetic draw each (the same count as the RNG helper).
    {
        FunObjectClock clock;
        for (int i = 0; i < 22; ++i) {
            const auto kind = static_cast<std::uint16_t>(i % 2 == 0 ? 9 : 10);
            check(clock.allocate({kind, static_cast<float>(i), 0.0F, 0.0F, 0x40000000}).has_value(),
                  "initial pickup fits");
        }
        FunCourseObjectRegistry registry;
        std::uint32_t rng = 0U;
        std::uint32_t reference = 0U;
        check(registry.allocate(hazards, clock, rng), "course records fit after pickups");
        check(registry.entries().size() == 5U, "one pool object per allocated record");
        bool ordered = true;
        for (std::size_t i = 0; i < registry.entries().size(); ++i) {
            ordered &= registry.entries()[i].handle.slot == 22U + i;
            ordered &= registry.entries()[i].handle.order == 22U + i;
        }
        check(ordered, "course objects take slots 22..26 in record order");
        check(advance_original_course_object_rng(hazards, 22U, reference) && rng == reference,
              "one cosmetic draw per course object, matching the RNG helper");
        check(clock.pool.at(22U).kind == 6U && clock.pool.at(23U).kind == 7U &&
                  clock.pool.at(24U).kind == 8U && clock.pool.at(25U).kind == 12U &&
                  clock.pool.at(26U).kind == 12U,
              "pool records carry definitions 6, 7, 8, 12, 12");
        check(clock.pool.at(22U).timer == 0x40000000 && clock.pool.at(22U).timer >= 0,
              "course objects never expire (timer 0x40000000)");

        // Release frees exactly these slots; a later setup reuses them in the same order.
        registry.release(clock);
        check(registry.entries().empty() && clock.pool.active_count() == 22U,
              "release frees the course slots and leaves pickups");
        std::uint32_t rng_again = 0U;
        check(registry.allocate(hazards, clock, rng_again) && registry.entries()[0].handle.slot == 22U,
              "a new setup reuses the released slots");
    }

    // Eviction order. Slot 0 holds the protected flag, slots 1 and 2 the course objects of
    // types 0 and 1, slot 3 an oil (definition 1); the rest are mines. A full-pool deploy
    // first evicts the oil (pass 1). The next deploy finds no oil or glue and evicts the
    // lowest-index non-flag object, the type-0 course object at slot 1 (pass 2).
    {
        FunObjectClock clock;
        check(clock.allocate({11U, 0.0F, 0.0F, 0.0F, 0x40000000}).has_value(), "flag fits");
        FunCourseObjectRegistry registry;
        std::uint32_t rng = 0U;
        const std::vector<CourseHazard> two{hazard(0U, 1.0F), hazard(1U, 2.0F)};
        check(registry.allocate(two, clock, rng) && registry.entries()[0].handle.slot == 1U &&
                  registry.entries()[1].handle.slot == 2U,
              "course objects occupy slots 1 and 2 after the flag");
        const auto oil = clock.allocate({1U, 3.0F, 0.0F, 0.0F, 0x40000000});
        check(oil && oil->slot == 3U, "oil occupies slot 3");
        for (std::size_t n = clock.pool.active_count(); n < FunRearObjectPool::capacity; ++n)
            check(clock.allocate({0U, 4.0F, 0.0F, 0.0F, 0x40000000}).has_value(), "mine fills the pool");
        check(clock.pool.active_count() == FunRearObjectPool::capacity, "pool is full");

        // Handle::evicted only reports that an eviction happened; the victim is identified by
        // its generation (owns) or by the course entry that stops being active.
        const auto first = clock.allocate({0U, 5.0F, 0.0F, 0.0F, 0x40000000});
        check(first && first->evicted && first->slot == 3U && !clock.owns(oil->slot, oil->order),
              "pass 1 evicts the oil, not a course object");
        check(registry.active(0U, clock) && registry.active(1U, clock),
              "course objects survive a pass-1 eviction");

        const auto second = clock.allocate({0U, 6.0F, 0.0F, 0.0F, 0x40000000});
        check(second && second->evicted && second->slot == 1U,
              "pass 2 evicts the lowest-index non-flag object (type-0 course object)");
        check(!registry.active(0U, clock) && registry.active(1U, clock),
              "an evicted course object is no longer active");
        check(clock.pool.at(0U).kind == 11U && clock.owns(0U, 0U),
              "the protected flag is never evicted");

        // The physics gate follows the pool: the evicted record stops contacting cars.
        CourseCollisionWorld world;
        for (const auto& record : two) world.add_hazard(record);
        registry.apply(world, clock);
        check(!world.hazards()[0].pool_active && world.hazards()[1].pool_active,
              "apply() writes the pool state onto the matching hazard records");
    }

    // A pool full of protected flags refuses every course object; nothing is registered.
    {
        FunObjectClock clock;
        for (std::size_t i = 0; i < FunRearObjectPool::capacity; ++i)
            check(clock.allocate({11U, 0.0F, 0.0F, 0.0F, 0x40000000}).has_value(), "flag fills pool");
        FunCourseObjectRegistry registry;
        std::uint32_t rng = 7U;
        check(!registry.allocate(hazards, clock, rng) && registry.entries().empty() && rng == 7U,
              "a protected-only pool refuses course objects without drawing");
    }

    // Initial pickup pass (0x4200b9): Time Trial (coordinator mode 1) skips it; other setups run it.
    check(!fun_initial_pickup_pass_runs(true) && fun_initial_pickup_pass_runs(false),
          "time trial skips the initial pickup pass, other setups run it");

    if (failures == 0) std::cout << "fun-course-objects: all checks passed\n";
    return failures == 0 ? 0 : 1;
}
