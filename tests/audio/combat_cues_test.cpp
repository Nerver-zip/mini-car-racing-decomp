// Deterministic checks for the MCR-13 combat cue table and event list.
// No assets, no SDL: every input is constructed in place.
#include "mcr/audio/combat_cues.hpp"
#include "mcr/audio/original_volume.hpp"
#include "mcr/audio/sound_record_queue.hpp"
#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_gameplay_rng.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

namespace audio = mcr::audio;
namespace sim = mcr::simulation;

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

bool same_sound(std::optional<audio::SoundId> id, std::uint16_t expected) {
    return id && static_cast<std::uint16_t>(*id) == expected;
}

void test_table_covers_every_identity() {
    const auto count = static_cast<std::size_t>(audio::CombatCue::terrain_impact) + 1U;
    check(audio::combat_cue_rows().size() == count, "one table row per cue identity");
    for (std::size_t i = 0; i < count; ++i) {
        const auto cue = static_cast<audio::CombatCue>(i);
        check(audio::find_combat_cue(cue) != nullptr, "every cue identity has a row");
    }
}

void test_flag_pickup_cue() {
    // Key 421 (kind 23, FUN_0040fcd0 at 0x410083..0x4100f5): the flag collection plays the key with
    // no position, so the record is unpositioned and the routed sound is the flag key.
    sim::CombatCueLog log;
    sim::emit_single_cue(&log, audio::CombatCue::flag_pickup, 500U, std::nullopt);
    check(log.events().size() == 1U, "flag pickup emits one cue");
    if (log.events().size() == 1U) {
        const auto& event = log.events()[0];
        check(event.cue == audio::CombatCue::flag_pickup && !event.has_position && event.tick == 500U,
              "flag pickup cue is unpositioned at its tick");
        const auto sound = sim::sound_for_cue_event(event);
        check(sound && static_cast<std::uint16_t>(*sound) == 421U, "flag pickup routes to key 421");
    }
    const auto* row = audio::find_combat_cue(audio::CombatCue::flag_pickup);
    check(row && row->sound_id == 421U && row->status == audio::CombatCueStatus::static_definition,
          "flag pickup row is the static definition key 421");
    const auto keys = audio::combat_playable_keys();
    check(std::find(keys.begin(), keys.end(), std::uint16_t{421}) != keys.end(),
          "key 421 is preloaded with the other playable combat keys");
}

void test_fixed_wiring_matches_static_evidence() {
    // Statically resolved literal keys whose call sites or initializers are in the table.
    check(same_sound(audio::wired_sound_for(audio::CombatCue::versus_pickup), 418), "Versus event 0");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::rear_drop_mine), 408), "mine drop 408");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::rear_drop_oil), 410), "oil drop 410");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::rear_drop_glue), 412), "glue drop 412");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::rear_explode), 409), "rear explosion 409");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::rear_contact_oil), 411), "oil contact 411");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::rear_contact_glue), 413), "glue contact 413");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::emp_loop), 415), "EMP loop 415");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::nitro_loop), 380), "nitro loop 380");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::jumpjet), 366), "jumpjet 366");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::empty_weapon), 414), "empty weapon 414");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::shield_block), 416), "shield 416");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::destruction), 364), "destruction 364");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::collision_barrier), 368), "barrier 368");
    check(!audio::wired_sound_for(audio::CombatCue::attack_bonus).has_value(),
          "attack bonus event 1 is silent in FUN_0040eb50");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::lapping_bonus), 422),
          "lapping bonus event 2 plays key 422");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::keep_periodic), 424), "keep 424");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::pickup_spawn), 423), "pickup spawn 423");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::ammo_pickup), 419), "ammo pickup 419");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::armor_pickup), 420), "armor pickup 420");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::flag_pickup), 421), "flag pickup 421");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::finish), 363), "finish 363");

    // Unresolved or runtime-only identities stay silent.
    check(!audio::wired_sound_for(audio::CombatCue::front_impact).has_value(), "impact without a weapon id is silent");
    check(!audio::wired_sound_for(audio::CombatCue::terrain_impact, 1).has_value(),
          "terrain impact has no emitter and no wired key");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::extra_loop), 417),
          "hazard loop 417 is wired (played by the presenter, not by an event)");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::segment_362), 362),
          "tracked segment 362 is wired through its volume");
}

void test_front_fire_table_policy() {
    const auto rows = audio::front_fire_rows();
    check(rows.size() == 9U, "nine fire rows (weapon ids 0-8)");
    check(audio::find_front_fire(9) == nullptr, "fire table excludes the fragment id");
    // Index chain proven from x86 (slot word = weapon row); Laser also logged.
    check(same_sound(audio::wired_sound_for(audio::CombatCue::front_fire, 4), 398), "Laser fire 398");
    check(static_cast<std::uint16_t>(audio::SoundId::laser_fire) == 398U, "SoundId::laser_fire is 398");
    // Ids 5 and 6 are the pre-push table stores in FUN_00411390 (entries 5 and 6 = 379).
    const std::array<std::pair<std::int32_t, std::uint16_t>, 9> proven{{
        {0, 383}, {1, 379}, {2, 395}, {3, 379}, {4, 398}, {5, 379}, {6, 379}, {7, 401}, {8, 405}}};
    for (const auto& [id, key] : proven)
        check(same_sound(audio::wired_sound_for(audio::CombatCue::front_fire, id), key),
              "proven fire row is wired to its table key");
    check(audio::find_front_fire(5) != nullptr && audio::find_front_fire(6) != nullptr &&
              audio::find_front_fire(5)->status == audio::CombatCueStatus::static_table_proven &&
              audio::find_front_fire(6)->status == audio::CombatCueStatus::static_table_proven,
          "ids 5 and 6 are static_table_proven (Swarmer and EMP-Missile fire)");
    check(!audio::wired_sound_for(audio::CombatCue::front_fire, -1).has_value(), "no weapon, no fire");
}

