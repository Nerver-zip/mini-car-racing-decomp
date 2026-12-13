// Low-health latch (original +0xa14) and the Armor Up pickup (definition 9).
// Evidence: analysis/evidence/MCR-13-EQUIPMENT-CAPACITY.md, FUN_0040b460 0x40b4c8..0x40b802,
// pickup branch 0x410034..0x410081. Deterministic.

#include "mcr/simulation/fun_low_health_latch.hpp"
#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/fun_course_object_rng.hpp"
#include "mcr/simulation/fun_low_health_particle_position.hpp"

#include <bit>
#include "mcr/simulation/fun_refill_world.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"

#include <cstdio>

namespace {

using mcr::simulation::FunLowHealthLatch;
using mcr::simulation::OriginalVehicleState;

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

void test_course_object_cosmetic_draws() {
    const std::array<mcr::simulation::CourseHazard, 7> hazards{{
        {0}, {1}, {2}, {3}, {4}, {5}, {6}
    }};
    std::uint32_t rng = 0U;
    check(mcr::simulation::advance_original_course_object_rng(hazards, 10U, rng),
          "course objects fit into the original pool");
    check(rng == 0x098520c4U, "four supported course records consume four cosmetic draws");
    const auto before = rng;
    check(!mcr::simulation::advance_original_course_object_rng(hazards, 597U, rng) && rng == before,
          "unreconstructed saturated pool leaves cosmetic stream untouched");
    const std::array<mcr::simulation::CourseHazard, 3> world41{{{5}, {5}, {5}}};
    rng = 0U;
    check(mcr::simulation::advance_original_course_object_rng(world41, 22U, rng) && rng == 0xd2f65b55U,
          "three world-41 static objects reach captured original pre-impact state");
}

void test_emitter_history_advances_with_physics() {
    const auto world = mcr::simulation::CourseCollisionWorld::from_triangles({}, {});
    mcr::simulation::OriginalVehicleState state;
    mcr::simulation::OriginalVehicleParameters params;
    params.low_health_emitter_local = std::array<float, 3>{-0.06F, 0.0F, 0.05F};
    check(mcr::simulation::step_original_vehicle(state, {}, params, world), "first emitter physics step");
    check(state.low_health_emitter_source.has_value() && state.low_health_emitter_history_size == 1,
          "movement publishes the first emitter source");
    const auto first = state.low_health_emitter_history[0];
    state.pos_x += 0.5;
    check(mcr::simulation::step_original_vehicle(state, {}, params, world), "second emitter physics step");
    check(state.low_health_emitter_history_size == 2 && state.low_health_emitter_history[1] == first &&
          state.low_health_emitter_history[0] == *state.low_health_emitter_source,
          "emitter history retains the prior movement source");
}

void test_captured_attached_impact_position() {
    // r115 tick 600: original car rotation and model-centered anchor, with
    // both local and transformed effect positions from the scene dump.
    OriginalVehicleState car{};
    car.pos_x = 5.482646; car.pos_y = -1.539214; car.pos_z = 0.0;
    car.forward_x = -2.0510342851735343e-10; car.forward_y = 1.0;
    car.yaw = 1.570796327;
    const auto result = mcr::simulation::original_attached_effect_position(
        car, 0.04643847793340683F,
        {std::bit_cast<float>(0xbd8c8fc6U), std::bit_cast<float>(0x3cf5c200U),
         std::bit_cast<float>(0x3d23d70aU)});
    check(std::bit_cast<std::uint32_t>(result[0]) == 0x40ae7c14U &&
          std::bit_cast<std::uint32_t>(result[1]) == 0xbfd3bfa5U &&
          std::bit_cast<std::uint32_t>(result[2]) == 0x3d23d70aU,
          "captured original attached impact position");
}

void test_inactive_attachment_origin() {
    // V14. CPU 2 was last rendered at 2980 and destroyed at 2993.
    // Both slot-16 records retain this origin at 3000, 3020 and 3040.
    OriginalVehicleState car{};
    car.car_active = false;
    car.movement_rotation = mcr::simulation::original_vehicle_rotation_matrix(1.3392051922998132, 0, 0);
    const std::array<double, 3> last{-0.18337969481945038, -1.682786464691162, 0};
    const auto first = mcr::simulation::original_attached_effect_position(
        car, 0, {-0.095469475F, 0.039891496F, 0.04F}, &last);
    const auto second = mcr::simulation::original_attached_effect_position(
        car, 0, {-0.11669123F, -0.016556527F, 0.04F}, &last);
    check(first == std::array{-0.24411896F, -1.766551F, 0.04F} &&
          second == std::array{-0.19404891F, -1.8001624F, 0.04F},
          "inactive effects use the saved movement rotation and last rendered origin");
    car.car_active = true;
    car.pos_x = 2;
    check(mcr::simulation::original_attached_effect_position(car, 0, {}, &last) ==
              std::array{2.F, 0.F, 0.F}, "active effect refreshes the origin");
}

void test_captured_emitter_source() {
    // r121 tick 518, before the contact pass changes the vehicle's Z.
    mcr::simulation::OriginalVehicleState state;
    state.pos_x = std::bit_cast<double>(0x4015ee3ac0c62e4dULL);
    state.pos_y = std::bit_cast<double>(0xbff8a09edbf8b9bbULL);
    state.pos_z = std::bit_cast<double>(0xbf6eb852da740db4ULL);
    state.yaw = std::bit_cast<double>(0x3ff921fb54524550ULL);
    state.pitch = std::bit_cast<double>(0x3fb319d368000000ULL);
    state.roll = std::bit_cast<double>(0x8000000000000000ULL);
    const auto result = mcr::simulation::original_low_health_emitter_source(state,
        {std::bit_cast<float>(0xbd7fcb44U), 0.0F, 0.05F});
    check(std::bit_cast<std::uint32_t>(result[0]) == 0x40af71d6U &&
          std::bit_cast<std::uint32_t>(result[1]) == 0xbfcd77c1U &&
          std::bit_cast<std::uint32_t>(result[2]) == 0x3d29cd69U,
          "captured pre-contact original emitter source");
}

void test_captured_particle_positions() {
    // Original r119: frames 520, 560 and 600; adjacent history entries,
    // particle velocities and outputs retained as exact float32 bit patterns.
    const auto vec = [](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        return std::array<float, 3>{std::bit_cast<float>(a), std::bit_cast<float>(b), std::bit_cast<float>(c)};
    };
    struct Sample { int age, index; std::array<float, 3> velocity, first, second, expected; };
    const std::array samples{
        Sample{2, 0, vec(0xbcc5b333U,0xbd2cd159U,0x3e4ccccdU), vec(0x40af71d6U,0xbfcd09bcU,0x3d53df45U), vec(0x40af71d6U,0xbfcd0351U,0x3d51440aU), vec(0x40af6e8aU,0xbfcd1b1aU,0x3d5f3848U)},
        Sample{42, 18, vec(0xbcc5b333U,0xbd2cd159U,0x3e4ccccdU), vec(0x40af71d6U,0xbfcd0351U,0x3d4bf259U), vec(0x40af71d6U,0xbfcd0351U,0x3d4bf259U), vec(0x40af2ca4U,0xbfcee735U,0x3df55556U)},
        Sample{50, 22, vec(0x3da71c9dU,0x3ce33a0dU,0x3e4ccccdU), vec(0x40af71d6U,0xbfcd0351U,0x3d4bf259U), vec(0x40af71d6U,0xbfcd0351U,0x3d4bf259U), vec(0x40b0885bU,0xbfcb889bU,0x3e0851ecU)}
    };
    for (const auto& sample : samples) {
        std::array<std::array<float, 3>, 24> history{};
        history[sample.index] = sample.first; history[sample.index + 1] = sample.second;
        const auto result = mcr::simulation::original_low_health_particle_position(
            static_cast<std::int16_t>(sample.age), 120, 13, {}, sample.velocity, history);
        check(result && result->position == sample.expected && result->frame == sample.age / 4,
              "captured original particle position and animation frame");
    }
    std::array<std::array<float, 3>, 24> history{};
    check(!mcr::simulation::original_low_health_particle_position(52, 120, 13, {}, {}, history),
          "expired particle has no position");
}

void test_set_below_thirty_only() {
    FunLowHealthLatch latch;
    check(!latch.tick(30, true) && !latch.latched(), "health 30 does not latch (strictly below 30)");
    check(!latch.latched(), "latch stays clear at health 30");
    latch.tick(29, true);
    check(latch.latched(), "health 29 sets the latch");
    latch.tick(80, true);
    check(latch.latched(), "a latch stays set after health recovers until cleared");
}

void test_presentation_only_while_alive_and_latched() {
    FunLowHealthLatch latch;
    check(!latch.tick(10, true), "the presentation branch first runs one tick after the set");
    check(latch.tick(10, true), "a latched, alive car runs the presentation branch");
    check(!latch.tick(10, false), "a dead car never runs the presentation branch");
}

void test_captured_cosmetic_draw_schedule() {
    // mcr13-r50-low-health-rng-a: the sixth hit crosses 30 at tick 630.
    FunLowHealthLatch latch;
    std::uint32_t rng = 0xa8d2826bU;
    check(!latch.tick(24, true, &rng) && rng == 0xa8d2826bU,
          "the low-health latch sets without a draw on the crossing tick");
    for (unsigned tick = 631U; tick <= 653U; ++tick) {
        const auto before = rng;
        latch.tick(24, true, &rng);
        const bool expected_draws = (tick - 631U) % 4U == 0U;
        check((rng != before) == expected_draws, "two cosmetic draws occur every fourth tick");
    }
    check(rng == 0xd1f05dc7U, "twelve captured low-health draws reach the original pre-impact state");
    const auto draw = mcr::simulation::next_fun_cosmetic_random(rng);
    check(draw == 31891U && rng == 0x7c93616eU,
          "the next impact draw matches the original tick-654 state");
}

void test_captured_particle_ring_lifecycle() {
    // r119: P1 crosses the threshold at tick 518; these two draws seed
    // particle slot 0 and the original finalizer increments its age to 1.
    FunLowHealthLatch latch;
    std::uint32_t rng = 0xa2974c77U;
    latch.tick(20, true, &rng);
    latch.tick(20, true, &rng);
    const auto& first = latch.particles()[0];
    check(first.active && first.velocity_known && first.age == 1 && latch.particle_cursor() == 1,
          "captured first plume particle is emitted and aged");
    check(std::bit_cast<std::uint32_t>(first.velocity[0]) == 0xbcc5b333U &&
          std::bit_cast<std::uint32_t>(first.velocity[1]) == 0xbd2cd159U &&
          std::bit_cast<std::uint32_t>(first.velocity[2]) == 0x3e4ccccdU,
          "captured original plume velocity and float rounding");
    check(rng == 0x20ad96a9U, "plume emission consumes exactly two shared cosmetic draws");
    for (int tick = 520; tick <= 595; ++tick) latch.tick(20, true, &rng);
    check(latch.particle_cursor() == 20 && latch.presentation_countdown() == 3,
          "captured twenty emissions occur at four-tick intervals");
    for (int tick = 596; tick <= 629; ++tick) latch.tick(-20, false, &rng);
    std::size_t active = 0;
    for (const auto& particle : latch.particles()) active += particle.active;
    check(active == 5 && latch.particle_cursor() == 20,
          "particles age after destruction without further emission");
    FunLowHealthLatch unseeded;
    unseeded.tick(20, true); unseeded.tick(20, true, nullptr, 3U);
    check(unseeded.particles()[0].layer == 3U, "particle preserves emission layer");
    check(unseeded.particles()[0].active && !unseeded.particles()[0].velocity_known,
          "missing cosmetic RNG does not invent a particle velocity");
}

void test_dead_car_refresh_quirk() {
    // 0x40b7d7 clears the latch and then falls into the set test (0x40b7ef), so a
    // destroyed car (health < 0) is latched again in the same tick.
    FunLowHealthLatch latch;
    latch.tick(10, true);
    latch.tick(-20, false);
    check(latch.latched(), "a dead car with health below 30 is latched again");
    latch.tick(80, false);
    check(!latch.latched(), "a dead car with health >= 30 is unlatched");
}

void test_respawn_clear() {
    FunLowHealthLatch latch;
    latch.tick(-20, false);
    latch.clear();  // activation path FUN_0040ab00 (0x40ab56)
    check(!latch.latched(), "respawn clears the latch");
}

void test_armor_up_pickup_restores_and_clears() {
    OriginalVehicleState car;
    auto& latch = car.low_health;
    latch.tick(12, true);
    car.max_health = 60;
    car.current_health = 12;
    mcr::simulation::fun_armor_up_pickup(car);
    check(car.current_health == 60, "Armor Up sets health to the upgraded maximum");
    check(!latch.latched(), "Armor Up clears the low-health latch");

    // Armor Up does not compare with the current health: full health is restored
    // from any value, and the pickup still clears the latch.
    car.current_health = 59;
    latch.tick(59, true);
    mcr::simulation::fun_armor_up_pickup(car);
    check(car.current_health == 60 && !latch.latched(), "Armor Up at near-full health restores fully");
}

// Armor Up through FunRefillWorld::collect. The definition-9 object is created with
// replace() (the only definition-9 producer besides the initial pool), then the car is
// placed on it. Returns the health after collection.
struct ArmorFixture {
    mcr::simulation::CourseCollisionWorld course = mcr::simulation::CourseCollisionWorld::from_triangles(
        {{0, 0, 0}, {2, 0, 0}, {0, 2, 0}}, {{{0, 1, 2}, {-1, -1, -1}, 0, 0, 7, 0, 0}});
};

void test_armor_up_collect_with_latch() {
    using mcr::simulation::FunRefillState;
    using mcr::simulation::FunRefillWorld;
    using mcr::simulation::OriginalVehicleParameters;
    ArmorFixture fx;
    FunRefillWorld world(fx.course);
    std::uint32_t rng = 7U;
    world.initialize(0U, {}, rng);
    OriginalVehicleState placer;
    (void)world.replace(placer, FunRefillWorld::Collected{1U, 0U, {}, {}}, rng);
    check(world.objects().size() == 1U && world.objects()[0].definition == 9U,
          "fixture: one definition-9 (Armor Up) object");
    const auto p = world.objects()[0].placement.position;

    // Latched car (health 12 < 30), standing on the pickup.
    OriginalVehicleState car;
    auto& latch = car.low_health;
    latch.tick(12, true);
    car.pos_x = p.x;
    car.pos_y = p.y;
    car.pos_z = p.z;
    car.max_health = 80;
    car.current_health = 12;
    OriginalVehicleParameters params;
    FunRefillState equipment{};
    const auto collected = world.collect(car, params, equipment);
    check(collected.armor == 1U && collected.ammo == 0U && world.objects().empty(),
          "collect takes the Armor Up object on contact");
    check(collected.contacts.size() == 1U && collected.contacts[0].definition == 9U &&
              collected.contacts[0].placement.position.x == p.x &&
              collected.contacts[0].placement.position.y == p.y,
          "collect retains the actual armor pickup position for its cue");
    check(car.current_health == car.max_health, "collect with latch restores health to the maximum");
    check(!latch.latched(), "collect with latch clears the low-health latch");

    // Repair also works before the first smoke update.
    FunRefillWorld plain(fx.course);
    std::uint32_t rng2 = 7U;
    plain.initialize(0U, {}, rng2);
    (void)plain.replace(placer, FunRefillWorld::Collected{1U, 0U, {}, {}}, rng2);
    const auto q = plain.objects()[0].placement.position;
    OriginalVehicleState plain_car;
    plain_car.pos_x = q.x;
    plain_car.pos_y = q.y;
    plain_car.pos_z = q.z;
    plain_car.max_health = 80;
    plain_car.current_health = 12;
    FunRefillState plain_equipment{};
    (void)plain.collect(plain_car, params, plain_equipment);
    check(plain_car.current_health == 80, "collect before the first smoke update still restores health");
}

void test_replacement_avoids_every_participant() {
    using mcr::formats::AsphaltDuellCoursePoint;
    using mcr::simulation::FunRefillWorld;
    ArmorFixture fx;
    std::uint32_t candidate_rng = 7U;
    const auto first = mcr::simulation::place_fun_refill(fx.course, {}, candidate_rng);
    check(first.has_value(), "fixture: first pickup candidate exists");
    if (!first) return;

    const std::array<AsphaltDuellCoursePoint, 2U> cars{{{100.0F, 100.0F, 0.0F}, first->position}};
    std::uint32_t expected_rng = 7U;
    const auto expected = mcr::simulation::place_fun_refill(fx.course, cars, expected_rng);
    check(expected.has_value() && expected_rng != candidate_rng,
          "a second participant on the first candidate causes a retry");
    if (!expected) return;

    FunRefillWorld world(fx.course);
    std::uint32_t actual_rng = 7U;
    const auto spawned = world.replace(cars, FunRefillWorld::Collected{0U, 1U, {}, {}}, actual_rng);
    check(spawned.size() == 1U && actual_rng == expected_rng &&
              spawned[0].position.x == expected->position.x &&
              spawned[0].position.y == expected->position.y,
          "replacement uses all participant positions and preserves retry RNG order");
}

void test_multiple_participants_collect() {
    using namespace mcr::simulation;
    ArmorFixture fx;
    FunRefillWorld world(fx.course);
    FunInitialPickup armor{{{1.0F, 1.0F, 0.0F}, 0U, 0}, 9U};
    FunInitialPickup ammo{{{0.0F, 0.0F, 0.0F}, 0U, 0}, 10U};
    world.probe_set_objects({armor, ammo});
    OriginalVehicleState owner, second, third;
    owner.pos_x = owner.pos_y = 0.0;
    second.pos_x = second.pos_y = 1.0;
    third.pos_x = third.pos_y = 1.0;
    second.max_health = third.max_health = 60;
    second.current_health = third.current_health = 10;
    OriginalVehicleParameters params;
    FunRefillState owner_equipment{}, second_equipment{}, third_equipment{};
    owner_equipment.front[0] = {2U, 3U, 0U};
    second.step_damage_smoke(nullptr);
    third.step_damage_smoke(nullptr);
    std::array<FunRefillWorld::Target, 3U> targets{{
        {0U, owner, params, owner_equipment},
        {1U, second, params, second_equipment},
        {2U, third, params, third_equipment},
    }};
    const auto collected = world.collect(targets);
    check(collected.ammo == 1U && collected.armor == 1U && world.objects().empty(),
          "multiple participants consume their contacted pickups once");
    check(collected.participants == std::vector<std::uint8_t>({0U, 1U}) &&
              collected.contacts[0].definition == 10U && collected.contacts[1].definition == 9U,
          "pickup contacts follow participant order even when object order differs");
    check(owner_equipment.front[0].remaining == 6U && second.current_health == 60 &&
              !second.low_health.latched(), "each pickup updates its collecting participant");
    check(third.current_health == 10 && third.low_health.latched(),
          "a shared pickup cannot also be consumed by a later participant");
}

void test_pickup_bucket_order() {
    using namespace mcr::simulation;
    ArmorFixture fx;
    FunRefillWorld world(fx.course);
    // The two negative-X objects share the lower bucket. Creation order is
    // A, B, C; the original's bucket/head traversal visits C, A, B.
    world.probe_set_objects({
        {{{-0.01F, 0.0F, 0.0F}, 0U, 0}, 10U},
        {{{0.01F, 0.0F, 0.0F}, 0U, 0}, 9U},
        {{{-0.02F, 0.0F, 0.0F}, 0U, 0}, 9U},
    });
    OriginalVehicleState car;
    OriginalVehicleParameters params;
    FunRefillState equipment{};
    const auto result = world.collect(car, params, equipment);
    check(result.contacts.size() == 3U, "three overlapping pickups are consumed");
    if (result.contacts.size() == 3U)
        check(result.contacts[0].placement.position.x == -0.02F &&
                  result.contacts[1].placement.position.x == -0.01F &&
                  result.contacts[2].placement.position.x == 0.01F,
              "pickup dispatch walks lower bucket first and newest first within a bucket");
}

void test_mixed_pickup_mine_order() {
    using namespace mcr::simulation;
    ArmorFixture fx;
    const auto run = [&](bool pickup_is_newer) {
        FunObjectClock clock;
        FunRearMineWorld rear(fx.course.world_half_extent(), nullptr, &clock);
        FunRefillWorld pickups(fx.course, &clock);
        OriginalVehicleState owner{}, victim{};
        owner.car_active = victim.car_active = true;
        victim.current_health = 20;
        victim.max_health = 60;
        OriginalVehicleParameters params{};
        FunRefillState owner_gear{}, victim_gear{};
        owner_gear.rear_remaining = 1U;
        const auto add_pickup = [&] {
            pickups.probe_set_objects({{{{0.0F, 0.0F, 0.0F}, 0U, 0}, 9U}});
        };
        if (!pickup_is_newer) add_pickup();
        auto update = rear.deploy(owner, owner_gear, 0U, 0, true);
        if (pickup_is_newer) add_pickup();
        RearContactTarget target{1U, victim, params, victim_gear};
        FunRefillWorld::Collected collected;
        rear.contact_pass(std::span<RearContactTarget>(&target, 1U), update, &pickups, &collected);
        check(update.contacts.size() == 1U && collected.armor == 1U,
              "mixed object pass consumes the mine and pickup once");
        // Ignore the placement cue; verify the two contact cues follow the
        // actual combined object order (Original r77: Armor Up then mine).
        update.mine_created = false;
        CombatCueLog cues;
        emit_rear_cues(&cues, update, std::nullopt, {}, 520U);
        using mcr::audio::CombatCue;
        check(cues.events().size() == 2U &&
                  cues.events()[0].cue == (pickup_is_newer ? CombatCue::armor_pickup : CombatCue::rear_explode) &&
                  cues.events()[1].cue == (pickup_is_newer ? CombatCue::rear_explode : CombatCue::armor_pickup),
              "mixed pickup and mine audio follows contact dispatch order");
        // Replacement is emitted by the later refill callback, not replayed
        // as a second collection cue.
        const auto replacement = collected.contacts[0].placement;
        emit_refill_cues(&cues, {}, std::span<const FunRefillPlacement>(&replacement, 1U), 520U);
        if (pickup_is_newer && cues.events().size() == 3U) {
            const auto* first = mcr::audio::find_combat_cue(cues.events()[0].cue);
            const auto* second = mcr::audio::find_combat_cue(cues.events()[1].cue);
            const auto* third = mcr::audio::find_combat_cue(cues.events()[2].cue);
            check(first && second && third && first->sound_id == 420U &&
                      second->sound_id == 409U && third->sound_id == 423U,
                  "mixed contact and replacement cue keys match captured r77 order");
        } else if (pickup_is_newer) {
            check(false, "mixed contact and replacement emit exactly three cues");
        }
        return victim.current_health;
    };
    check(run(true) == 30, "newer armor pickup resolves before the mine, matching round 77");
    check(run(false) == 60, "newer mine resolves before the older armor pickup");

    // An older pickup in the lower bucket still precedes a newer mine in
    // the higher bucket; bucket precedence overrides creation chronology.
    FunObjectClock clock;
    FunRearMineWorld rear(fx.course.world_half_extent(), nullptr, &clock);
    FunRefillWorld pickups(fx.course, &clock);
    pickups.probe_set_objects({{{{-0.01F, 0.0F, 0.0F}, 0U, 0}, 9U}});
    OriginalVehicleState owner{}, victim{};
    owner.car_active = victim.car_active = true;
    owner.pos_x = 0.01;
    victim.current_health = 20;
    victim.max_health = 60;
    OriginalVehicleParameters params{};
    FunRefillState owner_gear{}, victim_gear{};
    owner_gear.rear_remaining = 1U;
    auto update = rear.deploy(owner, owner_gear, 0U, 0, true);
    RearContactTarget target{1U, victim, params, victim_gear};
    FunRefillWorld::Collected collected;
    rear.contact_pass(std::span<RearContactTarget>(&target, 1U), update, &pickups, &collected);
    check(victim.current_health == 30 && collected.armor == 1U && update.contacts.size() == 1U,
          "lower pickup bucket precedes the newer mine in the adjacent bucket");
}

void test_mixed_pickup_rear_shared_pool() {
    using namespace mcr::simulation;
    ArmorFixture fx;
    FunObjectClock clock;
    FunRearMineWorld rear(fx.course.world_half_extent(), nullptr, &clock);
    FunRefillWorld pickups(fx.course, &clock);
    pickups.probe_set_objects({{{{0.0F, 0.0F, 0.0F}, 0U, 0}, 9U},
                               {{{0.0F, 0.0F, 0.0F}, 0U, 0}, 10U}});
    OriginalVehicleState owner{};
    owner.car_active = true;
    FunRefillState equipment{};
    equipment.rear_remaining = 700U;
    // r207: original allocator fills slots 0/1 with pickups and slot 5 with oil.
    for (std::size_t slot = 2U; slot < 600U; ++slot) {
        const auto update = rear.deploy(owner, equipment, 0U, slot == 5U ? 1 : 0, true);
        check(update.mine_created && rear.mines().back().slot == slot, "mixed pool fills sequential slots");
    }
    auto update = rear.deploy(owner, equipment, 0U, 0, true);
    check(update.object_evicted && rear.mines().back().slot == 5U && pickups.objects().size() == 2U,
          "full mixed pool evicts oil before pickups");
    update = rear.deploy(owner, equipment, 0U, 0, true);
    check(update.object_evicted && rear.mines().back().slot == 0U && pickups.objects().size() == 1U &&
              pickups.objects()[0].definition == 10U,
          "full mixed pool evicts first Armor Up when no oil or glue remains");
    std::uint32_t rng = 7U;
    FunRefillWorld::Collected ammo{}; ammo.ammo = 1U;
    check(pickups.replace(owner, ammo, rng).size() == 1U && pickups.objects().size() == 2U &&
              pickups.objects().back().pool_slot == 0U && clock.pool.active_count() == 600U,
          "Ammo Up allocation evicts the new mine in slot zero");
    FunRefillWorld::Collected armor{}; armor.armor = 1U;
    check(pickups.replace(owner, armor, rng).size() == 1U && pickups.objects().size() == 2U &&
              pickups.objects().back().pool_slot == 0U && pickups.objects().back().definition == 9U,
          "Armor Up allocation evicts Ammo Up in slot zero");
    // A stale rear entry must never release the replacement occupant.
    rear.reset();
    check(pickups.objects().size() == 2U, "rear reset preserves replacement pickups");
}

} // namespace

