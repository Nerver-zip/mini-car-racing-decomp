#pragma once

#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/fun_gameplay_rng.hpp"

#include <array>
#include <cstdint>

namespace mcr::simulation {

// Original vehicle byte +0xa14, the low-health latch (MCR-13-EQUIPMENT-CAPACITY.md).
//
// Set (FUN_0040b460, 0x40b7ef..0x40b802): while the car is alive and health
// is below 30 (0x1e) and the latch is clear, the latch is set and the
// accumulator +0x444 is reset.
//
// Clear: the dead-car branch (0x40b4c8 -> 0x40b7d7, which writes +0xa14 = 0,
// +0x444 = 0, +0xb30 = 0 and then falls through to the set test below); the
// Armor Up pickup (0x41005e); and the activation path FUN_0040ab00 (0x40ab56).
//
// Consumer: the presentation branch at 0x40b6a5..0x40b6ad runs only while the
// latch is set. It drives a countdown at +0x2f0 and a 26-entry ring at +0x2ec.
// No gameplay field is read by it, so the native latch has no effect on damage,
// collision, handling or the refill logic.
class FunLowHealthLatch {
public:
    static constexpr std::int32_t threshold = 30;
    static constexpr std::size_t particle_capacity = 26;
    struct Particle {
        std::array<float, 3> velocity{};
        std::int16_t age{};
        std::uint8_t layer{};
        bool active{};
        bool velocity_known{};
    };

    [[nodiscard]] bool latched() const noexcept { return latched_; }
    [[nodiscard]] const std::array<Particle, particle_capacity>& particles() const noexcept { return particles_; }
    [[nodiscard]] std::int32_t particle_cursor() const noexcept { return particle_cursor_; }
    [[nodiscard]] std::int32_t presentation_countdown() const noexcept { return presentation_countdown_; }

    // One per-tick evaluation in the original order. Returns true when the
    // presentation branch runs (alive and latched on entry to the tick).
    bool tick(std::int32_t health, bool car_alive, std::uint32_t* cosmetic_rng = nullptr,
              std::uint8_t layer = 0U, FunCosmeticObserver observer = {}) noexcept {
        bool presentation = false;
        if (!car_alive) {
            latched_ = false;          // 0x40b7d7
        } else {
            presentation = latched_;   // 0x40b6a5 consumer
            if (presentation && --presentation_countdown_ < 0) {
                presentation_countdown_ = 3;  // 120 Hz: FUN_0040b460 0x40b6c6..0x40b6e9
                auto& particle = particles_[static_cast<std::size_t>(particle_cursor_ % particle_capacity)];
                particle = {};
                particle.active = true;
                particle.layer = layer; // original car +0x7b8 at emission
                particle.velocity[2] = 0.2F;
                if (cosmetic_rng) {
                    for (std::size_t axis = 0; axis < 2; ++axis) {
                        const auto before = *cosmetic_rng;
                        const auto draw = next_fun_cosmetic_random(*cosmetic_rng);
                        observer.observe(FunCosmeticDraw::low_health, before, *cosmetic_rng);
                        // x87: float(draw) / float(32767) - float(0.5), then / float(5.8).
                        particle.velocity[axis] = static_cast<float>(
                            (static_cast<long double>(static_cast<float>(draw)) / 32767.0F - 0.5F) / 5.8F);
                    }
                    particle.velocity_known = true;
                }
                particle_cursor_ = particle_cursor_ % static_cast<std::int32_t>(particle_capacity) + 1;
            }
        }
        // Reached for dead cars too: 0x40b7d7 falls into 0x40b7ef. A destroyed
        // car (health < 0) is therefore latched again within the same tick.
        if (health < threshold && !latched_) latched_ = true;  // 0x40b7f8..0x40b802
        // 0x40b81e..0x40b857: aging still runs after destruction. The
        // captured sprite bank has 13 frames and advances every four ticks.
        for (auto& particle : particles_) {
            if (!particle.active) continue;
            ++particle.age;
            if (particle.age / 4 >= 13) particle.active = false;
        }
        return presentation;
    }

    // Armor Up pickup (0x41005e) and respawn (0x40ab56).
    void clear() noexcept { latched_ = false; }

private:
    bool latched_{};
    std::int32_t presentation_countdown_{};
    std::int32_t particle_cursor_{};
    std::array<Particle, particle_capacity> particles_{};
};

// Definition 9 (Armor Up) contact, 0x410034..0x410081: the latch is cleared,
// health becomes the upgraded maximum (+0x904 -> +0x908, equal to max_health
// in this model) without comparing with the current health. The caller
// consumes the object.
inline void fun_armor_up_pickup(OriginalVehicleState& car, FunLowHealthLatch& latch) noexcept {
    latch.clear();
    car.current_health = car.max_health;
}

} // namespace mcr::simulation
