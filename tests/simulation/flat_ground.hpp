#pragma once

#include "mcr/simulation/original_physics.hpp"

#include <cstdint>
#include <utility>
#include <vector>

namespace mcr::test {

[[nodiscard]] inline simulation::CourseCollisionWorld make_ground_world(
    float half_extent, std::uint32_t theme = 0U, std::uint8_t flags = 0U) {
    using simulation::CourseCollisionWorld;
    using simulation::CourseTriangleFace;
    // Faced flat ground at z = 0: four corners, two CW triangles sharing the
    // diagonal, in the same winding/neighbor convention as append_cw_quad
    // below. Unlike CourseCollisionWorld::flat_plane() (a face-less,
    // heightfield-only world) driving here actually touches the mesh, so the
    // face-found contact path of FUN_0040a0a0 runs every tick. The heightfield
    // fallback (0x40a217 jl 0x40a5c3..0x40a637) exists only for off-mesh
    // positions and never runs the landing block.
    std::vector<mcr::formats::AsphaltDuellCoursePoint> verts{
        {-half_extent, -half_extent, 0.0F},  // 0: SW
        {half_extent, -half_extent, 0.0F},    // 1: SE
        {half_extent, half_extent, 0.0F},    // 2: NE
        {-half_extent, half_extent, 0.0F},   // 3: NW
    };
    std::vector<CourseTriangleFace> faces;
    CourseTriangleFace tri0{};
    tri0.flags = flags;
    tri0.vertices = {0, 3, 2};
    tri0.neighbors = {0, 0, 1};  // diagonal links to tri1; outer edges closed
    tri0.face_id = 0;
    CourseTriangleFace tri1{};
    tri1.flags = flags;
    tri1.vertices = {0, 2, 1};
    tri1.neighbors = {0, 0, 0};  // diagonal links back to tri0
    tri1.face_id = 1;
    faces.push_back(tri0);
    faces.push_back(tri1);
    return CourseCollisionWorld::from_triangles(std::move(verts),
                                                std::move(faces), half_extent, theme);
}

} // namespace mcr::test
