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
        owner.pos_x = 5.0;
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
        owner.pos_x = 5.0;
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
                  victim.fun_shield_block_position.has_value() && victim.emp.mask == 0U,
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
                  !update.contacts[0].damage_applied,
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
        // Shared pool: 600 records are created; the 601st charge is consumed but
        // no record is added.
        FunRearMineWorld world;
        OriginalVehicleState owner = vehicle_at(0.0, 0.0);
        FunRefillState eq{};
        eq.rear_remaining = 601U;
        std::size_t created = 0U;
        for (std::size_t i = 0U; i < 601U; ++i) {
            if (world.deploy(owner, eq, static_cast<std::uint8_t>(i % 2U), 0, true).mine_created) ++created;
        }
        check(created == kFunRearPoolCapacity && world.mines().size() == kFunRearPoolCapacity &&
                  eq.rear_remaining == 0U,
              "pool: capacity 600 is shared; the overflow charge is consumed without a record");
    }

    if (failures != 0) {
        std::cerr << failures << " rear contact check(s) failed\n";
        return 1;
    }
    std::cout << "fun rear contact tests passed\n";
    return 0;
}
