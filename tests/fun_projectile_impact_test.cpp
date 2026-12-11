// Accepted-hit impact effects of FUN_00412650 for IDs 1, 2, 3, 5, 7, 8 and 9.
// Missile (ID 3) timing is pinned to the Original effect-manager snapshots of
// mcr13-v-missile-dump-d (creation at tick 531, one-shot at slot 13).

#include "mcr/simulation/fun_projectile_impact_effects.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <span>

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
              !effects.effects()[0].attached && effects.effects()[0].victim == 1,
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
        FunProjectileImpactEffects effects;
        const std::array<FunFrontProjectileWorld::Hit, 3> hits{{make_hit(0), make_hit(4), make_hit(6)}};
        effects.add(hits);
        check(effects.effects().empty(), "IDs 0, 4 and 6 use their own lists");
    }

    if (failures != 0) {
        std::cerr << failures << " projectile impact check(s) failed\n";
        return 1;
    }
    std::cout << "fun projectile impact tests passed\n";
    return 0;
}