void test_impact_tables_match_static_evidence() {
    // FUN_00410860 rows at manager+0x60e0 (vehicle hits) and +0x61a8 (terrain).
    const auto impacts = audio::front_impact_rows();
    const std::array<std::uint16_t, 10> vehicle_keys{384, 381, 396, 381, 399, 381, 396, 403, 406, 409};
    const std::array<std::uint8_t, 10> vehicle_counts{4, 1, 1, 1, 1, 1, 1, 1, 1, 1};
    check(impacts.size() == 10U, "vehicle impact table has rows 0..9");
    for (std::size_t id = 0; id < impacts.size(); ++id) {
        check(impacts[id].weapon_id == static_cast<std::int32_t>(id), "vehicle impact rows are ordered by id");
        check(impacts[id].sound_id == vehicle_keys[id] && impacts[id].variant_count == vehicle_counts[id],
              "vehicle impact row matches the stack-built table and count");
    }
    const auto terrain = audio::terrain_impact_rows();
    const std::array<std::uint16_t, 10> terrain_keys{388, 382, 397, 382, 400, 382, 397, 397, 397, 409};
    const std::array<std::uint8_t, 10> terrain_counts{7, 1, 1, 1, 1, 1, 1, 1, 1, 1};
    check(terrain.size() == 10U, "terrain impact table has rows 0..9");
    for (std::size_t id = 0; id < terrain.size(); ++id) {
        check(terrain[id].sound_id == terrain_keys[id] && terrain[id].variant_count == terrain_counts[id],
              "terrain impact row matches the stack-built table and count");
    }
    // Wiring: single-variant rows play; weapon 0 has several variants and stays silent.
    check(!audio::wired_sound_for(audio::CombatCue::front_impact, 0).has_value(),
          "impact id 0 (four variants) is not wired");
    for (const std::int32_t id : {1, 2, 3, 5, 6, 7, 8})
        check(same_sound(audio::wired_sound_for(audio::CombatCue::front_impact, id),
                         impacts[static_cast<std::size_t>(id)].sound_id),
              "single-variant vehicle impact plays its key");
    check(same_sound(audio::wired_sound_for(audio::CombatCue::front_impact, 4), 399),
          "Laser vehicle impact 399 (logged)");
    check(!audio::wired_sound_for(audio::CombatCue::front_impact, 10).has_value(), "no impact row past id 9");
}

void test_variant_index_emulation() {
    // FUN_0044fcb0 emits 15-bit values; FUN_00412650 and FUN_004128f0 use the exact
    // multiply-shift sequence (0x80010003, sar 14, sign fix), not floor(r*n/32768).
    for (const std::uint32_t count : {1U, 4U, 7U}) {
        check(audio::front_impact_variant_index(0U, count) == 0U, "variant index is 0 at rand 0");
        bool bounded = true;
        for (std::uint32_t r = 0; r <= 32767U; ++r) {
            const auto index = audio::front_impact_variant_index(r, count);
            const auto floor_index = (static_cast<std::uint64_t>(r) * count) / 32768U;
            bounded = bounded && index >= floor_index && index <= floor_index + 1U;
        }
        check(bounded, "variant index is floor(r*n/32768) or one above it (original rounding)");
    }
    check(audio::front_impact_variant_index(4681U, 7U) == 1U,
          "rand 4681 with 7 variants selects index 1 (floor would give 0)");
    check(audio::front_impact_variant_index(32767U, 1U) == 1U,
          "rand 32767 with 1 variant reads index 1 (the next entry, key 0 for ids 1..9)");
    check(audio::front_impact_variant_index(32767U, 4U) == 4U,
          "rand 32767 with 4 variants reads index 4 (the next row's first entry)");
}

