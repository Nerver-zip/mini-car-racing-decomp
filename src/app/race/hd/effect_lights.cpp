#include "effect_lights.hpp"

#include <algorithm>

namespace mcr::app::race {
namespace {

hd::DynamicLightInput fire_light(const CarFire &fire) {
    const float decay = 1.0F - static_cast<float>(fire.age) / 44.0F;
    hd::DynamicLightInput blast;
    blast.position = {static_cast<float>(fire.at[0]), static_cast<float>(fire.at[1]),
                      static_cast<float>(fire.at[2]) + 0.14F};
    blast.color = {1.0F, 0.50F, 0.12F};
    blast.intensity = 5.5F * decay * decay;
    blast.range = 4.2F;
    blast.layer = fire.layer == 0 ? 0 : 1;
    blast.priority = 120;
    return blast;
}

} // namespace

std::vector<hd::DynamicLightInput> effect_lights(const EffectScene &scene, const hd::CullView &) {
    std::vector<hd::DynamicLightInput> lights;
    for (const auto &fire : scene.fires)
        if (fire.age >= 0 && fire.age < 44)
            lights.push_back(fire_light(fire));
    for (const auto &flame : scene.flames.first(std::min<std::size_t>(scene.flames.size(), 2U))) {
        hd::DynamicLightInput glow;
        glow.position = {flame.position[0], flame.position[1], flame.position[2] + 0.04F};
        glow.color = {1.0F, 0.56F, 0.18F};
        glow.intensity = 1.05F;
        glow.range = 1.65F;
        glow.layer = flame.layer == 0 ? 0 : 1;
        glow.priority = 45;
        lights.push_back(glow);
    }
    return lights;
}

} // namespace mcr::app::race
