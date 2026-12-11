// Destroyed-driver effects (FUN_004201b0 0x420528..0x42059d): the burst draws on the
// shared cosmetic LCG and the slot 14/24 explosion record. RNG states are the
// observed Original trace values (fun_cosmetic_full_calls.bin, MCR-13 round 22);
// no pixels or asset bytes are used, so this test needs no local game data.

#include "mcr/simulation/fun_destruction_effects.hpp"

#include <cstdint>
#include <cstddef>
#include <iostream>

namespace {
int failures = 0;
#define CHECK(c)                                                            \
    do {                                                                    \
        if (!(c)) {                                                         \
            std::cerr << __FILE__ << ':' << __LINE__                       \
                      << " CHECK failed: " #c "\n";                       \
            ++failures;                                                     \
        }                                                                   \
    } while (false)

using namespace mcr::simulation;

std::size_t active_count(const std::array<mcr::render::DestructionParticle, 14U>& particles) {
    std::size_t count = 0U;
    for (const auto& particle : particles) count += particle.active ? 1U : 0U;
    return count;
}

// Advances the shared LCG once, as FUN_0044fcb0 does (same recurrence as the cosmetic stream).
std::uint32_t draw(std::uint32_t& state) {
    state = state * 214013U + 2531011U;
    return (state >> 16U) & 0x7fffU;
}
} // namespace

int main() {
    // Slot selection by coordinator tick parity (test $1, [esi+0x16d4] at 0x42054d).
    CHECK(fun_destruction_effect_slot(499) == 14);
    CHECK(fun_destruction_effect_slot(584) == 24);

    // Definitions: countdown 4 ticks per frame, 22 and 25 frames, one-shot.
    const auto slot14 = find_fun_impact_slot(14);
    CHECK(slot14 && slot14->countdown == 4 && slot14->frames == 22 && !slot14->loops);
    const auto slot24 = find_fun_impact_slot(24);
    CHECK(slot24 && slot24->countdown == 4 && slot24->frames == 25 && !slot24->loops);

    const FunDestructionPose pose{4.852646350860596, -2.485651969909668, 0.0, 0.0, 0.0, 0.0, 0U};

    // Start-pose kill at tick 499. The Original starts the burst at 3539360597 (after the
    // three pre-race allocator draws), draws 62 values (14 gates + 8 spawns x 6) and ends at
    // 3566475267. The spawned record is slot 14, countdown 4 before the tick's update.
    {
        std::uint32_t rng = 3539360597U;
        FunProjectileImpactEffects effects;
        const auto particles = spawn_fun_destruction(rng, 499, pose, effects);
        CHECK(rng == 3566475267U);
        CHECK(active_count(particles) == 8U);
        CHECK(effects.effects().size() == 1U);
        if (effects.effects().size() == 1U) {
            const auto& effect = effects.effects()[0];
            CHECK(effect.slot == 14U);
            CHECK(effect.countdown == 4);
            CHECK(effect.frame == 0U);
            CHECK(effect.victim == 0xFFU);
            CHECK(effect.layer == 0U);
            CHECK(!effect.attached);
            CHECK(!effect.loops);
        }
        effects.step();
        CHECK(effects.effects().size() == 1U && effects.effects()[0].countdown == 3);
    }

    // Quantumtorpedo kill at tick 584. The vehicle-hit draw (0x412691) comes first:
    // 3539360597 -> 159719620 (value 2437). The burst then starts at 159719620, draws 68
    // values (14 gates + 9 spawns x 6) and ends at 3013470472. The record is slot 24.
    {
        std::uint32_t rng = 3539360597U;
        CHECK(draw(rng) == 2437U);
        CHECK(rng == 159719620U);
        FunProjectileImpactEffects effects;
        const auto particles = spawn_fun_destruction(rng, 584, pose, effects);
        CHECK(rng == 3013470472U);
        CHECK(active_count(particles) == 9U);
        CHECK(effects.effects().size() == 1U && effects.effects()[0].slot == 24U);
    }

    if (failures != 0) {
        std::cerr << "fun_destruction_effects_test: " << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "fun_destruction_effects_test passed\n";
    return 0;
}
