// Three-car Disruptor pass-through (MCR-13), native only, deterministic.
//
// One Disruptor (front weapon ID 8) fired by participant 0 travels down a lane through
// two aligned cars. The production CombatScenario sequences the shipped projectile,
// damage, attribution and lifecycle code; the fixture only places cars and fires the
// weapon. No Wine, no game asset and no QA shim is needed.
//
// Checked, for two placements (the victims' IDs in lane order and swapped):
//   - one round creates two projectiles (weapon row +0x28 = 2, FUN-DISRUPTOR-PERSISTENCE.md);
//     each projectile hits each victim once, the nearer victim on an earlier tick, and keeps
//     flying after the first vehicle hit (Disruptor never expires on a vehicle hit);
//   - the per-projectile hit mask gains exactly the victim's participant bit per hit, never
//     the owner's bit 0, so the mask is keyed by participant index, not by distance;
//   - each victim takes two 20-point hits (40 health left) and is attributed to participant 0;
//     the shooter is not hit and has no attribution.
//
// Limit: this is the portable model of the Disruptor rule. Whether the original routes
// three local cars the same way is a separate, unverified question (see
// analysis/qa_harness/three_driver_route.md).

#include "mcr/simulation/combat_scenario.hpp"

#include "combat_test_model.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <optional>
#include <set>
#include <string>
#include <vector>

using namespace mcr::simulation;