void test_projectile_variant_rng_routing() {
    // The original r67 oil placement consumes the same cosmetic stream used
    // by projectile impact variants; this checks native cross-system wiring.
    std::uint32_t shared_rng = 0xd2f65b55U;
    sim::FunRearMineWorld rear(15.0F, &shared_rng);
    sim::OriginalVehicleState owner{};
    sim::FunRefillState rear_equipment{};
    rear_equipment.rear_remaining = 2;
    (void)rear.deploy(owner, rear_equipment, 0U, 1, true);
    sim::CombatCueLog after_oil;
    after_oil.push({audio::CombatCue::front_impact, 0, 1U, true, {0.0F, 0.0F}});
    sim::resolve_projectile_cue_sounds(after_oil, shared_rng);
    check(shared_rng == 0xa2974c77U && after_oil.events().size() == 1U &&
              same_sound(sim::sound_for_cue_event(after_oil.events()[0]), 385U),
          "oil frame draw precedes the next projectile draw on the shared cosmetic stream");
    // r68 observes a second rear/impact pair at tick 534 after the first at 510.
    (void)rear.deploy(owner, rear_equipment, 0U, 1, true);
    sim::CombatCueLog second_impact;
    second_impact.push({audio::CombatCue::front_impact, 0, 534U, true, {0.0F, 0.0F}});
    sim::resolve_projectile_cue_sounds(second_impact, shared_rng);
    check(rear.mines().size() == 2U && rear.mines()[0].animation_frame == 0U &&
              rear.mines()[1].animation_frame == 3U && shared_rng == 0x20ad96a9U &&
              second_impact.events().size() == 1U &&
              same_sound(sim::sound_for_cue_event(second_impact.events()[0]), 385U),
          "two original same-tick oil/impact pairs preserve frames, cues and RNG order");
    sim::FunGameplayRng gameplay;
    gameplay.seed_once(0x12345678U);
    const auto gameplay_before = gameplay.state_value();
    sim::FunCosmeticRng cosmetic;
    check(cosmetic.state_value() == 0U, "cosmetic RNG starts at the original zero state");
    sim::CombatCueLog independent;
    independent.push({audio::CombatCue::front_impact, 0, 1U, true, {0.0F, 0.0F}});
    sim::resolve_projectile_cue_sounds(independent, cosmetic.state());
    check(gameplay.state_value() == gameplay_before && cosmetic.state_value() == 2531011U,
          "projectile cue advances cosmetic RNG without changing pickup RNG");
    // First six successive original impact requests in mcr13-r47-machinegun-audio-a.
    // The trace records RNG 0xd2f65b55 before the first call and each post-draw state.
    sim::CombatCueLog captured;
    for (std::uint64_t tick : {510U, 534U, 558U, 582U, 606U, 630U})
        captured.push({audio::CombatCue::front_impact, 0, tick, true, {0.0F, 0.0F}});
    std::uint32_t captured_rng = 0xd2f65b55U;
    sim::resolve_projectile_cue_sounds(captured, captured_rng);
    constexpr std::array<std::uint16_t, 6U> original_keys{384U, 385U, 385U, 385U, 387U, 385U};
    for (std::size_t i = 0; i < original_keys.size(); ++i)
        check(same_sound(sim::sound_for_cue_event(captured.events()[i]), original_keys[i]),
              "machine-gun impact variant matches captured original RNG sequence");
    check(captured_rng == 0xa8d2826bU, "six original impact draws match captured RNG state");
    check(same_sound(audio::projectile_impact_sound_for_draw(0, false, 0U), 384U) &&
              same_sound(audio::projectile_impact_sound_for_draw(0, false, 32767U), 381U),
          "machine-gun vehicle row includes the original next-row boundary");
    check(same_sound(audio::projectile_impact_sound_for_draw(0, true, 0U), 388U) &&
              same_sound(audio::projectile_impact_sound_for_draw(0, true, 32767U), 382U),
          "machine-gun terrain row includes the original next-row boundary");
    check(same_sound(audio::projectile_impact_sound_for_draw(3, false, 32767U), 0U) &&
              !audio::projectile_impact_sound_for_draw(0, false, 32768U),
          "single-row boundary and invalid draw are distinguished");

    sim::CombatCueLog log;
    const std::array<sim::FunProjectileCueRequest, 5U> requests{{
        {sim::FunProjectileCueKind::vehicle, 0, {1.0F, 0.0F}, false},
        {sim::FunProjectileCueKind::shield, 3, {2.0F, 0.0F}, false},
        {sim::FunProjectileCueKind::vehicle, 3, {3.0F, 0.0F}, false},
        {sim::FunProjectileCueKind::ground, 0, {4.0F, 0.0F}, false},
        {sim::FunProjectileCueKind::vehicle, 0, {5.0F, 0.0F}, true},
    }};
    sim::emit_ordered_projectile_cues(&log, requests, 10U);
    std::uint32_t rng = 1U;
    std::uint32_t expected = rng;
    const auto draw = [&expected]() {
        expected = expected * 214013U + 2531011U;
        return (expected >> 16U) & 0x7fffU;
    };
    const auto first = draw();
    const auto second = draw();
    const auto third = draw();
    sim::resolve_projectile_cue_sounds(log, rng);
    const auto events = log.events();
    check(rng == expected && events.size() == 4U, "three accepted impacts consume three shared RNG draws");
    if (events.size() == 4U) {
        check(sim::sound_for_cue_event(events[0]) == audio::projectile_impact_sound_for_draw(0, false, first) &&
                  same_sound(sim::sound_for_cue_event(events[1]), 416U) &&
                  sim::sound_for_cue_event(events[2]) == audio::projectile_impact_sound_for_draw(3, false, second) &&
                  sim::sound_for_cue_event(events[3]) == audio::projectile_impact_sound_for_draw(0, true, third),
              "shared draws select impact variants in event order while shield is draw-free");
    }
}

void test_log_is_bounded_and_counts_overflow() {
    sim::CombatCueLog log;
    for (std::size_t i = 0; i < sim::CombatCueLog::capacity + 3U; ++i)
        log.push({audio::CombatCue::jumpjet, -1, i, false, {}});
    check(log.events().size() == sim::CombatCueLog::capacity, "log holds its capacity");
    check(log.dropped() == 3U, "overflow is counted");
    check(log.events().front().tick == 0U && log.events().back().tick == sim::CombatCueLog::capacity - 1U,
          "log keeps insertion order and drops the newest overflow");
    log.clear();
    check(log.events().empty() && log.dropped() == 0U, "clear resets the log");
}

void test_null_consumer_records_nothing() {
    sim::FunRearMineWorld::Update update;
    update.mine_created = true;
    update.impact_positions.push_back({1.0F, 2.0F});
    sim::emit_rear_cues(nullptr, update, 0, {0.0F, 0.0F}, 7U);
    sim::emit_single_cue(nullptr, audio::CombatCue::destruction, 7U);
    sim::emit_refill_cues(nullptr, {}, {}, 7U);
    sim::emit_front_fire_cues(nullptr, {}, {}, {4, -1, -1}, 7U);
    sim::emit_projectile_hit_cues(nullptr, {}, 7U);
    check(true, "null consumer returns without a log");
}

