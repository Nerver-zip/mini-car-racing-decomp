#pragma once

#include "mcr/simulation/extended.hpp"
#include "mcr/simulation/fun_objective_candidates.hpp"
#include "mcr/simulation/deterministic_math.hpp"

#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>

namespace mcr::simulation {

enum class PickupDraw { face, first_edge, second_edge, between, objective };
struct PickupObserver {
    using Callback = void (*)(void*, PickupDraw, std::uint32_t, std::uint32_t, std::uint32_t) noexcept;
    Callback record{};
    void* context{};
    [[nodiscard]] std::uint32_t draw(PickupDraw kind, std::uint32_t& rng) const noexcept {
        const auto before = rng;
        const auto result = next_fun_objective_random(rng);
        if (record) record(context, kind, before, result, rng);
        return result;
    }
};

struct FunRefillPlacement {
    formats::AsphaltDuellCoursePoint position{};
    std::uint32_t face_index{};
    std::int8_t layer{};
};

// FUN_00421920 sums 3D face areas and multiplies by the mode density.
// Native float rounding approximates the x87 area accumulator.
[[nodiscard]] inline float pickup_surface_area(const CourseCollisionWorld& world) noexcept {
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
        area = static_cast<float>(area + dmath::sqrt(x*x + y*y + z*z) * 0.5);
    }
    return area;
}

[[nodiscard]] inline std::size_t initial_fun_refill_count(
    const CourseCollisionWorld& world, bool keep_flag) noexcept {
    const float count = pickup_surface_area(world) * (keep_flag ? 0.13F : 0.1F);
    if (!(count > 0.0F) || !std::isfinite(count)) return 0;
    // Original object pool has 600 entries; cap to bounded native capacity.
    return static_cast<std::size_t>(count < 600.0F ? count : 600.0F);
}

// FUN_00422e00 samples a face and interpolates its vertices (x87 model, MCR-13).
// Draws per attempt: face index, weight a, weight b, weight c (the same order as
// the original calls at 0x422e56, 0x422e77, 0x422e94, 0x422eb1).
// Rounding follows the x87 code exactly: a and b are stored as float32, c stays in an
// 80-bit register, the edge interpolants P = v1*a + v0*(1-a) and Q = v2*b + v1*(1-b)
// are stored as float32, and each output coordinate is stored as float32 after
// (1-c)*P + c*Q. `Extended` has the 64-bit significand of
// the x87 stack on every supported target (extended.hpp).
// Evidence: analysis/evidence/MCR-13-PICKUP-REPLACEMENT.md (static x86 and captured replacements).
using FunRefillExtended = Extended;

// 0x45cf98 (1.8311106e-5) and 0x45c4ec (0.2f) in AsphaltDuell.exe, bit-exact.
inline constexpr float kFunRefillWeightScale = std::bit_cast<float>(0x37999acdU);
inline constexpr float kFunRefillWeightOffset = std::bit_cast<float>(0x3e4ccccdU);

[[nodiscard]] inline FunRefillExtended fun_refill_weight_x87(std::uint32_t draw) noexcept {
    // fild of the signed draw, fmul, fadd: all in 80-bit precision.
    return static_cast<FunRefillExtended>(static_cast<std::int32_t>(draw)) * kFunRefillWeightScale +
           kFunRefillWeightOffset;
}

[[nodiscard]] inline float fun_refill_edge(float first, float second, float weight) noexcept {
    // fld first; fmul w; fld (1-w); fmul second; faddp; fstp DWORD
    const auto w = static_cast<FunRefillExtended>(weight);
    return static_cast<float>(static_cast<FunRefillExtended>(first) * w +
                              static_cast<FunRefillExtended>(second) * (Extended{1.0} - w));
}

// FUN_00422e00 retries up to ten times when a participant is close (FUN_0040d7c0).
[[nodiscard]] inline std::optional<FunRefillPlacement> place_fun_refill(
    const CourseCollisionWorld& world, std::span<const formats::AsphaltDuellCoursePoint> cars,
    std::uint32_t& rng, PickupObserver observer = {}) noexcept {
    if (world.faces().empty()) return std::nullopt;
    std::optional<FunRefillPlacement> result;
    for (int attempt = 0; attempt < 10; ++attempt) {
        const auto index = fun_objective_candidate_index(
            observer.draw(PickupDraw::face, rng), world.faces().size());
        const float a = static_cast<float>(fun_refill_weight_x87(observer.draw(PickupDraw::first_edge, rng)));
        const float b = static_cast<float>(fun_refill_weight_x87(observer.draw(PickupDraw::second_edge, rng)));
        const FunRefillExtended c = fun_refill_weight_x87(observer.draw(PickupDraw::between, rng));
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
        const auto point = [&](float x0, float x1, float x2) {
            const float p = fun_refill_edge(x1, x0, a);  // P: v1*a + v0*(1-a)
            const float q = fun_refill_edge(x2, x1, b);  // Q: v2*b + v1*(1-b)
            return static_cast<float>((Extended{1.0} - c) * static_cast<FunRefillExtended>(p) +
                                      c * static_cast<FunRefillExtended>(q));
        };
        const formats::AsphaltDuellCoursePoint p{point(v0.x, v1.x, v2.x), point(v0.y, v1.y, v2.y),
                                                 point(v0.z, v1.z, v2.z)};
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
