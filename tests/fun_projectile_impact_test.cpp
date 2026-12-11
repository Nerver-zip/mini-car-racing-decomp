// Accepted-hit impact effects of FUN_00412650 (IDs 0 to 9) and terrain expiries of
// FUN_004128f0. Missile (ID 3) timing is pinned to the Original effect-manager snapshots
// of mcr13-v-missile-dump-d (creation at tick 531, one-shot at slot 13). The other
// timelines are pinned to scene_effects snapshots of the QA runs named beside them
// (analysis/evidence/MCR-13-PROJECTILE-IMPACT-SLOTS.md, section "Captured impact records").

#include "mcr/simulation/fun_emp_impact_effects.hpp"
#include "mcr/simulation/fun_projectile_impact_effects.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <span>
#include <utility>

using namespace mcr::simulation;

namespace {

FunFrontProjectileWorld::Hit make_hit(std::int32_t weapon_id, bool blocked = false) {
    return {0, 1, blocked, false, weapon_id, {4.8782F, -2.4392F}, {0.0F, -0.0582878F, 0.03F}, 0, 0.03F, false};
}

} // namespace

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) { std::cerr << label << "\n"; ++failures; }
    };

    // Table values: sprite-object +0x74 and +0x6a, read from the Original snapshot.
    check(find_fun_impact_slot(13) && find_fun_impact_slot(13)->countdown == 3 &&
              find_fun_impact_slot(13)->frames == 19 && !find_fun_impact_slot(13)->loops,
          "slot 13 matches the captured sprite object (countdown 3, 19 frames, one-shot)");
    check(find_fun_impact_slot(15) && find_fun_impact_slot(15)->countdown == 8 &&
              find_fun_impact_slot(15)->frames == 9,
          "slot 15 matches the captured EMP contact object");
    check(find_fun_impact_slot(18) && find_fun_impact_slot(18)->loops, "slot 18 loops (flag bit 1)");
    check(!find_fun_impact_slot(4), "slots outside the table are not defined");

    // Missile (ID 3): world effect at the projectile position. Snapshot ticks
    // 531, 533, 536, 545, 560, 569 and 586 (frame, countdown) are pinned below.
    {
        FunProjectileImpactEffects effects;
        const std::array<FunFrontProjectileWorld::Hit, 1> hits{{make_hit(3)}};
        effects.add(hits);
        effects.step();  // tick 531 (creation step)
        check(effects.effects().size() == 1 && effects.effects()[0].slot == 13 &&
              effects.effects()[0].frame == 0 && effects.effects()[0].countdown == 2 &&
              !effects.effects()[0].attached && effects.effects()[0].victim == kWorldVictim,
              "Missile creates one unattached slot-13 effect at tick 531 (frame 0, countdown 2)");
        const auto advance_to = [&](int ticks) { for (int i = 0; i < ticks; ++i) effects.step(); };
        advance_to(2);  // 533
        check(effects.effects()[0].frame == 1 && effects.effects()[0].countdown == 3,
              "Missile frame 1 at tick 533 (captured countdown 3)");
        advance_to(3);  // 536
        check(effects.effects()[0].frame == 2 && effects.effects()[0].countdown == 3,
              "Missile frame 2 at tick 536");
        advance_to(9);  // 545
        check(effects.effects()[0].frame == 5 && effects.effects()[0].countdown == 3,
              "Missile frame 5 at tick 545");
        advance_to(15);  // 560
        check(effects.effects()[0].frame == 10 && effects.effects()[0].countdown == 3,
              "Missile frame 10 at tick 560");
        advance_to(9);  // 569
        check(effects.effects()[0].frame == 13 && effects.effects()[0].countdown == 3,
              "Missile frame 13 at tick 569");
        advance_to(17);  // 586
        check(effects.effects().size() == 1 && effects.effects()[0].frame == 18,
              "Missile is still on its last frame (18) at tick 586");
        advance_to(1);  // 587: frame 19 ends the one-shot; the captured snapshot at 590 is empty
        check(effects.effects().empty(), "Missile one-shot ends at frame 19 (tick 587)");
    }

    // Attached and other world IDs.
    {
        FunProjectileImpactEffects effects;
        const std::array<FunFrontProjectileWorld::Hit, 2> hits{{make_hit(2), make_hit(8)}};
        effects.add(hits);
        effects.step();
        check(effects.effects().size() == 2 && effects.effects()[0].slot == 15 &&
              effects.effects()[0].attached && effects.effects()[0].countdown == 7 &&
              effects.effects()[1].slot == 19 && effects.effects()[1].attached &&
              effects.effects()[1].countdown == 6,
              "IDs 2 and 8 create attached slot 15 and slot 19 effects");
    }
    {
        FunProjectileImpactEffects effects;
        const std::array<FunFrontProjectileWorld::Hit, 5> hits{{
            make_hit(1), make_hit(5), make_hit(9), make_hit(7), make_hit(3, true)}};
        effects.add(hits);
        check(effects.effects().size() == 4 && effects.effects()[0].slot == 13 &&
              effects.effects()[1].slot == 13 && effects.effects()[2].slot == 13 &&
              effects.effects()[3].slot == 20 && !effects.effects()[3].attached,
              "IDs 1, 5, 9 and 7 create world effects; the blocked Missile creates none");
    }
    {
        // ID 0 (machine gun): attached to the victim at the contact point, slot 11. The
        // arg4 gate is the victim's health not below zero after the hit.
        FunProjectileImpactEffects effects;
        FunFrontProjectileWorld::Hit destroying = make_hit(0);
        destroying.destroyed_after_hit = true;
        const std::array<FunFrontProjectileWorld::Hit, 1> alive{{make_hit(0)}};
        effects.add(alive);
        check(effects.effects().size() == 1 && effects.effects()[0].slot == 11 &&
              effects.effects()[0].attached && effects.effects()[0].victim == 1 &&
              effects.effects()[0].countdown == 6,
              "ID 0 creates an attached slot-11 effect when the victim survives");
        const std::array<FunFrontProjectileWorld::Hit, 1> killed{{destroying}};
        effects.clear();
        effects.add(killed);
        check(effects.effects().empty(), "ID 0 creates nothing when the hit destroys the victim");
        effects.clear();
        const std::array<FunFrontProjectileWorld::Hit, 2> rest{{make_hit(4), make_hit(6)}};
        effects.add(rest);
        check(effects.effects().empty(), "IDs 4 and 6 use their own lists");
    }
    // Captured machine-gun vehicle hit (mcr13-t3-mg-hit-b): hit at tick 528, P1 health 60 to 54.
    {
        FunProjectileImpactEffects effects;
        const std::array<FunFrontProjectileWorld::Hit, 1> hits{{make_hit(0)}};
        effects.add(hits);
        effects.step();  // 528
        check(effects.effects().size() == 1 && effects.effects()[0].frame == 0 &&
              effects.effects()[0].countdown == 5, "MG hit at 528: frame 0, countdown 5");
        const auto advance_to = [&](int ticks) { for (int i = 0; i < ticks; ++i) effects.step(); };
        advance_to(4);  // 532
        check(effects.effects()[0].frame == 0 && effects.effects()[0].countdown == 1,
              "MG hit at 532: frame 0, countdown 1");
        advance_to(1);  // 533
        check(effects.effects()[0].frame == 1 && effects.effects()[0].countdown == 6,
              "MG hit at 533: frame 1, countdown 6 (reload)");
        advance_to(11);  // 544
        check(effects.effects()[0].frame == 2 && effects.effects()[0].countdown == 1,
              "MG hit frame 2 at 544 (captured frame 2 from 539)");
    }
    // Captured Homing (ID 1) hit (mcr13-t6-homing-hit-d): slot 13 world at tick 588.
    {
        FunProjectileImpactEffects effects;
        const std::array<FunFrontProjectileWorld::Hit, 1> hits{{make_hit(1)}};
        effects.add(hits);
        effects.step();  // 588
        check(effects.effects().size() == 1 && effects.effects()[0].slot == 13 &&
              !effects.effects()[0].attached && effects.effects()[0].countdown == 2,
              "Homing creates a world slot-13 effect at 588 (countdown 2)");
        const auto advance_to = [&](int ticks) { for (int i = 0; i < ticks; ++i) effects.step(); };
        advance_to(2);  // 590
        check(effects.effects()[0].frame == 1 && effects.effects()[0].countdown == 3,
              "Homing frame 1 at 590 (captured countdown 3)");
        advance_to(16);  // 606
        check(effects.effects()[0].frame == 6 && effects.effects()[0].countdown == 2,
              "Homing frame 6 at 606 (captured countdown 2)");
    }
    // Captured Plasma (ID 2) hit (mcr13-t7-plasma-hit-a): slot 15 attached at tick 552.
    {
        FunProjectileImpactEffects effects;
        const std::array<FunFrontProjectileWorld::Hit, 1> hits{{make_hit(2)}};
        effects.add(hits);
        effects.step();  // 552
        check(effects.effects().size() == 1 && effects.effects()[0].slot == 15 &&
              effects.effects()[0].attached && effects.effects()[0].countdown == 7,
              "Plasma creates an attached slot-15 effect at 552 (countdown 7)");
        const auto advance_to = [&](int ticks) { for (int i = 0; i < ticks; ++i) effects.step(); };
        advance_to(6);  // 558
        check(effects.effects()[0].frame == 0 && effects.effects()[0].countdown == 1,
              "Plasma frame 0 at 558 (captured countdown 1)");
        advance_to(1);  // 559
        check(effects.effects()[0].frame == 1 && effects.effects()[0].countdown == 8,
              "Plasma frame 1 at 559 (captured countdown 8)");
    }
    // Captured Quantumtorpedo (ID 7) hit (mcr13-t9-quantum-hit-a): slot 20 world at tick 584.
    {
        FunProjectileImpactEffects effects;
        const std::array<FunFrontProjectileWorld::Hit, 1> hits{{make_hit(7)}};
        effects.add(hits);
        effects.step();  // 584
        check(effects.effects().size() == 1 && effects.effects()[0].slot == 20 &&
              !effects.effects()[0].attached && effects.effects()[0].countdown == 1,
              "Quantumtorpedo creates a world slot-20 effect at 584 (countdown 1 after the step)");
        effects.step();  // 585
        check(effects.effects()[0].frame == 1 && effects.effects()[0].countdown == 2,
              "Quantumtorpedo frame 1 at 585 (captured countdown 2)");
    }
    // Captured Disruptor (ID 8) hits (mcr13-t10-disruptor-hit-a): two attached slot-19 records at 565.
    {
        FunProjectileImpactEffects effects;
        const std::array<FunFrontProjectileWorld::Hit, 2> hits{{make_hit(8), make_hit(8)}};
        effects.add(hits);
        effects.step();  // 565
        check(effects.effects().size() == 2 && effects.effects()[0].slot == 19 &&
              effects.effects()[1].slot == 19 && effects.effects()[0].attached &&
              effects.effects()[0].countdown == 6, "Disruptor creates two attached slot-19 effects at 565");
    }
    // Terrain expiries (FUN_004128f0): table, expiry filter, position, layer and world victim.
    {
        const std::array<std::pair<std::int32_t, std::uint8_t>, 10> table{{
            {0, 11}, {1, 13}, {2, 15}, {3, 13}, {4, 16}, {5, 11}, {6, 15}, {7, 20}, {8, 19}, {9, 11}}};
        bool table_ok = true;
        for (const auto& [id, slot] : table) table_ok = table_ok && fun_terrain_impact_slot(id) == slot;
        check(table_ok && !fun_terrain_impact_slot(10) && !fun_terrain_impact_slot(-1),
              "terrain slots by ID match the FUN_004128f0 field reads; other IDs have none");

        const mcr::formats::AsphaltDuellCoursePoint point{5.19F, 3.42F, 0.11F};
        FunProjectileImpactEffects effects;
        const std::array<FunProjectileExpiryEvent, 6> expired{{
            {3, 0, point, FunProjectileExpiry::ground, 1},
            {4, 3, point, FunProjectileExpiry::edge, 0},
            {5, 6, point, FunProjectileExpiry::lifetime, 0},
            {6, 2, point, FunProjectileExpiry::lifetime, 0},
            {7, 1, point, FunProjectileExpiry::other, 0},
            {8, 9, point, FunProjectileExpiry::ground, 0}}};
        effects.add_terrain(expired);
        check(effects.effects().size() == 4, "ground and edge expiries spawn; lifetime only for ID 6; other reasons none");
        check(effects.effects()[0].slot == 11 && effects.effects()[0].layer == 1 &&
              effects.effects()[0].victim == kWorldVictim && !effects.effects()[0].attached &&
              effects.effects()[0].position.x == point.x && effects.effects()[0].position.z == point.z &&
              effects.effects()[0].countdown == 6 && effects.effects()[0].frame == 0,
              "ground expiry of ID 0 spawns a world slot-11 effect at the expiry position");
        check(effects.effects()[1].slot == 13 && effects.effects()[2].slot == 15 &&
              effects.effects()[3].slot == 11, "edge (ID 3 -> 13), lifetime (ID 6 -> 15) and ID 9 ground -> 11");
    }
    // Captured terrain records (mcr13-t1-mg-wall-a, ground at 514, slot 11) and
    // (mcr13-r202-w43-plasma-original, ground at 534, slot 15) pin the frame timing.
    {
        FunProjectileImpactEffects effects;
        const mcr::formats::AsphaltDuellCoursePoint point{5.042F, 3.356F, 0.04F};
        const std::array<FunProjectileExpiryEvent, 1> expired{{{14, 0, point, FunProjectileExpiry::ground, 0}}};
        effects.add_terrain(expired);
        effects.step();  // 514
        check(effects.effects().size() == 1 && effects.effects()[0].countdown == 5 &&
              effects.effects()[0].frame == 0, "MG ground terrain at 514: frame 0, countdown 5");
        const auto advance_to = [&](int ticks) { for (int i = 0; i < ticks; ++i) effects.step(); };
        advance_to(6);  // 520
        check(effects.effects()[0].frame == 1 && effects.effects()[0].countdown == 5,
              "MG ground terrain at 520: frame 1, countdown 5");
        advance_to(42);  // 562, past the last captured frame
        check(effects.effects()[0].frame == 8, "MG ground terrain advances one frame per six ticks");
    }
    {
        FunProjectileImpactEffects effects;
        const mcr::formats::AsphaltDuellCoursePoint point{-3.3699F, 4.4517F, 0.04F};
        const std::array<FunProjectileExpiryEvent, 1> expired{{{0, 2, point, FunProjectileExpiry::ground, 0}}};
        effects.add_terrain(expired);
        effects.step();  // 534
        check(effects.effects().size() == 1 && effects.effects()[0].slot == 15 &&
              effects.effects()[0].countdown == 7, "Plasma ground terrain at 534: slot 15, countdown 7");
        const auto advance_to = [&](int ticks) { for (int i = 0; i < ticks; ++i) effects.step(); };
        advance_to(6);  // 540
        check(effects.effects()[0].frame == 0 && effects.effects()[0].countdown == 1,
              "Plasma ground terrain at 540: frame 0, countdown 1");
        advance_to(19);  // 559
        check(effects.effects()[0].frame == 3 && effects.effects()[0].countdown == 6,
              "Plasma ground terrain at 559: frame 3, countdown 6 (captured)");
    }

    // Object-pass effects (MCR-13 round 21). Timelines are the Original scene_effects
    // snapshots of mcr13-x1-emp-mine-contact-a (slot 12 at 600 and slot 18 at 600),
    // mcr13-x1-mine-contact-a and mcr13-x1-cluster-contact-a (slot 13 at 600 and 601) and
    // mcr13-x1-cluster-frag-a (slot 12 expiry at 612, slot 13 fragment hit at 697).
    {
        FunProjectileImpactEffects effects;
        effects.add_world(12, {4.8526458F, -1.1997917F, 0.0F}, 0);  // EMP mine contact at 600
        effects.step();
        check(effects.effects().size() == 1 && effects.effects()[0].slot == 12 &&
              effects.effects()[0].victim == kWorldVictim && effects.effects()[0].countdown == 3 &&
              effects.effects()[0].frame == 0, "EMP-mine slot 12 at 600: world, countdown 3 (captured)");
        const auto advance_to = [&](int ticks) { for (int i = 0; i < ticks; ++i) effects.step(); };
        advance_to(3);  // 603
        check(effects.effects()[0].frame == 1 && effects.effects()[0].countdown == 4,
              "EMP-mine slot 12 at 603: frame 1, countdown 4 (captured)");
        advance_to(7);  // 610
        check(effects.effects()[0].frame == 2 && effects.effects()[0].countdown == 1,
              "EMP-mine slot 12 at 610: frame 2, countdown 1 (captured)");
        advance_to(39);  // 649
        check(effects.effects()[0].frame == 12 && effects.effects()[0].countdown == 2,
              "EMP-mine slot 12 at 649: frame 12, countdown 2 (captured)");
    }
    {
        FunProjectileImpactEffects effects;
        effects.add_world(12, {4.8526458F, -2.2237458F, 0.01F}, 0);  // cluster expiry at 612
        effects.step();
        const auto advance_to = [&](int ticks) { for (int i = 0; i < ticks; ++i) effects.step(); };
        advance_to(84);  // 696
        check(effects.effects().size() == 1 && effects.effects()[0].frame == 21 &&
              effects.effects()[0].countdown == 3, "cluster expiry slot 12 at 696: frame 21, countdown 3");
        advance_to(3);  // 699
        check(effects.effects()[0].frame == 22 && effects.effects()[0].countdown == 4,
              "cluster expiry slot 12 at 699: frame 22, countdown 4 (captured)");
        advance_to(4);  // 703: the 23rd frame ends the one-shot record
        check(effects.effects().empty(), "cluster expiry slot 12 is removed at 703 (captured)");
    }
    {
        FunProjectileImpactEffects effects;
        effects.add_world(13, {4.8526458F, -1.1997917F, 0.0F}, 0);  // mine contact at 600
        effects.step();
        check(effects.effects().size() == 1 && effects.effects()[0].slot == 13 &&
              effects.effects()[0].countdown == 2, "standard mine slot 13 at 600: countdown 2 (captured)");
        effects.add_emp_attachment(1, 0);  // EMP-mine attachment, the same tick
        effects.step();
        check(effects.effects().size() == 2 && effects.effects()[1].slot == 18 &&
              effects.effects()[1].attached && effects.effects()[1].victim == 1 &&
              effects.effects()[1].position.z == 0.04F, "EMP-mine slot 18 is attached to the victim");
    }
    {
        FunProjectileImpactEffects effects;
        const auto fragment = make_hit(9);  // cluster fragment vehicle hit at 697
        effects.add(std::span<const FunFrontProjectileWorld::Hit>(&fragment, 1));
        effects.step();
        check(effects.effects().size() == 1 && effects.effects()[0].slot == 13 &&
              effects.effects()[0].victim == kWorldVictim && effects.effects()[0].countdown == 2,
              "cluster fragment hit at 697: slot 13 world, countdown 2 (captured)");
    }
    {
        FunEmpImpactEffects emp;
        emp.add_mine_start(1, 0);
        emp.step();
        check(emp.effects().size() == 1 && emp.effects()[0].effect_id == 18 && emp.effects()[0].countdown == 1 &&
              emp.effects()[0].attached, "EMP-mine start: slot 18 attached, countdown 1 at 600");
    }

    if (failures != 0) {
        std::cerr << failures << " projectile impact check(s) failed\n";
        return 1;
    }
    std::cout << "fun projectile impact tests passed\n";
    return 0;
}
