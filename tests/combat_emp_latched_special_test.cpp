// MCR-13 round 16: an EMP-latched special press fires on the first body tick after the EMP clears,
// replayed end to end through CombatScenario (native, deterministic, no game asset).
//
// Observed reference (analysis/evidence/MCR-13-SPECIAL-ACTIVATION.md, sections 6.1 and 9, pilot
// mcr13-r15-emp-nitro-c2, Original side): P1 fires an EMP-Missile at P0, who bought Nitro; P0's SPACE
// press is held 700..1010, the 6-tick poll latches it at 702 while the EMP is active, and the Original's
// boost timer starts on the first tick after the EMP clears (EMP last tick 887, boost 888).
// The QA replay of that pilot (analysis/qa_harness/fun_pair_replay.cpp, FUN_PAIR_P1_WEAPON) matches the
// Original on those ticks; this test is the asset-free regression of the same sequencing. The fixture is
// the synthetic cruiser model on flat ground, so the hit tick is the fixture's own and only the order of
// events is asserted: hit, EMP window, deferred edge, one charge spent at the clear.
//
// Cases:
//   latched   P1 fires 504..509, P0 holds the extra key 700..1010. Expected: EMP set by a hit, the
//             press latched at 702 (inside the EMP) fires at the first tick with no EMP, one charge.
//   released  as latched, but P0 releases the key at 704 (before the clear). Expected: no activation,
//             the charge stays 1 (a press released before the clear does not fire).
//   no_emp    P1 does not fire, P0 holds 700..1010. Expected: activation at the poll tick 702.
//
// Limits: the fixture hit and clear ticks differ from the pilot's 527 and 888; the test does not claim
// them. The Original-side numbers are the pilot's observed rows, not reproduced here.

#include "mcr/simulation/combat_scenario.hpp"

#include "combat_test_model.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

using namespace mcr::simulation;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr std::size_t kModel = 2U;          // default cruiser parameters (test model)
constexpr float kMuzzleHalfExtent = 0.09F;  // fixture value, as in combat_scenario_test.cpp
constexpr std::uint64_t kEndTick = 1010U;
constexpr std::uint64_t kFireBegin = 504U;  // P1 key 504..509 (the 6-tick poll latches 504)
constexpr std::uint64_t kFireEnd = 510U;
constexpr std::uint64_t kNitroId = 1U;
constexpr std::int32_t kEmpMissile = 6;

// Ground with two CW triangles, as the combat fixtures use.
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

struct Outcome {
    std::optional<std::uint64_t> hit_tick;      // first tick P0 carries EMP
    std::optional<std::uint64_t> clear_tick;    // first tick after the hit with no EMP on P0
    std::optional<std::uint64_t> boost_start;   // first tick with P0 boost timer > 0
    std::uint32_t charge_at_boost{};            // P0 extra charge at the first boost tick
    std::uint32_t charge_after{};               // P0 extra charge at the end of the run
    std::int32_t health_after_hit{};            // P0 health at the tick of the hit
};

Outcome run_case(bool p1_fires, std::uint64_t press_begin, std::uint64_t press_end) {
    const auto course = ground_course(40.0F);

    // P0 faces -Y at y = 3; P1 faces +Y from the origin, so P1's missile flies at P0.
    CombatParticipantSpec p0 = car(0, 0.0, 3.0, -kPi / 2.0, 100);
    p0.extra_id = static_cast<std::int32_t>(kNitroId);
    p0.equipment.extra_capacity = 1U;
    p0.equipment.extra_remaining = 1U;
    p0.script.assign(kEndTick + 1U, CombatScriptInput{});
    for (std::uint64_t t = press_begin; t < press_end && t <= kEndTick; ++t) {
        p0.script[t].extra_held = true;
    }

    CombatParticipantSpec p1 = car(1, 0.0, 0.0, kPi / 2.0, 100);
    p1.front_weapon_ids = {kEmpMissile, -1, -1};
    p1.equipment.front[0] = {1U, 1U, 1U};  // one round, as the garage purchase gives
    p1.script.assign(kEndTick + 1U, CombatScriptInput{});
    if (p1_fires) {
        for (std::uint64_t t = kFireBegin; t < kFireEnd; ++t) p1.script[t].fire_held[0] = true;
    }

    CombatScenarioConfig config;
    config.participants = {p0, p1};
    CombatScenario scenario(course, config);

    Outcome out{};
    for (std::uint64_t t = 0; t <= kEndTick; ++t) {
        scenario.step();
        const auto& p0_state = scenario.car(0);
        const bool emp = p0_state.emp.mask != 0U;
        if (emp && !out.hit_tick) {
            out.hit_tick = t;
            out.health_after_hit = p0_state.current_health;
        }
        if (out.hit_tick && !out.clear_tick && !emp && t > *out.hit_tick) out.clear_tick = t;
        if (p0_state.booster_timer > 0 && !out.boost_start) {
            out.boost_start = t;
            out.charge_at_boost = scenario.equipment(0).extra_remaining;
        }
    }
    out.charge_after = scenario.equipment(0).extra_remaining;
    return out;
}

