#pragma once

// Combat presentation event list (MCR-13). Emitters derive cue events from
// outputs that the portable Fun code already produces (rear Update, projectile
// hits, refill collection and placement, equipment before/after a tick). They
// read their inputs only; nothing here changes simulation state, so gameplay
// results do not depend on whether a log is attached.
//
// A null CombatCueLog* is the default-off consumer: emitters return without
// recording. Sound resource keys are resolved later through
// audio::wired_sound_for(), which applies the wiring policy in
// include/mcr/audio/combat_cues.hpp.

#include "mcr/audio/combat_cues.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_refill_placement.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace mcr::simulation {

struct CombatCueEvent {
    audio::CombatCue cue{};
    std::int32_t weapon_id{-1};
    std::uint64_t tick{};
    bool has_position{};
    std::array<float, 2U> position{};
};

// Bounded, in-order event list. Overflow is counted, never silently ignored.
class CombatCueLog {
public:
    static constexpr std::size_t capacity = 64U;

    bool push(const CombatCueEvent& event) noexcept;
    void clear() noexcept;
    [[nodiscard]] std::span<const CombatCueEvent> events() const noexcept {
        return {events_.data(), count_};
    }
    [[nodiscard]] std::size_t dropped() const noexcept { return dropped_; }

private:
    std::array<CombatCueEvent, capacity> events_{};
    std::size_t count_{};
    std::size_t dropped_{};
};

// Order matches the drive loop: placement first, then the update's impact,
// cluster, oil and glue contact lists.
void emit_rear_cues(CombatCueLog* log, const FunRearMineWorld::Update& update,
                    std::optional<std::int32_t> created_definition,
                    std::array<float, 2U> car_position, std::uint64_t tick) noexcept;

// Accepted hits: ID 9 (cluster fragment) is an explosion (rear_explode, key 409);
// IDs 1..8 are front impacts (front_impact, keyed per weapon in the audio table).
// Blocked hits are silent (the original's impact routine is reached for accepted
// hits only). Terrain impacts are not emitted: the front world reports no
// ground-expiry or edge-reflection events.
void emit_projectile_hit_cues(CombatCueLog* log,
                              std::span<const FunFrontProjectileWorld::Hit> hits,
                              std::uint64_t tick) noexcept;

// Armor pickups first, then ammo pickups, then placed pickups.
void emit_refill_cues(CombatCueLog* log, std::size_t armor_collected,
                      std::size_t collected_total,
                      std::span<const FunRefillPlacement> spawned,
                      std::uint64_t tick) noexcept;

// One front-fire cue per unit of ammunition removed from a slot in the tick.
// A refill and a shot in the same tick net to an increase and are not seen.
void emit_front_fire_cues(CombatCueLog* log, const std::array<FunRefillSlot, 3U>& before,
                          const std::array<FunRefillSlot, 3U>& after,
                          const std::array<std::int32_t, 3U>& weapon_ids,
                          std::uint64_t tick) noexcept;

// Single-event cues (destruction, jumpjet, empty weapon). Position is optional.
void emit_single_cue(CombatCueLog* log, audio::CombatCue cue, std::uint64_t tick,
                     std::optional<std::array<float, 2U>> position = std::nullopt) noexcept;

} // namespace mcr::simulation
