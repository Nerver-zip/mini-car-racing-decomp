#include "mcr/audio/combat_cues.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace mcr::audio {
namespace {

// Addresses are RVAs in the pinned AsphaltDuell.exe. "push $K" means the key K
// is the first (last-pushed) argument of the enqueue call `0x443e10`.
constexpr std::array<CombatCueRow, 27> kCueRows{{
    {CombatCue::front_fire, 0, CombatCueStatus::static_table_proven,
     "FUN_00411390 stack table (entry k at esp+0x34+4k), read at 0x4117a3 with index = arg5 = slot word; per-row status below."},
    {CombatCue::front_impact, 0, CombatCueStatus::static_table_proven,
     "FUN_00412650 call 0x4126d4 reads manager+0x60e0+16*ID+4*q; table built by FUN_00410860 (0x410ce0..0x4111fb). Per-row status below."},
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
    {CombatCue::extra_loop, 417, CombatCueStatus::static_loop_record,
     "FUN_0040c150 `push $0x1a1` (0x40c25d) persistent loop record (0x443d40, volume 0xff, flag 1). Started and stopped by FUN_0040c280 while the car is alive and the copied hazard cooldown +0x7ac is nonzero (0x40c396..0x40c41e); HazardLoopPresenter (round 14)."},
    {CombatCue::segment_362, 362, CombatCueStatus::static_tracked_volume,
     "FUN_0040c9f0 `push $0x16a` (0x40cc9d), enqueued at the finish when rank < participant count - 1 (0x40cc63..0x40cca2); the handle's volume byte is set at 0x40ccf5 (FUN_00443fc0)."},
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
    {CombatCue::attack_bonus, 0, CombatCueStatus::unresolved,
     "FUN_0040eb50 event 1 skips sound enqueue (0x40ebae: cmp esi, 0x2; jne 0x40ecd1)."},
    {CombatCue::lapping_bonus, 422, CombatCueStatus::static_call_site,
     "FUN_0040eb50 event 2 (circuit car+0xaec == -1) `push $0x1a6` (0x40ebe8) enqueued positionally at lapper (pos_x, pos_y); gated by 0x40ebae cmp esi, 0x2."},
    {CombatCue::keep_periodic, 424, CombatCueStatus::static_call_site,
     "FUN_004201b0 `push $0x1a8` (0x420973, 0x42097e) Keep periodic score sound."},
    {CombatCue::pickup_spawn, 423, CombatCueStatus::static_call_site,
     "FUN_00422e00 `push $0x1a7` (0x42303c) after a pickup placement."},
    {CombatCue::ammo_pickup, 419, CombatCueStatus::static_definition,
     "FUN_0040f060 `movl $0x1a3` (0x40f3c7); also FUN_0040c9f0 pickup branch (0x40cd4d). Logged 419 at the Ammo Up contact."},
    {CombatCue::armor_pickup, 420, CombatCueStatus::static_definition,
     "FUN_0040f060 `movl $0x1a4` (0x40f383); armor repair pickup."},
    {CombatCue::flag_pickup, 421, CombatCueStatus::static_definition,
     "FUN_0040f060 definition 11 (kind 23, row base 0x1e4, key at +0x18: `movl $0x1a5`, 0x40f404). The kind-23 contact "
     "branch (0x410083..0x4100a2) consumes the flag object and stores the car index as carrier; the shared enqueue at "
     "0x4100f5 plays the key with the sentinel coordinates 0x501502f9 (unpositioned). Round 16; no runtime sample of key 421."},
    {CombatCue::versus_pickup, 418, CombatCueStatus::static_definition,
     "FUN_0040f060 at 0x40f1f7 sets definition 5 sound, read at 0x41002a."},
    {CombatCue::terrain_impact, 0, CombatCueStatus::static_table_proven,
     "FUN_004128f0 call 0x412960 reads manager+0x61a8+4*(7*ID+q); table rows from FUN_00410860 (0x410f1d..0x411092). Callers: ground 0x412410 (FUN_00412190), edge 0x412e35 (FUN_00412ad0), lifetime 0x4125f1 (FUN_004125c0, ID 6 only). Policy in terrain_impact_sound_for_expiry; no native emitter."},
}};

// FUN_00411390 table, entry k at (esp after the four pushes) + 0x34 + 4k, with k = weapon id.
// The early stores at 0x41139a/0x41139e/0x4113a2/0x4113a6 happen after only two pushes
// (esp = entry - 0x54), so their offsets map 8 bytes higher: 0x30, 0x38, 0x40, 0x44 are
// entries 1, 3, 5, 6 (value 379). The later immediate stores are entries 0 (0x17f,
// 0x4113cf), 2 (0x18b), 4 (0x18e), 7 (0x191), 8 (0x195) and 9 (-1, 0x4113f7). No store between them and the read overwrites entries 5 or 6: the other
// stack writes in the function are the 3-element spread arrays at +0x1c..+0x30 and
// +0x0c..+0x18. The read at 0x41179f (`mov 0x38(%esp,%eax,4)` after one push, so table
// base +0x34) uses eax = arg5, read as `0x70(%esp)` at 0x411797 (the fifth argument slot,
// entry+0x14, of the `ret 0x1c` routine), which is the weapon id passed by the caller; the cluster caller pushes the literal 9 (0x41023b). The trigger-path source of
// arg5 is not re-traced here; the chain is the same one proven for IDs 0-4, 7 and 8.
// Logged: Laser fire 398 (k=4) at 0x4117ab, ticks 558 and 576.
constexpr std::array<FrontFireRow, 9> kFrontFireRows{{
    {0, 383, CombatCueStatus::static_table_proven,
     "FUN_00411390 table[0] = 383 (`movl $0x17f`, 0x4113cf)."},
    {1, 379, CombatCueStatus::static_table_proven,
     "FUN_00411390 table[1] = 379 (`mov %eax`, 0x41139a, pre-push frame 0x30 = entry 1)."},
    {2, 395, CombatCueStatus::static_table_proven,
     "FUN_00411390 table[2] = 395 (`movl $0x18b`, 0x4113d7)."},
    {3, 379, CombatCueStatus::static_table_proven,
     "FUN_00411390 table[3] = 379 (`mov %eax`, 0x41139e, pre-push frame 0x38 = entry 3)."},
    {4, 398, CombatCueStatus::static_table_observed,
     "FUN_00411390 table[4] = 398 (`movl $0x18e`, 0x4113df); Laser fire logged 398 at 0x4117ab (ticks 558, 576)."},
    {5, 379, CombatCueStatus::static_table_proven,
     "FUN_00411390 table[5] = 379 (`mov %eax`, 0x4113a2, pre-push frame 0x40 = entry 5); never overwritten. Swarmer fire."},
    {6, 379, CombatCueStatus::static_table_proven,
     "FUN_00411390 table[6] = 379 (`mov %eax`, 0x4113a6, pre-push frame 0x44 = entry 6); never overwritten. EMP-Missile fire."},
    {7, 401, CombatCueStatus::static_table_proven,
     "FUN_00411390 table[7] = 401 (`movl $0x191`, 0x4113e7)."},
    {8, 405, CombatCueStatus::static_table_proven,
     "FUN_00411390 table[8] = 405 (`movl $0x195`, 0x4113ef)."},
}};

// FUN_00410860 rows at manager+0x60e0 (16 bytes per weapon id, 4 entries), copied from
// stack words 0x2f8+16*ID (movl stores at 0x410ed8..0x410fe1 and 0x410cfe..0x410d9f).
// Read at 0x4126d4 with index q = floor(LCG15 * count / 32768), count = manager[0x6180+4*ID]:
// the count is 4 for id 0 and 1 for ids 1..9 (stack words 0x258..0x27c), so ids 1..9
// have a single key. Vehicle hits (accepted, FUN_004117c0 -> FUN_00412650).
constexpr std::array<FrontImpactRow, 10> kFrontImpactRows{{
    {0, 384, 4, CombatCueStatus::static_table_variant,
     "Row 0 = 384..387 (stack 0x2f8..0x304); four variants chosen by the cosmetic LCG (0x470c4c)."},
    {1, 381, 1, CombatCueStatus::static_table_proven,
     "Row 1 = 381 (stack 0x308, `mov %eax` with eax = 0x17d); count 1."},
    {2, 396, 1, CombatCueStatus::static_table_proven,
     "Row 2 = 396 (stack 0x318, `mov %ecx` with ecx = 0x18c); count 1."},
    {3, 381, 1, CombatCueStatus::static_table_proven,
     "Row 3 = 381 (stack 0x328); count 1."},
    {4, 399, 1, CombatCueStatus::static_table_observed,
     "Row 4 = 399 (`movl $0x18f`, 0x410f04..0x410f0f stack 0x338); Laser beam hits logged 399 at 0x4126d4 (x2)."},
    {5, 381, 1, CombatCueStatus::static_table_proven,
     "Row 5 = 381 (stack 0x348); count 1."},
    {6, 396, 1, CombatCueStatus::static_table_proven,
     "Row 6 = 396 (stack 0x358); count 1."},
    {7, 403, 1, CombatCueStatus::static_table_proven,
     "Row 7 = 403 (`movl $0x193`, stack 0x368); count 1."},
    {8, 406, 1, CombatCueStatus::static_table_proven,
     "Row 8 = 406 (`movl $0x196`, stack 0x378); count 1."},
    {9, 409, 1, CombatCueStatus::static_table_observed,
     "Row 9 = 409 (`movl $0x199`, stack 0x388); ID-9 hits logged 409; emitted as rear_explode."},
}};

// FUN_00410860 rows at manager+0x61a8 (28 bytes = 7 entries per weapon id), copied from
// stack words 0x398+28*ID. Read at 0x412952 with index 7*ID + q, q = floor(LCG15 * count / 32768),
// count = manager[0x62c0+4*ID]: 7 for id 0 and 1 for ids 1..9 (stack words 0x2a8..0x2cc).
constexpr std::array<FrontImpactRow, 10> kTerrainImpactRows{{
    {0, 388, 7, CombatCueStatus::static_table_variant,
     "Row 0 = 388..394 (stack 0x398..0x3b0); seven variants chosen by the cosmetic LCG (0x470c4c)."},
    {1, 382, 1, CombatCueStatus::static_table_proven,
     "Row 1 = 382 (`movl`/`mov` at stack 0x3b4 = 0x17e); count 1."},
    {2, 397, 1, CombatCueStatus::static_table_proven,
     "Row 2 = 397 (`movl $0x18d`, stack 0x3d0); count 1."},
    {3, 382, 1, CombatCueStatus::static_table_proven,
     "Row 3 = 382 (`movl $0x17e`, stack 0x3ec); count 1."},
    {4, 400, 1, CombatCueStatus::static_table_proven,
     "Row 4 = 400 (`movl $0x190`, stack 0x408); count 1."},
    {5, 382, 1, CombatCueStatus::static_table_proven,
     "Row 5 = 382 (`movl $0x17e`, stack 0x424); count 1."},
    {6, 397, 1, CombatCueStatus::static_table_proven,
     "Row 6 = 397 (`movl $0x18d`, stack 0x440); count 1."},
    {7, 397, 1, CombatCueStatus::static_table_proven,
     "Row 7 = 397 (`movl $0x18d`, stack 0x45c); count 1."},
    {8, 397, 1, CombatCueStatus::static_table_proven,
     "Row 8 = 397 (`movl $0x18d`, stack 0x478); count 1."},
    {9, 409, 1, CombatCueStatus::static_table_proven,
     "Row 9 = 409 (`movl $0x199`, stack 0x494); count 1."},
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

std::span<const FrontImpactRow> front_impact_rows() noexcept {
    return kFrontImpactRows;
}

const FrontImpactRow* find_front_impact(std::int32_t weapon_id) noexcept {
    for (const auto& row : kFrontImpactRows)
        if (row.weapon_id == weapon_id) return &row;
    return nullptr;
}

std::span<const FrontImpactRow> terrain_impact_rows() noexcept {
    return kTerrainImpactRows;
}

const FrontImpactRow* find_terrain_impact(std::int32_t weapon_id) noexcept {
    for (const auto& row : kTerrainImpactRows)
        if (row.weapon_id == weapon_id) return &row;
    return nullptr;
}

std::uint32_t front_impact_variant_index(std::uint32_t lcg15, std::uint32_t variant_count) noexcept {
    // FUN_0044fcb0 output is 15 bits. Original: ecx = rand * count (32-bit), then
    // edx:eax = 0x80010003 * ecx (signed), edx = ecx + high(product), edx >>= 14 (sar),
    // and one is added when the result is negative (sign-fix after sar).
    const auto x = static_cast<std::int64_t>(lcg15) * static_cast<std::int64_t>(variant_count);
    const auto multiplier = static_cast<std::int64_t>(static_cast<std::int32_t>(0x80010003U));
    const auto high = (multiplier * x) >> 32;
    const auto t = x + high;
    auto s = t >> 14;
    if (s < 0) s += 1;
    return static_cast<std::uint32_t>(s);
}

std::optional<SoundId> projectile_impact_sound_for_draw(
    std::int32_t weapon_id, bool terrain, std::uint32_t draw) noexcept {
    if (draw > 32767U) return std::nullopt;
    const auto* row = terrain ? find_terrain_impact(weapon_id) : find_front_impact(weapon_id);
    if (!row || row->variant_count == 0U) return std::nullopt;
    const auto index = front_impact_variant_index(draw, row->variant_count);
    if (index < row->variant_count)
        return static_cast<SoundId>(row->sound_id + index);
    // Rows have 4 vehicle or 7 terrain entries. At the maximum draw a
    // full first row reaches the next row; a single-entry row reaches its
    // zero-initialized second cell within the same row.
    if (row->variant_count == (terrain ? 7U : 4U)) {
        const auto* next = terrain ? find_terrain_impact(weapon_id + 1) : find_front_impact(weapon_id + 1);
        if (next) return static_cast<SoundId>(next->sound_id);
    }
    if (row->variant_count == 1U) return static_cast<SoundId>(0U);
    return std::nullopt;
}

std::uint8_t segment_tracked_volume_byte(std::int32_t index, std::int32_t count) noexcept {
    // The routine's gate (cmp eax,1 at 0x40cc5d): no volume unless count > 1.
    if (count <= 1) return 0U;
    // 0x40cc63..0x40ccd8: 1 + 2 * index / count, with the sum stored as float (fstp DWORD).
    const float denominator = static_cast<float>(
        1.0 + 2.0 * static_cast<double>(index) / static_cast<double>(count));
    if (denominator == 0.0F) return 0U;  // 0x40ccdc: the original's divide has no defined result here
    // 0x40cce4..0x40cce8: 255 / denominator, truncated by __ftol (0x451f30).
    const auto value = static_cast<std::int64_t>(std::trunc(255.0 / static_cast<double>(denominator)));
    // Only the low byte reaches the voice (0x443fc0 stores dl).
    return static_cast<std::uint8_t>(static_cast<std::uint64_t>(value) & 0xFFU);
}

std::optional<SoundId> terrain_impact_sound_for_expiry(TerrainExpiry reason,
                                                       std::int32_t weapon_id) noexcept {
    if (reason == TerrainExpiry::lifetime && weapon_id != 6) return std::nullopt;
    const auto* row = find_terrain_impact(weapon_id);
    if (!row || row->variant_count != 1U || !combat_cue_status_is_wired(row->status))
        return std::nullopt;
    return static_cast<SoundId>(row->sound_id);
}

std::vector<std::uint16_t> combat_playable_keys() {
    std::vector<std::uint16_t> keys;
    const auto add = [&keys](std::optional<SoundId> id) {
        if (!id) return;
        const auto key = static_cast<std::uint16_t>(*id);
        if (std::find(keys.begin(), keys.end(), key) == keys.end()) keys.push_back(key);
    };
    for (const auto& row : combat_cue_rows()) add(wired_sound_for(row.cue));
    for (std::uint16_t key = 384U; key <= 394U; ++key) add(static_cast<SoundId>(key));
    for (std::int32_t id = 0; id <= 9; ++id) {
        add(wired_sound_for(CombatCue::front_fire, id));
        add(wired_sound_for(CombatCue::front_impact, id));
        add(terrain_impact_sound_for_expiry(TerrainExpiry::ground, id));
        add(terrain_impact_sound_for_expiry(TerrainExpiry::edge, id));
        add(terrain_impact_sound_for_expiry(TerrainExpiry::lifetime, id));
    }
    return keys;
}

std::optional<SoundId> wired_sound_for(CombatCue cue, std::int32_t weapon_id) noexcept {
    if (cue == CombatCue::front_fire) {
        const auto* row = find_front_fire(weapon_id);
        if (!row || !combat_cue_status_is_wired(row->status)) return std::nullopt;
        return static_cast<SoundId>(row->sound_id);
    }
    if (cue == CombatCue::front_impact) {
        const auto* row = find_front_impact(weapon_id);
        // Weapon 0 has several variants that the original picks with the shared cosmetic
        // LCG (0x470c4c), whose draw sequence is not reproduced, so its key is not played.
        if (!row || row->variant_count != 1U || !combat_cue_status_is_wired(row->status))
            return std::nullopt;
        return static_cast<SoundId>(row->sound_id);
    }
    const auto* row = find_combat_cue(cue);
    if (!row || !combat_cue_status_is_wired(row->status) || row->sound_id == 0U)
        return std::nullopt;
    return static_cast<SoundId>(row->sound_id);
}

} // namespace mcr::audio
