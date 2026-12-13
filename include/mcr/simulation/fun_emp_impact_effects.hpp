#pragma once

#include "mcr/simulation/fun_front_projectile_world.hpp"
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace mcr::simulation {

// Bounded ID-6 impact entries from FUN_00412650/FUN_004128f0. The Original's
// 140-entry pool is shared with other effects; saturation is not reconstructed.
struct FunEmpImpactEffect {
    formats::AsphaltDuellCoursePoint position{};
    std::uint8_t victim{};
    std::uint8_t layer{};
    std::uint8_t effect_id{};
    std::uint8_t frame{};
    std::int16_t countdown{};
    bool attached{};
};

struct FunEmpImpactVisual {
    std::array<float, 3U> position{};
    std::uint8_t effect_id{};
    std::uint8_t frame{};
    std::uint8_t layer{};
    bool biased_depth{true};
};

class FunEmpImpactEffects {
public:
    void clear() noexcept { effects_.clear(); }
    void add(std::span<const FunFrontProjectileWorld::Hit> hits) {
        for (const auto& hit : hits) {
            if (hit.weapon_id != 6 || hit.blocked) continue;
            if (effects_.size() < 140U)
                effects_.push_back({hit.local_impact, hit.victim, hit.layer, 15U, 0U, 8, true});
            if (hit.emp_started && effects_.size() < 140U)
                effects_.push_back({{0.0F, 0.0F, 0.04F}, hit.victim, hit.layer, 18U, 0U, 2, true});
            if (effects_.size() < 140U)
                effects_.push_back({{hit.position[0], hit.position[1], hit.impact_z},
                                    hit.victim, hit.layer, 15U, 0U, 8, false});
        }
    }
    // Attached slot-18 effect of an EMP-mine contact whose activation started
    // (FUN_00407850 call at 0x40ffbf; the pose offset (0, 0, 0.04) is captured).
    void add_mine_start(std::uint8_t victim, std::uint8_t layer) {
        if (effects_.size() < 140U)
            effects_.push_back({{0.0F, 0.0F, 0.04F}, victim, layer, 18U, 0U, 2, true});
    }
    void step() {
        for (auto& effect : effects_) {
            if (--effect.countdown < 1) {
                ++effect.frame;
                effect.countdown = effect.effect_id == 18U ? 2 : 8;
                if (effect.effect_id == 18U && effect.frame >= 30U) effect.frame = 0U;
            }
        }
        for (std::size_t i = 0; i < effects_.size();) {
            if (effects_[i].effect_id == 15U && effects_[i].frame >= 9U) {
                effects_[i] = effects_.back(); effects_.pop_back();
            } else ++i;
        }
    }
    template <class IsActive>
    void remove_inactive_emp(IsActive is_active) {
        for (std::size_t i = 0; i < effects_.size();) {
            if (effects_[i].effect_id == 18U && !is_active(effects_[i].victim)) {
                effects_[i] = effects_.back(); effects_.pop_back();
            } else ++i;
        }
    }
    [[nodiscard]] std::span<const FunEmpImpactEffect> effects() const noexcept { return effects_; }
private:
    std::vector<FunEmpImpactEffect> effects_;
};
} // namespace mcr::simulation
