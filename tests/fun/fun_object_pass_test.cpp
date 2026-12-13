// The ground flag inside the shared object pass (MCR-13-REAR-POOL-LIMITS.md, section 21).
// One pass visits a bucket's linked objects newest first (FUN_0040f900 at 0x40f993..0x40fa25),
// so a flag created after a mine in the same bucket is tested first and its key-421 cue
// precedes the mine's impact cue. The carrier is still assigned by update(), as in the
// coordinator, and a staged test is skipped for a tick the pass already evaluated.

#include "mcr/simulation/fun_course_objects.hpp"
#include "mcr/simulation/fun_flag_world.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cmath>
#include <iostream>
#include <optional>
#include <vector>

using namespace mcr::simulation;

namespace {

std::size_t flags_in_pool(const FunObjectClock& clock) {
    std::size_t count = 0;
    for (std::size_t i = 0; i < FunRearObjectPool::capacity; ++i)
        if (clock.pool.is_active(i) && clock.pool.at(i).kind == 11U) ++count;
    return count;
}

void enable_contact_latch_geometry(OriginalVehicleParameters& params) {
    params.aspect_scale = 1.0F;
    OriginalVehicleContactAnchors anchors;
    anchors.local_points = {{{0.2F, 0.1F, 0.0F}, {0.2F, -0.1F, 0.0F},
                            {-0.2F, -0.1F, 0.0F}, {-0.2F, 0.1F, 0.0F}}};
    anchors.longitudinal_field_7d0 = 0.2F;
    anchors.lateral_field_7d8 = 0.1F;
    params.model_contact_anchors = anchors;
}

struct Scenario {
    FunObjectClock clock;
    FunRearMineWorld rear{10.0F, nullptr, &clock};
    FunFlagWorld flag;
    FunModeSession session{{FunMode::capture_flag, FunLimitKind::score, 10, 2}};
    OriginalVehicleState owner{};
    OriginalVehicleState victim{};
    OriginalVehicleParameters params{};
    FunRefillState owner_equipment{};
    FunRefillState victim_equipment{};
    FunRearMineWorld::Update deploy_result{};

    Scenario() : flag({FunObjectiveCandidate{0, 0, 0, {0.0F, 0.0F, 0.0F}, 0}}, std::nullopt, 1U) {
        flag.use_shared_object_clock(&clock);
        owner.car_active = true;
        owner.fun_self_index = 0;
        owner.pos_x = -5.0;
        owner.pos_y = -5.0;
        victim.car_active = true;
        victim.fun_self_index = 1;
        victim.max_health = victim.current_health = 100;
        victim.pos_x = 5.0;
        victim.pos_y = 5.0;
        owner_equipment.rear_remaining = 700U;
        victim_equipment.rear_remaining = 0U;
        // A non-owner mine: the owner deploys it at its own pose; the victim later stands on it.
        deploy_result = rear.deploy(owner, owner_equipment, 0U, 0, true);
        // The mine lies behind the owner, so move the owner away before any flag placement can
        // contact it there.
        owner.pos_x = 9.0;
        owner.pos_y = -9.0;
    }

