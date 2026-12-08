// Deterministic multi-participant combat scenarios through the production
// projectile, damage, attribution, lifecycle and physics code.
//
// Fixtures (course, placements, scripts, loadouts) live in this file. The
// runner in mcr/simulation/combat_scenario.hpp is exercised as shipped; no
// fixture path awards damage, kills or respawns directly.

#include "mcr/simulation/combat_scenario.hpp"

#include "combat_test_model.hpp"

#include <algorithm>
#include <array>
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
    std::array<std::byte, 64U> encoded{};
    const auto model = combat_test::make_combat_test_model(encoded);
    auto spec = production_participant(id, kModel, model);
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

// Original P0 trajectory (tick, x, y, planar vx, planar vy) of the captured mcr13-mine-m4-rear-b
// run (MCR-13-PAIR-REPLAY-STEERING.md): model 4 with no upgrades, left steering latched on the
// 6-tick polls from tick 504 (driver steer byte -100, held), throttle from 504. Observed values;
// the test needs no game asset.
struct OriginalSteerRow {
    std::uint64_t tick;
    double x;
    double y;
    double vx;
    double vy;
};
constexpr std::array<OriginalSteerRow, 42> kOriginalSteerTrace{{
    {504, 4.852646054972987, -1.1997916666748996, -6.002997528797134e-06, 0.024999999279280403},
    {505, 4.852646091017461, -1.1993824800735804, -4.402205390028141e-05, 0.049102373496670744},
    {506, 4.852645841017759, -1.1987729527431046, -0.0001367267470928388, 0.073143160901508},
    {507, 4.85264484810002, -1.197963593855857, -0.0003063563576384083, 0.09712266306598542},
    {508, 4.852642469904375, -1.1969549111790456, -0.0005746461542635077, 0.1210409063769418},
    {509, 4.852637882787565, -1.1957474132951436, -0.0009628323823486452, 0.14489761441311366},
    {510, 4.852630085986048, -1.194341612056468, -0.0014916560137922669, 0.16869218226703847},
    {511, 4.85261790574866, -1.1927380252574538, -0.0021813650639802727, 0.19242365277785614},
    {512, 4.8525999994516305, -1.190937179508459, -0.00305171567767899, 0.2160906946454388},
    {513, 4.852574859706061, -1.1889396132952008, -0.004121972059637545, 0.2396915824002638},
    {514, 4.852540818466288, -1.1867458802081463, -0.005410905059677362, 0.2632241782118174},
    {515, 4.852496051151373, -1.1843565523263218, -0.006936789679397292, 0.2866859155170285},
    {516, 4.852438580786858, -1.1817722237402037, -0.00871740116776271, 0.3100737844644032},
    {517, 4.8523662821826825, -1.1789935141982917, -0.010770010709086753, 0.33338431914111627},
    {518, 4.852276886142835, -1.176021072862469, -0.013111379066339376, 0.3566135866177749},
    {519, 4.852167983732838, -1.1728555821566502, -0.015757750196818757, 0.3797571777545963},
    {520, 4.852037030598784, -1.1694977616939883, -0.01872484358608031, 0.40281019979540783},
    {521, 4.85188135134954, -1.1659483722675905, -0.022027845511643735, 0.42576727074912757},
    {522, 4.851698144013224, -1.162208219889622, -0.025681399820566247, 0.44862251553364635},
    {523, 4.8514844845707605, -1.1582781598639817, -0.02969959806960951, 0.4713695638810556},
    {524, 4.851237331570695, -1.1541591008777887, -0.034095968856501895, 0.49400155001261586},
    {525, 4.850953530832672, -1.1498520090967848, -0.03888346656806015, 0.5165111140728212},
    {526, 4.85062982024685, -1.1453579122497053, -0.044074460221364985, 0.5388904052671938},
    {527, 4.850262834662615, -1.1406779036876507, -0.04968072116821324, 0.5611310867834038},
    {528, 4.849849110880383, -1.1358131464032708, -0.055713410694721986, 0.583224342426659},
    {529, 4.849385092749257, -1.1307648769951677, -0.062183068109704205, 0.6051608848930821},
    {530, 4.848867136362478, -1.1255344095640167, -0.0690995985502478, 0.6269309657207808},
    {531, 4.8482915153473645, -1.1201231395269735, -0.07647225922477231, 0.6485243870633579},
    {532, 4.847654426284365, -1.114532547333009, -0.08430964921426932, 0.6699305147095979},
    {533, 4.846951994193482, -1.1087642020717916, -0.09261969562047223, 0.6911382931033592},
    {534, 4.846180278143836, -1.1028197649570295, -0.10140964182988539, 0.7121362617328979},
    {535, 4.845335276966823, -1.0967009926726263, -0.1106860377460778, 0.7329125727810594},
    {536, 4.844412935035787, -1.0904097405737025, -0.12045472728081089, 0.7534550106574737},
    {537, 4.843409148159314, -1.083947965723845, -0.1307208387193435, 0.7737510126230315},
    {538, 4.8423197695496984, -1.0773177297612109, -0.14148877480673575, 0.7937876908840311},
    {539, 4.841140615877895, -1.07052120157992, -0.15276220472350968, 0.8135518557613026},
    {540, 4.839867473387102, -1.0635606598196488, -0.16454405524130394, 0.8330300403412109},
    {541, 4.838496104086548, -1.0564384951487233, -0.17683650454070637, 0.8522085259409805},
    {542, 4.837022251987866, -1.0491572123365234, -0.18964097522893006, 0.8710733689599741},
    {543, 4.835441649403753, -1.0417194321014425, -0.20295812962120036, 0.8896104284785148},
    {544, 4.833750023287934, -1.034127892728309, -0.21678786694566873, 0.907805394529682},
    {545, 4.831943101591537, -1.0263854514514934, -0.2311293204799133, 0.9256438174046075},
}};

