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
//   ID 0 (0x412738): attached to the struck car at the contact point, slot 11,
//       only when the victim is still alive after the hit (arg4 = the negated
//       health-below-zero test of FUN_0040c840, captured as destroyed_after_hit).
//
// Terrain expiries use FUN_004128f0 (RVA 0x128f0, jump table 0x412aa4) and
// add_terrain below. Slots are sprite-object indices (the Nth BM15 bank of
// DAT 357). Gate bytes read by the dispatch are all 1 in the captured block.
// The shared 140-entry effect pool is not modelled.
struct FunImpactSlotDefinition {
    std::uint8_t slot;
    std::int16_t countdown;  // sprite object +0x74: ticks per frame
    std::uint8_t frames;     // sprite object +0x6a: frame count
    bool loops;              // sprite object +0x70 bit 1 (bit 0 ends the effect)
};

// Terrain slot by weapon ID (FUN_004128f0 field reads: +0x1ada0 -> 11 for IDs 0, 5
// and 9; +0x1ada4 -> 13 for 1 and 3; +0x1ada8 -> 15 for 2 and 6; +0x1adaa -> 16 for 4;
// +0x1adb2 -> 20 for 7; +0x1adb0 -> 19 for 8). Other IDs return nothing.
[[nodiscard]] constexpr std::optional<std::uint8_t> fun_terrain_impact_slot(std::int32_t weapon_id) noexcept {
    switch (weapon_id) {
        case 0: case 5: case 9: return std::uint8_t{11};
        case 1: case 3: return std::uint8_t{13};
        case 2: case 6: return std::uint8_t{15};
        case 4: return std::uint8_t{16};
        case 7: return std::uint8_t{20};
        case 8: return std::uint8_t{19};
        default: return std::nullopt;
    }
}

inline constexpr std::array<FunImpactSlotDefinition, 10> fun_impact_slot_definitions{{
    {11, 6, 10, false},
    {12, 4, 23, false},
    {13, 3, 19, false},
    {14, 4, 22, false},  // destroyed-driver explosion, odd coordinator ticks (MCR-13 round 22)
    {15, 8, 9, false},
    {16, 6, 9, false},
    {18, 2, 30, true},
    {19, 7, 9, false},
    {20, 2, 29, false},
    {24, 4, 25, false},  // destroyed-driver explosion, even coordinator ticks (MCR-13 round 22)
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
    bool biased_depth{true};
};

// Victim index of a world effect (the dispatch passes -1 as arg5).
inline constexpr std::uint8_t kWorldVictim = 0xFFU;

class FunProjectileImpactEffects {
public:
    void clear() noexcept { effects_.clear(); }

    void add(std::span<const FunFrontProjectileWorld::Hit> hits) {
        for (const auto& hit : hits) {
            if (hit.blocked) continue;  // blocked hits skip FUN_00412650 entirely
            if (hit.weapon_id == 0 && hit.destroyed_after_hit) continue;  // ID 0 arg4 gate
            std::uint8_t slot = 0U;
            bool attached = false;
            switch (hit.weapon_id) {
                case 0: slot = 11U; attached = true; break;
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
            // Victim field as the dispatch's arg5: the struck car when attached, -1 for world effects.
            effects_.push_back({point, attached ? hit.victim : kWorldVictim, hit.layer, slot, 0U,
                                definition->countdown, attached, definition->loops});
        }
    }

    // Terrain expiries of the last world update (FUN_004128f0 callers): ground and edge
    // for every ID, and lifetime for ID 6 only. Each spawns one world effect at the
    // shot's expiry position with the shot's layer; victim -1 and flag 1 as captured.
    void add_terrain(std::span<const FunProjectileExpiryEvent> expired) {
        for (const auto& shot : expired) {
            const bool terrain = shot.reason == FunProjectileExpiry::ground ||
                                 shot.reason == FunProjectileExpiry::edge ||
                                 (shot.reason == FunProjectileExpiry::lifetime && shot.weapon_id == 6);
            if (!terrain) continue;
            const auto slot = fun_terrain_impact_slot(shot.weapon_id);
            if (!slot) continue;
            const auto definition = find_fun_impact_slot(*slot);
            if (!definition || effects_.size() >= 140U) continue;
            effects_.push_back({shot.position, kWorldVictim, static_cast<std::uint8_t>(shot.layer), *slot,
                                0U, definition->countdown, false, definition->loops});
        }
    }

    // World effect of the object pass (rear contact or cluster expiry, FUN_00407850
    // with victim -1 and flag 1). Slot 12 (EMP-mine contact, cluster expiry) and
    // slot 13 (standard and cluster mine contact) are the captured slots.
    void add_world(std::uint8_t slot, const std::array<float, 3U>& position, std::uint8_t layer,
                   bool biased_depth = true) {
        const auto definition = find_fun_impact_slot(slot);
        if (!definition || effects_.size() >= 140U) return;
        effects_.push_back({formats::AsphaltDuellCoursePoint{position[0], position[1], position[2]},
                            kWorldVictim, layer, slot, 0U, definition->countdown, false,
                            definition->loops, biased_depth});
    }

    // Attached slot-18 effect of an EMP-mine contact whose activation started (the
    // pose offset (0, 0, 0.04) and the victim are captured). The drive loop keeps this
    // entry in FunEmpImpactEffects instead, so it is drawn once there.
    void add_emp_attachment(std::uint8_t victim, std::uint8_t layer) {
        const auto definition = find_fun_impact_slot(18U);
        if (!definition || effects_.size() >= 140U) return;
        effects_.push_back({formats::AsphaltDuellCoursePoint{0.0F, 0.0F, 0.04F}, victim, layer, 18U, 0U,
                            definition->countdown, true, definition->loops});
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
