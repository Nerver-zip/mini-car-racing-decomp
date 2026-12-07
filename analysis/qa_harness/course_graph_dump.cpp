// Offline QA aid (MCR-12): dump one decoded course's drivable face graph as text.
//
// Usage: course_graph_dump DAT_PATH COURSE_RESOURCE > graph.txt
//
// Reads only the canonical DAT (read-only) and uses the native decoder and
// CourseCollisionWorld; it does not run the original. Output lines:
//   COURSE res faces vertices half_extent grid_dim cell_size
//   V index x y z
//   F index v0 v1 v2 n0 n1 n2 layer flags face_id
//   SEG index kind checkpoint_index p0x p0y p1x p1y
//   START slot x y z yaw
// Neighbor n < 0 marks a physical barrier edge (see asphalt_duell_course.hpp).
//
// Build (after `cmake --build --preset dev`), from the repository root:
//   c++ -std=c++20 -O1 -Iinclude -o <tmpdir>/course_graph_dump
//       analysis/qa_harness/course_graph_dump.cpp
//       build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <variant>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: course_graph_dump DAT_PATH COURSE_RESOURCE\n";
        return 2;
    }
    const std::string dat_path = argv[1];
    const std::size_t resource = std::strtoul(argv[2], nullptr, 10);
    std::ifstream file(dat_path, std::ios::binary);
    if (!file) {
        std::cerr << "cannot open " << dat_path << '\n';
        return 1;
    }
    file.seekg(0, std::ios::end);
    const auto dat_size = static_cast<std::uint64_t>(file.tellg());
    file.seekg(0);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) {
        std::cerr << "DAT index read failed\n";
        return 1;
    }
    const auto parsed = mcr::formats::parse_datfile_index(raw, dat_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) {
        std::cerr << "DAT index parse failed\n";
        return 1;
    }
    const auto extent = index->entry(resource);
    if (!extent || extent->length > mcr::formats::asphalt_duell_course_max_payload_size) {
        std::cerr << "no course extent for resource " << resource << '\n';
        return 1;
    }
    std::vector<std::byte> bytes(extent->length);
    file.clear();
    file.seekg(extent->offset);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) {
        std::cerr << "course read failed\n";
        return 1;
    }
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(bytes);
    const auto* course = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (!course || !course->has_face_grid) {
        std::cerr << "course decode failed or no face grid\n";
        return 1;
    }
    const auto world = mcr::simulation::CourseCollisionWorld::from_course_payload(*course);
    std::cout << std::setprecision(9);
    std::cout << "COURSE " << resource << ' ' << world.face_count() << ' '
              << world.vertices().size() << ' ' << world.world_half_extent() << ' '
              << course->face_grid_dimension() << ' ' << course->face_grid_cell_size() << '\n';
    for (std::size_t i = 0; i < world.vertices().size(); ++i) {
        const auto& v = world.vertices()[i];
        std::cout << "V " << i << ' ' << v.x << ' ' << v.y << ' ' << v.z << '\n';
    }
    for (std::size_t i = 0; i < world.faces().size(); ++i) {
        const auto& f = world.faces()[i];
        std::cout << "F " << i << ' ' << f.vertices[0] << ' ' << f.vertices[1] << ' ' << f.vertices[2]
                  << ' ' << f.neighbors[0] << ' ' << f.neighbors[1] << ' ' << f.neighbors[2]
                  << ' ' << static_cast<int>(f.layer) << ' ' << static_cast<unsigned>(f.flags)
                  << ' ' << f.face_id << '\n';
    }
    for (std::size_t i = 0; i < course->checkpoint_segment_count; ++i) {
        const auto seg = course->checkpoint_segment(i);
        if (!seg) continue;
        std::cout << "SEG " << i << ' ' << static_cast<unsigned>(seg->kind) << ' '
                  << seg->checkpoint_index << ' ' << seg->p0.x << ' ' << seg->p0.y << ' '
                  << seg->p1.x << ' ' << seg->p1.y << '\n';
    }
    for (std::size_t i = 0; i < course->start_grid.size(); ++i) {
        const auto& s = course->start_grid[i];
        std::cout << "START " << i << ' ' << s.position.x << ' ' << s.position.y << ' '
                  << s.position.z << ' ' << s.yaw << '\n';
    }
    return 0;
}
