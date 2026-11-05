#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/track_world_mesh.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <variant>
#include <vector>

namespace {

constexpr int skip_code = 77;
constexpr std::uint64_t expected_archive_size = 475'009'693U;
constexpr std::array<std::size_t, 50> candidate_ids{
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9,
    10, 11, 12, 13, 14, 15, 16, 17, 18, 19,
    20, 21, 22, 23, 24, 25, 26, 27, 28, 29,
    30, 31, 32, 33, 34, 35, 36, 37, 38, 39,
    41, 42, 43, 44, 45, 46, 47, 48, 49, 50,
};

int fail(const char* message) {
    std::cerr << "FAIL: " << message << '\n';
    return 1;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return fail("expected the local datfile.dat path");

    const std::filesystem::path path(argv[1]);
    std::error_code error;
    if (!std::filesystem::exists(path, error) && !error) {
        std::cerr << "SKIP: local game data is missing: " << path << '\n';
        return skip_code;
    }
    if (error || !std::filesystem::is_regular_file(path, error) || error) {
        return fail("the local archive path is not a readable regular file");
    }
    const auto archive_size = std::filesystem::file_size(path, error);
    if (error || archive_size != expected_archive_size) {
        return fail("archive size does not match the documented Asphalt Duell build");
    }

    std::ifstream stream(path, std::ios::binary);
    if (!stream) return fail("could not open the local archive");
    std::array<std::byte, mcr::formats::datfile_index_size> index_bytes{};
    stream.read(reinterpret_cast<char*>(index_bytes.data()),
                static_cast<std::streamsize>(index_bytes.size()));
    if (stream.gcount() != static_cast<std::streamsize>(index_bytes.size())) {
        return fail("could not read the complete DAT index");
    }
    const auto parsed_index =
        mcr::formats::parse_datfile_index(index_bytes, archive_size);
    const auto* index =
        std::get_if<mcr::formats::DatfileIndex>(&parsed_index);
    if (index == nullptr) return fail("the DAT index failed bounds validation");

    for (const auto resource_id : candidate_ids) {
        const auto extent = index->entry(resource_id);
        if (!extent || extent->length >
                           mcr::formats::asphalt_duell_course_max_payload_size) {
            return fail("a selector-table candidate has an invalid DAT extent");
        }

        std::vector<std::byte> payload(extent->length);
        stream.clear();
        stream.seekg(static_cast<std::streamoff>(extent->offset), std::ios::beg);
        if (!stream) return fail("could not seek to a candidate resource");
        stream.read(reinterpret_cast<char*>(payload.data()),
                    static_cast<std::streamsize>(payload.size()));
        if (stream.gcount() != static_cast<std::streamsize>(payload.size())) {
            return fail("could not read a complete candidate resource");
        }

        const auto decoded =
            mcr::formats::decode_asphalt_duell_course_payload(payload);
        const auto* course =
            std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
        if (course == nullptr || course->height_grid_dimension != 64U ||
            course->vertex_count == 0U || course->face_count == 0U) {
            return fail("a candidate did not match the recovered course prefix");
        }

        const auto prepared = mcr::render::prepare_track_world_mesh(*course);
        const auto* mesh = std::get_if<mcr::render::TrackWorldMesh>(&prepared);
        if (mesh == nullptr || mesh->terrain_triangle_count == 0U ||
            mesh->triangle_vertices.empty()) {
            return fail("a candidate could not prepare its diagnostic geometry");
        }
    }

    std::cout << "TOTAL pass=" << candidate_ids.size()
              << " expected=50 candidate_table_entries=50 excluded_resource=40"
              << '\n';
    return 0;
}
