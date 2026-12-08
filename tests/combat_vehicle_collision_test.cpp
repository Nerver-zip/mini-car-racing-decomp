// Opt-in car-to-car collision inside CombatScenario (FUN_0040d9b0 through
// FUN_0040ef00). Ram-Booster is the source flag (+0xb08) of the other car; the
// boost must come out of the collision routine, not from an added bonus.
//
// Relations are asserted rather than absolute amounts: the routine's inputs
// come after the production vehicle physics step. The window check uses the
// protection rule of FUN_0040ef00 (blocked strictly between 15 and 1000).

#include "mcr/simulation/combat_scenario.hpp"
#include "combat_test_model.hpp"
#include <array>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <vector>

using namespace mcr::simulation;

namespace {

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
constexpr double kPi = 3.14159265358979323846;

// Fixture car on flat ground. `vx` is the initial planar velocity along +x.
CombatParticipantSpec car(std::uint8_t id, double x, double yaw, double vx, bool ram_booster) {
    std::array<std::byte, 64U> encoded{};
    const auto model = combat_test::make_combat_test_model(encoded);
    auto spec = production_participant(id, kModel, model);
    spec.initial.pos_x = x;
    spec.initial.pos_y = 0.0;
    spec.initial.pos_z = 0.0;
    spec.initial.yaw = yaw;
    spec.initial.forward_x = std::cos(yaw);
    spec.initial.forward_y = std::sin(yaw);
    spec.initial.vel_x = vx;
    spec.initial.face_id = 0;
    spec.muzzle_half_extent = 0.09F;
    spec.ram_booster = ram_booster;
    spec.collision_extents = {-0.2F, 0.2F, -0.2F, 0.2F};
    spec.collision_mass = 2.0F;
    return spec;
}

// Head-on pair: car 0 at x=0 moving +x, car 1 at x=0.15 moving -x (or still).
struct Pair {
    std::int32_t amount_on_first{};   // victim 0 amount in the first tick
    std::int32_t amount_on_second{};  // victim 1 amount in the first tick
    bool blocked_second{};
    std::size_t events{};
    std::int32_t health_first{};
    std::int32_t health_second{};
};

// Runs one update with the collision option on and reports the first tick.
Pair run_pair(const CourseCollisionWorld& course, bool first_boost, double speed,
              bool second_moves, bool second_armor = false, bool collisions = true) {
    auto a = car(0, 0.0, 0.0, speed, first_boost);
    auto b = car(1, 0.15, kPi, second_moves ? -speed : 0.0, false);
    if (second_armor) b.equipment.special_remaining = 1U;
    CombatScenarioConfig cfg;
    cfg.participants = {a, b};
    cfg.vehicle_collisions = collisions;
    CombatScenario sc(course, cfg);
    const auto& record = sc.step();
    Pair out;
    for (const auto& e : record.events) {
        if (e.kind != CombatEventKind::vehicle_collision) continue;
        ++out.events;
        if (e.participant == 0U) out.amount_on_first = static_cast<std::int32_t>(e.count);
        else {
            out.amount_on_second = static_cast<std::int32_t>(e.count);
            out.blocked_second = e.blocked == 1U;
        }
    }
    out.health_first = sc.car(0U).current_health;
    out.health_second = sc.car(1U).current_health;
    return out;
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
        // Default off: the same overlapping pair produces no collision events or damage.
        const auto off = run_pair(course, true, 1.2, true, false, false);
        check(off.events == 0U && off.health_first == 80 && off.health_second == 80,
              "default off: no vehicle_collision events and no damage without the option");
    }
    {
        // Head-on at several relative speeds: the source Ram-Booster flag raises the
        // victim's damage, and it does not change the damage to the flagged car.
        const double speeds[] = {0.4, 0.8, 1.2};
        std::int32_t previous_boost = -1;
        std::int32_t previous_plain = -1;
        bool boost_always_higher = true;
        bool first_car_unchanged = true;
        bool monotone = true;
        for (const double v : speeds) {
            const auto plain = run_pair(course, false, v, true);
            const auto boosted = run_pair(course, true, v, true);
            boost_always_higher = boost_always_higher && boosted.amount_on_second >= plain.amount_on_second;
            first_car_unchanged = first_car_unchanged && boosted.amount_on_first == plain.amount_on_first;
            monotone = monotone && boosted.amount_on_second >= previous_boost &&
                       plain.amount_on_second >= previous_plain;
            previous_boost = boosted.amount_on_second;
            previous_plain = plain.amount_on_second;
        }
        check(boost_always_higher, "head-on: the Ram-Booster source raises the victim amount at every speed");
        check(first_car_unchanged, "head-on: the flagged car's own damage is unchanged by its flag");
        check(monotone, "head-on: damage does not fall as relative speed rises");
        const auto plain_fast = run_pair(course, false, 1.2, true);
        const auto boosted_fast = run_pair(course, true, 1.2, true);
        check(plain_fast.amount_on_second <= 15 && boosted_fast.amount_on_second > 15 &&
                  boosted_fast.amount_on_second <= 45,
              "head-on at 1.2: plain amount stays within 15, boosted amount is in the window (15, 45]");
    }
    {
        // Stationary target against a moving car, and the stationary-stationary overlap.
        const auto plain = run_pair(course, false, 1.2, false);
        const auto boosted = run_pair(course, true, 1.2, false);
        check(boosted.amount_on_second > plain.amount_on_second && plain.events == 2U,
              "stationary target: the boosted hit exceeds the plain hit against a parked car");
        const auto still = run_pair(course, false, 0.0, false);
        check(still.events == 2U && still.amount_on_first == 0 && still.amount_on_second == 0 &&
                  still.health_first == 80 && still.health_second == 80,
              "stationary overlap: contact is reported with zero amounts and no health loss");
    }
    {
        // Active armor (protection charge on the victim) against a boosted hit.
        // The boosted amount sits in the blocking window, so the charge is spent and
        // the health is kept. The plain amount is outside the window and lands.
        const auto armored_boost = run_pair(course, true, 1.2, true, true);
        check(armored_boost.blocked_second && armored_boost.health_second == 80,
              "Active armor: a boosted collision request in (15, 45] is blocked and health is kept");
        const auto armored_plain = run_pair(course, false, 1.2, true, true);
        check(!armored_plain.blocked_second && armored_plain.health_second < 80,
              "Active armor: a plain collision request outside the window still lands");
    }
    {
        // Attribution and the destruction source: the victim's last cause is the other car.
        auto a = car(0, 0.0, 0.0, 1.2, true);
        auto b = car(1, 0.15, kPi, -1.2, false);
        CombatScenarioConfig cfg;
        cfg.participants = {a, b};
        cfg.vehicle_collisions = true;
        CombatScenario sc(course, cfg);
        (void)sc.step();
        check(sc.attribution().source(1U) == std::optional<std::size_t>{0U},
              "attribution: a collision damage request records the other car as the source");
    }
    {
        // Probe gate (QA replay): the car-to-car step does not run before the first tick. The
        // overlapping pair produces contacts from tick 0 when the gate is 0 (see run_pair above).
        auto a = car(0, 0.0, 0.0, 1.2, true);
        auto b = car(1, 0.15, kPi, -1.2, false);
        CombatScenarioConfig cfg;
        cfg.participants = {a, b};
        cfg.vehicle_collisions = true;
        cfg.vehicle_collision_first_tick = 2;
        CombatScenario sc(course, cfg);
        const auto collision_events = [](const CombatTickRecord& r) {
            std::size_t n = 0;
            for (const auto& e : r.events)
                if (e.kind == CombatEventKind::vehicle_collision) ++n;
            return n;
        };
        const auto first = collision_events(sc.step());
        const auto second = collision_events(sc.step());
        check(first == 0U && second == 0U && sc.car(0U).current_health == 80 &&
                  sc.car(1U).current_health == 80,
              "gate: no car-to-car event or damage before vehicle_collision_first_tick");
    }
    {
        // Validation: the opt-in needs collision inputs on every participant.
        bool threw = false;
        try {
            auto a = car(0, 0.0, 0.0, 0.0, false);
            a.collision_mass = 0.0F;
            CombatScenarioConfig cfg;
            cfg.participants = {a, car(1, 0.15, kPi, 0.0, false)};
            cfg.vehicle_collisions = true;
            CombatScenario sc(course, cfg);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        check(threw, "validation: vehicle collisions reject a participant without a mass");
        threw = false;
        try {
            auto a = car(0, 0.0, 0.0, 0.0, false);
            a.collision_extents = {0.2F, -0.2F, -0.2F, 0.2F};
            CombatScenarioConfig cfg;
            cfg.participants = {a, car(1, 0.15, kPi, 0.0, false)};
            cfg.vehicle_collisions = true;
            CombatScenario sc(course, cfg);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        check(threw, "validation: vehicle collisions reject inverted extents");
    }

    if (failures != 0) {
        std::cerr << failures << " vehicle collision scenario check(s) failed\n";
        return 1;
    }
    std::cout << "combat vehicle collision scenario tests passed\n";
    return 0;
}