    // Places the flag exactly where the mine lies (same bucket, created later), then sets the
    // victim on that spot for the pass. The owner and victim start far from the placement.
    void place_flag_on_mine() {
        const auto& mine = rear.mines().back();
        flag = FunFlagWorld({FunObjectiveCandidate{0, 0, 0, {mine.x, mine.y, mine.z}, 0}},
                            std::nullopt, 1U);
        flag.use_shared_object_clock(&clock);
        const std::array<FunFlagVehicle, 2> vehicles{{{&owner, &params, 0.0F}, {&victim, &params, 0.0F}}};
        victim.pos_x = 5.0;
        victim.pos_y = 5.0;
        flag.update(session, vehicles);
        victim.pos_x = mine.x;
        victim.pos_y = mine.y;
        victim.pos_z = mine.z;
    }
};

} // namespace

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) { std::cerr << "FAIL: " << label << "\n"; ++failures; }
    };

    // 1. Flag and mine in one bucket: the newer flag precedes the mine; both cues are ordered.
    {
        Scenario s;
        check(s.deploy_result.mine_created && s.rear.mines().size() == 1U, "setup mine is deployed");
        s.place_flag_on_mine();
        enable_contact_latch_geometry(s.params);
        const auto& mine = s.rear.mines().back();
        s.victim.pos_x = static_cast<double>(mine.x) - 0.005;
        s.victim.pos_y = mine.y;
        check(s.flag.ground_flag().has_value() && flags_in_pool(s.clock) == 1U,
              "flag occupies its pool slot");
        const auto victim_hp = s.victim.current_health;
        FunRearMineWorld::Update pass;
        RearContactTarget target{1U, s.victim, s.params, s.victim_equipment};
        s.rear.contact_pass(std::span<RearContactTarget>(&target, 1U), pass, nullptr, nullptr,
                            &s.flag, &s.session);
        check(pass.ordered_contact_cues.size() == 2U, "pass emits two cues");
        check(pass.ordered_contact_cues.size() == 2U &&
                  pass.ordered_contact_cues[0].kind == FunRearMineWorld::ContactCueKind::flag &&
                  !pass.ordered_contact_cues[0].has_position &&
                  pass.ordered_contact_cues[1].kind == FunRearMineWorld::ContactCueKind::impact,
              "the newer flag cue precedes the older mine cue in the same bucket");
        check(s.victim.current_health < victim_hp, "the victim takes the mine damage in the pass");
        check(s.victim.original_contact_latched && s.victim.original_contact_mode == 1 &&
                  std::abs(s.victim.original_contact_along - 0.025F) < 1e-6F,
              "non-owner rear contact publishes the mode-1 CPU latch");
        check(!s.session.carrier() && !s.flag.flag_collected_by(),
              "a pass contact does not assign the carrier before update()");
        check(s.flag.pass_contact(s.session, 1U, s.victim, s.params) == false,
              "a consumed flag cannot be taken again");
        const std::array<FunFlagVehicle, 2> vehicles{{{&s.owner, &s.params, 0.0F},
                                                      {&s.victim, &s.params, 0.0F}}};
        s.flag.update(s.session, vehicles);
        check(s.session.carrier() == 1U && s.flag.flag_collected_by() == 1U &&
                  s.flag.flag_collected_in_pass(),
              "update() assigns the carrier from the pass collection");
        check(flags_in_pool(s.clock) == 0U && !s.flag.ground_flag(),
              "the collected flag releases its shared slot");
    }

    // 2. A carried flag removes the flag entry from the pass, and the mine still resolves.
    {
        Scenario s;
        s.place_flag_on_mine();
        s.session.flag_acquired(0U);
        check(!s.flag.pass_open(s.session), "a carried flag is not open to the pass");
        FunRearMineWorld::Update pass;
        RearContactTarget target{1U, s.victim, s.params, s.victim_equipment};
        s.rear.contact_pass(std::span<RearContactTarget>(&target, 1U), pass, nullptr, nullptr,
                            &s.flag, &s.session);
        check(pass.ordered_contact_cues.size() == 1U &&
                  pass.ordered_contact_cues[0].kind == FunRearMineWorld::ContactCueKind::impact,
              "only the mine cue is emitted while a carrier exists");
        check(s.flag.ground_flag().has_value(), "the ground flag stays while a carrier exists");
    }

    // 3. Without a pass the staged test still collects the flag (fallback path).
    {
        Scenario s;
        s.place_flag_on_mine();
        const std::array<FunFlagVehicle, 2> vehicles{{{&s.owner, &s.params, 0.0F},
                                                      {&s.victim, &s.params, 0.0F}}};
        s.flag.stage_update(s.session, vehicles);
        s.flag.update(s.session, vehicles);
        check(s.session.carrier() == 1U && s.flag.flag_collected_by() == 1U &&
                  !s.flag.flag_collected_in_pass(),
              "without a pass the flag is collected by the staged test");
    }

    // 4. A pass that evaluated the flag (even with no contact) suppresses the staged test.
    {
        Scenario s;
        s.place_flag_on_mine();
        RearContactTarget far{0U, s.owner, s.params, s.owner_equipment};
        FunRearMineWorld::Update pass;
        s.rear.contact_pass(std::span<RearContactTarget>(&far, 1U), pass, nullptr, nullptr,
                            &s.flag, &s.session);
        const std::array<FunFlagVehicle, 2> vehicles{{{&s.owner, &s.params, 0.0F},
                                                      {&s.victim, &s.params, 0.0F}}};
        s.flag.stage_update(s.session, vehicles);
        check(!s.session.carrier() && s.flag.ground_flag().has_value(),
              "the staged test does not re-test a flag the pass evaluated");
    }

    // 4. Static course records join the same pass with owner -1: every participant contacts them.
    //    Oil (key 10) sets the 180-tick recovery and reports its position; the owner is not exempt.
    {
        std::vector<CourseHazard> hazards(3);
        hazards[0].record_type = 0U;  // oil at the victim's spot
        hazards[0].x = 5.0F;
        hazards[0].y = 5.0F;
        hazards[1].record_type = 2U;  // 20 damage, inside the 10 m test world (the window is empty outside it)
        hazards[1].x = -9.0F;
        hazards[1].y = 0.0F;
        hazards[2].record_type = 5U;  // spin, 0.1 m from the victim test point
        hazards[2].x = -8.0F;
        hazards[2].y = -8.0F;
        Scenario s;
        enable_contact_latch_geometry(s.params);
        FunCourseObjectRegistry registry;
        std::uint32_t course_rng = 1U;
        check(registry.allocate(hazards, s.clock, course_rng), "course records allocate");
        const auto entries = registry.pass_entries(s.clock, 10.0F);
        check(entries.size() == 3U, "three course records join the pass");
        check(entries.size() == 3U && entries[0].definition == 6U && entries[1].definition == 8U &&
                  entries[2].definition == 12U,
              "course definitions keep the record order");
        check(fun_course_object_radius(12U) == 0.14F && fun_course_object_radius(6U) == 0.0F &&
                  fun_course_object_radius(8U) == 0.0F,
              "course contact radius is 0.14 for definition 12 and zero otherwise");
        {
            s.victim.pos_x = 4.995;
            s.victim.pos_y = 5.0;
            FunRearMineWorld::Update pass;
            RearContactTarget target{1U, s.victim, s.params, s.victim_equipment};
            s.rear.contact_pass(std::span<RearContactTarget>(&target, 1U), pass, nullptr, nullptr,
                                nullptr, nullptr, entries);
            check(s.victim.recovery_timer == 180, "oil record sets the 180-tick recovery in the pass");
            check(pass.oil_contact_positions.size() == 1U, "oil record reports one contact position");
            check(pass.ordered_contact_cues.size() == 1U &&
                      pass.ordered_contact_cues[0].kind == FunRearMineWorld::ContactCueKind::oil,
                  "oil record emits one oil cue");
            check(s.victim.original_contact_latched && s.victim.original_contact_mode == 1,
                  "course-object contact publishes its mode-1 CPU latch");
        }
        // Owner -1: the owner standing on the oil is contacted as well.
        {
            s.owner.pos_x = 5.0;
            s.owner.pos_y = 5.0;
            s.victim.pos_x = -30.0;
            s.victim.pos_y = 30.0;
            FunRearMineWorld::Update pass;
            RearContactTarget owner_target{0U, s.owner, s.params, s.owner_equipment};
            s.rear.contact_pass(std::span<RearContactTarget>(&owner_target, 1U), pass, nullptr, nullptr,
                                nullptr, nullptr, entries);
            check(s.owner.recovery_timer == 180, "the owner is contacted by a course record (owner -1)");
        }
        // 20-damage record: one hit, then the 24-tick cooldown blocks a second hit in the same pass.
        {
            s.victim.fun_self_index = 1;
            record_fun_damage_source(s.victim, 0);
            s.victim.pos_x = -9.0;
            s.victim.pos_y = 0.0;
            s.victim.recovery_timer = 0;
            FunRearMineWorld::Update pass;
            RearContactTarget target{1U, s.victim, s.params, s.victim_equipment};
            s.rear.contact_pass(std::span<RearContactTarget>(&target, 1U), pass, nullptr, nullptr,
                                nullptr, nullptr, entries);
            check(s.victim.current_health == 80 && s.victim.hazard_cooldown == 24,
                  "the 20-damage record hits once and sets the 24-tick cooldown");
            s.rear.contact_pass(std::span<RearContactTarget>(&target, 1U), pass, nullptr, nullptr,
                                nullptr, nullptr, entries);
            check(s.victim.current_health == 80, "the cooldown blocks a second 20-damage hit");
            check(s.victim.fun_last_damage_source == 1 && s.victim.fun_recent_damage_ticks == 40,
                  "type-2 hazard replaces the recent attacker with the victim's own ID");
            s.victim.hazard_cooldown = 0;
            s.victim.current_health = 10;
            s.victim_equipment.special_remaining = 1;
            record_fun_damage_source(s.victim, 0);
            s.victim.fun_recent_damage_ticks = 5;
            s.rear.contact_pass(std::span<RearContactTarget>(&target, 1U), pass, nullptr, nullptr,
                                nullptr, nullptr, entries);
            check(s.victim.current_health == 10 && s.victim_equipment.special_remaining == 0 &&
                      s.victim.fun_last_damage_source == 0 && s.victim.fun_recent_damage_ticks == 5,
                  "protected hazard leaves the earlier attacker and timer untouched");
            s.victim.hazard_cooldown = 0;
            s.rear.contact_pass(std::span<RearContactTarget>(&target, 1U), pass, nullptr, nullptr,
                                nullptr, nullptr, entries);
            check(s.victim.current_health == -10 && s.victim.fun_last_damage_source == 1 &&
                      s.victim.fun_self_damage_penalty, "lethal type-2 hazard sets the self penalty");
            s.victim.current_health = 80;
        }
        // Spin record (definition 12, radius 0.14): contact at 0.1 m from its centre sets the spin.
        {
            s.victim.pos_x = -8.1;
            s.victim.pos_y = -8.0;
            s.victim.hazard_cooldown = 0;
            s.victim.spin_active = false;
            s.victim.hazard_sound_count = 0U;
            FunRearMineWorld::Update pass;
            RearContactTarget target{1U, s.victim, s.params, s.victim_equipment};
            s.rear.contact_pass(std::span<RearContactTarget>(&target, 1U), pass, nullptr, nullptr,
                                nullptr, nullptr, entries);
            check(s.victim.spin_active && s.victim.hazard_sound_count == 1U,
                  "the spin record sets the spin and queues the oil sound");
        }
        // Registration marks each record as pass-owned, so the vehicle pre-pass skips it, and an
        // evicted record stops contacting (checked through the pool state written by apply).
        {
            CourseCollisionWorld world;
            for (const auto& hazard : hazards) world.add_hazard(hazard);
            registry.apply(world, s.clock);
            check(world.hazards()[0].in_object_pass && world.hazards()[2].in_object_pass &&
                      world.hazards()[0].pool_active,
                  "registered records are pass-owned and pool-active");
        }
    }

    // 5. Versus event-zero pickup definition 5 passes mode 0 and does not arm the CPU latch.
    {
        const auto world = CourseCollisionWorld::flat_plane(10.0F);
        FunObjectClock clock;
        FunRearMineWorld rear(10.0F, nullptr, &clock);
        FunRefillWorld pickups(world, &clock);
        FunInitialPickup event_zero{};
        event_zero.placement.position = {0.0F, 0.0F, 0.0F};
        event_zero.definition = 5U;
        pickups.probe_set_objects({event_zero});

        OriginalVehicleState car;
        car.car_active = true;
        car.fun_self_index = 0;
        car.pos_x = -0.005;
        car.forward_x = 1.0;
        OriginalVehicleParameters params;
        enable_contact_latch_geometry(params);
        FunRefillState equipment;
        RearContactTarget target{0U, car, params, equipment};
        FunRefillWorld::Collected collected;
        FunRearMineWorld::Update pass;
        rear.contact_pass(std::span<RearContactTarget>(&target, 1U), pass,
                          &pickups, &collected);
        check(collected.event_zero == 1U && collected.contacts.size() == 1U,
              "Versus definition 5 event-zero pickup is collected");
        check(!car.original_contact_latched,
              "Versus definition 5's mode-0 contact does not publish a CPU latch");
    }

    if (failures == 0) std::cout << "fun-object-pass: all checks passed\n";
    return failures == 0 ? 0 : 1;
}
