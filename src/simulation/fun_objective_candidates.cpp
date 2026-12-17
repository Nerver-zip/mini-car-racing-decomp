#include "mcr/simulation/fun_objective_candidates.hpp"
#include "mcr/simulation/deterministic_math.hpp"

#include <cmath>
#include <limits>

namespace mcr::simulation {
namespace {

// FUN_0044d5b0 intersects the horizontal scan line with triangle edges, then
// interpolates height along the pair of intersections. Boundary behavior in
// degenerate/horizontal cases and x87 precision remain unverified.
std::optional<float> face_height(const CourseCollisionWorld& world,
                                 const CourseTriangleFace& face,
                                 float x, float y) {
    struct Hit { float x; float z; };
    Hit hits[3]{};
    std::size_t count = 0;
    const auto& vertices = world.vertices();
    for (std::size_t edge = 0; edge < 3; ++edge) {
        const auto ia = face.vertices[edge];
        const auto ib = face.vertices[(edge + 1) % 3];
        if (ia < 0 || ib < 0 || static_cast<std::size_t>(ia) >= vertices.size() ||
            static_cast<std::size_t>(ib) >= vertices.size()) return std::nullopt;
        const auto& a = vertices[static_cast<std::size_t>(ia)];
        const auto& b = vertices[static_cast<std::size_t>(ib)];
        if (a.y == b.y) continue;
        const float t = (y - a.y) / (b.y - a.y);
        if (t > 0.0F && t < 1.0F) {
            hits[count++] = {a.x + t * (b.x - a.x), a.z + t * (b.z - a.z)};
        }
    }
    if (count != 2 || hits[0].x == hits[1].x) return std::nullopt;
    const float t = (x - hits[0].x) / (hits[1].x - hits[0].x);
    if (!(t > 0.0F && t < 1.0F)) return std::nullopt;
    return hits[0].z + t * (hits[1].z - hits[0].z);
}

bool edge_clearance(const CourseCollisionWorld& world,
                    const CourseTriangleFace& face, float x, float y) {
    const auto& vertices = world.vertices();
    for (std::size_t edge = 0; edge < 3; ++edge) {
        if (face.neighbors[edge] >= 0) continue;
        const auto& a = vertices[static_cast<std::size_t>(face.vertices[edge])];
        const auto& b = vertices[static_cast<std::size_t>(face.vertices[(edge + 1) % 3])];
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float length = dmath::sqrt(dx * dx + dy * dy);
        if (!(length > 0.0F)) return false;
        const float signed_distance = (dy * (x - a.x) - dx * (y - a.y)) / length;
        if (signed_distance < 0.05F) return false;
    }
    return true;
}

} // namespace

std::vector<FunObjectiveCandidate> build_fun_objective_candidates(
    const CourseCollisionWorld& world) {
    std::vector<FunObjectiveCandidate> result;
    std::vector<std::uint32_t> faces;
    const float extent = world.world_half_extent();
    if (!(extent > 0.0F) || !std::isfinite(extent)) return result;
    for (unsigned y = 0; y < 64; ++y) {
        for (unsigned x = 0; x < 64; ++x) {
            const float px = static_cast<float>(x) * extent * 0.03125F - extent;
            const float py = static_cast<float>(y) * extent * 0.03125F - extent;
            // FUN_0044d300 consumes the ordered references from exactly one
            // FUN_0044c640 face-grid cell. Keep duplicates and source order;
            // the broader physics collector deduplicates across rectangles.
            world.collect_face_grid_cell(px, py, faces);
            for (const auto index : faces) {
                if (index >= world.faces().size()) continue;
                const auto& face = world.faces()[index];
                const auto z = face_height(world, face, px, py);
                if (z && edge_clearance(world, face, px, py)) {
                    result.push_back({index, static_cast<std::uint8_t>(x),
                                      static_cast<std::uint8_t>(y),
                                      {px, py, *z}, face.layer});
                }
            }
        }
    }
    return result;
}

std::uint32_t next_fun_objective_random(std::uint32_t& state) noexcept {
    state = state * 214013U + 2531011U;
    return (state >> 16U) & 0x7fffU;
}

std::optional<std::size_t> fun_objective_candidate_index(
    std::uint32_t random_value, std::size_t count) noexcept {
    if (count == 0 || random_value > 32767U ||
        count > std::numeric_limits<std::uint32_t>::max() / 32767U) return std::nullopt;
    const auto index = static_cast<std::size_t>(random_value) * count / 32767U;
    if (index >= count) return std::nullopt;
    return index;
}

} // namespace mcr::simulation
