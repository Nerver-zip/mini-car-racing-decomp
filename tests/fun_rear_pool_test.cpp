// Rear-object pool semantics recovered from FUN_0040f630 (allocate) and
// FUN_0040f900 (per-tick update). Evidence: analysis/evidence/MCR-13-REAR-POOL-LIMITS.md.
// Deterministic; no assets, RNG or graphics are needed.

#include "mcr/simulation/fun_rear_pool.hpp"

#include <cstdio>
#include <cstdlib>

namespace {

using mcr::simulation::FunRearObjectPool;

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

FunRearObjectPool::Placement item(std::uint16_t kind, std::int32_t timer = 100) {
    FunRearObjectPool::Placement p;
    p.kind = kind;
    p.timer = timer;
    return p;
}

void fill(FunRearObjectPool& pool, std::uint16_t kind) {
    for (std::size_t i = 0; i < FunRearObjectPool::capacity; ++i) {
        const auto result = pool.allocate(item(kind));
        if (!result || result->slot != i || result->evicted) {
            check(false, "filling an empty pool uses slots in index order without eviction");
            return;
        }
    }
}

void test_pickup_animation() {
    FunRearObjectPool pool;
    const auto money = pool.allocate(item(5, FunRearObjectPool::pickup_lifetime));
    const auto repair = pool.allocate(item(9, FunRearObjectPool::pickup_lifetime));
    if (!money || !repair) return check(false, "failed to allocate pickups");
    const auto advance = [&](int ticks) {
        while (ticks-- > 0) pool.tick([](auto, auto) {});
    };
    const auto expect = [&](int frame, int remaining, int repair_remaining) {
        const auto a = pool.at(money->slot).pickup_animation();
        const auto b = pool.at(repair->slot).pickup_animation();
        check(a.frame == frame && a.remaining == remaining, "cash pickup phase");
        check(b.frame == 0 && b.remaining == repair_remaining, "repair pickup phase");
    };
    expect(0, 5, 6);
    advance(2); // setup and tick 0
    expect(0, 3, 4);
    advance(3);
    expect(1, 5, 1);
    advance(144);
    expect(29, 1, 1);
    advance(1);
    expect(0, 5, 6);
    advance(392); // tick 540
    expect(18, 3, 4);
    pool.release(money->slot);
    check(pool.at(money->slot).pickup_animation().remaining == 0, "released pickup");
    const auto other = pool.allocate(item(4));
    check(other && pool.at(other->slot).pickup_animation().remaining == 0, "non-pickup reuse");
}

void test_capacity_and_free_slot_order() {
    FunRearObjectPool pool;
    check(FunRearObjectPool::capacity == 600U, "pool holds 600 entries (0x258)");
    fill(pool, 0U);
    check(pool.active_count() == 600U, "600 objects are active after filling");
}

void test_free_slot_before_eviction() {
    // Slot 300 has a timer of 0 and expires on the first tick; the rest are long-lived
    // kind 1 objects. A new object must take the free slot, not evict a kind 1 object.
    FunRearObjectPool pool;
    const std::size_t expired = 300U;
    for (std::size_t i = 0; i < FunRearObjectPool::capacity; ++i) {
        const auto r = pool.allocate(item(1U, i == expired ? 0 : 100));
        if (!r) std::abort();
    }
    pool.tick([](std::size_t, std::uint16_t) {});
    check(!pool.is_active(expired), "a timer of 0 expires on the first tick (native dec; jns)");
    const auto next = pool.allocate(item(0U));
    check(next && next->slot == expired && !next->evicted,
          "a free slot is reused before any eviction");
}

void test_pass_one_prefers_kinds_one_and_two() {
    FunRearObjectPool pool;
    for (std::size_t i = 0; i < FunRearObjectPool::capacity; ++i) {
        const std::uint16_t kind = (i == 407U) ? 2U : 0U;
        (void)pool.allocate(item(kind));
    }
    const auto result = pool.allocate(item(0U));
    check(result && result->slot == 407U && result->evicted && *result->evicted == 407U,
          "full pool evicts the first kind 1/2 object (pass 1) before kind 0");
}

void test_pass_two_evicts_first_non_protected() {
    FunRearObjectPool pool;
    fill(pool, 11U);  // every object is protected except the last one
    FunRearObjectPool mixed;
    for (std::size_t i = 0; i < FunRearObjectPool::capacity; ++i) {
        (void)mixed.allocate(item(i == 599U ? 0U : 11U));
    }
    const auto result = mixed.allocate(item(3U));
    check(result && result->slot == 599U && result->evicted && *result->evicted == 599U,
          "pass 2 evicts the first object whose kind is not 11");
}

void test_all_protected_pool_refuses() {
    FunRearObjectPool pool;
    fill(pool, 11U);
    check(!pool.allocate(item(0U)).has_value(),
          "a pool full of kind 11 refuses new objects (no eviction)");
    check(pool.active_count() == 600U, "refused allocation leaves the pool unchanged");
}

void test_original_full_pool_sequence() {
    // r65 cloned the original manager, populated it through FUN_0040f630,
    // then allocated three mines after kinds 1 and 2 occupied slots 5/501.
    FunRearObjectPool pool;
    for (std::size_t i = 0; i < FunRearObjectPool::capacity; ++i) {
        const std::uint16_t kind = i == 5U ? 1U : (i == 501U ? 2U : 0U);
        const auto result = pool.allocate(item(kind));
        check(result && result->slot == i && !result->evicted,
              "r65: original fill uses every slot in index order");
    }
    for (const std::size_t expected : {5U, 501U, 0U}) {
        const auto result = pool.allocate(item(0U));
        check(result && result->slot == expected && result->evicted == expected,
              "r65: full-pool priority and fallback eviction match original");
    }
    check(pool.active_count() == 600U, "r65: evictions retain a full pool");
    // The original probe prepared kind words 11 on all linked records; a new
    // native protected pool has the same allocator-visible kind/timer state.
    FunRearObjectPool protected_pool;
    fill(protected_pool, 11U);
    check(!protected_pool.allocate(item(0U)) && protected_pool.active_count() == 600U,
          "r65: prepared all-protected pool refuses and remains full");
}

void test_expiry_hook_runs_before_free() {
    FunRearObjectPool pool;
    (void)pool.allocate(item(4U, 0));
    std::size_t hook_slot = 99U;
    std::uint16_t hook_kind = 0U;
    pool.tick([&](std::size_t slot, std::uint16_t kind) {
        hook_slot = slot;
        hook_kind = kind;
    });
    check(hook_slot == 0U && hook_kind == 4U, "expiry hook receives slot and kind");
    check(!pool.is_active(0U), "expired object is freed after the hook");
}

} // namespace

int main() {
    test_pickup_animation();
    test_capacity_and_free_slot_order();
    test_free_slot_before_eviction();
    test_pass_one_prefers_kinds_one_and_two();
    test_pass_two_evicts_first_non_protected();
    test_all_protected_pool_refuses();
    test_original_full_pool_sequence();
    test_expiry_hook_runs_before_free();
    if (failures != 0) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::puts("fun-rear-pool: all checks passed");
    return 0;
}
