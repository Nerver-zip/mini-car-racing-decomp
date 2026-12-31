#pragma once

#include "mcr/hd/lighting.hpp"
#include "mcr/simulation/fun_nitro_flame_emitter.hpp"

#include <array>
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
    std::span<const simulation::FunNitroFlameRecord> flames{};
};

// The lights that effects throw on a night course.
[[nodiscard]] std::vector<hd::DynamicLightInput> effect_lights(const EffectScene &scene,
                                                               const hd::CullView &view);

} // namespace mcr::app::race
