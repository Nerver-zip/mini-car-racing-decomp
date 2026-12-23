#pragma once

#include "mcr/simulation/extended.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>

namespace mcr::simulation {

// FUN_0040e5a0 selection; x87 conversion uses truncation. Reject exceptional
// inputs rather than inventing a result for x87 integer-indefinite cases.
[[nodiscard]] inline std::optional<unsigned> fun_emp_effect_index(
    double forward_x, double velocity_y) noexcept {
    const Extended scaled = (static_cast<Extended>(forward_x) * Extended{687.0} +
                                static_cast<Extended>(velocity_y)) * Extended{65536.0};
    if (!is_finite(scaled) ||
        scaled <= static_cast<Extended>(std::numeric_limits<std::int64_t>::min()) ||
        scaled >= static_cast<Extended>(std::numeric_limits<std::int64_t>::max()))
        return std::nullopt;
    const auto low = static_cast<std::uint16_t>(static_cast<std::int64_t>(scaled));
    const float fraction = static_cast<float>(low) / 65536.0F;
    return static_cast<unsigned>(static_cast<Extended>(fraction) * Extended{3.9999001026153564});
}

// Bounded transcription of the six counter slots at vehicle +0xa1c/+0xa20.
// Selection and impact activation remain separate; see
// FUN-MODE-RULE-STATIC.md. The vehicle step consumes this state.
struct FunEmpState {
    std::uint32_t mask{};
    std::array<std::int32_t, 6U> remaining{};

    [[nodiscard]] bool activate(unsigned slot, std::int32_t duration) noexcept {
        if (slot >= remaining.size()) return false;
        const bool was_clear = mask == 0U;
        remaining[slot] = duration;
        mask |= 1U << slot;
        return was_clear;
    }

    void tick() noexcept {
        for (unsigned slot = 0; slot < remaining.size(); ++slot) {
            const auto bit = 1U << slot;
            if ((mask & bit) == 0U) continue;
            if (remaining[slot] > 0) --remaining[slot];
            else mask &= ~bit;
        }
    }

    void apply_controls(float& throttle, float& steer) const noexcept {
        if (mask & 1U) throttle = 0.0F;
        if (mask & 2U) throttle = -throttle;
        if (mask & 4U) steer = -steer;
        if (mask & 8U) steer = -1.0F;
    }
};

}  // namespace mcr::simulation
