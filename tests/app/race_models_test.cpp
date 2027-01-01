// The geometry that dynamic light reads from wreck parts and cars. It needs no
// OpenGL context: a model is made before anything is drawn.
#include "race/hd/models.hpp"

#include "mcr/render/fun_projectile_visual.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <optional>
#include <string>
#include <utility>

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

// A missile takes the light of the night when it knows its place, and the original's
// daylight when it does not.
void missiles_are_shaded_for_the_night() {
    const auto basis = mcr::render::original_weapon_mesh_view_basis(camera_basis(), 1.4F);
    const auto fly = [&](float x, float y, std::optional<std::array<double, 3>> place) {
        const auto angles = mcr::render::original_weapon_mesh_angles({x, y, 0.0F}, true, 0.0F);
        check(angles.has_value(), "a flying missile has angles");
        return part_model(cube(0U), basis, angles.value_or(std::array<std::int16_t, 3>{}),
                          {100, 100}, mcr::hd::Layer::ground, {}, place);
    };
    const std::array<double, 3> place{3.0, -1.0, 0.25};
    for (const auto &[x, y] : {std::pair{1.0F, 0.0F}, std::pair{0.6F, 0.8F}, std::pair{-0.7F, 0.7F}}) {
        const auto day = fly(x, y, std::nullopt), night = fly(x, y, place);
        check(!day.faces.empty() && day.faces.size() == night.faces.size(),
              "night does not change what is visible of a missile");
        bool forward = false;
        for (std::size_t i = 0; i < day.faces.size(); ++i)
            for (std::size_t c = 0; c < day.faces[i].count; ++c) {
                const auto &by_day = day.faces[i].corners[c], &by_night = night.faces[i].corners[c];
                check(by_day.pos[0] == by_night.pos[0] && by_day.pos[1] == by_night.pos[1] &&
                          std::equal(by_day.color, by_day.color + 4, by_night.color),
                      "night does not move or paint a missile");
                // From -1 down the shader takes the light of the scene; above, a level of the
                // original.
                check(by_day.extra[0] > -1.0F, "without a place the original's light stays");
                check(by_night.extra[0] < -1.0F, "with a place the scene lights the missile");
                check(std::abs(by_night.world[0] - 3.0F) < 1e-6F &&
                          std::abs(by_night.world[1] + 1.0F) < 1e-6F &&
                          std::abs(by_night.world[2] - 0.25F) < 1e-6F,
                      "light reaches a missile at its place");
                const auto &n = by_night.normal;
                check(towards_camera(n) > -0.05, "a visible side is lit from the camera's side");
                forward = forward || std::abs(std::abs(n[0] * x + n[1] * y) - 1.0F) < 0.02F ||
                          std::abs(n[0] * y - n[1] * x) > 0.98F;
            }
        check(forward, "the sides of a missile turn with its flight");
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
    missiles_are_shaded_for_the_night();
    lamps_are_placed_like_the_drawn_car();
    if (failures) return 1;
    std::cout << "race model tests passed\n";
    return 0;
}
