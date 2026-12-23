#pragma once

#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

namespace mcr::simulation {

// Where FUN_0040ab00 puts a car that has crossed no route line and stands on
// no face (0x40acd1..0x40ada2): on the last face that carried it, at the mean
// of the middles of the edges it shares with other faces. The original rounds
// the running sums to binary32 and divides in 53 bits.
[[nodiscard]] inline std::optional<std::array<double, 3>> last_face_place(
    const CourseCollisionWorld& world, std::int32_t face_id) {
    const auto& faces = world.faces();
    const auto& points = world.vertices();
    const auto face = std::ranges::find(faces, face_id, &CourseTriangleFace::face_id);
    if (face_id < 0 || face == faces.end()) return std::nullopt;
    std::array<float, 3> sum{};
    float edges = 0;
    for (std::size_t i = 0; i < 3; ++i) {
        const auto a = face->vertices[i], b = face->vertices[(i + 1) % 3];
        if (face->neighbors[i] < 0 || a < 0 || b < 0 || static_cast<std::size_t>(a) >= points.size() ||
            static_cast<std::size_t>(b) >= points.size())
            continue;
        const auto &from = points[static_cast<std::size_t>(a)], &to = points[static_cast<std::size_t>(b)];
        const auto add = [](float first, float second, float total) {
            return static_cast<float>(static_cast<double>(second) + first + total);
        };
        sum = {add(from.x, to.x, sum[0]), add(from.y, to.y, sum[1]), add(from.z, to.z, sum[2])};
        ++edges;
    }
    if (edges == 0) return std::nullopt;
    const auto mean = [edges](float total) { return static_cast<double>(total) / 2.0 / edges; };
    return std::array{mean(sum[0]), mean(sum[1]), mean(sum[2])};
}

} // namespace mcr::simulation