void test_rear_emission_order_and_selection() {
    sim::CombatCueLog log;
    sim::FunRearMineWorld::Update update;
    update.mine_created = true;
    update.impact_positions = {{1.0F, 1.5F}};
    update.cluster_expirations = {{3.0F, 4.0F, 5.0F}};
    update.oil_contact_positions = {{6.0F, 6.5F}};
    update.glue_contact_positions = {{7.0F, 7.5F}};
    sim::emit_rear_cues(&log, update, 1, {10.0F, 20.0F}, 42U);
    const auto events = log.events();
    check(events.size() == 5U, "rear update produces five cues");
    if (events.size() == 5U) {
        check(events[0].cue == audio::CombatCue::rear_drop_oil, "definition 1 drops oil");
        check(events[0].has_position && events[0].position[0] == 10.0F, "drop uses the car position");
        check(events[1].cue == audio::CombatCue::rear_explode && events[1].position[1] == 1.5F,
              "impact follows placement");
        check(events[2].cue == audio::CombatCue::rear_explode && events[2].position[0] == 3.0F &&
                  events[2].position[1] == 4.0F, "cluster expiry uses the first two coordinates");
        check(events[3].cue == audio::CombatCue::rear_contact_oil, "oil contact");
        check(events[4].cue == audio::CombatCue::rear_contact_glue, "glue contact");
        check(events[0].tick == 42U, "tick is carried through");
    }

    for (const auto [definition, expected] : {
             std::pair{0, audio::CombatCue::rear_drop_mine},
             std::pair{1, audio::CombatCue::rear_drop_oil},
             std::pair{2, audio::CombatCue::rear_drop_glue},
             std::pair{3, audio::CombatCue::rear_drop_mine},
             std::pair{4, audio::CombatCue::rear_drop_mine}}) {
        sim::CombatCueLog single;
        sim::FunRearMineWorld::Update placed;
        placed.mine_created = true;
        sim::emit_rear_cues(&single, placed, definition, {0.0F, 0.0F}, 0U);
        check(single.events().size() == 1U && single.events()[0].cue == expected,
              "placement cue follows the definition");
    }

    sim::CombatCueLog none;
    sim::FunRearMineWorld::Update idle;
    sim::emit_rear_cues(&none, idle, std::nullopt, {0.0F, 0.0F}, 0U);
    check(none.events().empty(), "no update fields, no cues");
}

void test_projectile_hit_emission() {
    sim::CombatCueLog log;
    const std::vector<sim::FunFrontProjectileWorld::Hit> hits{
        {0U, 1U, false, false, 9, {2.0F, 3.0F}},  // accepted fragment: explosion
        {0U, 1U, true, false, 9, {4.0F, 5.0F}},   // blocked: silent
        {0U, 1U, false, false, 4, {6.0F, 7.0F}},  // accepted Laser: impact 399
        {0U, 1U, true, false, 4, {8.0F, 9.0F}},   // blocked Laser: silent
        {0U, 1U, false, false, 0, {1.0F, 1.0F}},  // accepted MG: impact event, variant key not wired
    };
    sim::emit_projectile_hit_cues(&log, hits, 9U);
    check(log.events().size() == 3U, "accepted hits emit; blocked hits do not");
    if (log.events().size() == 3U) {
        check(log.events()[0].cue == audio::CombatCue::rear_explode, "fragment hit is an explosion");
        check(log.events()[0].position[0] == 2.0F && log.events()[0].position[1] == 3.0F,
              "explosion keeps the hit position");
        check(log.events()[1].cue == audio::CombatCue::front_impact && log.events()[1].weapon_id == 4 &&
                  same_sound(audio::wired_sound_for(log.events()[1].cue, log.events()[1].weapon_id), 399),
              "accepted Laser hit is a front impact that plays 399");
        check(log.events()[2].cue == audio::CombatCue::front_impact && log.events()[2].weapon_id == 0 &&
                  !audio::wired_sound_for(log.events()[2].cue, log.events()[2].weapon_id).has_value(),
              "accepted MG hit is a front impact with no wired key");
    }
}

void test_refill_emission_order() {
    sim::CombatCueLog log;
    const std::vector<sim::FunInitialPickup> collected{
        {{{1.0F, 2.0F, 0.0F}, 0U, 0}, 10U},
        {{{-1.3699736595F, -1.5205434561F, 0.0F}, 0U, 0}, 9U},
        {{{3.0F, 4.0F, 0.0F}, 0U, 0}, 10U},
    };
    const std::vector<sim::FunRefillPlacement> spawned{sim::FunRefillPlacement{
        {11.0, 12.0, 0.0}, 0U, 0}};
    sim::emit_refill_cues(&log, collected, spawned, 5U);
    const auto events = log.events();
    check(events.size() == 4U, "refill emits three collected pickups, then spawn");
    if (events.size() == 4U) {
        check(events[0].cue == audio::CombatCue::ammo_pickup &&
                  events[1].cue == audio::CombatCue::armor_pickup &&
                  events[2].cue == audio::CombatCue::ammo_pickup,
              "refill preserves collection order across pickup kinds");
        check(events[1].has_position && events[1].position[0] == collected[1].placement.position.x &&
                  events[1].position[1] == collected[1].placement.position.y &&
                  same_sound(audio::wired_sound_for(events[1].cue, events[1].weapon_id), 420),
              "armor cue retains the captured original pickup coordinates and key");
        check(events[3].cue == audio::CombatCue::pickup_spawn && events[3].has_position &&
                  events[3].position[0] == 11.0F && events[3].position[1] == 12.0F,
              "placed pickup keeps its position");
    }
}

