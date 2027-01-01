// The geometry that dynamic light reads from wreck parts and cars. It needs no
// OpenGL context: a model is made before anything is drawn.
#include "race/hd/models.hpp"

#include <array>
#include <cmath>
#include <iostream>
#include <string>

namespace {

using namespace mcr::app::race;

int failures = 0;
void check(bool ok, const std::string &what) {
    if (ok) return;
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
}

// Towards the race camera.
constexpr std::array<double, 3> to_camera{0.664463, -0.664463, 0.342020};
double towards_camera(const float (&n)[3]) {
    return n[0] * to_camera[0] + n[1] * to_camera[1] + n[2] * to_camera[2];
}

std::array<float, 16> camera_basis() {
    return {12.0F, 12.0F, 0.0F, 0.0F, -4.0F, 4.0F, 15.0F, 0.0F,
            12.0F, -12.0F, 6.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F};
}

// A cube whose faces look outwards.
DestructionRenderMesh cube(std::uint8_t flags) {
    DestructionRenderMesh mesh;
    for (int i = 0; i < 8; ++i)
        mesh.vertices.push_back({{i & 1 ? 500.0 : -500.0, i & 2 ? 500.0 : -500.0,
                                  i & 4 ? 500.0 : -500.0}});
    constexpr std::array<std::array<std::uint32_t, 4>, 6> corners{{{4, 5, 7, 6},
                                                                   {0, 2, 3, 1},
                                                                   {0, 1, 5, 4},
                                                                   {2, 6, 7, 3},
                                                                   {1, 3, 7, 5},
                                                                   {0, 4, 6, 2}}};
    for (const auto &c : corners) {
        DestructionRenderFace face;
        std::copy(c.begin(), c.end(), face.vertex_indices.begin());
        face.corner_count = 4U;
        face.backface_flags = flags;
        mesh.faces.push_back(face);
    }
    return mesh;
}

Model tumbled(std::array<std::int16_t, 3> angles, std::uint8_t flags = 0U) {
    return part_model(cube(flags), camera_basis(), angles, {100, 100}, mcr::hd::Layer::ground, {},
                      std::array<double, 3>{1.0, 2.0, 0.5});
}

void wreck_light_turns_with_the_part() {
    // At rest the camera sees the sides towards +x, -y and +z.
    const auto still = tumbled({0, 0, 0});
    check(still.faces.size() == 3U, "three sides of a cube are visible");
    // Turned an eighth about the vertical, one side faces the camera squarely.
    const auto turned = tumbled({8192, 0, 0});
    bool squarely = false;
    for (const auto &face : turned.faces) {
        const auto &n = face.corners[0].normal;
        squarely = squarely || (std::abs(n[0] - 0.7071F) < 0.01F && std::abs(n[1] + 0.7071F) < 0.01F);
    }
    check(squarely, "the light on a side follows the part's turn");
    // What the camera sees is turned towards it, whatever the tumble.
    for (int step = 0; step < 200; ++step) {
        const std::array angles{static_cast<std::int16_t>(step * 7919),
                                static_cast<std::int16_t>(step * 5003),
                                static_cast<std::int16_t>(step * 3001)};
        const auto model = tumbled(angles);
        check(!model.faces.empty(), "a cube is visible from anywhere");
        for (const auto &face : model.faces) {
            const auto &n = face.corners[0].normal;
            check(std::abs(std::hypot(n[0], n[1], n[2]) - 1.0F) < 1e-3F, "a normal has length one");
            check(towards_camera(n) > -0.05,
                  "a visible side is lit from the camera's side at step " + std::to_string(step));
        }
        if (failures) return;
    }
}

void lamps_are_placed_like_the_drawn_car() {
    CarPose pose;
    pose.at = {300, 200};
    const auto place = [&](std::array<double, 3> p) { return car_point(pose, p); };
    const auto origin = place({0, 0, 0});
    check(origin[0] == 300 && origin[1] == 200, "the car's origin");
    check(place({0, 0, 0.1})[1] < 200 && std::abs(place({0, 0, 0.1})[0] - 300) < 1e-6, "up is up");
    // Heading 0 drives away to the right and up; half a turn mirrors it.
    const auto nose = place({0, 0.2, 0});
    check(nose[0] > 320 && nose[1] < 200, "the nose of a car that drives away");
    pose.heading = 3.14159265358979;
    const auto back = place({0, 0.2, 0});
    check(std::abs(back[0] + nose[0] - 600) < 1e-3 && std::abs(back[1] + nose[1] - 400) < 1e-3,
          "the nose of the same car coming back");
}

} // namespace

int main() {
    wreck_light_turns_with_the_part();
    lamps_are_placed_like_the_drawn_car();
    if (failures) return 1;
    std::cout << "race model tests passed\n";
    return 0;
}
