#include "mcr/audio/combat_cues.hpp"

#include <array>

namespace mcr::audio {
namespace {

// Addresses are RVAs in the pinned AsphaltDuell.exe. "push $K" means the key K
// is the first (last-pushed) argument of the enqueue call `0x443e10`.
constexpr std::array<CombatCueRow, 23> kCueRows{{
    {CombatCue::front_fire, 0, CombatCueStatus::static_table_inferred,
     "FUN_00411390 stack table (body +0x34+4*W), read at 0x4117ab; per-row status below."},
    {CombatCue::front_impact, 399, CombatCueStatus::runtime_table,
     "FUN_00412650 call 0x4126d4 reads a runtime table (address esi+0x60e0+4*edx+16*slot, inferred); logged Laser beam hits 399 (x2). Table fill not located."},
    {CombatCue::rear_drop_mine, 408, CombatCueStatus::static_definition,
     "FUN_0040f060 definition init `mov $0x198` (0x40f073); placement logged 408 (MCR-13 rear notes)."},
    {CombatCue::rear_drop_oil, 410, CombatCueStatus::static_definition,
     "FUN_0040f060 `movl $0x19a` (0x40f0ec); oil placement logged 410."},
    {CombatCue::rear_drop_glue, 412, CombatCueStatus::static_definition,
     "FUN_0040f060 `movl $0x19c` (0x40f12c); glue placement logged 412."},
    {CombatCue::rear_explode, 409, CombatCueStatus::static_definition,
     "FUN_0040f060 `movl $0x199` (0x40f0b3); logged 409 for mine impact, cluster expiry and accepted ID-9 hits."},
    {CombatCue::rear_contact_oil, 411, CombatCueStatus::static_definition,
     "FUN_0040f060 `mov $0x19b,%edi` (0x40f078); oil contact logged 411."},
    {CombatCue::rear_contact_glue, 413, CombatCueStatus::static_definition,
     "FUN_0040f060 `mov $0x19d,%ebp` (0x40f07d); glue contact logged 413."},
    {CombatCue::emp_loop, 415, CombatCueStatus::static_loop_record,
     "FUN_0040c150 persistent loop record init `push $0x19f` (0x40c223)."},
    {CombatCue::nitro_loop, 380, CombatCueStatus::static_loop_record,
     "FUN_0040c150 persistent loop record init `push $0x17c` (0x40c16f)."},
    {CombatCue::extra_loop, 417, CombatCueStatus::unresolved,
     "FUN_0040c150 `push $0x1a1` (0x40c25d) labelled 'extra' in the function map; role not established."},
    {CombatCue::segment_362, 362, CombatCueStatus::unresolved,
     "FUN_0040c9f0 `push $0x16a` (0x40cc9d) then call 0x40cca2; branch role not established."},
    {CombatCue::finish, 363, CombatCueStatus::static_call_site,
     "FUN_00421320 `push $0x16b` (0x4213b6); FUN_0040c9f0 finish branch (`push $0x16b` at 0x40cd1a)."},
    {CombatCue::jumpjet, 366, CombatCueStatus::static_call_site,
     "FUN_0040aef0 `push $0x16e` (0x40b2d0); jumpjet logged 366."},
    {CombatCue::empty_weapon, 414, CombatCueStatus::static_call_site,
     "FUN_0040aef0 `push $0x19e` (0x40b129, 0x40b218); empty trigger logged 414."},
    {CombatCue::shield_block, 416, CombatCueStatus::static_call_site,
     "FUN_0040ef00 `push $0x1a0` (0x40ef4c) on protection block; also FUN_0040e5a0 (0x40e651). Logged 416 at tick 520."},
    {CombatCue::destruction, 364, CombatCueStatus::static_call_site,
     "FUN_0040d380 destroyed-driver handler `push $0x16c` (0x40d3d5); logged 364 at tick 577."},
    {CombatCue::collision_barrier, 368, CombatCueStatus::static_call_site,
     "FUN_00409650 `push $0x170` (0x409da7, collision spark); FUN_0040d9b0 (0x40e43e, car-to-car)."},
    {CombatCue::attack_bonus, 422, CombatCueStatus::static_call_site,
     "FUN_0040eb50 `push $0x1a6` (0x40ebe8) for Attack Bonus; the same key is used by flag capture (FUN_004201b0 at 0x420905)."},
    {CombatCue::keep_periodic, 424, CombatCueStatus::static_call_site,
     "FUN_004201b0 `push $0x1a8` (0x420973, 0x42097e) Keep periodic score sound."},
    {CombatCue::pickup_spawn, 423, CombatCueStatus::static_call_site,
     "FUN_00422e00 `push $0x1a7` (0x42303c) after a pickup placement."},
    {CombatCue::ammo_pickup, 419, CombatCueStatus::static_definition,
     "FUN_0040f060 `movl $0x1a3` (0x40f3c7); also FUN_0040c9f0 pickup branch (0x40cd4d). Logged 419 at the Ammo Up contact."},
    {CombatCue::armor_pickup, 420, CombatCueStatus::static_definition,
     "FUN_0040f060 `movl $0x1a4` (0x40f383); armor repair pickup."},
}};

constexpr std::array<FrontFireRow, 7> kFrontFireRows{{
    {0, 383, CombatCueStatus::static_table_inferred,
     "FUN_00411390 table[0] (body +0x34) = 383."},
    {1, 379, CombatCueStatus::static_table_inferred,
     "FUN_00411390 table[1] (body +0x38) = 379."},
    {2, 395, CombatCueStatus::static_table_inferred,
     "FUN_00411390 table[2] (body +0x3c) = 395."},
    {3, 379, CombatCueStatus::static_table_inferred,
     "FUN_00411390 table[3] (body +0x40) = 379."},
    {4, 398, CombatCueStatus::static_table_observed,
     "FUN_00411390 table[4] (body +0x44) = 398; Laser fire logged 398 at 0x4117ab (ticks 558, 576)."},
    {7, 401, CombatCueStatus::static_table_inferred,
     "FUN_00411390 table[7] (body +0x50) = 401."},
    {8, 405, CombatCueStatus::static_table_inferred,
     "FUN_00411390 table[8] (body +0x54) = 405."},
}};

} // namespace

std::span<const CombatCueRow> combat_cue_rows() noexcept {
    return kCueRows;
}

const CombatCueRow* find_combat_cue(CombatCue cue) noexcept {
    for (const auto& row : kCueRows)
        if (row.cue == cue) return &row;
    return nullptr;
}

std::span<const FrontFireRow> front_fire_rows() noexcept {
    return kFrontFireRows;
}

const FrontFireRow* find_front_fire(std::int32_t weapon_id) noexcept {
    for (const auto& row : kFrontFireRows)
        if (row.weapon_id == weapon_id) return &row;
    return nullptr;
}

std::optional<SoundId> wired_sound_for(CombatCue cue, std::int32_t weapon_id) noexcept {
    if (cue == CombatCue::front_fire) {
        const auto* row = find_front_fire(weapon_id);
        if (!row || !combat_cue_status_is_wired(row->status)) return std::nullopt;
        return static_cast<SoundId>(row->sound_id);
    }
    const auto* row = find_combat_cue(cue);
    if (!row || !combat_cue_status_is_wired(row->status) || row->sound_id == 0U)
        return std::nullopt;
    return static_cast<SoundId>(row->sound_id);
}

} // namespace mcr::audio
