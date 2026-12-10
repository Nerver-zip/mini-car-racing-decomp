// The ground flag inside the shared object pass (MCR-13-REAR-POOL-LIMITS.md, section 21).
// One pass visits a bucket's linked objects newest first (FUN_0040f900 at 0x40f993..0x40fa25),
// so a flag created after a mine in the same bucket is tested first and its key-421 cue
// precedes the mine's impact cue. The carrier is still assigned by update(), as in the
// coordinator, and a staged test is skipped for a tick the pass already evaluated.

#include "mcr/simulation/fun_flag_world.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"

#include <array>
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
        owner.pos_x = -5.0;
        owner.pos_y = -5.0;
        victim.car_active = true;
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

    if (failures == 0) std::cout << "fun-object-pass: all checks passed\n";
    return failures == 0 ? 0 : 1;
}
