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

namespace mcr::audio {

enum class CombatCue : std::uint8_t {
    front_fire,         // Sound depends on the weapon id; see front_fire_rows().
    front_impact,       // Beam or projectile contact; id read from a runtime table (unresolved).
    rear_drop_mine,     // Mine placement (definition 0 or >= 3).
    rear_drop_oil,      // Oil placement (definition 1).
    rear_drop_glue,     // Glue placement (definition 2).
    rear_explode,       // Mine impact, cluster expiry, and an accepted ID-9 fragment hit.
    rear_contact_oil,   // Persistent oil contact.
    rear_contact_glue,  // Persistent glue contact.
    emp_loop,           // Persistent EMP loop record.
    nitro_loop,         // Persistent Nitro loop record.
    extra_loop,         // Persistent loop record 417; role not established (unresolved).
    segment_362,        // Key 362 in the FUN_0040c9f0 segment test; role not established (unresolved).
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
};

// Evidence status. Only the first four statuses are wired by default; the rest
// are kept in the table so that unresolved mappings remain visible.
enum class CombatCueStatus : std::uint8_t {
    // Literal resource key pushed at a call site inside the routine that owns the event.
    static_call_site,
    // Literal key in the persistent-audio initializer FUN_0040c150 (loop records).
    static_loop_record,
    // Literal key in the Fun definition initializer FUN_0040f060; role from the definition.
    static_definition,
    // Literal table entry of FUN_00411390 with a logged request confirming index = weapon id.
    static_table_observed,
    // Literal table entry whose index-to-weapon mapping is inferred but not logged.
    static_table_inferred,
    // Key read from a runtime-filled table; only logged values are known.
    runtime_table,
    // Call site or table found but the event identity is not established.
    unresolved,
};

struct CombatCueRow {
    CombatCue cue;
    std::uint16_t sound_id;  // 0 when the cue has no fixed key (front_fire).
    CombatCueStatus status;
    std::string_view evidence;
};

struct FrontFireRow {
    std::int32_t weapon_id;
    std::uint16_t sound_id;
    CombatCueStatus status;
    std::string_view evidence;
};

// Whether a status may be played by the native drive loop.
[[nodiscard]] constexpr bool combat_cue_status_is_wired(CombatCueStatus status) noexcept {
    return status == CombatCueStatus::static_call_site ||
           status == CombatCueStatus::static_loop_record ||
           status == CombatCueStatus::static_definition ||
           status == CombatCueStatus::static_table_observed;
}

[[nodiscard]] std::span<const CombatCueRow> combat_cue_rows() noexcept;
[[nodiscard]] const CombatCueRow* find_combat_cue(CombatCue cue) noexcept;

// Front weapon fire table, indexed by front weapon id (0..8). Entries 5 and 6
// have no store in FUN_00411390 and are absent.
[[nodiscard]] std::span<const FrontFireRow> front_fire_rows() noexcept;
[[nodiscard]] const FrontFireRow* find_front_fire(std::int32_t weapon_id) noexcept;

// Resource key to play for a cue, or nullopt when the cue is not wired.
// For front_fire, pass the weapon id; other cues ignore it.
[[nodiscard]] std::optional<SoundId> wired_sound_for(CombatCue cue,
                                                     std::int32_t weapon_id = -1) noexcept;

} // namespace mcr::audio