std::string show(const std::optional<std::uint64_t>& value) {
    return value ? std::to_string(*value) : std::string("none");
}

} // namespace

int main() {
    int failed = 0;
    const auto check = [&failed](bool ok, const std::string& label) {
        if (!ok) {
            std::cerr << "FAIL: " << label << '\n';
            ++failed;
        }
    };

    // latched: the P0 press starts at 700 (poll 702), inside the EMP that the P1 missile starts.
    const Outcome latched = run_case(true, 700U, kEndTick + 1U);
    std::cout << "latched: hit=" << show(latched.hit_tick) << " clear=" << show(latched.clear_tick)
              << " boost=" << show(latched.boost_start) << " charge_after=" << latched.charge_after
              << " health_after_hit=" << latched.health_after_hit << '\n';
    check(latched.hit_tick.has_value(), "latched: P1 EMP-Missile hits P0 (EMP set)");
    if (latched.hit_tick) {
        check(*latched.hit_tick >= kFireBegin && *latched.hit_tick < 700U,
              "latched: the hit comes after P1 fires and before the press (EMP covers 702)");
        check(latched.health_after_hit == 90, "latched: the EMP-Missile hit costs 10 health");
    }
    check(latched.clear_tick.has_value(), "latched: EMP clears within the run");
    if (latched.clear_tick) {
        check(*latched.clear_tick > 702U, "latched: the EMP is still on at the poll that latches the press");
        check(latched.boost_start == latched.clear_tick,
              "latched: boost starts on the first tick after EMP clears (deferred edge)");
    }
    check(latched.charge_at_boost == 0U && latched.charge_after == 0U,
          "latched: one Nitro charge is spent, at the activation");

    // released: the press ends at 704, so the latch at 708 is 0 and the press is gone before the clear.
    const Outcome released = run_case(true, 700U, 704U);
    std::cout << "released: hit=" << show(released.hit_tick) << " clear=" << show(released.clear_tick)
              << " boost=" << show(released.boost_start) << " charge_after=" << released.charge_after
              << '\n';
    check(released.hit_tick.has_value() && released.clear_tick.has_value(),
          "released: EMP window exists");
    check(!released.boost_start.has_value(), "released: a press released before the clear does not fire");
    check(released.charge_after == 1U, "released: the charge is kept");

    // no_emp: no P1 fire, so the press fires at its own poll (702), with no deferral.
    const Outcome no_emp = run_case(false, 700U, kEndTick + 1U);
    std::cout << "no_emp: hit=" << show(no_emp.hit_tick) << " boost=" << show(no_emp.boost_start)
              << " charge_after=" << no_emp.charge_after << '\n';
    check(!no_emp.hit_tick.has_value(), "no_emp: nothing hits P0");
    check(no_emp.boost_start == std::optional<std::uint64_t>(702U),
          "no_emp: the press latched at the poll 702 starts the boost at once");
    check(no_emp.charge_after == 0U, "no_emp: one Nitro charge is spent");

    if (failed == 0) std::cout << "PASS: combat-emp-latched-special\n";
    return failed == 0 ? 0 : 1;
}
