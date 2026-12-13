#pragma once

#include <array>
#include <cstdint>

namespace mcr::simulation {

// Original FUN_00410860 definitions, record +0x20, indexed by weapon ID.
inline constexpr std::array<std::uint32_t, 9U> fun_front_capacity_per_level{
    10U, 1U, 1U, 1U, 1U, 1U, 1U, 1U, 1U};

// The three fields correspond to each original 24-byte front equipment
// record at vehicle +0x914, +0x918 and +0x91c. The garage copy FUN_004229f0
// writes factor = purchased level (+0x914) and multiplier = capacity per level
// from the FUN_00410860 table (+0x918); FUN_0040ed20 then sets remaining (+0x91c)
// to their product. See analysis/evidence/MCR-13-EQUIPMENT-CAPACITY.md.
struct FunRefillSlot {
    std::uint32_t factor{};
    std::uint32_t multiplier{};
    std::uint32_t remaining{};
};

struct FunRefillState {
    std::array<FunRefillSlot, 3> front{};
    std::uint32_t rear_factor{};
    std::uint32_t rear_multiplier{};
    std::uint32_t rear_remaining{};
    std::uint32_t extra_capacity{};
    std::uint32_t extra_remaining{};
    std::uint8_t special_capacity{};
    std::uint8_t special_remaining{};
};

// Pinned original 0x40ed20: x86 32-bit multiplication retains low bits.
inline void refill_fun_equipment(FunRefillState& state) noexcept {
    for (auto& slot : state.front) slot.remaining = slot.factor * slot.multiplier;
    state.rear_remaining = state.rear_factor * state.rear_multiplier;
    state.extra_remaining = state.extra_capacity;
    state.special_remaining = state.special_capacity;
}

} // namespace mcr::simulation
