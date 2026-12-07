// Deterministic multi-participant combat scenarios through the production
// projectile, damage, attribution, lifecycle and physics code.
//
// Fixtures (course, placements, scripts, loadouts) live in this file. The
// runner in mcr/simulation/combat_scenario.hpp is exercised as shipped; no
// fixture path awards damage, kills or respawns directly.

#include "mcr/simulation/combat_scenario.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace mcr::simulation;

namespace {

// Flat, faced ground (two CW triangles), same convention as the physics tests.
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

constexpr std::size_t kModel = 2U;  // default cruiser parameters
constexpr float kMuzzleHalfExtent = 0.09F;  // captured QA fixture value

// Fixture vehicle: production defaults with a fixture pose on the ground.
CombatParticipantSpec car(std::uint8_t id, double x, double y, double yaw, std::int32_t health) {
    auto spec = production_participant(id, kModel);
    spec.initial.pos_x = x;
    spec.initial.pos_y = y;
    spec.initial.pos_z = 0.0;
    spec.initial.yaw = yaw;
    spec.initial.forward_x = std::cos(yaw);
    spec.initial.forward_y = std::sin(yaw);
    spec.initial.face_id = 0;
    spec.initial.current_health = health;
    spec.muzzle_half_extent = kMuzzleHalfExtent;
    return spec;
}

// Script helpers: a script is one entry per tick.
std::vector<CombatScriptInput> script(std::size_t ticks) {
    return std::vector<CombatScriptInput>(ticks);
}
void fire(std::vector<CombatScriptInput>& s, std::size_t begin, std::size_t end, std::size_t slot = 0) {
    for (std::size_t t = begin; t < end && t < s.size(); ++t) s[t].fire_held[slot] = true;
}
void drive(std::vector<CombatScriptInput>& s, std::size_t begin, std::size_t end, float throttle) {
    for (std::size_t t = begin; t < end && t < s.size(); ++t) s[t].vehicle.throttle = throttle;
}

FunRefillSlot slot(std::uint32_t rounds) { return {1U, 1U, rounds}; }

std::size_t count_hits(const CombatScenario& sc, std::uint8_t attacker, std::uint8_t victim,
                       std::int32_t weapon) {
    std::size_t n = 0;
    for (const auto& h : sc.hits_dealt(attacker))
        if (h.victim == victim && h.weapon_id == weapon) ++n;
    return n;
}

std::size_t fire_events(const CombatScenario& sc, std::uint8_t participant, std::uint8_t slot_bit) {
    std::size_t n = 0;
    for (const auto& record : sc.telemetry())
        for (const auto& s : record.shooters)
            if (s.participant == participant && (s.fired_mask & slot_bit) != 0U) ++n;
    return n;
}

std::string telemetry_text(const CombatScenario& sc) {
    std::ostringstream out;
    sc.write_telemetry_jsonl(out);
    return out.str();
}

} // namespace

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) {
            std::cerr << "FAILED: " << label << "\n";
            ++failures;
        }
    };
    const auto course = ground_course(40.0F);

    {
        // Shooter + stationary target: standard machinegun (ID 0, held fire, 6 damage,
        // 24-tick cadence). Target sits 2.0 m ahead and is never scripted.
        auto shooter = car(0, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {0, -1, -1};
        shooter.equipment.front[0] = slot(20U);
        shooter.script = script(240U);
        fire(shooter.script, 0U, 240U);
        auto target = car(1, 2.0, 0.0, 0.0, 80);
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, target};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 300U);

        const auto& received = sc.hits_received(1U);
        check(received.size() >= 2U, "stationary target: machinegun hits the target");
        bool damage_steps = true;
        for (std::size_t i = 0; i < received.size(); ++i) {
            damage_steps = damage_steps && !received[i].blocked && received[i].weapon_id == 0 &&
                           received[i].attacker == 0U &&
                           received[i].victim_health_after == 80 - 6 * static_cast<int>(i + 1U);
        }
        check(damage_steps, "stationary target: each unblocked MG hit removes exactly 6 health");
        check(std::abs(sc.car(1U).pos_x - 2.0) < 1e-9 && std::abs(sc.car(1U).pos_y) < 1e-9,
              "stationary target: unscripted target stays in place");
        check(sc.attribution().source(1U) == std::optional<std::size_t>{0U},
              "stationary target: damage source is recorded as the shooter");
        check(sc.equipment(0U).front[0].remaining == 20U - fire_events(sc, 0U, 1U),
              "stationary target: shooter ammunition decreases once per trigger fire");
    }
    {
        // Shooter + moving target: the target drives forward at full throttle
        // away from the shooter; the shooter keeps firing along the lane.
        auto shooter = car(0, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {0, -1, -1};
        shooter.equipment.front[0] = slot(20U);
        shooter.script = script(240U);
        fire(shooter.script, 0U, 240U);
        auto target = car(1, 2.0, 0.0, 0.0, 80);
        target.script = script(240U);
        drive(target.script, 0U, 240U, 1.0F);
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, target};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 240U);

        const auto& received = sc.hits_received(1U);
        check(received.size() >= 2U, "moving target: machinegun hits the moving target");
        bool advancing = true;
        for (std::size_t i = 1; i < received.size(); ++i)
            advancing = advancing && received[i].victim_position[0] > received[i - 1].victim_position[0];
        check(advancing, "moving target: hit positions advance with the target's trajectory");
        check(sc.car(1U).pos_x > 2.5, "moving target: target physics moved it forward");
    }
    {
        // Shooter + two aligned targets with the Disruptor (ID 8). Shots persist
        // through vehicle hits, so one projectile can hit both targets in order.
        auto shooter = car(0, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {8, -1, -1};
        shooter.equipment.front[0] = slot(3U);
        shooter.script = script(120U);
        fire(shooter.script, 0U, 1U);
        fire(shooter.script, 40U, 41U);
        fire(shooter.script, 80U, 81U);
        auto near = car(1, 2.0, 0.0, 0.0, 80);
        auto far = car(2, 3.5, 0.0, 0.0, 80);
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, near, far};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 120U);

        check(count_hits(sc, 0U, 1U, 8) >= 1U && count_hits(sc, 0U, 2U, 8) >= 1U,
              "aligned targets: Disruptor hits both targets");
        bool persisted = false;
        for (const auto& record : sc.telemetry())
            for (const auto& p : record.projectiles)
                if (p.weapon_id == 8 && (p.hit_mask & 0x06U) == 0x06U) persisted = true;
        check(persisted, "aligned targets: one Disruptor projectile carries both target hit bits");
        bool no_vehicle_hit_expiry = true;
        for (const auto& record : sc.telemetry())
            for (const auto& s : record.shooters)
                no_vehicle_hit_expiry = no_vehicle_hit_expiry && s.expired_vehicle_hit == 0U;
        check(no_vehicle_hit_expiry, "aligned targets: Disruptor vehicle hits never expire the shot");
        check(sc.car(1U).current_health == 80 - 20 * static_cast<int>(count_hits(sc, 0U, 1U, 8)) &&
              sc.car(2U).current_health == 80 - 20 * static_cast<int>(count_hits(sc, 0U, 2U, 8)),
              "aligned targets: each unblocked Disruptor hit removes 20 health");
    }
    {
        // Protected target: one protection charge absorbs the first Missile (40).
        auto shooter = car(0, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {3, -1, -1};
        shooter.equipment.front[0] = slot(2U);
        shooter.script = script(120U);
        fire(shooter.script, 0U, 1U);
        fire(shooter.script, 60U, 61U);
        auto target = car(1, 3.0, 0.0, 0.0, 80);
        target.equipment.special_remaining = 1U;
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, target};
        CombatScenario sc(course, cfg);
        // The first missile lands at tick 78 and the second at tick 138.
        sc.run_until({}, 200U);

        const auto& received = sc.hits_received(1U);
        check(received.size() == 2U, "protected target: two missiles reach the target");
        check(received.size() == 2U && received[0].blocked && received[0].victim_protection_after == 0U &&
              received[0].victim_health_after == 80,
              "protected target: first missile is blocked, consumes protection, keeps health");
        check(received.size() == 2U && !received[1].blocked && received[1].victim_health_after == 40,
              "protected target: second missile applies its 40 damage");
    }
    {
        // Damaged target kill and respawn: 30 health, one missile (40) destroys it.
        auto shooter = car(0, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {3, -1, -1};
        shooter.equipment.front[0] = slot(1U);
        shooter.script = script(1U);
        fire(shooter.script, 0U, 1U);
        auto target = car(1, 3.0, 0.0, 0.0, 30);
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, target};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 200U);

        std::uint64_t destroyed_tick = 0;
        std::uint64_t respawn_tick = 0;
        bool destroyed_credited = false;
        std::optional<std::uint8_t> destroyed_source;
        bool seen_destroyed = false;
        for (const auto& record : sc.telemetry())
            for (const auto& e : record.events) {
                if (e.kind == CombatEventKind::destroyed && e.participant == 1U && !seen_destroyed) {
                    seen_destroyed = true;
                    destroyed_tick = record.tick;
                    destroyed_credited = e.credited;
                    destroyed_source = e.source;
                }
                if (e.kind == CombatEventKind::respawned && e.participant == 1U && respawn_tick == 0U)
                    respawn_tick = record.tick;
            }
        check(seen_destroyed && destroyed_credited && destroyed_source == std::optional<std::uint8_t>{0U},
              "kill: destruction is attributed to the shooter and credited");
        check(sc.session().combat_result(0U, 1U) == 1 && sc.session().score(0U) == 1,
              "kill: session records one elimination for the shooter");
        check(respawn_tick == destroyed_tick + 120U,
              "respawn: participant re-enters 120 updates after destruction");
        check(sc.car(1U).car_active && sc.car(1U).current_health == sc.car(1U).max_health,
              "respawn: participant is active at full health");
        check(!sc.attribution().source(1U).has_value(),
              "respawn: attribution for the respawned participant is cleared");
        check(!sc.hits_received(1U).empty() && sc.hits_received(1U)[0].crossed_death_threshold,
              "kill: lethal hit is flagged as crossing the death threshold");
    }
    {
        // Control: the same kill with respawns disabled stays destroyed.
        auto shooter = car(0, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {3, -1, -1};
        shooter.equipment.front[0] = slot(1U);
        shooter.script = script(1U);
        fire(shooter.script, 0U, 1U);
        auto target = car(1, 3.0, 0.0, 0.0, 30);
        target.respawns = false;
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, target};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 200U);
        check(!sc.car(1U).car_active && sc.session().combat_result(0U, 1U) == 1,
              "respawn disabled: destroyed participant stays inactive");
    }
    {
        // Two shooters crossing: A drives +x from x=-4 and B drives +y from y=-4,
        // both firing forward with the machinegun. The lanes cross near the
        // origin. The offsets (A at y=+0.10, B at x=+0.10) were chosen by sweeping
        // lateral offsets: only a narrow band (about +/-0.05 m) yields hits in both
        // directions, and the pinned run below reproduces them exactly.
        auto a = car(0, -4.0, 0.10, 0.0, 80);
        a.front_weapon_ids = {0, -1, -1};
        a.equipment.front[0] = slot(40U);
        a.script = script(300U);
        drive(a.script, 0U, 300U, 1.0F);
        fire(a.script, 0U, 300U);
        auto b = car(1, 0.10, -4.0, std::acos(-1.0) * 0.5, 80);
        b.front_weapon_ids = {0, -1, -1};
        b.equipment.front[0] = slot(40U);
        b.script = script(300U);
        drive(b.script, 0U, 300U, 1.0F);
        fire(b.script, 0U, 300U);
        CombatScenarioConfig cfg;
        cfg.participants = {a, b};
        CombatScenario first(course, cfg);
        first.run_until({}, 300U);
        CombatScenario second(course, cfg);
        second.run_until({}, 300U);

        check(count_hits(first, 0U, 1U, 0) >= 1U,
              "crossing: shooter A's shots strike crossing vehicle B");
        check(count_hits(first, 1U, 0U, 0) >= 1U,
              "crossing: shooter B's shots strike crossing vehicle A");
        check(telemetry_text(first) == telemetry_text(second),
              "crossing: identical scenarios produce byte-identical telemetry");
        bool owner_zero = false, owner_one = false;
        for (const auto& record : first.telemetry())
            for (const auto& p : record.projectiles) {
                owner_zero = owner_zero || p.owner == 0U;
                owner_one = owner_one || p.owner == 1U;
            }
        check(owner_zero && owner_one, "crossing: projectiles keep their own shooter as owner");
    }
    {
        // Rear equipment: a pressed rear use (sampled on the six-tick grid) consumes one
        // charge, places one object, and is reported as a rear_charge event.
        auto mine_layer = car(0, 0.0, 0.0, 0.0, 80);
        mine_layer.rear_weapon_id = 0;
        mine_layer.equipment.rear_remaining = 2U;
        mine_layer.script = script(30U);
        mine_layer.script[12].rear_held = true;
        CombatScenarioConfig cfg;
        cfg.participants = {mine_layer};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 30U);
        std::size_t charges = 0;
        for (const auto& record : sc.telemetry())
            for (const auto& e : record.events)
                if (e.kind == CombatEventKind::rear_charge && e.count == 1U) ++charges;
        check(charges == 1U && sc.equipment(0U).rear_remaining == 1U && sc.rear_objects(0U).size() == 1U,
              "rear: one pressed use consumes one charge and places one object");
    }
    {
        // Telemetry shape: one line per tick, schema tag, structurally complete.
        auto shooter = car(0, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {0, -1, -1};
        shooter.equipment.front[0] = slot(5U);
        shooter.script = script(60U);
        fire(shooter.script, 0U, 60U);
        auto target = car(1, 2.0, 0.0, 0.0, 80);
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, target};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 60U);
        std::istringstream lines(telemetry_text(sc));
        std::string line;
        std::size_t count = 0;
        bool schema_ok = true;
        while (std::getline(lines, line)) {
            schema_ok = schema_ok && line.rfind("{\"schema\":\"mcr.combat_scenario.v1\"", 0U) == 0U;
            ++count;
        }
        check(count == 60U && schema_ok, "telemetry: one schema-tagged JSON line per tick");
    }
    {
        // Validation: ids must be 0..n-1, weapon IDs must be known, and shooters need a muzzle extent.
        auto a = car(0, 0.0, 0.0, 0.0, 80);
        auto b = car(2, 1.0, 0.0, 0.0, 80);
        CombatScenarioConfig gap;
        gap.participants = {a, b};
        bool threw = false;
        try { CombatScenario bad(course, gap); } catch (const std::invalid_argument&) { threw = true; }
        check(threw, "validation: non-contiguous participant ids are rejected");

        auto weapon = car(0, 0.0, 0.0, 0.0, 80);
        weapon.front_weapon_ids = {9, -1, -1};
        CombatScenarioConfig unknown;
        unknown.participants = {weapon};
        threw = false;
        try { CombatScenario bad(course, unknown); } catch (const std::invalid_argument&) { threw = true; }
        check(threw, "validation: front weapon IDs outside the supported table are rejected");

        auto no_muzzle = car(0, 0.0, 0.0, 0.0, 80);
        no_muzzle.front_weapon_ids = {0, -1, -1};
        no_muzzle.muzzle_half_extent = 0.0F;
        CombatScenarioConfig muzzle;
        muzzle.participants = {no_muzzle};
        threw = false;
        try { CombatScenario bad(course, muzzle); } catch (const std::invalid_argument&) { threw = true; }
        check(threw, "validation: shooters must set a muzzle half extent");
    }

    if (failures != 0) {
        std::cerr << failures << " combat scenario check(s) failed\n";
        return 1;
    }
    std::cout << "combat scenario tests passed\n";
    return 0;
}