void test_front_fire_emission_from_ammunition_drop() {
    sim::CombatCueLog log;
    const std::array<mcr::simulation::FunRefillSlot, 3U> before{{{1U, 5U, 5U}, {1U, 1U, 5U}, {1U, 1U, 5U}}};
    const std::array<mcr::simulation::FunRefillSlot, 3U> after{{{1U, 5U, 4U}, {1U, 1U, 5U}, {1U, 1U, 3U}}};
    sim::emit_front_fire_cues(&log, before, after, {4, 2, 8}, 33U);
    const auto events = log.events();
    check(events.size() == 3U, "slot 0 fires once, slot 2 fires twice, slot 1 is idle");
    if (events.size() == 3U) {
        check(events[0].cue == audio::CombatCue::front_fire && events[0].weapon_id == 4,
              "slot 0 fire carries its weapon id");
        check(events[1].weapon_id == 8 && events[2].weapon_id == 8, "slot 2 fires its weapon id twice");
        check(events[0].tick == 33U, "fire keeps the tick");
    }

    // A refill (increase) or an empty slot (no weapon) never emits fire.
    sim::CombatCueLog refill;
    sim::emit_front_fire_cues(&refill, after, before, {4, 2, 8}, 0U);
    check(refill.events().empty(), "increase in ammunition is not a shot");
    sim::CombatCueLog unarmed;
    sim::emit_front_fire_cues(&unarmed, before, after, {-1, -1, -1}, 0U);
    check(unarmed.events().empty(), "slots without a weapon never fire");
}

void test_single_cue_positions() {
    sim::CombatCueLog log;
    sim::emit_single_cue(&log, audio::CombatCue::destruction, 3U, std::array<float, 2U>{1.0F, 2.0F});
    sim::emit_single_cue(&log, audio::CombatCue::empty_weapon, 4U);
    const auto events = log.events();
    check(events.size() == 2U, "two single cues");
    if (events.size() == 2U) {
        check(events[0].has_position && events[0].position[1] == 2.0F, "destruction keeps its position");
        check(!events[1].has_position, "empty weapon without position");
    }
}

void test_terrain_expiry_policy() {
    using Reason = audio::TerrainExpiry;
    // Lifetime expiry emits only for weapon 6 (FUN_004125c0 `cmpb $0x6`), with row 6 = 397.
    check(same_sound(audio::terrain_impact_sound_for_expiry(Reason::lifetime, 6), 397),
          "EMP-missile lifetime expiry plays terrain row 6");
    for (const std::int32_t id : {0, 1, 2, 3, 4, 5, 7, 8, 9})
        check(!audio::terrain_impact_sound_for_expiry(Reason::lifetime, id).has_value(),
              "lifetime expiry is silent for every weapon but 6");
    // Ground and edge expiries play the terrain row of any single-variant weapon.
    check(same_sound(audio::terrain_impact_sound_for_expiry(Reason::ground, 1), 382),
          "ground expiry of the homing missile plays 382");
    check(same_sound(audio::terrain_impact_sound_for_expiry(Reason::edge, 4), 400),
          "edge expiry of the laser plays 400");
    check(same_sound(audio::terrain_impact_sound_for_expiry(Reason::ground, 9), 409),
          "ground expiry of a cluster fragment plays 409");
    // Weapon 0 has seven terrain variants chosen by the cosmetic LCG: not wired.
    check(!audio::terrain_impact_sound_for_expiry(Reason::ground, 0).has_value(),
          "ground expiry of the machinegun stays silent (variants)");
    check(!audio::terrain_impact_sound_for_expiry(Reason::edge, 0).has_value(),
          "edge expiry of the machinegun stays silent (variants)");
    check(!audio::terrain_impact_sound_for_expiry(Reason::ground, 10).has_value(),
          "no terrain row past id 9");
}


// Routing of the terrain expiry events through the production path the viewer uses
// (route_cue_events with a recording consumer). Asset-free: the expiry list is built in place.
void test_terrain_routing_with_recording_sink() {
    using Expiry = sim::FunProjectileExpiry;
    const std::vector<sim::FunProjectileExpiryEvent> expired{
        {0U, 1, {1.0F, 2.0F, 0.0F}, Expiry::ground},    // homing missile on ground: 382
        {1U, 4, {3.0F, 4.0F, 0.0F}, Expiry::edge},      // laser on an edge: 400
        {2U, 6, {5.0F, 6.0F, 0.0F}, Expiry::other},     // EMP-missile removed by bounds: lifetime 397
        {3U, 1, {7.0F, 8.0F, 0.0F}, Expiry::other},     // homing missile removed by bounds: silent
        {4U, 6, {9.0F, 10.0F, 0.0F}, Expiry::ground},   // EMP-missile on ground: 397, then lifetime 397
    };
    sim::CombatCueLog log;
    sim::emit_terrain_expiry_cues(&log, expired, 77U);

    // Recording consumer: key, tick and position as the viewer's play_sound receives them.
    using Play = std::tuple<std::uint16_t, std::uint64_t, std::optional<std::array<float, 2U>>>;
    std::vector<Play> played;
    sim::route_cue_events(log.events(), [&](audio::SoundId id, std::uint64_t tick,
                                            std::optional<std::array<float, 2U>> position) {
        played.emplace_back(static_cast<std::uint16_t>(id), tick, position);
    });

    const std::array<float, 2U> p1{1.0F, 2.0F}, p2{3.0F, 4.0F}, p3{5.0F, 6.0F}, p4{9.0F, 10.0F};
    const std::vector<Play> expected{
        {382, 77U, p1},  // ground, slot 0
        {400, 77U, p2},  // edge, slot 1
        {397, 77U, p4},  // ground, slot 4
        {397, 77U, p3},  // lifetime sweep, slot 2 (removed by bounds)
        {397, 77U, p4},  // lifetime sweep, slot 4
    };
    check(played.size() == expected.size(), "terrain routing plays one sound per emitted event");
    if (played.size() == expected.size()) {
        for (std::size_t i = 0; i < expected.size(); ++i) {
            check(std::get<0>(played[i]) == std::get<0>(expected[i]) &&
                      std::get<1>(played[i]) == std::get<1>(expected[i]) &&
                      std::get<2>(played[i]) == std::get<2>(expected[i]),
                  "terrain routing keeps key, tick and position in emission order");
        }
    }
    // Every routed key must be preloaded by the viewer.
    const auto keys = audio::combat_playable_keys();
    for (const auto& play : played) {
        check(std::find(keys.begin(), keys.end(), std::get<0>(play)) != keys.end(),
              "every routed terrain key is in the playable (preload) list");
    }
}

