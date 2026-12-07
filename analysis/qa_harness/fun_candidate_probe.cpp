// Read-only QA probe (MCR-12): print the native objective candidate at given
// indices for a DAT course. Used to check replacement/initial placements against
// original fun_state records (selected face, position).
//
// Usage: fun_candidate_probe DAT_PATH COURSE_RESOURCE INDEX [COURSE_RESOURCE INDEX ...]
// Build (from the repository root, after cmake --build --preset dev):
//   c++ -std=c++20 -O1 -Iinclude -o <tmpdir>/fun_candidate_probe
//       analysis/qa_harness/fun_candidate_probe.cpp
//       build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/fun_objective_candidates.hpp"
#include <array>
#include <cstdio>
#include <fstream>
#include <variant>
#include <vector>
using namespace mcr;
int main(int argc, char** argv) {
    std::ifstream file(argv[1], std::ios::binary);
    file.seekg(0, std::ios::end); auto sz = static_cast<std::uint64_t>(file.tellg()); file.seekg(0);
    std::array<std::byte, formats::datfile_index_size> raw{};
    file.read(reinterpret_cast<char*>(raw.data()), raw.size());
    auto idx = std::get<formats::DatfileIndex>(formats::parse_datfile_index(raw, sz));
    for (int a = 2; a + 1 < argc; a += 2) {
        std::size_t res = std::strtoul(argv[a], nullptr, 10);
        std::size_t want = std::strtoul(argv[a + 1], nullptr, 10);  // candidate index to report
        auto e = *idx.entry(res);
        std::vector<std::byte> bytes(e.length);
        file.clear(); file.seekg(e.offset); file.read(reinterpret_cast<char*>(bytes.data()), bytes.size());
        auto dec = formats::decode_asphalt_duell_course_payload(bytes);
        auto* course = std::get_if<formats::AsphaltDuellCoursePayloadView>(&dec);
        auto world = simulation::CourseCollisionWorld::from_course_payload(*course);
        auto cands = simulation::build_fun_objective_candidates(world);
        std::printf("res %zu candidates %zu\n", res, cands.size());
        if (want < cands.size())
            std::printf("  index %zu face %u pos %.9f %.9f\n", want, (unsigned)cands[want].face_index, cands[want].position.x, cands[want].position.y);
    }
}
