// The lights of a fight on a night course. They are plain data, so this needs no
// OpenGL context.
#include "race/hd/effect_lights.hpp"

#include <array>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace mcr::app::race;
namespace hd = mcr::hd;
namespace simulation = mcr::simulation;

int failures = 0;
void check(bool ok, const std::string &what) {
    if (ok)
        return;
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
}

bool near(double a, double b, double by = 1e-4) { return std::abs(a - b) <= by; }

// A view of 1280x720 pixels with the origin of the world in its middle.
hd::CullView view_at(hd::LightingQuality quality = hd::LightingQuality::high) {
    hd::CullView view{-640.0, -360.0, 1280.0, 720.0};
    view.camera_matrix = {199.12127F, 199.12127F, 0.0F, 0.0F, -68.10348F, 68.10348F,
                          264.61744F, 0.0F,       0.0F, 0.0F, 1.0F,       0.0F,
                          0.0F,       0.0F,       0.0F, 1.0F};
    view.quality = quality;
    return view;
}

void a_destroyed_car_burns() {
    const auto at = [](int age, int layer = 0) {
        const std::array fires{CarFire{{1.0, 0.5, 0.2}, age, layer}};
        return effect_lights({.fires = fires}, view_at());
    };
    const auto first = at(0);
    check(first.size() == 1U && near(first[0].intensity, 5.5) && near(first[0].range, 4.2) &&
              near(first[0].position[2], 0.34) && first[0].priority == 120,
          "an explosion starts as a strong flash over the car");
    check(at(20).size() == 1U && at(20)[0].intensity < first[0].intensity / 2.0F,
          "the flash of an explosion fades");
    check(at(-1).empty(), "a car that drives does not burn");
    check(at(0, 3)[0].layer == 1 && at(0)[0].layer == 0, "an explosion keeps the layer of its car");
}

} // namespace

int main() {
    a_destroyed_car_burns();
    if (failures == 0)
        std::cout << "effect lights: all checks passed\n";
    return failures == 0 ? 0 : 1;
}
