#pragma once

#include "mcr/simulation/fun_front_projectile_world.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation {

// Accepted-hit impact effects from the vehicle-hit dispatch FUN_00412650
// (RVA 0x12650, jump table at 0x4128c4) that are not covered by the Laser
// (ID 4) or EMP (ID 6) lists. Each entry is one call to FUN_00407850 with
// the table fields read from the front world's definition block:
//
//   ID 1, 3, 5, 9 and any other ID above 8 (default branch 0x412884):
//       world effect at the projectile position, DAT-357 slot 13.
//   ID 7 (0x41283b): world effect, slot 20.
//   ID 2 (0x41276e): attached to the struck car at the contact point, slot 15.
//   ID 8 (0x41285d): attached to the struck car at the contact point, slot 19.
//
// Slots are sprite-object indices (the Nth BM15 bank of DAT 357). Gate bytes
// read by the dispatch are all 1 in the captured block. ID 0 (machine gun,
// slot 11) is gated by an argument this list does not reconstruct and is not
// included. The shared 140-entry effect pool is not modelled.
struct FunImpactSlotDefinition {
    std::uint8_t slot;
    std::int16_t countdown;  // sprite object +0x74: ticks per frame
    std::uint8_t frames;     // sprite object +0x6a: frame count
    bool loops;              // sprite object +0x70 bit 1 (bit 0 ends the effect)
};

inline constexpr std::array<FunImpactSlotDefinition, 7> fun_impact_slot_definitions{{
    {11, 6, 10, false},
    {13, 3, 19, false},
    {15, 8, 9, false},
    {16, 6, 9, false},
    {18, 2, 30, true},
    {19, 7, 9, false},
    {20, 2, 29, false},
}};

[[nodiscard]] constexpr std::optional<FunImpactSlotDefinition> find_fun_impact_slot(std::uint8_t slot) noexcept {
    for (const auto& definition : fun_impact_slot_definitions)
        if (definition.slot == slot) return definition;
    return std::nullopt;
}

struct FunProjectileImpactEffect {
    formats::AsphaltDuellCoursePoint position{};
    std::uint8_t victim{};
    std::uint8_t layer{};
    std::uint8_t slot{};
    std::uint8_t frame{};
    std::int16_t countdown{};
    bool attached{};
    bool loops{};
};

class FunProjectileImpactEffects {
public:
    void clear() noexcept { effects_.clear(); }

    void add(std::span<const FunFrontProjectileWorld::Hit> hits) {
        for (const auto& hit : hits) {
            if (hit.blocked) continue;  // blocked hits skip FUN_00412650 entirely
            std::uint8_t slot = 0U;
            bool attached = false;
            switch (hit.weapon_id) {
                case 1: case 3: case 5: case 9: slot = 13U; break;
                case 2: slot = 15U; attached = true; break;
                case 7: slot = 20U; break;
                case 8: slot = 19U; attached = true; break;
                default: continue;
            }
            const auto definition = find_fun_impact_slot(slot);
            if (!definition || effects_.size() >= 140U) continue;
            // World effects use the projectile position at the hit; attached
            // effects keep the contact-local point and the struck car.
            const formats::AsphaltDuellCoursePoint point = attached
                ? hit.local_impact
                : formats::AsphaltDuellCoursePoint{hit.position[0], hit.position[1], hit.impact_z};
            effects_.push_back({point, hit.victim, hit.layer, slot, 0U, definition->countdown,
                                attached, definition->loops});
        }
    }

    // One update, as in FUN_00407950: decrement the countdown, advance the
    // frame at zero and reload the delay. One-shot effects end at their frame
    // count and are removed in the same update.
    void step() {
        for (auto& effect : effects_) {
            const auto definition = find_fun_impact_slot(effect.slot);
            if (!definition) continue;
            if (--effect.countdown < 1) {
                ++effect.frame;
                effect.countdown = definition->countdown;
                if (effect.loops && effect.frame >= definition->frames) effect.frame = 0U;
            }
        }
        for (std::size_t i = 0; i < effects_.size();) {
            const auto definition = find_fun_impact_slot(effects_[i].slot);
            if (definition && !effects_[i].loops && effects_[i].frame >= definition->frames) {
                effects_[i] = effects_.back();
                effects_.pop_back();
            } else {
                ++i;
            }
        }
    }

    [[nodiscard]] std::span<const FunProjectileImpactEffect> effects() const noexcept { return effects_; }

private:
    std::vector<FunProjectileImpactEffect> effects_;
};

} // namespace mcr::simulation
