#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/fun_objective_candidates.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <variant>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "FAIL: expected canonical DAT path\n";
        return 1;
    }
    const std::filesystem::path path(argv[1]);
    std::error_code error;
    if (!std::filesystem::exists(path, error) && !error) {
        std::cout << "SKIP: canonical DAT is absent\n";
        return 77;
    }
    if (error || std::filesystem::file_size(path, error) != 475009693U || error) {
        std::cerr << "FAIL: incorrect DAT size or unreadable path\n";
        return 1;
    }
    std::ifstream file(path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) {
        std::cerr << "FAIL: DAT index read\n";
        return 1;
    }
    const auto parsed = mcr::formats::parse_datfile_index(raw, 475009693U);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) {
        std::cerr << "FAIL: DAT index parse\n";
        return 1;
    }
    for (std::size_t resource = 41; resource <= 51; ++resource) {
        const auto extent = index->entry(resource);
        if (!extent || extent->length > mcr::formats::asphalt_duell_course_max_payload_size) {
            std::cerr << "FAIL: course extent " << resource << '\n';
            return 1;
        }
        std::vector<std::byte> bytes(extent->length);
        file.clear();
        file.seekg(extent->offset);
        if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) {
            std::cerr << "FAIL: course read " << resource << '\n';
            return 1;
        }
        const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(bytes);
        const auto* course = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
        if (!course || !course->has_face_grid) {
            std::cerr << "FAIL: course decode or face grid " << resource << '\n';
            return 1;
        }
        bool has_capture_line = false;
        for (std::size_t i = 0; i < course->checkpoint_segment_count; ++i) {
            const auto segment = course->checkpoint_segment(i);
            if (segment && segment->kind == 2U &&
                std::isfinite(segment->p0.x) && std::isfinite(segment->p0.y) &&
                std::isfinite(segment->p1.x) && std::isfinite(segment->p1.y) &&
                (segment->p0.x != segment->p1.x || segment->p0.y != segment->p1.y)) {
                has_capture_line = true;
                break;
            }
        }
        if (!has_capture_line) {
            std::cerr << "FAIL: no valid capture line on course " << resource << std::endl;
            return 1;
        }
        const auto world = mcr::simulation::CourseCollisionWorld::from_course_payload(*course);
        const auto candidates = mcr::simulation::build_fun_objective_candidates(world);
        if (candidates.empty()) {
            std::cerr << "FAIL: no objective candidates on course " << resource << '\n';
            return 1;
        }
        for (const auto& candidate : candidates) {
            if (candidate.face_index >= world.face_count() || candidate.grid_x >= 64 ||
                candidate.grid_y >= 64 || !std::isfinite(candidate.position.x) ||
                !std::isfinite(candidate.position.y) || !std::isfinite(candidate.position.z)) {
                std::cerr << "FAIL: invalid candidate on course " << resource << '\n';
                return 1;
            }
        }
        std::cout << "course=" << resource << " candidates=" << candidates.size() << '\n';
    }
}
