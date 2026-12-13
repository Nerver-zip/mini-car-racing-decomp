// Rear object contact for every participant (FUN_0040f900 / FUN_0040fcd0).
//
// Covers the static contact rules recorded in MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md:
// deployer latch versus non-deployer eligibility, damage cause and attribution
// to the deployer, per-kind effects on the touched vehicle, consumption order,
// natural cluster expiry, and the shared 600-record pool cap.
//
// Owner-only behaviour through FunRearMineWorld::step is covered by
// fun_mode_session_test; these checks use the multi-target contact_pass.

#include "mcr/simulation/fun_rear_mine_world.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <vector>

using namespace mcr::simulation;

namespace {

OriginalVehicleState vehicle_at(double x, double y, double yaw = 0.0) {
    OriginalVehicleState car{};
    car.pos_x = x;
    car.pos_y = y;
    car.yaw = yaw;
    car.forward_x = std::cos(yaw);
    car.forward_y = std::sin(yaw);
    return car;
}

// Non-owning participant view used by contact_pass.
RearContactTarget target(std::uint8_t id, OriginalVehicleState& car, FunRefillState& equipment,
                         const OriginalVehicleParameters& params) {
    return RearContactTarget{id, car, params, equipment};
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
    const OriginalVehicleParameters params{};

    {
        // r67 original oil capture: two FUN_0044fcb0 calls at ticks 504/516
        // start at 0xd2f65b55 and select object frames 0 and 2.
        std::uint32_t rng = 0xd2f65b55U;
        FunRearMineWorld world(15.0F, &rng);
        unsigned frame_draws{};
        world.set_cosmetic_rng(&rng, {[](void* count, FunCosmeticDraw site, std::uint32_t before,
                                         std::uint32_t result, std::uint32_t after) noexcept {
            if (site == FunCosmeticDraw::course_object && next_fun_cosmetic_random(before) == result &&
                before == after) ++*static_cast<unsigned*>(count);
        }, &frame_draws});
        auto owner = vehicle_at(0.0, 0.0);
        FunRefillState eq{}; eq.rear_remaining = 4U;
        (void)world.deploy(owner, eq, 0U, 0, true);
        check(rng == 0xd2f65b55U, "animated mine placement consumes no cosmetic draw");
        (void)world.deploy(owner, eq, 0U, 1, true, false);
        check(rng == 0xd2f65b55U && frame_draws == 0, "refused rear-object placement consumes no cosmetic draw");
        (void)world.deploy(owner, eq, 0U, 1, true);
        (void)world.deploy(owner, eq, 0U, 2, true);
        check(world.mines().size() == 3U && world.mines()[1].animation_frame == 0U &&
                  world.mines()[2].animation_frame == 2U && rng == 0xa2974c77U && frame_draws == 2,
              "oil and glue consume the shared original cosmetic sequence");
        check(fun_rear_random_frame(0U) == 0U && fun_rear_random_frame(32766U) == 9U &&
                  fun_rear_random_frame(32767U) == 10U,
              "original frame scaling preserves both endpoints and the maximum-draw case");
    }
    {
        // Original captures: a mine placed at tick 504 has frame 0/count 7,
        // advances at 511, and wraps from frame 9 to 0 at 583.
        for (const int kind : {0, 3}) {
            FunRearMineWorld world;
            auto owner = vehicle_at(0.0, 0.0);
            FunRefillState eq{}; eq.rear_remaining = 2U;
            (void)world.deploy(owner, eq, 0U, kind, true);
            for (int tick = 0; tick < 80; ++tick) {
                if (tick == 4) (void)world.deploy(owner, eq, 0U, kind, true);
                FunRearMineWorld::Update update{};
                world.contact_pass({}, update);
                if (tick == 0)
                    check(world.mines()[0].animation_frame == 0U &&
                              world.mines()[0].animation_countdown == 7U,
                          "mine animation starts at frame 0 and decrements on placement tick");
                if (tick == 7)
                    check(world.mines()[0].animation_frame == 1U &&
                              world.mines()[1].animation_frame == 0U,
                          "mine animations advance independently of race time and each other");
                if (tick == 79)
                    check(world.mines()[0].animation_frame == 0U &&
                              world.mines()[0].animation_countdown == 8U,
                          "mine animation wraps after ten eight-tick frames");
            }
        }
    }
    {
        // A non-deployer touching a fresh mine is hit at once: no separation gate,
        // damage 30 and cause/attribution to the deployer (index 0).
        FunRearMineWorld world;
        OriginalVehicleState owner = vehicle_at(0.0, 0.0);
        FunRefillState owner_eq{};
        owner_eq.rear_remaining = 2U;
        OriginalVehicleState victim = vehicle_at(0.0, 0.0);
        FunRefillState victim_eq{};
        const auto placed = world.deploy(owner, owner_eq, 0U, 0, true);
        check(placed.charge_consumed && placed.mine_created && owner_eq.rear_remaining == 1U,
              "deploy: one charge places one mine");

        std::vector<RearContactTarget> targets{target(0U, owner, owner_eq, params),
                                               target(1U, victim, victim_eq, params)};
        FunRearMineWorld::Update update{};
        world.contact_pass(targets, update);
        check(victim.current_health == 50, "non-deployer: mine damage 30 reaches the victim");
        check(owner.current_health == 80, "deployer: still in contact at placement, not hit");
        check(update.other_hits == 1U && update.other_contacts == 1U && update.owner_hits == 0U,
              "non-deployer: counted as an other-vehicle hit, not an owner hit");
        check(update.contacts.size() == 1U && update.contacts[0].victim == 1U &&
                  update.contacts[0].deployer == 0U && update.contacts[0].damage_applied,
              "non-deployer: contact records victim and deployer attribution");
        check(world.mines().empty(), "non-deployer: mine is consumed by the hit");
        check(victim.fun_self_damage_penalty == false,
              "non-deployer: self-damage penalty latch stays clear for another deployer");
    }
    {
        // Deployer latch: separation is required before the deployer can be hit.
        FunRearMineWorld world;
        OriginalVehicleState owner = vehicle_at(0.0, 0.0);
        FunRefillState eq{};
        eq.rear_remaining = 1U;
        (void)world.deploy(owner, eq, 0U, 0, true);
        std::vector<RearContactTarget> only_owner{target(0U, owner, eq, params)};
        FunRearMineWorld::Update first{};
        world.contact_pass(only_owner, first);
        check(first.owner_contacts == 0U && owner.current_health == 80 && world.mines().size() == 1U,
              "deployer: in contact at placement is not hit (latch unset)");
        owner.pos_x = 0.2;  // separated, while the mine remains in the bucket window
        FunRearMineWorld::Update away{};
        world.contact_pass(only_owner, away);
        owner.pos_x = 0.0;
        FunRearMineWorld::Update back{};
        world.contact_pass(only_owner, back);
        check(back.owner_hits == 1U && owner.current_health == 50 && world.mines().empty(),
              "deployer: after separation a return contact hits and consumes the mine");
    }
    {
        // Oil persists on a non-deployer; recovery is 180 and the first-contact
        // position is recorded once per recovery window.
        FunRearMineWorld world;
        OriginalVehicleState owner = vehicle_at(0.0, 0.0);
        FunRefillState owner_eq{};
        owner_eq.rear_remaining = 1U;
        (void)world.deploy(owner, owner_eq, 0U, 1, true);
        OriginalVehicleState victim = vehicle_at(0.0, 0.0);
        FunRefillState victim_eq{};
        std::vector<RearContactTarget> targets{target(0U, owner, owner_eq, params),
                                               target(1U, victim, victim_eq, params)};
        FunRearMineWorld::Update first{};
        world.contact_pass(targets, first);
        check(victim.recovery_timer == 180 && first.oil_contact_positions.size() == 1U,
              "oil: non-deployer contact sets recovery 180 and records one position");
        check(owner.recovery_timer == 0 && first.owner_contacts == 0U,
              "oil: deployer not yet separated, so no oil effect on the deployer");
        check(world.mines().size() == 1U, "oil: persists after contact");
        FunRearMineWorld::Update second{};
        world.contact_pass(targets, second);
        check(second.oil_contact_positions.empty() && second.other_contacts == 1U &&
                  victim.recovery_timer == 180,
              "oil: repeated contact in the same window adds no new position");
        owner.pos_x = 0.2;  // separated, while the oil remains in the bucket window
        FunRearMineWorld::Update away{};
        world.contact_pass(targets, away);
        owner.pos_x = 0.0;
        victim.recovery_timer = 0;
        FunRearMineWorld::Update back{};
        world.contact_pass(targets, back);
        check(owner.recovery_timer == 180 && back.owner_contacts == 1U,
              "oil: deployer receives oil only after separation");
    }
    {
        // Glue sets the touched car's flag; the deployer gets nothing until separated.
        FunRearMineWorld world;
        OriginalVehicleState owner = vehicle_at(0.0, 0.0);
        FunRefillState owner_eq{};
        owner_eq.rear_remaining = 1U;
        (void)world.deploy(owner, owner_eq, 0U, 2, true);
        OriginalVehicleState victim = vehicle_at(0.0, 0.0);
        FunRefillState victim_eq{};
        std::vector<RearContactTarget> targets{target(0U, owner, owner_eq, params),
                                               target(1U, victim, victim_eq, params)};
        FunRearMineWorld::Update update{};
        world.contact_pass(targets, update);
        check(victim.glue_active && update.glue_contact_positions.size() == 1U &&
                  !owner.glue_active && world.mines().size() == 1U,
              "glue: non-deployer contact sets glue on the victim and persists");
    }
    {
        // EMP mine: 10 damage to the touched car; with no protection the EMP
        // effect path runs on that car and the mine is consumed.
        FunRearMineWorld world;
        OriginalVehicleState owner = vehicle_at(0.0, 0.0);
        FunRefillState owner_eq{};
        owner_eq.rear_remaining = 1U;
        (void)world.deploy(owner, owner_eq, 0U, 3, true);
        OriginalVehicleState victim = vehicle_at(0.0, 0.0, 0.3);
        FunRefillState victim_eq{};
        std::vector<RearContactTarget> targets{target(0U, owner, owner_eq, params),
                                               target(1U, victim, victim_eq, params)};
        FunRearMineWorld::Update update{};
        world.contact_pass(targets, update);
        const bool effect = fun_emp_effect_index(victim.forward_x, victim.vel_y).has_value();
        check(victim.current_health == 70 && update.other_hits == 1U && world.mines().empty(),
              "EMP: non-deployer takes 10 damage and the mine is consumed");
        check((victim.emp.mask != 0U) == effect,
              "EMP: the victim's electronics state follows the victim's heading");
    }
    {
        // EMP mine against a protected non-deployer: 10 is outside the blocking
        // window, so the damage lands (70); the success branch then spends the
        // victim's protection charge, records the shield position and does not
        // activate the EMP effect.
        FunRearMineWorld world;
        OriginalVehicleState owner = vehicle_at(0.0, 0.0);
        FunRefillState owner_eq{};
        owner_eq.rear_remaining = 1U;
        (void)world.deploy(owner, owner_eq, 0U, 3, true);
        OriginalVehicleState victim = vehicle_at(0.0, 0.0);
        FunRefillState victim_eq{};
        victim_eq.special_remaining = 1U;
        std::vector<RearContactTarget> targets{target(0U, owner, owner_eq, params),
                                               target(1U, victim, victim_eq, params)};
        FunRearMineWorld::Update update{};
        world.contact_pass(targets, update);
        check(victim.current_health == 70 && victim_eq.special_remaining == 0U &&
                  update.shield_positions.size() == 1U && !victim.fun_shield_block_position &&
                  victim.emp.mask == 0U,
              "EMP: victim takes 10, spends its protection charge, and records the shield position");
    }
    {
        // A mine against a protected non-deployer is blocked (30 is in the window):
        // the charge is consumed, no health is lost, and the mine is still consumed.
        FunRearMineWorld world;
        OriginalVehicleState owner = vehicle_at(0.0, 0.0);
        FunRefillState owner_eq{};
        owner_eq.rear_remaining = 1U;
        (void)world.deploy(owner, owner_eq, 0U, 0, true);
        OriginalVehicleState victim = vehicle_at(0.0, 0.0);
        FunRefillState victim_eq{};
        victim_eq.special_remaining = 1U;
        std::vector<RearContactTarget> targets{target(0U, owner, owner_eq, params),
                                               target(1U, victim, victim_eq, params)};
        FunRearMineWorld::Update update{};
        world.contact_pass(targets, update);
        check(victim.current_health == 80 && victim_eq.special_remaining == 0U &&
                  update.blocked_contacts == 1U && update.other_hits == 0U && world.mines().empty(),
              "mine: protected non-deployer blocks 30 damage, loses the charge, mine consumed");
        check(update.contacts.size() == 1U && update.contacts[0].blocked &&
                  !update.contacts[0].damage_applied && update.shield_positions.size() == 1U &&
                  !victim.fun_shield_block_position,
              "mine: blocked contact is recorded as blocked, not applied");
    }
    {
        // Order of targets: a consumed object is not tested for later targets.
        FunRearMineWorld world;
        OriginalVehicleState owner = vehicle_at(0.0, 0.0);
        FunRefillState owner_eq{};
        owner_eq.rear_remaining = 1U;
        (void)world.deploy(owner, owner_eq, 0U, 0, true);
        OriginalVehicleState first_victim = vehicle_at(0.0, 0.0);
        FunRefillState first_eq{};
        OriginalVehicleState second_victim = vehicle_at(0.0, 0.0);
        FunRefillState second_eq{};
        std::vector<RearContactTarget> targets{target(1U, first_victim, first_eq, params),
                                               target(2U, second_victim, second_eq, params)};
        FunRearMineWorld::Update update{};
        world.contact_pass(targets, update);
        check(first_victim.current_health == 50 && second_victim.current_health == 80 &&
                  update.contacts.size() == 1U,
              "order: the first touched vehicle consumes the mine; later vehicles are not hit");
    }
    {
        // Cluster expiry: natural expiry reports the deployer; a hit-consumed
        // cluster makes no fragments.
        FunRearMineWorld world;
        OriginalVehicleState deployer = vehicle_at(0.0, 0.0);
        FunRefillState deployer_eq{};
        deployer_eq.rear_remaining = 2U;
        (void)world.deploy(deployer, deployer_eq, 1U, 4, true);
        OriginalVehicleState far = vehicle_at(10.0, 0.0);
        FunRefillState far_eq{};
        std::vector<RearContactTarget> none{target(0U, far, far_eq, params)};
        std::size_t expired_at = 0U;
        std::size_t expiry_count = 0U;
        std::uint8_t expiry_owner = 255U;
        for (std::size_t tick = 1U; tick <= 120U; ++tick) {
            FunRearMineWorld::Update update{};
            world.contact_pass(none, update);
            if (!update.cluster_expirations.empty()) {
                expired_at = tick;
                expiry_count = update.cluster_expirations.size();
                expiry_owner = update.cluster_deployers[0];
                break;
            }
        }
        check(expired_at == 109U && expiry_count == 1U && expiry_owner == 1U,
              "cluster: natural expiry on tick 109 credits the deployer (participant 1)");

        FunRearMineWorld hit_world;
        OriginalVehicleState owner = vehicle_at(0.0, 0.0);
        FunRefillState owner_eq{};
        owner_eq.rear_remaining = 1U;
        (void)hit_world.deploy(owner, owner_eq, 0U, 4, true);
        OriginalVehicleState victim = vehicle_at(0.0, 0.0);
        FunRefillState victim_eq{};
        std::vector<RearContactTarget> targets{target(0U, owner, owner_eq, params),
                                               target(1U, victim, victim_eq, params)};
        FunRearMineWorld::Update hit{};
        hit_world.contact_pass(targets, hit);
        check(victim.current_health == 40 && hit_world.mines().empty(),
              "cluster: non-deployer contact deals 40 and consumes the cluster");
        std::size_t fragments = 0U;
        for (std::size_t tick = 0U; tick < 130U; ++tick) {
            FunRearMineWorld::Update update{};
            hit_world.contact_pass(targets, update);
            fragments += update.cluster_expirations.size();
        }
        check(fragments == 0U, "cluster: a hit-consumed cluster creates no fragments");
    }
    {
        // Full pool through the real world: 600 objects take slots 0..599 in order.
        // The 601st has no free slot and no oil/glue, so pass 2 evicts slot 0 (the
        // first object that is not kind 11). The charge is consumed for each deploy.
        FunRearMineWorld world;
        OriginalVehicleState owner = vehicle_at(0.0, 0.0);
        FunRefillState eq{};
        eq.rear_remaining = 601U;
        std::size_t created = 0U;
        std::size_t evictions = 0U;
        for (std::size_t i = 0U; i < 600U; ++i) {
            const auto r = world.deploy(owner, eq, static_cast<std::uint8_t>(i % 2U), 0, true);
            if (r.mine_created && r.object_evicted) ++evictions;
            if (r.mine_created) ++created;
        }
        check(created == 600U && evictions == 0U && world.mines().size() == kFunRearPoolCapacity,
              "pool: the first 600 deploys fill free slots without eviction");
        const auto overflow = world.deploy(owner, eq, 1U, 0, true);
        check(overflow.mine_created && overflow.object_evicted && !overflow.pool_refused &&
                  world.mines().size() == kFunRearPoolCapacity && eq.rear_remaining == 0U,
              "pool: a full pool evicts one object and still creates the new one");
        bool slot_zero_is_new = false;
        for (const auto& m : world.mines()) slot_zero_is_new |= (m.slot == 0U && m.deployer == 1U);
        check(slot_zero_is_new && world.mines().back().slot == 0U,
              "pool: pass 2 evicts the lowest-index object (slot 0) and the new object takes it");
    }
    {
        // Pass 1 by index: glue at slot 9 and oil at slot 407 are evicted before any
        // kind 0 object, lowest index first; slot 0 (kind 0) goes only after both.
        FunRearMineWorld world;
        OriginalVehicleState owner = vehicle_at(0.0, 0.0);
        FunRefillState eq{};
        eq.rear_remaining = 603U;
        for (std::size_t i = 0U; i < 600U; ++i) {
            std::int32_t id = 0;
            if (i == 9U) id = 2;
            if (i == 407U) id = 1;
            (void)world.deploy(owner, eq, 0U, id, true);
        }
        const auto first = world.deploy(owner, eq, 0U, 0, true);
        const auto second = world.deploy(owner, eq, 0U, 0, true);
        const auto third = world.deploy(owner, eq, 0U, 0, true);
        bool oil_or_glue_left = false;
        bool slot_one_untouched = false;
        for (const auto& m : world.mines()) {
            oil_or_glue_left |= (m.definition == 1 || m.definition == 2);
            slot_one_untouched |= (m.slot == 1U && m.definition == 0);
        }
        check(first.object_evicted && second.object_evicted && third.object_evicted,
              "pass 1: each full-pool deploy evicts");
        check(!oil_or_glue_left, "pass 1: the glue (slot 9) and the oil (slot 407) are both evicted");
        check(slot_one_untouched && world.mines().size() == kFunRearPoolCapacity,
              "pass 1 then pass 2: slot 1 survives while slot 0 is the pass 2 victim");
    }
    {
        // A cluster evicted by pass 2 creates no fragments (no expiry hook).
        FunRearMineWorld world;
        OriginalVehicleState owner = vehicle_at(0.0, 0.0);
        FunRefillState eq{};
        eq.rear_remaining = 601U;
        (void)world.deploy(owner, eq, 0U, 4, true);  // slot 0, the cluster
        for (std::size_t i = 1U; i < 600U; ++i) (void)world.deploy(owner, eq, 0U, 0, true);
        const auto evicted = world.deploy(owner, eq, 0U, 0, true);
        FunRearMineWorld::Update tick{};
        std::vector<RearContactTarget> none;
        world.contact_pass(none, tick);
        check(evicted.object_evicted && tick.cluster_expirations.empty(),
              "eviction of a cluster creates no fragments");
    }
    {
        // A consumed object frees its slot: the next deploy takes slot 0 without
        // eviction, and the one after evicts it again (index order).
        FunRearMineWorld world;
        FunRefillState eq{};
        eq.rear_remaining = 602U;
        for (std::size_t i = 0U; i < 600U; ++i) {
            OriginalVehicleState owner = vehicle_at(100.0 * static_cast<double>(i), 0.0);
            (void)world.deploy(owner, eq, 0U, 0, true);
        }
        OriginalVehicleState victim = vehicle_at(0.0, 0.0);
        FunRefillState victim_eq{};
        std::vector<RearContactTarget> targets{target(1U, victim, victim_eq, params)};
        FunRearMineWorld::Update hit{};
        world.contact_pass(targets, hit);
        check(hit.other_hits == 1U && world.mines().size() == 599U,
              "consumption: the touched object is removed (slot 0)");
        OriginalVehicleState far_owner = vehicle_at(-500.0, 0.0);
        const auto reuse = world.deploy(far_owner, eq, 0U, 0, true);
        check(reuse.mine_created && !reuse.object_evicted && world.mines().back().slot == 0U,
              "consumption: the freed slot is reused before any eviction");
        const auto again = world.deploy(far_owner, eq, 0U, 0, true);
        check(again.object_evicted && world.mines().back().slot == 0U,
              "consumption: the next full-pool deploy evicts the lowest index again");
    }
    {
        // Natural cluster expiry (tick 109) frees slot 0 and spawns its fragments.
        FunRearMineWorld world;
        OriginalVehicleState owner = vehicle_at(0.0, 0.0);
        FunRefillState eq{};
        eq.rear_remaining = 601U;
        (void)world.deploy(owner, eq, 0U, 4, true);
        for (std::size_t i = 1U; i < 600U; ++i) (void)world.deploy(owner, eq, 0U, 0, true);
        std::size_t fragments = 0U;
        std::vector<RearContactTarget> none;
        for (int t = 0; t < 109; ++t) {
            FunRearMineWorld::Update tick{};
            world.contact_pass(none, tick);
            fragments += tick.cluster_expirations.size();
        }
        check(fragments == 1U && world.mines().size() == 599U,
              "expiry: the cluster expires on tick 109 and leaves 599 objects");
        const auto reuse = world.deploy(owner, eq, 0U, 0, true);
        check(reuse.mine_created && !reuse.object_evicted && world.mines().back().slot == 0U,
              "expiry: the expired slot is reused before any eviction");
    }
    {
        // Refusal is not reachable through deploy with native kinds 0..4 (kind 11 has no
        // producer here), so the object_slot_available override is the only way to
        // skip creation. The charge is still consumed.
        FunRearMineWorld world;
        OriginalVehicleState owner = vehicle_at(0.0, 0.0);
        FunRefillState eq{};
        eq.rear_remaining = 1U;
        const auto skipped = world.deploy(owner, eq, 0U, 0, true, false);
        check(skipped.charge_consumed && !skipped.mine_created && !skipped.object_evicted &&
                  world.mines().empty() && eq.rear_remaining == 0U,
              "override: object_slot_available=false consumes the charge without an object");
    }

    {
        // Observed MCR-13 run mcr13-mine-m4-rear-b (model 4 owner drops a standard mine at
        // tick 504 at (4.852646, -1.1998); scripted non-owner P1 of model 0 drives up the lane).
        // Object pool: mine created with deployer 0, charge consumed, lifetime 0x3FFFFFFF after
        // the creation pass. P1 positions and velocity come from fun_duel_pose/fun_duel_emp.
        // The P1 radius and aspect are the model 0 values in MCR-13-CAR-COLLISION-RAM-BOOSTER.md.
        OriginalVehicleParameters observed{};
        observed.bounding_radius = 0.0452568F;
        observed.aspect_scale = 0.5072848F;
        const double mine_x = 4.852646354760258;
        const double mine_y = -1.1998;
        FunRearMineWorld world;
        OriginalVehicleState owner = vehicle_at(mine_x, mine_y, 1.5707963267948966);
        FunRefillState owner_eq{};
        owner_eq.rear_remaining = 1U;
        const auto dropped = world.deploy(owner, owner_eq, 0U, 0, true);
        check(dropped.mine_created && owner_eq.rear_remaining == 0U && world.mines().size() == 1U &&
                  world.mines().front().deployer == 0U && world.mines().front().lifetime == 0x40000000,
              "observed mine drop: created by deployer 0 with lifetime 0x40000000, charge spent");
        // The creation tick's lifetime pass gives 0x3FFFFFFF (observed at tick 504).
        FunRearMineWorld::Update creation{};
        std::vector<RearContactTarget> nobody{};
        world.contact_pass(nobody, creation);
        check(world.mines().front().lifetime == 0x3FFFFFFF,
              "observed mine lifetime: 0x3FFFFFFF after the creation tick (observed tick 504)");

        // Tick 599: P1 at y = -1.3188 is outside the disk (no damage). Tick 600: y = -1.3026 is in.
        OriginalVehicleState p1_599 = vehicle_at(mine_x, -1.3188, 1.5707963267948966);
        p1_599.current_health = 60;
        p1_599.vel_y = 1.98526;
        FunRefillState p1_599_eq{};
        FunRearMineWorld::Update before{};
        std::vector<RearContactTarget> at_599{target(1U, p1_599, p1_599_eq, observed)};
        world.contact_pass(at_599, before);
        check(before.contacts.empty() && p1_599.current_health == 60 && world.mines().size() == 1U,
              "observed mine boundary: no contact or damage at P1 y = -1.3188 (tick 599)");

        OriginalVehicleState p1_600 = vehicle_at(mine_x, -1.3026, 1.5707963267948966);
        p1_600.current_health = 60;
        p1_600.vel_y = 1.94497;  // pre-impact planar velocity at tick 600 (oil run, same path)
        FunRefillState p1_600_eq{};
        FunRearMineWorld::Update hit{};
        std::vector<RearContactTarget> at_600{target(1U, p1_600, p1_600_eq, observed)};
        world.contact_pass(at_600, hit);
        check(hit.contacts.size() == 1U && hit.contacts.front().victim == 1U &&
                  hit.contacts.front().deployer == 0U && hit.contacts.front().damage_applied,
              "observed mine contact: P1 hit at y = -1.3026 (tick 600), attributed to deployer 0");
        check(p1_600.current_health == 30, "observed mine damage: P1 health 60 -> 30 (mine 30)");
        check(world.mines().empty(), "observed mine consumed on hit");
        check(std::abs(p1_600.vel_y - 0.94497) < 1e-5,
              "observed mine impulse: planar vy 1.94497 -> 0.94497 (unit impulse along the mine)");

        // Oil (ID 1) on the same lane. Oil has no radius term (only mines 0 and 3 add 0.01), so
        // P1 at y = -1.3026 (tick 600) is outside its disk and at y = -1.2867 (tick 601) inside.
        // That matches the observed recovery row, which first reads 180 at tick 601.
        FunRearMineWorld oil_world;
        OriginalVehicleState oil_owner = vehicle_at(mine_x, mine_y, 1.5707963267948966);
        FunRefillState oil_owner_eq{};
        oil_owner_eq.rear_remaining = 1U;
        (void)oil_world.deploy(oil_owner, oil_owner_eq, 0U, 1, true);
        OriginalVehicleState oil_600 = vehicle_at(mine_x, -1.3026, 1.5707963267948966);
        oil_600.current_health = 60;
        FunRefillState oil_600_eq{};
        FunRearMineWorld::Update oil_none{};
        std::vector<RearContactTarget> oil_t600{target(1U, oil_600, oil_600_eq, observed)};
        oil_world.contact_pass(oil_t600, oil_none);
        check(oil_none.contacts.empty() && oil_600.recovery_timer == 0,
              "observed oil boundary: no recovery at P1 y = -1.3026 (tick 600)");
        OriginalVehicleState oil_601 = vehicle_at(mine_x, -1.2867, 1.5707963267948966);
        oil_601.current_health = 60;
        FunRefillState oil_601_eq{};
        FunRearMineWorld::Update oil_hit{};
        std::vector<RearContactTarget> oil_t601{target(1U, oil_601, oil_601_eq, observed)};
        oil_world.contact_pass(oil_t601, oil_hit);
        check(oil_hit.contacts.size() == 1U && oil_601.current_health == 60 &&
                  oil_world.mines().size() == 1U && oil_601.recovery_timer == 180,
              "observed oil contact: recovery 180 at P1 y = -1.2867 (tick 601), no damage, object persists");
    }

    {
        // Same bucket: original inserts each object at the chain head.
        FunRearMineWorld world(15.0F);
        auto owner = vehicle_at(0.1, 0.0);
        auto victim = vehicle_at(0.1, 0.0);
        FunRefillState eq{}; eq.rear_remaining = 2U;
        FunRefillState victim_eq{};
        (void)world.deploy(owner, eq, 0U, 0, true);
        (void)world.deploy(owner, eq, 1U, 0, true);
        auto t = target(2U, victim, victim_eq, params);
        FunRearMineWorld::Update result{};
        world.contact_pass(std::span<RearContactTarget>(&t, 1U), result);
        check(result.contacts.size() == 2U && result.contacts[0].deployer == 1U &&
                  result.contacts[1].deployer == 0U,
              "same-bucket contacts dispatch newest object first");
    }
    {
        // x=0 is a bucket boundary: lower bucket wins over newer placement.
        FunRearMineWorld world(15.0F);
        auto owner = vehicle_at(-0.01, 0.0);
        auto victim = vehicle_at(0.0, 0.0);
        FunRefillState eq{}; eq.rear_remaining = 2U;
        FunRefillState victim_eq{};
        (void)world.deploy(owner, eq, 0U, 0, true);
        owner.pos_x = 0.01;
        (void)world.deploy(owner, eq, 1U, 0, true);
        auto t = target(2U, victim, victim_eq, params);
        FunRearMineWorld::Update result{};
        world.contact_pass(std::span<RearContactTarget>(&t, 1U), result);
        check(result.contacts.size() == 2U && result.contacts[0].deployer == 0U &&
                  result.contacts[1].deployer == 1U,
              "contacts visit lower spatial buckets before newer objects");
    }
    {
        // Original r54/r57 prepared owner-return captures: original slots
        // 25/26 correspond to native slots 0/1 in these otherwise empty pools.
        for (const bool adjacent_buckets : {false, true}) {
            FunRearMineWorld world(15.0F);
            auto owner = vehicle_at(adjacent_buckets ? -0.01 : 5.482646465301514,
                                    adjacent_buckets ? 2.4 : -2.439213514328003);
            owner.current_health = 60;
            FunRefillState eq{}; eq.rear_remaining = 2U;
            (void)world.deploy(owner, eq, 0U, 0, true);
            if (adjacent_buckets) owner.pos_x += 0.02;
            (void)world.deploy(owner, eq, 0U, 0, true);
            owner.pos_x = adjacent_buckets ? 0.13 : 5.682646465301514;
            auto t = target(0U, owner, eq, params);
            FunRearMineWorld::Update away{};
            world.contact_pass(std::span<RearContactTarget>(&t, 1U), away);
            owner.pos_x = adjacent_buckets ? -0.01 : 5.482646465301514;
            FunRearMineWorld::Update hit{};
            world.contact_pass(std::span<RearContactTarget>(&t, 1U), hit);
            const std::size_t first = adjacent_buckets ? 0U : 1U;
            const std::size_t second = adjacent_buckets ? 1U : 0U;
            check(hit.contacts.size() == 2U && hit.contacts[0].object_slot == first &&
                      hit.contacts[1].object_slot == second && owner.current_health == 0,
                  "prepared original owner return: contact slots and health match");
        }
    }
    {
        // r58 original bounds: the +0.20 owner move excludes bucket 31,
        // leaving the older mine unarmed while the newer bucket-32 mine arms.
        FunRearMineWorld world(15.0F);
        auto owner = vehicle_at(-0.01, 2.4);
        owner.current_health = 60;
        FunRefillState eq{}; eq.rear_remaining = 2U;
        OriginalVehicleParameters observed = params;
        observed.bounding_radius = 0.0452568382F;
        observed.aspect_scale = 0.50728476F;
        (void)world.deploy(owner, eq, 0U, 0, true);
        owner.pos_x = 0.01;
        (void)world.deploy(owner, eq, 0U, 0, true);
        owner.pos_x = 0.19;
        owner.wheel_positions_valid = true;
        owner.wheel_positions = {{{0.14149269461631775, 2.3682374954223633, 0.0},
                                  {0.14149269461631775, 2.4315972328186035, 0.0},
                                  {0.23699195683002472, 2.4315972328186035, 0.0},
                                  {0.23699195683002472, 2.3682374954223633, 0.0}}};
        auto t = target(0U, owner, eq, observed);
        FunRearMineWorld::Update away{};
        world.contact_pass(std::span<RearContactTarget>(&t, 1U), away);
        check(world.mines().size() == 2U && !world.mines()[0].owner_separated &&
                  world.mines()[1].owner_separated,
              "original bucket window arms only the newer mine during separation");
        owner.pos_x = -0.01;
        owner.wheel_positions = {{{-0.058507293462753296, 2.3682374954223633, 0.0},
                                  {-0.058507293462753296, 2.4315972328186035, 0.0},
                                  {0.03699196130037308, 2.4315972328186035, 0.0},
                                  {0.03699196130037308, 2.3682374954223633, 0.0}}};
        FunRearMineWorld::Update hit{};
        world.contact_pass(std::span<RearContactTarget>(&t, 1U), hit);
        check(hit.contacts.size() == 1U && hit.contacts[0].object_slot == 1U &&
                  owner.current_health == 30 && world.mines().size() == 1U &&
                  world.mines()[0].slot == 0U && !world.mines()[0].owner_separated,
              "original owner return dispatches only the newer mine");
    }
    {
        // r62: model 4's wider original anchors include both buckets at the
        // same prepared positions where r58's model 0 excludes bucket 31.
        FunRearMineWorld world(15.0F);
        auto owner = vehicle_at(-0.01, 2.4);
        owner.current_health = 100;
        FunRefillState eq{}; eq.rear_remaining = 2U;
        (void)world.deploy(owner, eq, 0U, 0, true);
        owner.pos_x = 0.01;
        (void)world.deploy(owner, eq, 0U, 0, true);
        owner.pos_x = 0.19;
        owner.wheel_positions_valid = true;
        owner.wheel_positions = {{{0.12442697584629059, 2.359635353088379, 0.0},
                                  {0.12442697584629059, 2.439537763595581, 0.0},
                                  {0.26121747493743896, 2.439537763595581, 0.0},
                                  {0.26121747493743896, 2.359635353088379, 0.0}}};
        auto t = target(0U, owner, eq, params);
        FunRearMineWorld::Update away{};
        world.contact_pass(std::span<RearContactTarget>(&t, 1U), away);
        check(world.mines().size() == 2U && world.mines()[0].owner_separated &&
                  world.mines()[1].owner_separated,
              "model 4 original bucket window arms both mines during separation");
        owner.pos_x = -0.01;
        owner.wheel_positions = {{{-0.07557301968336105, 2.359635353088379, 0.0},
                                  {-0.07557301968336105, 2.439537763595581, 0.0},
                                  {0.06121749430894852, 2.439537763595581, 0.0},
                                  {0.06121749430894852, 2.359635353088379, 0.0}}};
        FunRearMineWorld::Update hit{};
        world.contact_pass(std::span<RearContactTarget>(&t, 1U), hit);
        check(hit.contacts.size() == 2U && hit.contacts[0].object_slot == 0U &&
                  hit.contacts[1].object_slot == 1U && owner.current_health == 40 &&
                  world.mines().empty(),
              "model 4 original owner return dispatches both mines in bucket order");
    }
    {
        // The lifetime walk uses the same buckets and chain order, which also
        // controls the ordering of simultaneous cluster-fragment spawns.
        FunRearMineWorld world(15.0F);
        auto owner = vehicle_at(0.1, 0.0);
        FunRefillState eq{}; eq.rear_remaining = 2U;
        (void)world.deploy(owner, eq, 0U, 4, true);
        (void)world.deploy(owner, eq, 1U, 4, true);
        FunRearMineWorld::Update result{};
        for (std::uint32_t tick = 0; tick <= 108U; ++tick)
            world.contact_pass({}, result);
        check(result.cluster_deployers.size() == 2U && result.cluster_deployers[0] == 1U &&
                  result.cluster_deployers[1] == 0U,
              "same-bucket simultaneous cluster expiries follow chain order");
    }

    if (failures != 0) {
        std::cerr << failures << " rear contact check(s) failed\n";
        return 1;
    }
    std::cout << "fun rear contact tests passed\n";
    return 0;
}
