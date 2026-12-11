// QA/TEST-ONLY fixture coverage. The stationary participant is not original
// game behaviour; see fun_qa_stationary_participants.hpp.
//
// The per-update order below mirrors run_native_original_drive_loop: respawn,
// owner projectile update with fixture targets, observe hits, fixture
// destruction, then the session tick. The SDL drive loop itself is not run here.

#include "mcr/simulation/fun_qa_stationary_participants.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

using namespace mcr::simulation;

namespace {

struct DuelOutcome {
    std::size_t fixture_size{};
    std::size_t hits{};
    bool destroyed{};
    std::uint64_t destroyed_tick{};
    int victim_health_at_destruction{};
    std::uint64_t respawn_tick{};
    int victim_health_after_respawn{};
    bool victim_active_after_respawn{};
    int owner_score{};
    int combat_0_1{};
    bool finished{};
    bool ready{};
    std::vector<FunStanding> standings;
    bool reset_restores_target{};
};

// Owner pose copied from the natural Laser duel regression (world 41 capture);
// the fixture target is placed 2.0 m straight ahead of it on the flat test world.
DuelOutcome run_duel(std::int32_t weapon_id, FunRefillSlot slot, std::size_t count,
                     int score_limit, std::uint64_t max_ticks, double first_distance = 2.0) {
    const auto flat_world = CourseCollisionWorld::from_triangles(
        {{3.0, -4.0, 0.0}, {7.0, -4.0, 0.0}, {7.0, 0.0, 0.0}, {3.0, 0.0, 0.0}},
        {{{0, 1, 2}, {-1, -1, 1}, 0, 0, 0, 0, 0},
         {{0, 2, 3}, {0, -1, -1}, 0, 0, 0, 0, 0}});
    const auto params = OriginalVehicleParameters::from_model_index(0U, 0U, 0U, 0U);
    OriginalVehicleState owner{};
    owner.car_active = true;
    owner.max_health = owner.current_health = 60;
    owner.face_id = 0;
    owner.pos_x = 5.360;
    owner.pos_y = -2.677;
    owner.pos_z = 0.0;
    owner.forward_x = -0.906;
    owner.forward_y = 0.423;
    owner.yaw = std::atan2(owner.forward_y, owner.forward_x);

    FunQaStationaryParticipants fixture(flat_world, owner, params, count, first_distance);
    const std::size_t participants = 1U + fixture.size();
    FunModeSession session({FunMode::deathmatch, FunLimitKind::score, score_limit, participants});
    FunCombatAttribution combat(participants);
    FunFrontProjectileWorld projectiles(flat_world);
    projectiles.reset({weapon_id, -1, -1});
    FunRefillState owner_ammo{};
    owner_ammo.front[0] = slot;
    const float owner_extent = 0.09F;

    DuelOutcome out{};
    out.fixture_size = fixture.size();
    for (std::uint64_t tick = 0; tick < max_ticks && !session.ready_for_results(); ++tick) {
        fixture.pre_step(combat);
        if (out.destroyed && !out.respawn_tick && fixture.car(0).car_active) {
            out.respawn_tick = tick;
            out.victim_health_after_respawn = fixture.car(0).current_health;
            out.victim_active_after_respawn = fixture.car(0).car_active;
        }
        // Trigger pull every 40 updates, enough to fire both owner slots.
        const bool pulse = tick % 40U == 0U;
        projectiles.update(owner, params, owner_extent, owner_ammo,
                           {pulse, false, false}, {pulse, false, false}, fixture.targets());
        combat.observe(projectiles.hits());
        out.hits += projectiles.hits().size();
        if (fixture.post_step(session, combat) > 0U && !out.destroyed) {
            out.destroyed = true;
            out.destroyed_tick = tick;
            out.victim_health_at_destruction = fixture.car(0).current_health;
        }
        session.tick();
    }
    out.owner_score = session.score(0);
    out.combat_0_1 = count > 0U ? session.combat_result(0, 1) : 0;
    out.finished = session.finished();
    out.ready = session.ready_for_results();
    out.standings = session.standings();
    // Reset restores the fixture health, candidates and attribution.
    fixture.reset();
    combat.reset();
    out.reset_restores_target = count == 0U || (fixture.car(0).car_active &&
        fixture.car(0).current_health == 60 && fixture.targets().size() == count &&
        !combat.source(1U).has_value() && fixture.car(0).pos_x == owner.pos_x + 2.0 * owner.forward_x);
    return out;
}

} // namespace

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) {
            std::cerr << label << "\n";
            ++failures;
        }
    };
    {
        const auto world = CourseCollisionWorld::from_triangles(
            {{-5.0, -5.0, 0.0}, {5.0, -5.0, 0.0}, {5.0, 5.0, 0.0}, {-5.0, 5.0, 0.0}},
            {{{0, 1, 2}, {-1, -1, 1}, 0, 0, 0, 0, 0},
             {{0, 2, 3}, {0, -1, -1}, 0, 0, 0, 0, 0}});
        auto params = OriginalVehicleParameters::from_model_index(0U, 0U, 0U, 0U);
        params.low_health_emitter_local = std::array<float, 3>{-0.06F, 0.0F, 0.05F};
        OriginalVehicleState owner{};
        owner.car_active = true;
        owner.forward_x = 1.0; owner.forward_y = 0.0; owner.face_id = 0;
        FunQaStationaryParticipants fixture(world, owner, params, 1U, 1.0, true);
        auto expected = fixture.car(0);
        std::uint8_t protection = 0;
        check(step_original_vehicle(expected, {}, params, world, nullptr, nullptr, true, &protection),
              "reference fixture physics step succeeds");
        FunCombatAttribution attribution(2);
        fixture.pre_step(attribution);
        // pre_step runs the motion only; the loop's contact_step follows the car-to-car pass.
        check(fixture.car(0).tick + 1 == expected.tick,
              "opt-in target's pre_step runs the motion half (the tick advances in the contact)");
        fixture.contact_step();
        const auto& actual = fixture.car(0);
        check(actual.tick == expected.tick && actual.pos_x == expected.pos_x &&
              actual.pos_y == expected.pos_y && actual.pos_z == expected.pos_z &&
              actual.low_health_emitter_source == expected.low_health_emitter_source &&
              actual.low_health_emitter_history_size == 1,
              "opt-in target runs the production physics across pre_step and contact_step and publishes the pre-contact source");
    }

    {
        const auto world = CourseCollisionWorld::from_triangles({}, {});
        auto params = OriginalVehicleParameters::from_model_index(0U, 0, 0, 0);
        params.low_health_emitter_local = std::array<float, 3U>{-0.06F, 0.0F, 0.05F};
        OriginalVehicleState owner{};
        owner.car_active = true; owner.max_health = owner.current_health = 60;
        FunQaStationaryParticipants fixture(world, owner, params, 1U, 0.9);
        FunModeSession session({FunMode::deathmatch, FunLimitKind::score, 5, 2});
        FunCombatAttribution combat(2);
        std::uint32_t rng = 0xa2974c77U;
        for (int i = 0; i < 24; ++i) fixture.pre_step(combat);
        check(fixture.car(0).low_health_emitter_history_size == 24U,
              "stationary visual fixture retains emitter history");
        fixture.targets()[0].car->current_health = 20;
        fixture.post_step(session, combat, &rng);
        fixture.pre_step(combat);
        fixture.post_step(session, combat, &rng);
        check(fixture.low_health(0).particles()[0].active && fixture.low_health(0).particles()[0].velocity_known,
              "stationary visual fixture exposes the original-seeded plume ring");
        fixture.reset();
        check(fixture.car(0).low_health_emitter_history_size == 0U && !fixture.low_health(0).particles()[0].active,
              "fixture reset clears presentation history and ring");
    }
    {
        // Laser (ID 4): twin 20-damage beams. Two pulls take the fixture 60 -> 20 -> -20.
        const auto laser = run_duel(4, {3U, 1U, 3U}, 1U, 1, 6000U);
        check(laser.fixture_size == 1U && laser.hits >= 2U,
              "Laser duel: owner hits the stationary participant through the fixture targets");
        check(laser.destroyed && laser.victim_health_at_destruction < 0,
              "Laser duel: participant 1 is destroyed by owner damage");
        check(laser.owner_score == 1 && laser.combat_0_1 == 1,
              "Laser duel: owner is credited one elimination and one score point");
        check(laser.respawn_tick == laser.destroyed_tick + 120U,
              "Laser duel: participant 1 respawns 120 updates after destruction");
        check(laser.victim_active_after_respawn && laser.victim_health_after_respawn == 60,
              "Laser duel: respawned participant 1 has full health");
        check(laser.finished && laser.ready,
              "Laser duel: score limit 1 finishes the match and reaches results");
        check(laser.reset_restores_target,
              "Laser duel: reset restores fixture health, candidates and attribution");
        check(laser.standings.size() == 2U &&
              laser.standings[0].participant == 0U && laser.standings[0].rank == 1U &&
              laser.standings[0].score == 1 && laser.standings[0].eliminations == 1 &&
              laser.standings[1].participant == 1U && laser.standings[1].rank == 2U &&
              laser.standings[1].score == 0 && laser.standings[1].self_destructions == 0,
              "Laser duel: standings rank the owner first with one elimination");
    }
    {
        const auto close = run_duel(4, {3U, 1U, 3U}, 1U, 1, 6000U, 0.9);
        check(close.destroyed && close.owner_score == 1 && close.respawn_tick == close.destroyed_tick + 120U,
              "nearby visual fixture still receives Laser hits and respawns");
    }
    {
        // Missile (ID 3): 40-damage hits. Two shots take the fixture 60 -> 20 -> -20.
        const auto missile = run_duel(3, {2U, 1U, 2U}, 1U, 1, 6000U);
        check(missile.destroyed && missile.owner_score == 1 && missile.combat_0_1 == 1,
              "Missile duel: owner destroys participant 1 and is credited one elimination");
        check(missile.respawn_tick == missile.destroyed_tick + 120U &&
              missile.victim_health_after_respawn == 60,
              "Missile duel: participant 1 respawns 120 updates later at full health");
        check(missile.finished && missile.ready && missile.standings.size() == 2U &&
              missile.standings[0].participant == 0U && missile.standings[0].score == 1,
              "Missile duel: limit finish produces standings with the owner first");
    }
    {
        // Control: with no fixture the session stays solo, so the same weapon
        // produces no target hits, no destruction and a single standings row.
        const auto solo = run_duel(4, {3U, 1U, 3U}, 0U, 1, 400U);
        check(solo.fixture_size == 0U && solo.hits == 0U && !solo.destroyed &&
              solo.owner_score == 0 && !solo.finished,
              "solo control: no fixture means no target hits or elimination");
        check(solo.standings.size() == 1U && solo.standings[0].rank == 1U,
              "solo control: standings keep one row");
    }
    {
        // QA-only drop (MCR_QA_FUN_TARGET_DROP): the Original laser target is prepared at
        // z = 0.04 m and falls under the vehicle physics (mcr13-r5-laser-original-a,
        // fun_duel_pose.bin rows 499 to 517): z(n) = 0.04 - (0.04 / 192) * n(n+1) / 2.
        // Touchdown (row 518) is not asserted here: the flat test world does not clamp
        // at n = 20, while the course run reaches z = 0 at the laser hit.
        const auto world = CourseCollisionWorld::from_triangles(
            {{-5.0, -5.0, 0.0}, {5.0, -5.0, 0.0}, {5.0, 5.0, 0.0}, {-5.0, 5.0, 0.0}},
            {{{0, 1, 2}, {-1, -1, 1}, 0, 0, 0, 0, 0},
             {{0, 2, 3}, {0, -1, -1}, 0, 0, 0, 0, 0}});
        const auto params = OriginalVehicleParameters::from_model_index(0U, 0U, 0U, 0U);
        OriginalVehicleState owner{};
        owner.car_active = true;
        owner.max_health = owner.current_health = 60;
        owner.forward_x = 0.0; owner.forward_y = 1.0; owner.face_id = 0;
        owner.yaw = std::atan2(owner.forward_y, owner.forward_x);
        FunQaStationaryParticipants fixture(world, owner, params, 1U, 0.9, true);
        fixture.prepare_original_drop_height(0.04);
        FunCombatAttribution attribution(2);
        double worst = 0.0;
        for (int n = 1; n <= 19; ++n) {
            fixture.pre_step(attribution);
            fixture.contact_step();
            const double expected = 0.04 - (0.04 / 192.0) * n * (n + 1) / 2.0;
            worst = std::max(worst, std::abs(fixture.car(0).pos_z - expected));
        }
        check(worst < 1e-6, "QA target drop follows the Original fall track over ticks 1 to 19");
    }
    if (failures != 0) {
        std::cerr << failures << " fun QA stationary participant check(s) failed\n";
        return 1;
    }
    std::cout << "fun QA stationary participant tests passed\n";
    return 0;
}
