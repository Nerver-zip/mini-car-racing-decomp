#pragma once

#include "mcr/simulation/fun_front_projectile_world.hpp"
#include <cstdint>
#include <span>
#include <vector>

namespace mcr::simulation {

// Laser's attached effect in FUN_00407850 / FUN_00407950. Its observed
// definition has nine frames and a six-update countdown. The original pool
// also holds other effect kinds; full-pool interactions are not reconstructed.
struct FunLaserImpactEffect {
    formats::AsphaltDuellCoursePoint local{};
    std::uint8_t victim{};
    std::uint8_t layer{};
    std::uint8_t frame{};
    std::int16_t countdown{6};
};
struct FunLaserImpactVisual {
    std::array<float, 3U> position{};
    std::uint8_t frame{};
    std::uint8_t layer{};
};
class FunLaserImpactEffects {
public:
    void clear() noexcept { effects_.clear(); }
    void add(std::span<const FunFrontProjectileWorld::Hit> hits) {
        for (const auto& hit : hits) {
            if (hit.weapon_id != 4 || hit.blocked) continue;
            // Unreconstructed shared-pool saturation: drop additional effects.
            if (effects_.size() >= 140U) continue;
            effects_.push_back({hit.local_impact, hit.victim, hit.layer, 0U, 6});
        }
    }
    void step() {
        for (auto& effect : effects_) {
            --effect.countdown;
            if (effect.countdown < 1) { ++effect.frame; effect.countdown = 6; }
        }
        for (std::size_t i = 0; i < effects_.size();) {
            if (effects_[i].frame >= 9U) {
                effects_[i] = effects_.back(); effects_.pop_back();
            } else ++i;
        }
    }
    [[nodiscard]] std::span<const FunLaserImpactEffect> effects() const noexcept { return effects_; }
private:
    std::vector<FunLaserImpactEffect> effects_;
};
} // namespace mcr::simulation