void test_playable_keys_and_routing_null_consumers() {
    const auto keys = audio::combat_playable_keys();
    for (const std::uint16_t key : {382, 397, 400, 409, 379, 383, 395, 401, 405, 381, 396, 399, 403, 406, 398, 380, 415})
        check(std::find(keys.begin(), keys.end(), key) != keys.end(), "combat key is in the playable list");
    for (std::uint16_t key = 384U; key <= 394U; ++key)
        check(std::find(keys.begin(), keys.end(), key) != keys.end(),
              "machine-gun impact and terrain variants are preloaded");
    check(std::find(keys.begin(), keys.end(), static_cast<std::uint16_t>(362)) != keys.end(),
          "tracked segment key 362 is playable");
    check(std::find(keys.begin(), keys.end(), static_cast<std::uint16_t>(417)) != keys.end(),
          "hazard loop key 417 is playable");
    std::vector<std::uint16_t> unique = keys;
    std::sort(unique.begin(), unique.end());
    check(std::adjacent_find(unique.begin(), unique.end()) == unique.end(), "playable keys are unique");

    // A null CombatCueLog records nothing, and a null consumer plays nothing.
    const std::vector<sim::FunProjectileExpiryEvent> expired{
        {0U, 6, {0.0F, 0.0F, 0.0F}, sim::FunProjectileExpiry::other}};
    sim::emit_terrain_expiry_cues(nullptr, expired, 1U);
    sim::CombatCueLog log;
    sim::emit_terrain_expiry_cues(&log, expired, 1U);
    check(log.events().size() == 1U, "one lifetime event for a weapon-6 shot removed by bounds");
    std::size_t calls = 0U;
    sim::route_cue_events(log.events(), sim::CuePlayFn{});
    sim::route_cue_events(log.events(), [&](audio::SoundId, std::uint64_t,
                                            std::optional<std::array<float, 2U>>) { ++calls; });
    check(calls == 1U, "the routed terrain event plays once");
    // Non-terrain events without a wired key are skipped.
    sim::CombatCueLog silent;
    sim::emit_single_cue(&silent, audio::CombatCue::terrain_impact, 0U);
    sim::route_cue_events(silent.events(), [&](audio::SoundId, std::uint64_t,
                                               std::optional<std::array<float, 2U>>) { ++calls; });
    check(calls == 1U, "a terrain event without a reason-specific key plays nothing");
}

} // namespace

void test_collision_spark_event_and_gain() {
    // FUN_0040d9b0 0x40e40f..0x40e46c: key 368 at the first car, FUN_00443fc0 volume byte
    // from the intensity. The byte travels with the event and is optional for other cues.
    sim::CombatCueLog log;
    sim::emit_collision_spark_cue(&log, 468U, {1.5F, -2.0F}, 369);
    check(log.events().size() == 1U, "spark emits one event");
    const auto& spark = log.events().empty() ? sim::CombatCueEvent{} : log.events().front();
    check(spark.cue == audio::CombatCue::collision_barrier && spark.has_position &&
              spark.position[0] == 1.5F && spark.position[1] == -2.0F && spark.tick == 468U,
          "spark event keeps the cue, tick and first-car position");
    check(spark.volume.has_value() && *spark.volume == 113U,
          "spark intensity 369 stores volume byte 113");
    check(same_sound(sim::sound_for_cue_event(spark), 368), "spark plays key 368");
    const auto gain = sim::collision_spark_gain(spark, 100U);
    check(gain.has_value() &&
              *gain == audio::original_race_voice_gain(113U, 100U, true),
          "spark gain uses the original positional voice model with the byte");
    const auto silent = sim::collision_spark_gain(spark, 0U);
    check(silent.has_value() && *silent < 1e-4F, "master volume 0 silences the spark");

    sim::CombatCueLog none;
    sim::emit_collision_spark_cue(nullptr, 1U, {0.0F, 0.0F}, 10);
    check(none.events().empty(), "a null log records nothing");

    sim::CombatCueLog other;
    sim::emit_single_cue(&other, audio::CombatCue::jumpjet, 1U, std::array<float, 2U>{0.0F, 0.0F});
    check(!sim::collision_spark_gain(other.events().front(), 100U).has_value(),
          "events without a volume byte have no spark gain");
    // Routing is unchanged for consumers that ignore the byte: the same key and position.
    std::vector<std::uint16_t> played;
    sim::route_cue_events(log.events(), [&](audio::SoundId id, std::uint64_t, auto position) {
        played.push_back(static_cast<std::uint16_t>(id));
        check(position.has_value() && (*position)[0] == 1.5F, "routed spark keeps its position");
    });
    check(played.size() == 1U && played.front() == 368U, "routing plays key 368 once");
}

void test_segment_tracked_volume() {
    // FUN_0040c9f0 0x40cc54..0x40ccf5 (key 362): trunc(255 / float(1 + 2 index / count)),
    // gated on count > 1. The routine's finish key 363 covers index >= count - 1.
    check(audio::segment_tracked_volume_byte(0, 1) == 0U, "count 1 has no tracked volume");
    check(audio::segment_tracked_volume_byte(0, 2) == 255U, "index 0 of 2 is full volume");
    check(audio::segment_tracked_volume_byte(1, 2) == 127U, "index 1 of 2 gives 255 / 2");
    check(audio::segment_tracked_volume_byte(1, 3) == 153U,
          "index 1 of 3: the float denominator 1.6666667 gives 153");
    check(audio::segment_tracked_volume_byte(3, 4) == 102U, "index 3 of 4 gives 255 / 2.5");
    check(audio::segment_tracked_volume_byte(-1, 2) == 0U,
          "a zero denominator (index -1 of 2) gives no defined volume");
}


