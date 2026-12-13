// Destroyed-driver effects (FUN_004201b0 0x420528..0x42059d): the burst draws on the
// shared cosmetic LCG and the slot 14/24 explosion record. RNG states are the
// observed Original trace values (fun_cosmetic_full_calls.bin, MCR-13 round 22);
// no pixels or asset bytes are used, so this test needs no local game data.

#include "mcr/simulation/fun_destruction_effects.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <cstddef>
#include <iostream>
#include <optional>
#include <vector>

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

    // Versus Hard, course 0, seed 10000. The first two shared meshes
    // are visible on this draw sequence. Reference the first record at
    // 2960 after 13 updates from the current physics pose at 2947.
    {
        auto ring = make_destruction_ring({true, true, true});
        std::uint32_t rng = 675573142U;
        spawn_fun_debris(ring, rng, {-0.7613395346732355, 0.4642386733451387, 0.0,
            -0.05879936851227947, 0.2537418510287807, -0.14885467228155905, 0});
        CHECK(rng == 997041020U);
        CHECK(ring.size() == 14);
        std::vector<std::uint16_t> active;
        for (const auto& p : ring)
            if (p.active) active.push_back(p.object_index);
        CHECK((active == std::vector<std::uint16_t>{5, 6, 7, 9, 9, 11, 12, 13}));
        auto& first = ring.front();
        for (int i = 0; i < 13; ++i) mcr::render::integrate_destruction_particle(first, 0);
        const std::array record{first.x, first.y, first.z, first.vx, first.vy, first.vz,
            first.angle_x, first.angle_y, first.angle_z, first.omega_x, first.omega_y, first.omega_z};
        constexpr std::array expected{0xbf4ef0c2U, 0x3ef75b36U, 0x3d620c61U,
            0xbede3b2eU, 0x3e327302U, 0x3ede6cd0U, 0x3eeb5200U, 0x3e165ad3U,
            0x3e996afcU, 0x3d10d000U, 0x3c390d54U, 0x3cbcd272U};
        CHECK((std::bit_cast<std::array<std::uint32_t, 12>>(record) == expected));
    }
    {
        // Sparse group IDs keep their order. Even the two forced slots
        // consume gate draws. A skipped slot retains a previous particle.
        auto ring = make_destruction_ring({false, true, false, true});
        CHECK(ring.size() == 13 && ring[11].object_index == 12 && ring[12].object_index == 14);
        ring[0].active = true;
        ring[0].x = 5.0F;
        int draws = 0;
        const auto spawned = mcr::render::spawn_fun_destruction_burst_with(
            ring, [&](mcr::render::BurstDraw) { ++draws; return 0x3fffU; }, {});
        CHECK(draws == 25 && spawned == 2 && ring[0].active && ring[0].x == 5.0F);
        CHECK(!ring[10].active && ring[11].active && ring[12].active);
        mcr::render::integrate_destruction_particle(ring[0], 5);
        CHECK(ring[0].vz == -0.2F * 2.5F / 120.0F);
        ring[0].z = -0.1F;
        mcr::render::retire_destruction_particle(ring[0], 0.0);
        CHECK(ring[0].active);
        mcr::render::retire_destruction_particle(ring[0], 0.001);
        CHECK(!ring[0].active);
    }

    // Render anchor: pos - forward * field_7dc. A model-free car has centre zero.
    {
        OriginalVehicleState car;
        car.pos_x = 5.0; car.pos_y = -2.0; car.pos_z = 0.25;
        car.forward_x = 0.0; car.forward_y = 1.0; car.forward_z = 0.0;
        OriginalVehicleParameters params;
        CHECK(fun_render_anchor(car, params) == (std::array<double, 3U>{5.0, -2.0, 0.25}));
        // The operands are float32 before the multiply (FUN_0040b9c0 fstps): 0.1 is stored as
        // float(0.1) and the anchor is float32 as well.
        OriginalVehicleState rounded = car;
        rounded.pos_x = 0.1;
        CHECK(fun_render_anchor(rounded, params)[0] == static_cast<double>(0.1F));
        OriginalVehicleContactAnchors anchors;
        anchors.center_offset = 0.5F;
        params.model_contact_anchors = anchors;
        const auto anchor = fun_render_anchor(car, params);
        CHECK(anchor[0] == 5.0 && anchor[1] == -2.5 && anchor[2] == 0.25);
    }

    // Destroyed pass (run_fun_destroyed_pass): the previous tick's anchor is used for the
    // burst and the explosion, and every call stores the current anchor. The start-pose
    // kill's draws (62, 3539360597 -> 3566475267) follow the anchor, not the current pose.
    {
        OriginalVehicleState car;
        car.pos_x = 9.0; car.pos_y = 9.0; car.pos_z = 0.0;
        car.forward_y = 1.0;
        car.car_active = false;
        car.current_layer = 0U;
        OriginalVehicleParameters params;
        std::optional<std::array<double, 3U>> anchor{std::array<double, 3U>{
            4.852646350860596, -2.485651969909668, 0.0}};
        std::uint32_t rng = 3539360597U;
        FunProjectileImpactEffects effects;
        run_fun_destroyed_pass(true, car, params, anchor, 499U, &rng, &effects);
        CHECK(rng == 3566475267U);
        CHECK(effects.effects().size() == 1U && effects.effects()[0].slot == 14U);
        if (effects.effects().size() == 1U) {
            CHECK(effects.effects()[0].position.x == static_cast<float>(4.852646350860596));
            CHECK(effects.effects()[0].position.y == static_cast<float>(-2.485651969909668));
        }
        CHECK(anchor && (*anchor)[0] == 9.0 && (*anchor)[1] == 9.0);
    }
    // No previous anchor: the current pose is the fallback. A survivor draws nothing.
    {
        OriginalVehicleState car;
        car.pos_x = 1.0; car.pos_y = 2.0; car.car_active = true;
        OriginalVehicleParameters params;
        std::optional<std::array<double, 3U>> anchor;
        std::uint32_t rng = 42U;
        FunProjectileImpactEffects effects;
        run_fun_destroyed_pass(true, car, params, anchor, 500U, &rng, &effects);
        CHECK(rng == 42U && effects.effects().empty());
        CHECK(anchor && (*anchor)[0] == 1.0 && (*anchor)[1] == 2.0);
    }
    // Destroyed without the cosmetic state or the effect pool: no draws, anchor still stored.
    {
        OriginalVehicleState car;
        car.pos_x = 3.0; car.car_active = false;
        OriginalVehicleParameters params;
        std::optional<std::array<double, 3U>> anchor;
        std::uint32_t rng = 7U;
        run_fun_destroyed_pass(true, car, params, anchor, 499U, nullptr, nullptr);
        CHECK(rng == 7U && anchor && (*anchor)[0] == 3.0);
    }

    if (failures != 0) {
        std::cerr << "fun_destruction_effects_test: " << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "fun_destruction_effects_test passed\n";
    return 0;
}
