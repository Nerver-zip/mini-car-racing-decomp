#pragma once

// Combat presentation cue table (MCR-13). Portable: no SDL, no filesystem.
//
// Each cue is keyed by event identity (what happened in the simulation), not by
// sound resource. The sound resource key comes from the pinned executable
// (AsphaltDuell.exe SHA-256 75df2508...26d18af). Evidence strings name the
// enclosing routine and the instruction address of the enqueue call
// (`0x443e10`, the sound queue entry; first argument = resource key).
// Full evidence: analysis/evidence/MCR-13-COMBAT-PRESENTATION.md.

#include "mcr/audio/sound_event.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace mcr::audio {

enum class CombatCue : std::uint8_t {
    front_fire,         // Sound depends on the weapon id; see front_fire_rows().
    front_impact,       // Front projectile accepted by a vehicle; see front_impact_rows().
    rear_drop_mine,     // Mine placement (definition 0 or >= 3).
    rear_drop_oil,      // Oil placement (definition 1).
    rear_drop_glue,     // Glue placement (definition 2).
    rear_explode,       // Mine impact, cluster expiry, and an accepted ID-9 fragment hit.
    rear_contact_oil,   // Persistent oil contact.
    rear_contact_glue,  // Persistent glue contact.
    emp_loop,           // Persistent EMP loop record.
    nitro_loop,         // Persistent Nitro loop record.
    extra_loop,         // Persistent loop record 417: the type-2 hazard loop (FUN_0040c280); see HazardLoopPresenter.
    segment_362,        // Positional tracked sound 362 of FUN_0040c9f0, volume from the segment index and count.
    finish,             // Finish sound (FUN_00421320, FUN_0040c9f0 finish branch).
    jumpjet,            // Jumpjet activation.
    empty_weapon,       // Trigger or rear press with no ammunition.
    shield_block,       // Protection absorbed a damage request.
    destruction,        // Driver destroyed.
    collision_barrier,  // Vehicle-to-wall or car-to-car contact.
    attack_bonus,       // Attack Bonus event (also shares resource 422 with flag capture).
    keep_periodic,      // Keep periodic score sound.
    pickup_spawn,       // Pickup placed on the course.
    ammo_pickup,        // Ammo Up collected.
    armor_pickup,       // Armor Up / Repair collected.
    flag_pickup,        // Capture or Keep flag collected (kind 23 contact); unpositioned.
    versus_pickup,      // Versus event 0, definition 5.
    terrain_impact,     // Front projectile ground, edge or lifetime impact (FUN_004128f0); see terrain_impact_sound_for_expiry.
};

// Evidence status. Only the statuses accepted by combat_cue_status_is_wired are
// played by the native consumers; the rest stay visible in the table.
enum class CombatCueStatus : std::uint8_t {
    // Literal resource key pushed at a call site inside the routine that owns the event.
    static_call_site,
    // Literal key in the persistent-audio initializer FUN_0040c150 (loop records).
    static_loop_record,
    // Literal key in the Fun definition initializer FUN_0040f060; role from the definition.
    static_definition,
    // Table entry with a logged request confirming the index-to-key mapping.
    static_table_observed,
    // Table entry proven from pinned x86: the immediate store in the table builder and
    // the index chain in the reader. No logged request for this row.
    static_table_proven,
    // Table row with several variants chosen by the cosmetic LCG (FUN_0044fcb0, word 0x470c4c).
    // The table contents are proven, the per-event choice is not reproducible: not wired.
    static_table_variant,
    // Literal table entry whose index-to-weapon mapping is inferred. Not wired.
    static_table_inferred,
    // Positional tracked sound (key 362, FUN_0040c9f0): enqueued each tick with the
    // SetVolume byte from segment_tracked_volume_byte. Wired through the event's volume.
    static_tracked_volume,
    // Call site or table found but the event identity is not established.
    unresolved,
};

struct CombatCueRow {
    CombatCue cue;
    std::uint16_t sound_id;  // 0 when the cue has no fixed key (front_fire, front_impact).
    CombatCueStatus status;
    std::string_view evidence;
};

struct FrontFireRow {
    std::int32_t weapon_id;
    std::uint16_t sound_id;
    CombatCueStatus status;
    std::string_view evidence;
};

// Per-weapon impact table. `sound_id` is the key of variant 0; `variant_count` is the
// number of variants the original selects from (1 means the key is deterministic).
struct FrontImpactRow {
    std::int32_t weapon_id;
    std::uint16_t sound_id;
    std::uint8_t variant_count;
    CombatCueStatus status;
    std::string_view evidence;
};

// Whether a status may be played by the native drive loop.
[[nodiscard]] constexpr bool combat_cue_status_is_wired(CombatCueStatus status) noexcept {
    return status == CombatCueStatus::static_call_site ||
           status == CombatCueStatus::static_loop_record ||
           status == CombatCueStatus::static_definition ||
           status == CombatCueStatus::static_table_observed ||
           status == CombatCueStatus::static_table_proven ||
           status == CombatCueStatus::static_tracked_volume;
}

