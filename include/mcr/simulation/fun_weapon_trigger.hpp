#pragma once

#include "mcr/simulation/fun_refill.hpp"

#include <bit>
#include <cstdint>

namespace mcr::simulation {

enum class FunWeaponTriggerResult { idle, fired, empty };

// FUN_0040af6d..0x40b0f6. The caller provides the held and newly-pressed
// states for this slot, and must create the original weapon entity on fired.
// This component does not model projectile motion, hits or damage.
struct FunWeaponTrigger {
    std::int32_t weapon_id{-1};
    std::int32_t interval{-1};
    std::uint32_t elapsed{};

    [[nodiscard]] FunWeaponTriggerResult update(bool held, bool pressed,
                                                 FunRefillSlot& ammunition) noexcept {
        ++elapsed; // unsigned wrap models the original 32-bit increment
        if (!(interval < 0 ? pressed : held)) return FunWeaponTriggerResult::idle;
        if (std::bit_cast<std::int32_t>(elapsed) < interval) return FunWeaponTriggerResult::idle;
        if (weapon_id < 0) return FunWeaponTriggerResult::idle;
        elapsed = 0U;
        if (std::bit_cast<std::int32_t>(ammunition.remaining) <= 0)
            return FunWeaponTriggerResult::empty;
        --ammunition.remaining;
        return FunWeaponTriggerResult::fired;
    }
};

} // namespace mcr::simulation
