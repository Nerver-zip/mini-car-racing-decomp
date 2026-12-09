#pragma once

#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/fun_gameplay_rng.hpp"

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

    [[nodiscard]] bool latched() const noexcept { return latched_; }

    // One per-tick evaluation in the original order. Returns true when the
    // presentation branch runs (alive and latched on entry to the tick).
    bool tick(std::int32_t health, bool car_alive, std::uint32_t* cosmetic_rng = nullptr) noexcept {
        bool presentation = false;
        if (!car_alive) {
            latched_ = false;          // 0x40b7d7
        } else {
            presentation = latched_;   // 0x40b6a5 consumer
            if (presentation && --presentation_countdown_ < 0) {
                presentation_countdown_ = 3;  // 120 Hz: FUN_0040b460 0x40b6c6..0x40b6e9
                if (cosmetic_rng) {
                    (void)next_fun_cosmetic_random(*cosmetic_rng);
                    (void)next_fun_cosmetic_random(*cosmetic_rng);  // 0x40b770 loop, ebx=2
                }
            }
        }
        // Reached for dead cars too: 0x40b7d7 falls into 0x40b7ef. A destroyed
        // car (health < 0) is therefore latched again within the same tick.
        if (health < threshold && !latched_) latched_ = true;  // 0x40b7f8..0x40b802
        return presentation;
    }

    // Armor Up pickup (0x41005e) and respawn (0x40ab56).
    void clear() noexcept { latched_ = false; }

private:
    bool latched_{};
    std::int32_t presentation_countdown_{};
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
