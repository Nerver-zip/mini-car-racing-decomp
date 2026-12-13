#pragma once

#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <bit>
#include <cstdint>

namespace mcr::simulation::physics {

// FUN_0040ef00 with the car as its own source (`+0xaa4`): lava, the type-2 hazard
// and Time Trial hazards, and the countdown damage. A protection charge blocks a
// hit strictly between 15 and 1000 and latches the shield position; otherwise
// health drops and the self-source latch is set. Used by the motion phase and by
// the object pass of the contact phase.
inline void apply_fun_self_sourced_damage(OriginalVehicleState& state,
                                          std::uint8_t* fun_protection,
                                          std::int32_t amount) noexcept {
    if (fun_protection && *fun_protection && amount > 15 && amount < 1000) {
        *fun_protection = 0U;
        state.fun_shield_block_position = std::array<float, 2U>{
            static_cast<float>(state.pos_x), static_cast<float>(state.pos_y)};
        return;
    }
    state.current_health = std::bit_cast<std::int32_t>(
        std::bit_cast<std::uint32_t>(state.current_health) - static_cast<std::uint32_t>(amount));
    record_fun_damage_penalty(state, state.fun_self_index, state.fun_self_index);
    state.fun_self_source_this_tick = true;
}

} // namespace mcr::simulation::physics
