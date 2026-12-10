// Course-object census on the canonical DAT (MCR-13-REAR-POOL-LIMITS.md, section 21).
// The counts were read from the pinned DAT by the native course decoder; the allocation
// order after 22 initial pickups is the one FUN_0041fce0 produces (record order, slots from 22).
// Usage: mcr_fun_course_objects_asset_tests <canonical datfile.dat>. Exit 77 skips when the DAT is absent.

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/fun_course_object_rng.hpp"
#include "mcr/simulation/fun_course_objects.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

using namespace mcr::simulation;

namespace {

// True when every record lies inside the course half extent. The object window
// (fun_object_candidate_window) is empty outside that extent, so an outside record would
// never reach the pass.
bool records_inside(const std::vector<CourseHazard>& hazards, float half_extent) {
    if (!(half_extent > 0.0F)) return false;
    for (const auto& hazard : hazards)
        if (std::fabs(hazard.x) > half_extent || std::fabs(hazard.y) > half_extent) return false;
    return true;
}

std::optional<std::vector<CourseHazard>> course_records(const std::string& dat_path,
                                                        std::size_t resource,
                                                        float* half_extent = nullptr) {
    std::ifstream file(dat_path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) return std::nullopt;
    file.seekg(0, std::ios::end);
    const auto dat_size = static_cast<std::uint64_t>(file.tellg());
    const auto parsed = mcr::formats::parse_datfile_index(raw, dat_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) return std::nullopt;
    const auto extent = index->entry(resource);
    if (!extent || extent->length > mcr::formats::asphalt_duell_course_max_payload_size) return std::nullopt;
    std::vector<std::byte> storage(extent->length);
    file.clear();
    file.seekg(extent->offset);
    if (!file.read(reinterpret_cast<char*>(storage.data()), storage.size())) return std::nullopt;
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(storage);
    const auto* course = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (!course || !course->has_face_grid) return std::nullopt;
    const auto world = CourseCollisionWorld::from_course_payload(*course);
    if (half_extent) *half_extent = world.world_half_extent();
    return world.hazards();
}

// Allocates the 22 initial pickups, then the course objects; returns the registry and the RNG state.
struct Setup {
    FunObjectClock clock;
    FunCourseObjectRegistry registry;
    std::uint32_t rng{};
    bool ok{};
};

Setup allocate_after_pickups(const std::vector<CourseHazard>& hazards) {
    Setup setup;
    for (int i = 0; i < 22; ++i)
        (void)setup.clock.allocate({9U, static_cast<float>(i), 0.0F, 0.0F, 0x40000000});
    setup.ok = setup.registry.allocate(hazards, setup.clock, setup.rng);
    return setup;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: " << argv[0] << " <canonical datfile.dat>\n";
        return 2;
    }
    if (!std::filesystem::exists(argv[1])) {
        std::cout << "SKIP: canonical DAT is absent\n";
        return 77;
    }
    const std::string dat = argv[1];
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) { std::cerr << "FAIL: " << label << "\n"; ++failures; }
    };

    // World 41: three static type-5 records. Their allocations take slots 22..24 and draw the
    // cosmetic stream to 0xd2f65b55 (the state observed before the first oil frame draw).
    float extent41 = 0.0F;
    if (const auto hazards = course_records(dat, 41U, &extent41)) {
        check(records_inside(*hazards, extent41), "world 41 records lie inside the course half extent");
        const auto setup = allocate_after_pickups(*hazards);
        check(setup.ok && setup.registry.entries().size() == 3U, "world 41 has three course objects");
        bool slots = setup.registry.entries().size() == 3U;
        for (std::size_t i = 0; slots && i < 3U; ++i)
            slots = setup.registry.entries()[i].handle.slot == 22U + i &&
                    setup.registry.entries()[i].definition == 12U;
        check(slots, "world 41 objects are definition 12 at slots 22..24");
        check(setup.rng == 0xd2f65b55U, "world 41 cosmetic state after the three draws");
    } else {
        check(false, "world 41 decodes");
    }

    // World 24: eight type-2 records (definition 8, dispatch key 12), slots 22..29.
    float extent24 = 0.0F;
    if (const auto hazards = course_records(dat, 24U, &extent24)) {
        check(records_inside(*hazards, extent24), "world 24 records lie inside the course half extent");
        const auto setup = allocate_after_pickups(*hazards);
        bool all_type2 = setup.ok && setup.registry.entries().size() == 8U;
        for (std::size_t i = 0; all_type2 && i < 8U; ++i)
            all_type2 = setup.registry.entries()[i].handle.slot == 22U + i &&
                        setup.registry.entries()[i].definition == 8U;
        check(all_type2, "world 24 has eight definition-8 objects in slots 22..29");
    } else {
        check(false, "world 24 decodes");
    }

    // World 7: records of types 0, 0, 1, 1 (plus boosters). Plan keeps that order: 6, 6, 7, 7.
    if (const auto hazards = course_records(dat, 7U)) {
        const auto plan = fun_course_object_plan(*hazards);
        check(plan.size() == 4U && plan[0].definition == 6U && plan[1].definition == 6U &&
                  plan[2].definition == 7U && plan[3].definition == 7U,
              "world 7 course objects follow record order (6, 6, 7, 7)");
    } else {
        check(false, "world 7 decodes");
    }

    // World 51: booster records only (types 3 and 4), so nothing is allocated.
    if (const auto hazards = course_records(dat, 51U)) {
        check(fun_course_object_plan(*hazards).empty(), "booster-only course allocates nothing");
    } else {
        check(false, "world 51 decodes");
    }

    if (failures == 0) std::cout << "fun-course-objects-local-asset: all checks passed\n";
    return failures == 0 ? 0 : 1;
}