[[nodiscard]] std::span<const CombatCueRow> combat_cue_rows() noexcept;
[[nodiscard]] const CombatCueRow* find_combat_cue(CombatCue cue) noexcept;

// Front weapon fire table, indexed by front weapon id. Entries 5 (Swarmer) and 6
// (EMP-Missile) hold 379 from the pre-push stores in FUN_00411390 (static_table_proven,
// see src/audio/combat_cues.cpp); id 9 (fragments) is absent (its table entry is -1).
[[nodiscard]] std::span<const FrontFireRow> front_fire_rows() noexcept;
[[nodiscard]] const FrontFireRow* find_front_fire(std::int32_t weapon_id) noexcept;

// Vehicle-hit impact table (FUN_00410860 rows at manager+0x60e0, read by FUN_00412650).
// Rows 0..9 are the weapon ids; row 0 has four variants.
[[nodiscard]] std::span<const FrontImpactRow> front_impact_rows() noexcept;
[[nodiscard]] const FrontImpactRow* find_front_impact(std::int32_t weapon_id) noexcept;

// Ground and wall impact table (FUN_00410860 rows at manager+0x61a8, read by
// FUN_004128f0). Same layout; row 0 has seven variants. The events come from
// FunFrontProjectileWorld::expired() through simulation::emit_terrain_expiry_cues.
[[nodiscard]] std::span<const FrontImpactRow> terrain_impact_rows() noexcept;
[[nodiscard]] const FrontImpactRow* find_terrain_impact(std::int32_t weapon_id) noexcept;

// Reason a front projectile left the ground-and-wall world, as the original's routines
// report it. Ground: FUN_00412190 at 0x412410, after the terrain height sample. Edge:
// FUN_00412ad0 at 0x412e35, on a non-passable edge (flag byte +0xd, bit 0x2 clear).
// Lifetime: FUN_004125c0 at 0x4125f1, when the countdown word +0x326 goes negative.
enum class TerrainExpiry : std::uint8_t { ground, edge, lifetime };

// Terrain impact key for an expiry, or nullopt when the original plays nothing.
// Ground and edge expiries play the terrain row of the projectile's weapon id.
// Lifetime expiry plays it only for weapon 6 (EMP-missile); FUN_004125c0 gates the
// call with `cmpb $0x6`. Without a draw, rows with several variants return nullopt.
// The reason is reported per expired shot by FunFrontProjectileWorld;
// the sweep's lifetime event applies to every removed weapon-6 shot, not only the
// countdown (see analysis/evidence/MCR-13-COMBAT-PRESENTATION.md).
[[nodiscard]] std::optional<SoundId> terrain_impact_sound_for_expiry(TerrainExpiry reason,
                                                                     std::int32_t weapon_id) noexcept;

// The ordinary resource keys the combat tables can play, including machine-gun variants.
// The exceptional zero key at the maximum draw is not preloaded. The native viewer
// preloads these keys so each cue the routing can produce has its clip. Each key appears once.
[[nodiscard]] std::vector<std::uint16_t> combat_playable_keys();

// Variant index the original selects for a table row with `variant_count` entries,
// given the 15-bit LCG output (FUN_0044fcb0). Exact emulation of the x86 multiply and
// shift sequence. The word is zero-initialised and shared with other effects whose
// draws are not fully traced, so the caller cannot reproduce a given event's index;
// this is provided for the table tests.
[[nodiscard]] std::uint32_t front_impact_variant_index(std::uint32_t lcg15,
                                                       std::uint32_t variant_count) noexcept;

// Resolve the original projectile sound-table lookup for one already-consumed
// 15-bit draw. The 32767 boundary can address the next table cell.
[[nodiscard]] std::optional<SoundId> projectile_impact_sound_for_draw(
    std::int32_t weapon_id, bool terrain, std::uint32_t draw) noexcept;

// Key 362 volume (FUN_0040c9f0 0x40cc54..0x40ccf5). While the segment index b98 is below
// count - 1 and count > 1, the routine enqueues key 362 positionally at the car every tick,
// and the handle's SetVolume byte is trunc(255 / float(1 + 2 * index / count)): the
// denominator is stored as float before the divide. At index >= count - 1 the finish key 363
// plays instead. The native trigger (laps as count, the lap index as index) is inferred; see
// analysis/evidence/MCR-13-OPEN-ITEMS-ROUND14.md.
[[nodiscard]] std::uint8_t segment_tracked_volume_byte(std::int32_t index,
                                                       std::int32_t count) noexcept;

// Resource key to play for a cue, or nullopt when the cue is not wired.
// For front_fire and front_impact, pass the weapon id; other cues ignore it.
// Front impacts with more than one variant (weapon 0) are not wired.
[[nodiscard]] std::optional<SoundId> wired_sound_for(CombatCue cue,
                                                     std::int32_t weapon_id = -1) noexcept;

} // namespace mcr::audio