void test_observe_low_health_draws() {
    using namespace mcr::simulation;
    FunLowHealthLatch latch;
    std::uint32_t rng = 17;
    struct Trace { int calls{}; std::uint32_t word{17}; } trace;
    FunCosmeticObserver observer{
        [](void* data, FunCosmeticDraw kind, std::uint32_t before, std::uint32_t result,
           std::uint32_t after) noexcept {
            auto& t = *static_cast<Trace*>(data);
            check(kind == FunCosmeticDraw::low_health && before == t.word,
                  "ordered low health particle draws");
            check(result == next_fun_cosmetic_random(t.word) && after == t.word,
                  "observer retains both states and the returned value");
            ++t.calls;
        }, &trace};
    for (int tick = 616; tick <= 640; ++tick) {
        latch.tick(28, true, &rng, 0, observer);
        check(trace.calls == 2 * ((tick-616+3)/4) && trace.word == rng,
              "both axes at tick 617 and every fourth update");
    }
}

int main() {
    test_observe_low_health_draws();
    test_course_object_cosmetic_draws();
    test_emitter_history_advances_with_physics();
    test_captured_emitter_source();
    test_captured_attached_impact_position();
    test_inactive_attachment_origin();
    test_captured_particle_positions();
    test_set_below_thirty_only();
    test_presentation_only_while_alive_and_latched();
    test_captured_cosmetic_draw_schedule();
    test_captured_particle_ring_lifecycle();
    test_dead_car_refresh_quirk();
    test_respawn_clear();
    test_armor_up_pickup_restores_and_clears();
    test_armor_up_collect_with_latch();
    test_replacement_avoids_every_participant();
    test_multiple_participants_collect();
    test_pickup_bucket_order();
    test_mixed_pickup_mine_order();
    test_mixed_pickup_rear_shared_pool();
    if (failures != 0) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::puts("fun-low-health-latch: all checks passed");
    return 0;
}