namespace {

// Flat, faced ground (two CW triangles), the same convention as combat_scenario_test.cpp.
CourseCollisionWorld ground_course(float half_extent) {
    std::vector<mcr::formats::AsphaltDuellCoursePoint> verts{
        {-half_extent, -half_extent, 0.0F},
        {half_extent, -half_extent, 0.0F},
        {half_extent, half_extent, 0.0F},
        {-half_extent, half_extent, 0.0F},
    };
    CourseTriangleFace tri0{};
    tri0.vertices = {0, 3, 2};
    tri0.neighbors = {0, 0, 1};
    tri0.face_id = 0;
    CourseTriangleFace tri1{};
    tri1.vertices = {0, 2, 1};
    tri1.neighbors = {0, 0, 0};
    tri1.face_id = 1;
    return CourseCollisionWorld::from_triangles(std::move(verts), {tri0, tri1}, half_extent);
}

constexpr std::size_t kModel = 2U;          // default cruiser parameters (as the fixture suite)
constexpr float kMuzzleHalfExtent = 0.09F;  // captured QA fixture value
constexpr std::int32_t kDisruptor = 8;
constexpr std::int32_t kDisruptorDamage = 20;
constexpr std::int32_t kFullHealth = 80;
constexpr std::size_t kProjectilesPerRound = 2U;  // weapon row +0x28 (FUN-DISRUPTOR-PERSISTENCE.md)

CombatParticipantSpec car(std::uint8_t id, double x, double y, std::int32_t health) {
    std::array<std::byte, 64U> encoded{};
    const auto model = combat_test::make_combat_test_model(encoded);
    auto spec = production_participant(id, kModel, model);
    spec.initial.pos_x = x;
    spec.initial.pos_y = y;
    spec.initial.pos_z = 0.0;
    spec.initial.yaw = 0.0;
    spec.initial.forward_x = 1.0;
    spec.initial.forward_y = 0.0;
    spec.initial.face_id = 0;
    spec.initial.current_health = health;
    spec.muzzle_half_extent = kMuzzleHalfExtent;
    return spec;
}

// Projectile hit-mask bit of one participant in the projectile hit mask.
std::uint8_t bit(std::uint8_t participant) {
    return static_cast<std::uint8_t>(1U << participant);
}

// Ticks on which `participant` pulled a front trigger (ammunition decreased).
std::size_t fire_events(const CombatScenario& sc, std::uint8_t participant) {
    std::size_t n = 0;
    for (const auto& record : sc.telemetry())
        for (const auto& s : record.shooters)
            if (s.participant == participant && s.fired_mask != 0U) ++n;
    return n;
}

// Runs one lane: the shooter (id 0) at the origin fires one Disruptor, and the two
// victims stand on the lane at the given x positions (the victim IDs are given per
// placement, so the nearer car may carry either ID). Returns false on a failed check.
bool run_lane(const CourseCollisionWorld& course, const std::string& label,
              std::uint8_t near_id, std::uint8_t far_id) {
    int failures = 0;
    const auto check = [&](bool ok, const std::string& what) {
        if (!ok) {
            std::cerr << "FAILED: " << label << ": " << what << "\n";
            ++failures;
        }
    };

    constexpr double kNearX = 2.0;
    constexpr double kFarX = 3.5;

    auto shooter = car(0, 0.0, 0.0, kFullHealth);
    shooter.front_weapon_ids = {kDisruptor, -1, -1};
    shooter.equipment.front[0] = {1U, 1U, 1U};  // one round, one slot
    shooter.script.assign(120U, CombatScriptInput{});
    shooter.script[0].fire_held[0] = true;  // single trigger pull on tick 0

    // Vehicle list order is irrelevant: CombatScenario sorts by participant id.
    std::vector<CombatParticipantSpec> specs{shooter, car(1, 0.0, 0.0, kFullHealth),
                                             car(2, 0.0, 0.0, kFullHealth)};
    specs[near_id].initial.pos_x = kNearX;
    specs[far_id].initial.pos_x = kFarX;

    CombatScenarioConfig cfg;
    cfg.participants = specs;
    CombatScenario sc(course, cfg);
    sc.run_until({}, 120U);

    // One round is two projectiles (weapon row +0x28 = 2): both are in telemetry on tick 0.
    std::size_t spawned = 0;
    for (const auto& p : sc.telemetry().front().projectiles)
        if (p.owner == 0U && p.weapon_id == kDisruptor) ++spawned;
    check(spawned == kProjectilesPerRound, "one round creates two Disruptor projectiles");
    check(fire_events(sc, 0U) == 1U && sc.equipment(0U).front[0].remaining == 0U,
          "the one round is fired once and consumed");

    // Each projectile hits each victim once: kProjectilesPerRound hits per victim.
    const auto hits_on = [&](std::uint8_t victim) {
        std::vector<CombatHitSample> out;
        for (const auto& h : sc.hits_dealt(0U))
            if (h.victim == victim && h.weapon_id == kDisruptor) out.push_back(h);
        return out;
    };
    const auto near_hits = hits_on(near_id);
    const auto far_hits = hits_on(far_id);
    check(near_hits.size() == kProjectilesPerRound, "nearer victim is hit once per projectile");
    check(far_hits.size() == kProjectilesPerRound, "farther victim is hit once per projectile");
    check(sc.hits_dealt(0U).size() == 2U * kProjectilesPerRound,
          "shooter deals exactly the two victims' hits and nothing else");
    check(sc.hits_received(0U).empty(), "shooter is not hit by its own Disruptor");
    if (near_hits.empty() || far_hits.empty()) {
        std::cerr << "FAILED: " << label << ": missing victim hits, no further checks\n";
        return false;
    }
    const std::uint64_t near_tick = near_hits.front().tick;
    const std::uint64_t far_tick = far_hits.front().tick;
    bool same_tick = true;
    for (const auto& h : near_hits) same_tick = same_tick && h.tick == near_tick;
    for (const auto& h : far_hits) same_tick = same_tick && h.tick == far_tick;
    check(same_tick, "the projectiles hit each victim on the same tick");

    // Pass-through: the nearer car is hit first, the farther one later on the same flight.
    check(near_tick < far_tick, "hits arrive nearer victim first, farther later");
    bool unblocked = true;
    for (const auto& h : near_hits) unblocked = unblocked && !h.blocked;
    for (const auto& h : far_hits) unblocked = unblocked && !h.blocked;
    check(unblocked, "no hit is blocked (no protection charge)");
    // victim_health_after is the end-of-tick value, so the last sample is the final health.
    check(near_hits.back().victim_health_after == kFullHealth - kProjectilesPerRound * kDisruptorDamage,
          "nearer victim ends at 40 health (two 20-point hits)");
    check(far_hits.back().victim_health_after == kFullHealth - kProjectilesPerRound * kDisruptorDamage,
          "farther victim ends at 40 health (two 20-point hits)");

    // Per-projectile hit mask: the mask gains each victim's own bit.
    std::set<std::uint8_t> masks_seen;
    std::uint64_t first_near_bit_tick = 0U;
    std::uint64_t first_both_bits_tick = 0U;
    bool alive_after_far_hit = false;
    for (const auto& record : sc.telemetry()) {
        for (const auto& p : record.projectiles) {
            if (p.owner != 0U || p.weapon_id != kDisruptor) continue;
            masks_seen.insert(p.hit_mask);
            if (first_near_bit_tick == 0U && (p.hit_mask & bit(near_id)) != 0U)
                first_near_bit_tick = record.tick;
            if (first_both_bits_tick == 0U && (p.hit_mask & bit(near_id)) != 0U &&
                (p.hit_mask & bit(far_id)) != 0U)
                first_both_bits_tick = record.tick;
            if (record.tick >= far_tick && (p.hit_mask & bit(near_id)) != 0U &&
                (p.hit_mask & bit(far_id)) != 0U)
                alive_after_far_hit = true;
        }
    }
    check(!masks_seen.empty(), "the Disruptor is present in telemetry");
    bool owner_bit_clear = true;
    for (const auto mask : masks_seen) owner_bit_clear = owner_bit_clear && (mask & bit(0U)) == 0U;
    check(owner_bit_clear, "the owner's bit 0 is never set in the hit mask");
    check(masks_seen.count(bit(near_id)) == 1U,
          "a projectile carries the nearer victim's bit alone between the two hits");
    check(masks_seen.count(static_cast<std::uint8_t>(bit(near_id) | bit(far_id))) == 1U,
          "a projectile carries both victim bits after the second hit");
    check(masks_seen.count(bit(far_id)) == 0U,
          "the farther victim's bit never appears without the nearer victim's bit");
    check(first_near_bit_tick == near_tick, "the nearer victim's bit appears on the tick of its hit");
    check(first_both_bits_tick == far_tick, "the second victim's bit appears on the tick of its hit");
    check(alive_after_far_hit, "the projectile keeps flying after the second vehicle hit");

    // Attribution is per victim and keyed by participant index.
    check(sc.attribution().source(near_id) == std::optional<std::size_t>{0U},
          "nearer victim is attributed to the shooter");
    check(sc.attribution().source(far_id) == std::optional<std::size_t>{0U},
          "farther victim is attributed to the shooter");
    check(!sc.attribution().source(0U).has_value(), "shooter has no attribution");

    // Health, per car.
    check(sc.car(near_id).current_health == kFullHealth - kProjectilesPerRound * kDisruptorDamage,
          "nearer victim final health is 40");
    check(sc.car(far_id).current_health == kFullHealth - kProjectilesPerRound * kDisruptorDamage,
          "farther victim final health is 40");
    check(sc.car(0U).current_health == kFullHealth, "shooter health is unchanged");
    check(sc.hits_received(near_id).size() == kProjectilesPerRound &&
              sc.hits_received(far_id).size() == kProjectilesPerRound,
          "each victim records one received hit per projectile");

    if (failures == 0) {
        std::cout << "ok: " << label << " (near " << static_cast<int>(near_id) << " at tick "
                  << near_tick << ", far " << static_cast<int>(far_id) << " at tick " << far_tick
                  << ")\n";
    }
    return failures == 0;
}

} // namespace

int main() {
    const auto course = ground_course(40.0F);
    int failed = 0;
    // Lane order equals ID order: participant 1 is nearer, participant 2 farther.
    if (!run_lane(course, "lane A (ids 1 near, 2 far)", 1U, 2U)) ++failed;
    // Swapped: participant 2 is nearer. The mask must key on the participant index.
    if (!run_lane(course, "lane B (ids 2 near, 1 far)", 2U, 1U)) ++failed;
    if (failed != 0) {
        std::cerr << failed << " lane(s) failed\n";
        return 1;
    }
    return 0;
}
