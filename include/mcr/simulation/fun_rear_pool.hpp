#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace mcr::simulation {

// Shared world-object pool of the original (FUN_0040f630 allocate, FUN_0040f900
// per-tick update). Recovered semantics are in MCR-13-REAR-POOL-LIMITS.md.
//
// - 600 slots (0x258), each with timer +0x10; a negative timer means free.
// - Allocation takes the first free slot in index order.
// - When no slot is free, pass 1 evicts the first active object whose
//   definition kind is 1 or 2. If none, pass 2 evicts the first active object
//   whose kind is not 11 (0xb). If neither exists, nothing is created.
//
// Both eviction passes scan the 600 records in index order (0x40f668 and
// 0x40f6ea). The spatial bucket list is used only as a membership test: a
// candidate is taken when it is linked in the bucket of its own X
// (0x40f6ab..0x40f6cb, 0x40f71d..0x40f744). Bucket order never changes which
// slot is chosen. Creation links the record at the head of its bucket
// (0x40f8bc..0x40f8c9); expiry and eviction unlink it (0x40fa7d, 0x40f6cb,
// 0x40f744). So "linked" equals "active" in the full-pool state, and index
// order is exact. Evicting a victim does not run the kind 4 expiry hook.
// (Known exception, unproven: the fuse path at 0x40facc sets the timer to -1
// without unlinking; see MCR-13-REAR-POOL-LIMITS.md, section 8.)
//
// Not modelled: the per-definition table at +0x1cc (28-byte records, fuse and
// pulse counters at +0x17/+0x18, expiry flags at +0x1d4) and the expiry hook
// for kind 4 (0x4101c0). Callers pass the lifetime explicitly.
class FunRearObjectPool {
public:
    static constexpr std::size_t capacity = 600U;
    static constexpr std::uint16_t first_eviction_kind_a = 1U;
    static constexpr std::uint16_t first_eviction_kind_b = 2U;
    static constexpr std::uint16_t protected_kind = 11U;
    static constexpr std::int32_t pickup_lifetime = 0x40000000;

    struct PickupAnimation {
        std::uint8_t frame{};
        std::uint8_t remaining{};
    };

    struct Object {
        std::int32_t timer{-1};  // +0x10, negative means free
        std::uint16_t kind{};    // +0xc, definition id
        float x{}, y{}, z{};     // +0x0..+0x8, position

        // FUN_0040f900 decrements +0x10 and +0x18 on the same updates,
        // including the setup update. +0x17 cycles on countdown expiry.
        [[nodiscard]] constexpr PickupAnimation pickup_animation() const noexcept {
            if ((kind != 5 && kind != 9) || timer < 0 || timer > pickup_lifetime) return {};
            const auto age = pickup_lifetime - timer;
            const auto period = kind == 5 ? 5 : 6;
            return {static_cast<std::uint8_t>(kind == 5 ? (age / period) % 30 : 0),
                    static_cast<std::uint8_t>(period - age % period)};
        }
    };

    struct Placement {
        std::uint16_t kind{};
        float x{}, y{}, z{};
        std::int32_t timer{};
    };

    struct Allocation {
        std::size_t slot{};
        std::optional<std::size_t> evicted{};
    };

    // Returns nullopt when the pool is full of protected objects.
    [[nodiscard]] std::optional<Allocation> allocate(const Placement& placement) noexcept {
        for (std::size_t i = 0; i < capacity; ++i) {
            if (slots_[i].timer < 0) return place(i, placement, std::nullopt);
        }
        for (std::size_t i = 0; i < capacity; ++i) {
            if (is_active(i) && (slots_[i].kind == first_eviction_kind_a ||
                                 slots_[i].kind == first_eviction_kind_b)) {
                return place(i, placement, i);
            }
        }
        for (std::size_t i = 0; i < capacity; ++i) {
            if (is_active(i) && slots_[i].kind != protected_kind) return place(i, placement, i);
        }
        return std::nullopt;
    }

    // One tick, as FUN_0040f900 decrements each linked timer. Objects that
    // expire are reported to on_expire(slot, kind) before they are freed.
    template <typename OnExpire>
    void tick(OnExpire&& on_expire) {
        for (std::size_t i = 0; i < capacity; ++i) {
            if (!is_active(i)) continue;
            if (--slots_[i].timer < 0) {
                on_expire(i, slots_[i].kind);
                slots_[i].timer = -1;
            }
        }
    }

    // Frees a slot whose object was consumed or expired by the caller (the
    // original unlinks it and sets the timer to -1 at the same point).
    void release(std::size_t slot) noexcept {
        if (slot < capacity) slots_[slot].timer = -1;
    }

    void clear() noexcept { slots_ = {}; }

    [[nodiscard]] bool is_active(std::size_t slot) const noexcept {
        return slot < capacity && slots_[slot].timer >= 0;
    }

    [[nodiscard]] std::size_t active_count() const noexcept {
        std::size_t count = 0;
        for (std::size_t i = 0; i < capacity; ++i) count += is_active(i) ? 1U : 0U;
        return count;
    }

    [[nodiscard]] const Object& at(std::size_t slot) const noexcept { return slots_[slot]; }

private:
    Allocation place(std::size_t slot, const Placement& p,
                     std::optional<std::size_t> evicted) noexcept {
        slots_[slot] = Object{p.timer, p.kind, p.x, p.y, p.z};
        return Allocation{slot, evicted};
    }

    std::array<Object, capacity> slots_{};
};

} // namespace mcr::simulation
