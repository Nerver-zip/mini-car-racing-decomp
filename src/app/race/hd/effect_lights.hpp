#pragma once

#include "mcr/hd/lighting.hpp"
#include "mcr/simulation/fun_emp_impact_effects.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_laser_impact_effects.hpp"
#include "mcr/simulation/fun_nitro_flame_emitter.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace mcr::app::race {

// A destroyed car, from the tick of its explosion on.
struct CarFire {
    std::array<double, 3> at{};
    int age{};
    int layer{};
};

// What glows in one frame. It is only read.
struct EffectScene {
    std::span<const CarFire> fires{};
    std::span<const simulation::FunFrontProjectileWorld::Shot> shots{};
    std::span<const simulation::FunRearMineWorld::Mine> mines{};
    std::span<const simulation::FunEmpImpactVisual> hits{};
    std::span<const simulation::FunLaserImpactVisual> laser_hits{};
    std::span<const simulation::FunNitroFlameRecord> flames{};
};

enum class EffectKind : std::uint8_t { fire, hit, mine, shot, nitro };

struct EffectLight {
    hd::DynamicLightInput light;
    EffectKind kind{};
    int id{}; // weapon of a shot, rear weapon of a mine, sprite slot of a hit
};

// The lights that effects throw on a night course: only those that the view can show,
// and no more than the quality allows. Car explosions come on top of that number.
[[nodiscard]] std::vector<EffectLight> effect_lights(const EffectScene &scene,
                                                     const hd::CullView &view);

} // namespace mcr::app::race
