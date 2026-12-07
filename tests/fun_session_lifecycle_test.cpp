// Fun session lifecycle through the production combat code: multiple sessions
// in one process, ammunition exhaustion and refill, protection followed by
// destruction, the owner-only rear path, and the no-fixture defaults.
//
// Scenario fixtures live in this file. Damage, kills and respawns come only
// from the production projectile, rear-object and lifecycle code.

#include "mcr/simulation/combat_scenario.hpp"
#include "mcr/simulation/fun_gameplay_rng.hpp"
#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/fun_qa_stationary_participants.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/fun_refill.hpp"

#include "combat_test_model.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace mcr::simulation;

namespace {

int failures = 0;

void check(bool ok, const char* label) {
    if (!ok) {
        std::cerr << "FAILED: " << label << "\n";
        ++failures;
    }
}

// Flat, faced ground (two CW triangles), as in the combat scenario tests.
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

constexpr std::size_t kModel = 2U;
constexpr float kMuzzleHalfExtent = 0.09F;

CombatParticipantSpec car(std::uint8_t id, double x, double y, std::int32_t health) {
    std::array<std::byte, 64U> encoded{};
    const auto model = combat_test::make_combat_test_model(encoded);
    auto spec = production_participant(id, kModel, model);
    spec.initial.pos_x = x;
    spec.initial.pos_y = y;
    spec.initial.pos_z = 0.0;
    spec.initial.face_id = 0;
    spec.initial.current_health = health;
    spec.muzzle_half_extent = kMuzzleHalfExtent;
    return spec;
}

FunRefillSlot slot(std::uint32_t rounds) { return {1U, 1U, rounds}; }

std::vector<CombatScriptInput> script(std::size_t ticks) {
    return std::vector<CombatScriptInput>(ticks);
}

// One-tick pulses: a pressed edge at each listed tick.
void pulse(std::vector<CombatScriptInput>& s, std::initializer_list<std::size_t> ticks,
           std::size_t slot_index = 0) {
    for (const auto t : ticks)
        if (t < s.size()) s[t].fire_held[slot_index] = true;
}

std::size_t fire_events(const CombatScenario& sc, std::uint8_t participant) {
    std::size_t n = 0;
    for (const auto& record : sc.telemetry())
        for (const auto& s : record.shooters)
            if (s.participant == participant && (s.fired_mask & 1U) != 0U) ++n;
    return n;
}

std::size_t count_events(const CombatScenario& sc, CombatEventKind kind) {
    std::size_t n = 0;
    for (const auto& record : sc.telemetry())
        for (const auto& e : record.events)
            if (e.kind == kind) ++n;
    return n;
}

std::string telemetry_text(const CombatScenario& sc) {
    std::ostringstream out;
    sc.write_telemetry_jsonl(out);
    return out.str();
}

template <typename Fn>
bool throws_invalid(Fn&& fn) {
    try {
        fn();
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------

void test_defaults_have_no_fixtures() {
    const CombatScenarioConfig scenario{};
    check(!scenario.vehicle_collisions, "default scenario has car-to-car collision off");
    check(scenario.participants.empty(), "default scenario has no participants");

    const CombatParticipantSpec spec{};
    check(!spec.ram_booster && !spec.initial.fun_ram_booster_source,
          "default participant has no Ram-Booster flag");
    check(spec.collision_mass == 0.0F, "default participant has no collision mass");
    check(spec.collision_extents == std::array<float, 4U>{}, "default participant has no collision extents");

    std::array<std::byte, 64U> encoded{};
    const auto model = combat_test::make_combat_test_model(encoded);
    const auto production = production_participant(0U, kModel, model);
    check(!production.ram_booster && !production.initial.fun_ram_booster_source,
          "production participant has no Ram-Booster flag");
    check(!OriginalVehicleState{}.fun_ram_booster_source, "default vehicle state has no Ram-Booster flag");

    const FunModeSessionConfig mode{};
    check(mode.participants == 1U, "default Fun session is one participant (no fixtures)");
    check(mode.mode == FunMode::deathmatch, "default Fun mode is deathmatch");

    // Environment parsing: unset or empty means no fixture.
    check(parse_qa_stationary_count(nullptr) == 0U, "unset controlled-participant variable adds nobody");
    check(parse_qa_stationary_count("") == 0U, "empty controlled-participant variable adds nobody");
    check(parse_qa_stationary_count("0") == 0U, "explicit zero adds nobody");
    check(parse_qa_stationary_count("7") == 7U, "seven is the largest fixture count");
    check(throws_invalid([] { (void)parse_qa_stationary_count("8"); }), "eight is rejected");
    check(throws_invalid([] { (void)parse_qa_stationary_count("3x"); }), "trailing text is rejected");
    check(throws_invalid([] { (void)parse_qa_stationary_count("x"); }), "non-numeric text is rejected");
    check(parse_qa_controlled_rounds(nullptr, 0U) == 0U, "no rounds without fixtures");
    check(parse_qa_controlled_rounds("50", 0U) == 0U,
          "rounds variable alone does not change the owner's ammunition");
    check(parse_qa_controlled_rounds("50", 2U) == 50U, "rounds apply only with fixtures present");
    check(throws_invalid([] { (void)parse_qa_controlled_rounds("100", 1U); }), "rounds above 99 are rejected");

    // Fixture participants: none means no rear targets are added.
    const auto course = ground_course(40.0F);
    OriginalVehicleState owner{};
    owner.car_active = true;
    const auto params = OriginalVehicleParameters::from_model_index(kModel, 2, 2, 0);
    FunQaStationaryParticipants none(course, owner, params, 0U);
    std::vector<RearContactTarget> none_targets;
    none.append_rear_targets(none_targets);
    check(none_targets.empty() && none.size() == 0U, "no fixture means no extra rear targets");
    check(throws_invalid([&] { FunQaStationaryParticipants bad(course, owner, params, 8U); }),
          "fixture participant count is capped at seven");

    FunQaStationaryParticipants two(course, owner, params, 2U);
    std::vector<RearContactTarget> two_targets;
    two.append_rear_targets(two_targets);
    check(two_targets.size() == 2U && two_targets[0].participant == 1U && two_targets[1].participant == 2U,
          "fixture rear targets are ids 1 and 2 in order");
    check(!two.car(0).fun_ram_booster_source && !two.car(1).fun_ram_booster_source,
          "fixture participants never inherit the owner's Ram-Booster flag");
}

// The drive loop's rear pass is deploy() followed by contact_pass() over the
// local vehicle (plus fixtures). With no fixtures that must equal the owner-only
// step() that earlier releases used.
void test_owner_only_rear_equivalence() {
    const auto params = OriginalVehicleParameters::from_model_index(kModel, 2, 2, 0);
    OriginalVehicleState owner_a{};
    owner_a.car_active = true;
    owner_a.current_health = 80;
    owner_a.max_health = 80;
    owner_a.face_id = 0;
    OriginalVehicleState owner_b = owner_a;
    FunRefillState equipment_a{};
    equipment_a.rear_factor = 4U;
    equipment_a.rear_multiplier = 1U;
    refill_fun_equipment(equipment_a);
    FunRefillState equipment_b = equipment_a;

    FunRearMineWorld world_a;
    FunRearMineWorld world_b;
    for (std::uint64_t tick = 0; tick < 60U; ++tick) {
        const bool pressed = tick % 12U == 0U;
        const auto a = world_a.step(owner_a, params, equipment_a, 0, pressed);

        auto b = world_b.deploy(owner_b, equipment_b, 0U, 0, pressed);
        std::vector<RearContactTarget> targets{RearContactTarget{0U, owner_b, params, equipment_b}};
        world_b.contact_pass(targets, b);

        check(a.charge_consumed == b.charge_consumed && a.mine_created == b.mine_created,
              "rear deploy matches owner-only step");
        check(a.owner_contacts == b.owner_contacts && a.owner_hits == b.owner_hits &&
                  a.contacts.size() == b.contacts.size(),
              "rear contacts match owner-only step");
        check(world_a.mines().size() == world_b.mines().size(), "rear pool size matches owner-only step");
    }
    check(equipment_a.rear_remaining == equipment_b.rear_remaining && equipment_b.rear_remaining == 0U,
          "rear charges are spent identically (four charges, four drops)");
    check(world_b.mines().size() == 4U, "four drops at four charges");
}

// The Ram-Booster flag is read only by the collision routine. Without it,
// the flag changes nothing: telemetry must be identical either way.
void test_ram_booster_inert_without_collisions() {
    const auto course = ground_course(40.0F);
    const auto build = [&](bool flag) {
        auto driver = car(0, 0.0, 0.0, 80);
        driver.script = script(240U);
        for (std::size_t t = 0; t < 240U; ++t) driver.script[t].vehicle.throttle = 1.0F;
        driver.ram_booster = flag;
        CombatScenarioConfig cfg;
        cfg.participants = {driver};
        return cfg;
    };
    CombatScenario off(course, build(false));
    CombatScenario on(course, build(true));
    off.run_until({}, 240U);
    on.run_until({}, 240U);
    check(on.car(0).fun_ram_booster_source && !off.car(0).fun_ram_booster_source,
          "flag reaches the vehicle state");
    check(telemetry_text(off) == telemetry_text(on),
          "solo driving is identical with and without the Ram-Booster flag");

    // Solo sessions never run the car-to-car routine: overlapping flagged cars
    // produce no collision events by default.
    auto a = car(0, 0.0, 0.0, 80);
    a.ram_booster = true;
    a.script = script(60U);
    auto b = car(1, 0.5, 0.0, 80);
    b.ram_booster = true;
    b.script = script(60U);
    CombatScenarioConfig overlap;
    overlap.participants = {a, b};
    CombatScenario sc(course, overlap);
    sc.run_until({}, 60U);
    check(count_events(sc, CombatEventKind::vehicle_collision) == 0U,
          "default scenario never invokes the collision routine");
}

// Several sessions in one process must not share state. Each run reproduces its
// standalone telemetry regardless of order, repetition or interleaving.
void test_multiple_sessions_in_one_process() {
    const auto course = ground_course(40.0F);
    const auto make_a = [] {
        auto shooter = car(0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {4, -1, -1};
        shooter.equipment.front[0] = slot(2U);
        shooter.script = script(200U);
        pulse(shooter.script, {10U});
        auto target = car(1, 3.0, 0.0, 80);
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, target};
        return cfg;
    };
    const auto make_b = [] {
        auto driver = car(0, 0.0, 0.0, 80);
        driver.front_weapon_ids = {0, -1, -1};
        driver.equipment.front[0] = {20U, 1U, 0U};
        driver.rear_weapon_id = 0;
        driver.equipment.rear_factor = 2U;
        driver.equipment.rear_multiplier = 1U;
        refill_fun_equipment(driver.equipment);
        driver.script = script(200U);
        for (std::size_t t = 0; t < 200U; t += 6U) driver.script[t].rear_held = true;
        pulse(driver.script, {0U, 40U}, 0);
        auto target = car(1, 2.0, 0.0, 80);
        CombatScenarioConfig cfg;
        cfg.participants = {driver, target};
        return cfg;
    };

    const auto run_alone = [&](const CombatScenarioConfig& cfg) {
        CombatScenario sc(course, cfg);
        sc.run_until({}, 200U);
        return telemetry_text(sc);
    };
    const std::string a_alone = run_alone(make_a());
    const std::string b_alone = run_alone(make_b());
    check(!a_alone.empty() && a_alone != b_alone, "the two sessions are distinct");

    check(run_alone(make_b()) == b_alone, "session B after session A reproduces its telemetry");
    check(run_alone(make_a()) == a_alone, "session A after session B reproduces its telemetry");
    check(run_alone(make_a()) == a_alone, "session A repeated reproduces its telemetry");

    CombatScenario ia(course, make_a());
    CombatScenario ib(course, make_b());
    for (std::size_t t = 0; t < 200U; ++t) {
        ia.step();
        ib.step();
    }
    check(telemetry_text(ia) == a_alone, "interleaved session A matches its standalone telemetry");
    check(telemetry_text(ib) == b_alone, "interleaved session B matches its standalone telemetry");

    // Process-lifetime gameplay RNG: the first seed is the only one applied.
    FunGameplayRng rng;
    rng.seed_once(5U);
    const auto after_first = rng.state_value();
    rng.seed_once(9U);
    check(rng.state_value() == after_first && rng.seeded(), "a later seed does not reseed the stream");
    rng.state() ^= 1U;
    check(rng.state_value() != after_first, "the shared stream advances and persists");
}

// Exhaustion: a Laser with two rounds fires two pulls and then stops. Refill
// restores the purchased amount and the weapon fires again.
void test_exhaustion_and_refill() {
    const auto course = ground_course(40.0F);
    // Two Laser pulls, 40 ticks apart, against a stationary target nobody scripts.
    {
        auto shooter = car(0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {4, -1, -1};
        shooter.equipment.front[0] = slot(2U);
        shooter.script = script(300U);
        pulse(shooter.script, {10U, 50U, 90U, 130U, 170U});
        auto target = car(1, 0.0, 30.0, 80);  // off the firing line: no contacts
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, target};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 300U);
        check(fire_events(sc, 0U) == 2U, "two rounds give exactly two pulls");
        check(sc.equipment(0U).front[0].remaining == 0U, "ammunition is exhausted");
        std::size_t spawned_after = 0U;
        for (const auto& record : sc.telemetry()) {
            if (record.tick < 91U) continue;
            for (const auto& s : record.shooters) spawned_after += s.spawned;
        }
        check(spawned_after == 0U, "no projectiles are created after exhaustion");
    }
    // Refill to the purchased amount (factor 2 times multiplier 1), then fire again.
    {
        auto shooter = car(0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {4, -1, -1};
        shooter.equipment.front[0] = {2U, 1U, 0U};
        refill_fun_equipment(shooter.equipment);
        check(shooter.equipment.front[0].remaining == 2U, "refill restores the purchased rounds");
        shooter.script = script(300U);
        pulse(shooter.script, {10U, 50U, 90U});
        auto target = car(1, 0.0, 30.0, 80);
        CombatScenarioConfig cfg;
        cfg.participants = {shooter, target};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 300U);
        check(fire_events(sc, 0U) == 2U, "refilled Laser fires its two rounds and no more");
    }
    // Rear charges: two charges, then nothing; refill restores three.
    {
        auto driver = car(0, 0.0, 0.0, 80);
        driver.rear_weapon_id = 0;
        driver.equipment.rear_factor = 2U;
        driver.equipment.rear_multiplier = 1U;
        refill_fun_equipment(driver.equipment);
        driver.script = script(200U);
        for (std::size_t t = 0; t < 200U; t += 12U) driver.script[t].rear_held = true;
        CombatScenarioConfig cfg;
        cfg.participants = {driver};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 200U);
        check(count_events(sc, CombatEventKind::rear_charge) == 2U, "two rear charges, then no more");
        check(sc.all_rear_objects().size() == 2U, "two mines placed");
        check(sc.equipment(0U).rear_remaining == 0U, "rear ammunition is exhausted");

        auto refilled = car(0, 0.0, 0.0, 80);
        refilled.rear_weapon_id = 0;
        refilled.equipment.rear_factor = 3U;
        refilled.equipment.rear_multiplier = 1U;
        refill_fun_equipment(refilled.equipment);
        refilled.script = script(200U);
        for (std::size_t t = 0; t < 200U; t += 12U) refilled.script[t].rear_held = true;
        CombatScenarioConfig more;
        more.participants = {refilled};
        CombatScenario again(course, more);
        again.run_until({}, 200U);
        check(count_events(again, CombatEventKind::rear_charge) == 3U,
              "refill to three charges gives three rear uses");
    }
}

// Protection then destruction in one session. The first missile is absorbed by
// the protection charge, the second destroys the target and is credited to the
// owner, and the target respawns with a fresh charge state 120 updates later.
void test_protection_then_destruction() {
    const auto course = ground_course(40.0F);
    auto shooter = car(0, 0.0, 0.0, 80);
    shooter.front_weapon_ids = {3, -1, -1};
    shooter.equipment.front[0] = slot(2U);
    shooter.script = script(400U);
    pulse(shooter.script, {0U, 60U});
    auto target = car(1, 3.0, 0.0, 30);
    target.equipment.special_remaining = 1U;
    CombatScenarioConfig cfg;
    cfg.participants = {shooter, target};
    CombatScenario sc(course, cfg);
    sc.run_until({}, 400U);

    const auto& received = sc.hits_received(1U);
    check(received.size() == 2U, "two missiles reach the protected target");
    check(received.size() == 2U && received[0].blocked && received[0].victim_health_after == 30 &&
              received[0].victim_protection_after == 0U,
          "first missile is absorbed and keeps health");
    check(received.size() == 2U && !received[1].blocked && received[1].crossed_death_threshold,
          "second missile is unblocked and lethal");

    std::uint64_t destroyed_tick = 0U;
    std::uint64_t respawn_tick = 0U;
    bool credited = false;
    std::optional<std::uint8_t> source;
    for (const auto& record : sc.telemetry()) {
        for (const auto& e : record.events) {
            if (e.kind == CombatEventKind::destroyed && e.participant == 1U && destroyed_tick == 0U) {
                destroyed_tick = record.tick;
                credited = e.credited;
                source = e.source;
            }
            if (e.kind == CombatEventKind::respawned && e.participant == 1U && respawn_tick == 0U)
                respawn_tick = record.tick;
        }
    }
    check(destroyed_tick != 0U && credited && source == std::optional<std::uint8_t>{0U},
          "destruction is credited to the owner");
    check(sc.session().combat_result(0U, 1U) == 1 && sc.session().score(0U) == 1,
          "owner's combat matrix and score record the kill");
    check(respawn_tick == destroyed_tick + 120U, "target respawns 120 updates later");
    check(sc.car(1U).car_active && sc.car(1U).current_health == sc.car(1U).max_health,
          "respawned target is active at full health");
    check(sc.attribution().source(1U) == std::nullopt, "attribution is cleared on respawn");
    check(sc.equipment(1U).special_remaining == 0U, "protection stays consumed after the first missile");
}

} // namespace

int main() {
    test_defaults_have_no_fixtures();
    test_owner_only_rear_equivalence();
    test_ram_booster_inert_without_collisions();
    test_multiple_sessions_in_one_process();
    test_exhaustion_and_refill();
    test_protection_then_destruction();
    if (failures != 0) {
        std::cerr << failures << " Fun session lifecycle check(s) failed\n";
        return 1;
    }
    std::cout << "fun session lifecycle: all checks passed\n";
    return 0;
}