void test_segment_tracked_emission_and_volume_routing() {
    // FUN_0040c9f0 (key 362): one positional record at the finish for ranks
    // below count - 1, with the rank volume byte. The recording sink sees the id, tick, position and volume.
    sim::CombatCueLog log;
    sim::emit_segment_tracked_cue(&log, 10U, {2.0F, 3.0F}, 0, 3);
    sim::emit_segment_tracked_cue(&log, 11U, {2.0F, 3.0F}, 1, 3);
    sim::emit_segment_tracked_cue(&log, 12U, {2.0F, 3.0F}, 2, 3);  // index = count - 1: finish, not 362
    sim::emit_segment_tracked_cue(&log, 13U, {2.0F, 3.0F}, 0, 1);  // count 1: no tracked sound
    sim::emit_segment_tracked_cue(nullptr, 14U, {2.0F, 3.0F}, 0, 3);
    check(log.events().size() == 2U, "tracked cue: two records for index 0 and 1 of 3, none otherwise");
    check(log.events().size() == 2U && log.events()[0].volume == std::optional<std::uint8_t>{255U} &&
              log.events()[1].volume == std::optional<std::uint8_t>{153U},
          "tracked cue volumes are 255 and 153 (255 / (1 + 2/3))");

    std::vector<std::tuple<std::uint16_t, std::uint64_t, bool, std::optional<std::uint8_t>>> seen;
    sim::route_cue_events_with_volume(log.events(), [&](audio::SoundId id, std::uint64_t tick,
                                                        std::optional<std::array<float, 2U>> position,
                                                        std::optional<std::uint8_t> volume) {
        seen.emplace_back(static_cast<std::uint16_t>(id), tick, position.has_value() &&
                          (*position)[0] == 2.0F && (*position)[1] == 3.0F, volume);
    });
    check(seen.size() == 2U, "routing plays both tracked records");
    check(seen.size() == 2U && std::get<0>(seen[0]) == 362U && std::get<1>(seen[0]) == 10U &&
              std::get<2>(seen[0]) && std::get<3>(seen[0]) == std::optional<std::uint8_t>{255U},
          "first tracked record: key 362, tick 10, position kept, volume 255");

    // The volume-free routing keeps working for the same batch (keys and positions only).
    std::size_t plain = 0U;
    sim::route_cue_events(log.events(), [&](audio::SoundId, std::uint64_t,
                                            std::optional<std::array<float, 2U>>) { ++plain; });
    check(plain == 2U, "route_cue_events still plays every wired event");
}

void test_spark_volume_reaches_recording_sink() {
    // The spark's SetVolume byte (FUN_00443fc0) reaches the sink, and the gain the viewer
    // applies to it equals collision_spark_gain.
    sim::CombatCueLog log;
    sim::emit_collision_spark_cue(&log, 50U, {1.0F, 1.0F}, 369);  // stores 113
    sim::emit_single_cue(&log, audio::CombatCue::jumpjet, 50U);     // no volume byte
    std::vector<std::pair<std::uint16_t, std::optional<std::uint8_t>>> seen;
    sim::route_cue_events_with_volume(log.events(), [&](audio::SoundId id, std::uint64_t,
                                                        std::optional<std::array<float, 2U>>,
                                                        std::optional<std::uint8_t> volume) {
        seen.emplace_back(static_cast<std::uint16_t>(id), volume);
    });
    check(seen.size() == 2U, "spark and jumpjet both route");
    check(seen.size() == 2U && seen[0].first == 368U && seen[0].second == std::optional<std::uint8_t>{113U},
          "spark routes key 368 with volume byte 113 to the sink");
    check(seen.size() == 2U && seen[1].first == 366U && !seen[1].second.has_value(),
          "a cue without a volume byte delivers no volume");
    const auto gain = sim::collision_spark_gain(log.events()[0], 100U);
    check(gain.has_value() && *gain == audio::original_race_voice_gain(113U, 100U, true),
          "viewer gain for the spark is the byte through the positional voice model");
}

void test_hazard_loop_presenter_window() {
    // A type-2 hit arms the cooldown at 24 after the step (FUN_0040e550). The loop 417 plays
    // from the step after the hit while the copied cooldown is nonzero: 24 active steps.
    sim::HazardLoopPresenter presenter;
    std::int32_t cooldown = 0;
    std::size_t starts = 0U, stops = 0U, active_steps = 0U;
    for (std::uint64_t step = 0; step < 60U; ++step) {
        if (step == 5U) cooldown = 24;  // hit during this step (after the decrement)
        else if (cooldown > 0) --cooldown;
        const auto action = presenter.observe(true, cooldown);
        if (action == sim::HazardLoopPresenter::Action::start) ++starts;
        if (action == sim::HazardLoopPresenter::Action::stop) ++stops;
        if (presenter.playing()) ++active_steps;
        if (step == 5U) check(action == sim::HazardLoopPresenter::Action::none,
                              "the hit step itself does not start the loop");
        if (step == 6U) check(action == sim::HazardLoopPresenter::Action::start,
                              "the loop starts on the step after the hit");
        if (step == 30U) check(action == sim::HazardLoopPresenter::Action::stop,
                               "the loop stops on the step after the copy clears");
    }
    check(starts == 1U && stops == 1U && active_steps == 24U,
          "one start, one stop, and 24 active steps for one hit");

    // A dead car stops the loop at once; a reset clears the presenter.
    sim::HazardLoopPresenter dying;
    (void)dying.observe(true, 24);
    (void)dying.observe(true, 23);
    check(dying.playing(), "loop plays while alive and the copy is nonzero");
    check(dying.observe(false, 22) == sim::HazardLoopPresenter::Action::stop && !dying.playing(),
          "death stops the loop on that step");
    check(dying.observe(true, 21) == sim::HazardLoopPresenter::Action::start && dying.playing(),
          "a car alive again with a nonzero copy (22) restarts the loop, as the gate reads it");
    dying.reset();
    check(!dying.playing() && dying.observe(true, 0) == sim::HazardLoopPresenter::Action::none,
          "reset clears the copy and the playing state");
}