// P0 of the capture: model 4 with no upgrades. The ellipse and contact anchors are the
// values the production routines return for that model (apply_original_model_collision_ellipse,
// original_model_contact_anchors): wheelbase 0.19541502, which the original's yaw update implies.
CombatParticipantSpec steer_capture_car() {
    CombatParticipantSpec spec;
    spec.id = 0U;
    spec.model_index = 4U;
    spec.engine_upgrade_level = 0;
    spec.tire_upgrade_level = 0;
    spec.armor_upgrade_level = 0;
    spec.initial.max_health = 100;
    spec.initial.current_health = 100;
    spec.initial.fun_self_index = 0;
    CombatCollisionEllipse ellipse{0.057073243F, 0.418907195F, 0.0211750008F, {}};
    OriginalVehicleContactAnchors anchors{};
    anchors.wheelbase = 0.19541502F;
    anchors.center_offset = 0.0608544946F;
    anchors.local_points[0] = {0.101739272F, 0.0564824231F, 0.0F};
    anchors.local_points[1] = {0.101739272F, -0.0576640628F, 0.0F};
    anchors.local_points[2] = {-0.0936757475F, -0.0576640628F, 0.0F};
    anchors.local_points[3] = {-0.0936757475F, 0.0564824231F, 0.0F};
    ellipse.contact_anchors = anchors;
    spec.collision_ellipse = ellipse;
    spec.initial.pos_x = 4.852646;
    spec.initial.pos_y = -1.2;
    spec.initial.pos_z = 0.0;
    spec.initial.ground_z = 0.0;
    spec.initial.yaw = 1.570796;
    spec.initial.forward_x = 0.0;
    spec.initial.forward_y = 1.0;
    spec.initial.car_active = true;
    return spec;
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
        // origin. The offsets (A at y=+0.16, B at x=+0.16) were chosen by sweeping
        // lateral offsets (-0.20..+0.20 m, 0.01 m steps) against the model ellipse
        // from combat_collision_ellipse(): hits in both directions for 0.13..0.20 m
        // on both lanes. The earlier band (about +/-0.05 m, offsets 0.10) belonged to
        // the fallback circle, which is wider laterally (0.135 * 1.3 against
        // radius * 1.3 for the model).
        auto a = car(0, -4.0, 0.16, 0.0, 80);
        a.front_weapon_ids = {0, -1, -1};
        a.equipment.front[0] = slot(40U);
        a.script = script(300U);
        drive(a.script, 0U, 300U, 1.0F);
        fire(a.script, 0U, 300U);
        auto b = car(1, 0.16, -4.0, std::acos(-1.0) * 0.5, 80);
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

    {
        // Standard mine against a moving non-owner. The owner stays on the mine (it
        // is never hit by its own object without separation); the victim drives over it.
        auto owner = car(0, 0.0, 0.0, 0.0, 80);
        owner.rear_weapon_id = 0;
        owner.equipment.rear_remaining = 1U;
        owner.script = script(600U);
        owner.script[12].rear_held = true;
        auto victim = car(1, -2.0, 0.0, 0.0, 80);
        victim.script = script(600U);
        drive(victim.script, 0U, 600U, 1.0F);
        CombatScenarioConfig cfg;
        cfg.participants = {owner, victim};
        CombatScenario sc(course, cfg);
        sc.run_until([](const CombatScenario& s) { return s.car(1U).current_health < 80; }, 600U);

        const CombatTickRecord* hit_record = nullptr;
        for (const auto& record : sc.telemetry()) {
            for (const auto& e : record.events) {
                if (e.kind == CombatEventKind::rear_contact_other && !hit_record) hit_record = &record;
            }
        }
        bool other_event = false;
        bool self_event = false;
        if (hit_record) {
            for (const auto& e : hit_record->events) {
                other_event = other_event || (e.kind == CombatEventKind::rear_contact_other &&
                                              e.participant == 1U && e.source && *e.source == 0U &&
                                              e.count == 1U && e.blocked == 0U);
            }
        }
        for (const auto& record : sc.telemetry())
            for (const auto& e : record.events) self_event = self_event || e.kind == CombatEventKind::rear_contact;
        const bool moving = hit_record && std::hypot(hit_record->participants[1].velocity[0],
                                                     hit_record->participants[1].velocity[1]) > 0.05;
        check(sc.car(1U).current_health == 50, "rear vs moving non-owner: standard mine deals 30 to the victim");
        check(moving, "rear vs moving non-owner: the victim is moving at the contact tick");
        check(other_event, "rear vs moving non-owner: rear_contact_other names victim 1 and deployer 0");
        check(!self_event && sc.car(0U).current_health == 80,
              "rear vs moving non-owner: the deployer is neither hit nor credited for its own object");
        check(sc.all_rear_objects().empty(), "rear vs moving non-owner: the mine is consumed by the hit");
        check(sc.attribution().source(1U) == std::optional<std::size_t>{0U},
              "rear vs moving non-owner: damage source is the deployer");
    }
    {
        // Oil and glue on another car: the deployer drives off (separation), the victim
        // drives through the object from the side.
        for (const std::int32_t rear : {1, 2}) {
            auto owner = car(0, 0.0, 0.0, 3.14159265358979, 80);
            owner.rear_weapon_id = rear;
            owner.equipment.rear_remaining = 1U;
            owner.script = script(400U);
            owner.script[12].rear_held = true;
            drive(owner.script, 13U, 400U, 1.0F);
            auto victim = car(1, 0.0, 3.0, -1.5707963267948966, 80);
            victim.script = script(400U);
            drive(victim.script, 0U, 400U, 1.0F);
            CombatScenarioConfig cfg;
            cfg.participants = {owner, victim};
            CombatScenario sc(course, cfg);
            const bool oil = rear == 1;
            sc.run_until([oil](const CombatScenario& s) {
                return oil ? s.car(1U).recovery_timer > 0 : s.car(1U).glue_active;
            }, 400U);
            const bool effect = oil ? sc.car(1U).recovery_timer == 180 : sc.car(1U).glue_active;
            check(effect, oil ? "oil on another car: victim recovery timer is 180"
                              : "glue on another car: victim glue flag is set");
            check(sc.car(1U).current_health == 80 && sc.all_rear_objects().size() == 1U,
                  oil ? "oil on another car: no damage and the oil persists"
                      : "glue on another car: no damage and the glue persists");
            check(sc.car(0U).recovery_timer == 0 && !sc.car(0U).glue_active,
                  oil ? "oil on another car: the deployer, once separated, is not in contact"
                      : "glue on another car: the deployer, once separated, is not in contact");
        }
    }
    {
        // EMP mine against a moving non-owner: 10 damage, then the EMP effect (if the
        // victim's heading selects one) on the victim only.
        auto owner = car(0, 0.0, 0.0, 0.0, 80);
        owner.rear_weapon_id = 3;
        owner.equipment.rear_remaining = 1U;
        owner.script = script(600U);
        owner.script[12].rear_held = true;
        auto victim = car(1, -2.0, 0.0, 0.0, 80);
        victim.script = script(600U);
        drive(victim.script, 0U, 600U, 1.0F);
        CombatScenarioConfig cfg;
        cfg.participants = {owner, victim};
        CombatScenario sc(course, cfg);
        sc.run_until([](const CombatScenario& s) { return s.car(1U).current_health < 80; }, 600U);
        const auto expected_emp = fun_emp_effect_index(sc.car(1U).forward_x, sc.car(1U).vel_y).has_value();
        check(sc.car(1U).current_health == 70, "EMP mine vs moving non-owner: 10 damage to the victim");
        check((sc.car(1U).emp.mask != 0U) == expected_emp && sc.car(0U).emp.mask == 0U,
              "EMP mine vs moving non-owner: EMP state lands on the victim only");
        check(sc.all_rear_objects().empty(), "EMP mine vs moving non-owner: the object is consumed");
    }
    {
        // A protected non-owner standing on a mine: the first 30-damage request is
        // blocked, the charge is consumed, and the object is still consumed.
        auto owner = car(0, 0.0, 0.0, 3.14159265358979, 80);
        owner.rear_weapon_id = 0;
        owner.equipment.rear_remaining = 1U;
        owner.script = script(200U);
        owner.script[12].rear_held = true;
        drive(owner.script, 13U, 200U, 1.0F);
        auto victim = car(1, 0.0, 0.0, 0.0, 80);
        victim.equipment.special_remaining = 1U;
        victim.script = script(200U);
        CombatScenarioConfig cfg;
        cfg.participants = {owner, victim};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 200U);
        std::uint32_t blocked_events = 0U;
        for (const auto& record : sc.telemetry())
            for (const auto& e : record.events)
                if (e.kind == CombatEventKind::rear_contact_other && e.blocked == 1U) ++blocked_events;
        check(sc.car(1U).current_health == 80 && sc.equipment(1U).special_remaining == 0U,
              "protected non-owner: the mine is blocked, health is kept, the charge is spent");
        check(blocked_events == 1U && sc.all_rear_objects().empty(),
              "protected non-owner: one blocked rear_contact_other, then the object is gone");
    }
    {
        // Cluster fragments against a protected non-owner. The deployer drives away;
        // the cluster expires naturally (eight fragments credited to the deployer).
        auto owner = car(0, 0.0, 0.0, 3.14159265358979, 80);
        owner.rear_weapon_id = 4;
        owner.equipment.rear_remaining = 1U;
        owner.script = script(400U);
        owner.script[12].rear_held = true;
        drive(owner.script, 13U, 400U, 1.0F);
        // Fragments travel about 0.0015 units per tick over their 360-tick lifetime, so
        // the victim sits 0.35 units out on the +x fragment axis.
        auto victim = car(1, 0.35, 0.0, 0.0, 80);
        victim.equipment.special_remaining = 1U;
        victim.script = script(400U);
        CombatScenarioConfig cfg;
        cfg.participants = {owner, victim};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 400U);
        std::size_t expired = 0U;
        for (const auto& record : sc.telemetry())
            for (const auto& e : record.events)
                if (e.kind == CombatEventKind::cluster_expired && e.participant == 0U) expired += e.count;
        std::size_t fragment_hits = 0U;
        std::size_t blocked_fragment_hits = 0U;
        for (const auto& h : sc.hits_received(1U)) {
            if (h.weapon_id != 9 || h.attacker != 0U) continue;
            ++fragment_hits;
            if (h.blocked) ++blocked_fragment_hits;
        }
        check(expired == 1U, "cluster vs protected non-owner: natural expiry credits the deployer");
        check(fragment_hits == 1U && blocked_fragment_hits == 1U && sc.car(1U).current_health == 80 &&
                  sc.equipment(1U).special_remaining == 0U,
              "cluster vs protected non-owner: the first fragment is blocked and spends the protection");
    }

    {
        // Ellipse versus circle. The model ellipse is narrower than the fallback
        // circle (lateral half width radius * 1.3 against 0.135 * 1.3). A target
        // offset between the two is missed with the model ellipse and hit with the
        // fallback circle. The on-axis control target is hit by both.
        std::array<std::byte, 64U> encoded{};
        const auto model = combat_test::make_combat_test_model(encoded);
        const auto ellipse = combat_collision_ellipse(model);
        check(ellipse.has_value(), "ellipse: the test model yields a collision ellipse");
        if (ellipse) {
            const double ellipse_lateral = 1.3 * static_cast<double>(ellipse->bounding_radius);
            const double circle_lateral = 1.3 * 0.135;
            check(ellipse_lateral < circle_lateral, "ellipse: the test model is narrower than the fallback circle");
            const double between = 0.5 * (ellipse_lateral + circle_lateral);
            const CombatCollisionEllipse circle{0.135F, 1.5F, ellipse->wheel_radius};
            const auto target_hits = [&](double y_offset, const CombatCollisionEllipse& shape) {
                auto shooter = car(0, 0.0, 0.0, 0.0, 80);
                shooter.front_weapon_ids = {0, -1, -1};
                shooter.equipment.front[0] = slot(20U);
                shooter.script = script(240U);
                fire(shooter.script, 0U, 240U);
                shooter.collision_ellipse = shape;
                auto target = car(1, 2.0, y_offset, 0.0, 80);
                target.collision_ellipse = shape;
                CombatScenarioConfig cfg;
                cfg.participants = {shooter, target};
                CombatScenario sc(course, cfg);
                sc.run_until({}, 300U);
                check(sc.params(1U).bounding_radius == shape.bounding_radius &&
                          sc.params(1U).aspect_scale == shape.aspect_scale &&
                          sc.params(1U).wheel_radius == shape.wheel_radius,
                      "ellipse: participant parameters carry the supplied ellipse");
                return sc.hits_received(1U).size();
            };
            check(target_hits(0.0, *ellipse) > 0U, "ellipse: on-axis target is hit with the model ellipse");
            check(target_hits(between, *ellipse) == 0U,
                  "ellipse: offset target is missed by the model ellipse");
            check(target_hits(between, circle) > 0U,
                  "ellipse: the same offset target is hit by the fallback circle");
            // Production defaults: the spec built from the payload carries the same ellipse.
            const auto production = production_participant(0U, kModel, model);
            check(production.collision_ellipse.has_value() &&
                      production.collision_ellipse->bounding_radius == ellipse->bounding_radius,
                  "ellipse: production_participant(model) stores the model ellipse");
            // Without an ellipse the scenario refuses to run (no silent fallback).
            CombatParticipantSpec missing = production;
            missing.collision_ellipse.reset();
            CombatScenarioConfig bad;
            bad.participants = {missing};
            bool rejected = false;
            try {
                CombatScenario sc(course, bad);
            } catch (const std::invalid_argument&) {
                rejected = true;
            }
            check(rejected, "ellipse: a participant without an ellipse is rejected");
        }
    }

    {
        // Non-owner shooter against participant 0 (the role a hosted shooter plays against
        // the local car in the drive loop). One Missile (40 damage) kills a 30-health car
        // and the kill is credited to the shooter, not to the victim.
        auto shooter = car(1, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {3, -1, -1};
        shooter.equipment.front[0] = slot(1U);
        shooter.script = script(1U);
        fire(shooter.script, 0U, 1U);
        auto victim = car(0, 3.0, 0.0, 0.0, 30);
        CombatScenarioConfig cfg;
        cfg.participants = {victim, shooter};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 200U);
        bool destroyed_credited = false;
        std::optional<std::uint8_t> destroyed_source;
        bool seen_destroyed = false;
        for (const auto& record : sc.telemetry())
            for (const auto& e : record.events)
                if (e.kind == CombatEventKind::destroyed && e.participant == 0U && !seen_destroyed) {
                    seen_destroyed = true;
                    destroyed_credited = e.credited;
                    destroyed_source = e.source;
                }
        check(seen_destroyed && destroyed_credited && destroyed_source == std::optional<std::uint8_t>{1U},
              "non-owner kill: destruction of participant 0 is attributed to participant 1 and credited");
        check(sc.session().combat_result(1U, 0U) == 1 && sc.session().score(1U) == 1 &&
                  sc.session().score(0U) == 0,
              "non-owner kill: session credits participant 1 only");
    }
    {
        // The same non-owner Missile against a protected participant 0: the charge absorbs
        // the hit, health is kept, and a blocked hit attributes nothing.
        auto shooter = car(1, 0.0, 0.0, 0.0, 80);
        shooter.front_weapon_ids = {3, -1, -1};
        shooter.equipment.front[0] = slot(1U);
        shooter.script = script(1U);
        fire(shooter.script, 0U, 1U);
        auto victim = car(0, 3.0, 0.0, 0.0, 80);
        victim.equipment.special_remaining = 1U;
        CombatScenarioConfig cfg;
        cfg.participants = {victim, shooter};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 200U);
        const auto& received = sc.hits_received(0U);
        check(received.size() == 1U && received[0].blocked && received[0].attacker == 1U,
              "protected non-owner shot: one blocked hit from participant 1");
        check(sc.car(0U).current_health == 80 && sc.equipment(0U).special_remaining == 0U,
              "protected non-owner shot: health kept and the charge is spent");
        check(!sc.attribution().source(0U).has_value(),
              "protected non-owner shot: a blocked hit does not attribute participant 0");
    }

    {
        // Original +0xa14 low-health latch, state only: set at the end of a tick when
        // health is below 30; a car at 80 health stays clear. Default config has no
        // effect on the other state.
        auto low = car(0, 0.0, 0.0, 0.0, 20);
        auto healthy = car(1, 10.0, 0.0, 0.0, 80);
        CombatScenarioConfig cfg;
        cfg.participants = {low, healthy};
        CombatScenario sc(course, cfg);
        sc.run_until({}, 2U);
        check(sc.low_health_latched(0U) && !sc.low_health_latched(1U),
              "low-health latch: set below 30 health and clear at 80");
        check(sc.car(0U).current_health == 20 && sc.car(0U).car_active,
              "low-health latch: the latch does not change health or activity");
    }

    {
        // MCR-13 steering: the captured original P0 steers left from tick 504 (latched on
        // the 6-tick poll, full scale). The scenario must bind the model's contact anchors:
        // with the fallback axle span (0.4 m) instead of the model wheelbase (0.195 m) the
        // yaw rate halves and the lateral velocity drifts about 2x from the original.
        auto spec = steer_capture_car();
        spec.script.assign(546U, CombatScriptInput{});
        for (std::size_t t = 500U; t < 506U; ++t) {
            spec.script[t].vehicle.throttle = 1.0F;
            spec.script[t].vehicle.steering = -1.0F;
        }
        for (std::size_t t = 507U; t < 545U; ++t) {
            spec.script[t].vehicle.throttle = 1.0F;
            spec.script[t].vehicle.steering = -1.0F;
        }
        CombatScenarioConfig steer_cfg;
        steer_cfg.participants = {spec};
        const auto steer_course = ground_course(40.0F);
        CombatScenario steer_sc(steer_course, steer_cfg);
        double worst = 0.0;
        std::size_t next = 0U;
        for (std::uint64_t t = 0U; t <= 545U; ++t) {
            steer_sc.step();
            if (next < kOriginalSteerTrace.size() && kOriginalSteerTrace[next].tick == t) {
                const auto& row = kOriginalSteerTrace[next++];
                const auto& car_state = steer_sc.car(0U);
                worst = std::max({worst, std::abs(car_state.pos_x - row.x),
                                  std::abs(car_state.pos_y - row.y),
                                  std::abs(car_state.vel_x - row.vx),
                                  std::abs(car_state.vel_y - row.vy)});
            }
        }
        check(next == kOriginalSteerTrace.size() && worst < 1e-6,
              "steer capture: P0 position and planar velocity match the original, ticks 504..545");

        std::array<std::byte, 64U> encoded{};
        const auto model = combat_test::make_combat_test_model(encoded);
        const auto production = production_participant(0U, kModel, model);
        const auto anchors = original_model_contact_anchors(model);
        check(production.collision_ellipse.has_value() &&
                  production.collision_ellipse->contact_anchors.has_value() && anchors.has_value() &&
                  production.collision_ellipse->contact_anchors->wheelbase == anchors->wheelbase,
              "production ellipse carries the model contact anchors");
        CombatScenarioConfig bound_cfg;
        bound_cfg.participants = {production};
        CombatScenario bound_sc(course, bound_cfg);
        check(bound_sc.params(0U).model_contact_anchors.has_value(),
              "scenario binds the contact anchors into the vehicle parameters");
    }

    if (failures != 0) {
        std::cerr << failures << " combat scenario check(s) failed\n";
        return 1;
    }
    std::cout << "combat scenario tests passed\n";
    return 0;
}
