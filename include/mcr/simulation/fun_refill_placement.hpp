#pragma once

#include "mcr/simulation/fun_objective_candidates.hpp"

#include <cmath>
#include <cstdint>
#include <optional>
#include <span>

namespace mcr::simulation {

struct FunRefillPlacement {
    formats::AsphaltDuellCoursePoint position{};
    std::uint32_t face_index{};
    std::int8_t layer{};
};

// FUN_00421920 sums 3D face areas and multiplies by the mode density.
// Native float rounding approximates the x87 area accumulator.
[[nodiscard]] inline std::size_t initial_fun_refill_count(
    const CourseCollisionWorld& world, bool keep_flag) noexcept {
    float area = 0.0F;
    const auto& vertices = world.vertices();
    for (const auto& face : world.faces()) {
        if (face.vertices[0] < 0 || face.vertices[1] < 0 || face.vertices[2] < 0 ||
            static_cast<std::size_t>(face.vertices[0]) >= vertices.size() ||
            static_cast<std::size_t>(face.vertices[1]) >= vertices.size() ||
            static_cast<std::size_t>(face.vertices[2]) >= vertices.size()) continue;
        const auto& a = vertices[face.vertices[0]];
        const auto& b = vertices[face.vertices[1]];
        const auto& c = vertices[face.vertices[2]];
        const double x1 = b.x - a.x, y1 = b.y - a.y, z1 = b.z - a.z;
        const double x2 = c.x - a.x, y2 = c.y - a.y, z2 = c.z - a.z;
        const double x = y1*z2 - z1*y2, y = z1*x2 - x1*z2, z = x1*y2 - y1*x2;
        area = static_cast<float>(area + std::sqrt(x*x + y*y + z*z) * 0.5);
    }
    const float count = area * (keep_flag ? 0.13F : 0.1F);
    if (!(count > 0.0F) || !std::isfinite(count)) return 0;
    // Original object pool has 600 entries; cap to bounded native capacity.
    return static_cast<std::size_t>(count < 600.0F ? count : 600.0F);
}

// FUN_00422e00 samples a face and interpolates its vertices using three RNG
// draws, retrying up to ten times when a participant is close. Float rounding
// is a native approximation of the original x87 operations.
[[nodiscard]] inline std::optional<FunRefillPlacement> place_fun_refill(
    const CourseCollisionWorld& world, std::span<const formats::AsphaltDuellCoursePoint> cars,
    std::uint32_t& rng) noexcept {
    if (world.faces().empty()) return std::nullopt;
    std::optional<FunRefillPlacement> result;
    for (int attempt = 0; attempt < 10; ++attempt) {
        const auto index = fun_objective_candidate_index(
            next_fun_objective_random(rng), world.faces().size());
        const float a = static_cast<float>(next_fun_objective_random(rng)) * 0.000018311106F + 0.2F;
        const float b = static_cast<float>(next_fun_objective_random(rng)) * 0.000018311106F + 0.2F;
        const float c = static_cast<float>(next_fun_objective_random(rng)) * 0.000018311106F + 0.2F;
        // The original can select one past the face list at RNG value 32767.
        if (!index) continue;
        const auto& face = world.faces()[*index];
        const auto& verts = world.vertices();
        if (face.vertices[0] < 0 || face.vertices[1] < 0 || face.vertices[2] < 0 ||
            static_cast<std::size_t>(face.vertices[0]) >= verts.size() ||
            static_cast<std::size_t>(face.vertices[1]) >= verts.size() ||
            static_cast<std::size_t>(face.vertices[2]) >= verts.size()) continue;
        const auto& v0 = verts[face.vertices[0]];
        const auto& v1 = verts[face.vertices[1]];
        const auto& v2 = verts[face.vertices[2]];
        const auto blend = [a, b, c](float x, float y, float z) {
            return (x * (1.0F - a) + y * a) * (1.0F - c) +
                   (y * (1.0F - b) + z * b) * c;
        };
        const formats::AsphaltDuellCoursePoint p{
            blend(v0.x, v1.x, v2.x), blend(v0.y, v1.y, v2.y), blend(v0.z, v1.z, v2.z)};
        result = FunRefillPlacement{p, static_cast<std::uint32_t>(*index), face.layer};
        bool near = false;
        for (const auto& car : cars) {
            const float dx = p.x - car.x, dy = p.y - car.y, dz = p.z - car.z;
            if (std::abs(dz) <= 0.15F && dx * dx + dy * dy <= 0.16F) {
                near = true;
                break;
            }
        }
        if (!near) break;
    }
    return result;
}

} // namespace mcr::simulation