void test_sound_record_queue_semantics() {
    // FUN_00443e10 / FUN_00443fc0: at most 100 live records; a full queue returns -1.
    audio::SoundRecordQueue queue;
    std::int32_t first = -1;
    for (std::size_t i = 0; i < audio::SoundRecordQueue::capacity; ++i) {
        const auto handle = queue.enqueue(1000U + i);
        if (i == 0U) first = handle;
        if (handle < 0) {
            check(false, "the first 100 records are accepted");
            break;
        }
    }
    check(queue.live() == 100U && first > 0, "100 live records, handles positive");
    check(queue.enqueue(0U) == -1 && queue.live() == 100U, "the 101st record is refused");

    // Volume: the low byte of the stored value (369 stores 113; 34 stores 34).
    check(queue.set_volume(first, 369U) && queue.volume(first) == std::optional<std::uint8_t>{113U},
          "FUN_00443fc0 stores the low byte of 369 (113)");
    check(!queue.set_volume(-7, 10U), "an unknown handle stores nothing");

    // Release by tick: records with release tick <= 1002 leave (ticks 1000, 1001, 1002).
    queue.release_finished(1002U);
    check(queue.live() == 97U && !queue.volume(first).has_value(), "records due by the tick are released");
    check(queue.enqueue(5000U) > 0 && queue.live() == 98U, "a released slot is reused");
    queue.clear();
    check(queue.live() == 0U && queue.enqueue(1U) > 0, "clear empties the queue");
}

void test_ordered_projectile_requests() {
    // Slot 0 ground, slot 1 EMP hit, then a blocked hit and a sweep request.
    // Distinct positions make the ordering observable at the consumer.
    using sim::FunProjectileCueKind;
    const std::array<sim::FunProjectileCueRequest, 6U> requests{{
        {FunProjectileCueKind::ground, 2, {1.0F, 0.0F}, false},
        {FunProjectileCueKind::vehicle, 6, {2.0F, 0.0F}, false},
        {FunProjectileCueKind::shield, 6, {2.5F, 0.0F}, false},
        {FunProjectileCueKind::vehicle, 4, {3.0F, 0.0F}, true},
        {FunProjectileCueKind::sweep, 6, {4.0F, 0.0F}, false},
        {FunProjectileCueKind::sweep, 6, {5.0F, 0.0F}, false},
    }};
    sim::CombatCueLog log;
    sim::emit_ordered_projectile_cues(&log, requests, 531U);
    const auto events = log.events();
    check(events.size() == 5U, "ordered projectile requests include shield and omit blocked hits");
    sim::CombatCueLog terrain_only;
    sim::emit_ordered_projectile_cues(&terrain_only, requests, 531U, false);
    check(terrain_only.events().size() == 3U, "terrain-only sink omits vehicle impacts");
    if (events.size() == 5U) {
        check(events[0].terrain_reason == audio::TerrainExpiry::ground && events[0].position[0] == 1.0F,
              "ground event precedes a later slot vehicle hit");
        check(events[1].cue == audio::CombatCue::front_impact && events[1].weapon_id == 6 &&
                  events[1].position[0] == 2.0F, "vehicle impact retains its place");
        check(events[2].cue == audio::CombatCue::shield_block && events[2].position[0] == 2.5F &&
                  same_sound(sim::sound_for_cue_event(events[2]), 416),
              "shield event follows EMP impact at the victim position");
        check(events[3].terrain_reason == audio::TerrainExpiry::lifetime && events[3].position[0] == 4.0F &&
                  events[4].terrain_reason == audio::TerrainExpiry::lifetime && events[4].position[0] == 5.0F,
              "sweep requests retain compaction order");
        check(same_sound(sim::sound_for_cue_event(events[1]), 396) &&
                  same_sound(sim::sound_for_cue_event(events[3]), 397),
              "EMP impact precedes the terrain sweep key");
    }
}

int main() {
    test_table_covers_every_identity();
    test_fixed_wiring_matches_static_evidence();
    test_flag_pickup_cue();
    test_front_fire_table_policy();
    test_impact_tables_match_static_evidence();
    test_variant_index_emulation();
    test_projectile_variant_rng_routing();
    test_log_is_bounded_and_counts_overflow();
    test_null_consumer_records_nothing();
    test_rear_emission_order_and_selection();
    test_projectile_hit_emission();
    test_ordered_projectile_requests();
    test_refill_emission_order();
    test_front_fire_emission_from_ammunition_drop();
    test_single_cue_positions();
    test_terrain_expiry_policy();
    test_terrain_routing_with_recording_sink();
    test_playable_keys_and_routing_null_consumers();
    test_collision_spark_event_and_gain();
    test_segment_tracked_volume();
    test_segment_tracked_emission_and_volume_routing();
    test_spark_volume_reaches_recording_sink();
    test_hazard_loop_presenter_window();
    test_sound_record_queue_semantics();
    if (failures == 0) std::cout << "combat cue tests passed\n";
    return failures == 0 ? 0 : 1;
}
