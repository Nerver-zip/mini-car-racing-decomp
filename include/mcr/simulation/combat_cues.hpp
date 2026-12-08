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
#include <functional>
#include <optional>
#include <span>

namespace mcr::simulation {

struct CombatCueEvent {
    audio::CombatCue cue{};
    std::int32_t weapon_id{-1};
    std::uint64_t tick{};
    bool has_position{};
    std::array<float, 2U> position{};
    // terrain_impact events only: the expiry the sound is chosen from through
    // audio::terrain_impact_sound_for_expiry(terrain_reason, weapon_id).
    audio::TerrainExpiry terrain_reason{audio::TerrainExpiry::ground};
    // collision_barrier spark events only (opt-in presentation data): the SetVolume byte
    // that FUN_00443fc0 stores on the spark record. Absent for every other event; a
    // consumer that ignores it plays the key exactly as before.
    std::optional<std::uint8_t> volume{};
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

// Terrain impact events for the front shots that left the pool in the update, in the
// original's emission order: first the ground and edge expiries in slot order (the
// per-shot routines FUN_00412190 and FUN_00412ad0), then one lifetime event for every
// weapon-6 shot removed in the update. The last part follows FUN_004125c0, which calls
// FUN_004128f0 for each negative weapon-6 record in its sweep, whatever removed it. The
// caller plays the sound of each event with audio::terrain_impact_sound_for_expiry.
void emit_terrain_expiry_cues(CombatCueLog* log,
                              std::span<const FunProjectileExpiryEvent> expired,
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

// Car-to-car spark (FUN_0040d9b0 0x40e40f..0x40e46c): key 368 at the first car's position,
// with the volume byte of FUN_00443fc0 taken from `intensity` (see
// original_spark_volume_byte). Opt-in: the drive loop calls it only when a combat-cue
// consumer is set.
void emit_collision_spark_cue(CombatCueLog* log, std::uint64_t tick,
                              std::array<float, 2U> position, std::int32_t intensity) noexcept;

// Linear gain of a spark event for a master volume of 0..100, through the original race
// voice model (positional voice, unattenuated: the listener is at the spark). Empty when
// the event carries no volume byte.
[[nodiscard]] std::optional<float> collision_spark_gain(const CombatCueEvent& event,
                                                        unsigned master) noexcept;

// Resource key for one event. Terrain impacts resolve through the expiry reason
// (terrain_impact_sound_for_expiry); every other cue through wired_sound_for.
[[nodiscard]] std::optional<audio::SoundId> sound_for_cue_event(const CombatCueEvent& event) noexcept;

// Consumer used by the live paths: plays each event of a batch, in order, through `play`
// with its key, tick and position (absent for position-less events). Events without a
// wired key are skipped. The viewer passes its play_sound; tests pass a recorder.
using CuePlayFn = std::function<void(audio::SoundId, std::uint64_t,
                                     std::optional<std::array<float, 2U>>)>;
void route_cue_events(std::span<const CombatCueEvent> events, const CuePlayFn& play);

} // namespace mcr::simulation
