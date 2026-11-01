#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>
#include <variant>
#include <vector>

namespace {

using mcr::formats::AsphaltDuellMeshPayloadView;
using mcr::formats::DatfileExtent;
using mcr::formats::DatfileIndex;
using mcr::formats::datfile_index_size;
using mcr::formats::decode_asphalt_duell_mesh_payload;
using mcr::formats::parse_datfile_index;

constexpr std::uint64_t expected_archive_size = 475'009'693;

struct Options {
    std::filesystem::path archive;
    std::size_t model_index{};
    std::int32_t variant{-1};
    std::filesystem::path obj_path;
};

void usage(std::ostream& out, const char* program) {
    out << "Usage: " << program
        << " ARCHIVE.dat MODEL_INDEX [VARIANT] [--obj NEW_FILE.obj]\n"
        << "  MODEL_INDEX is 0..7; VARIANT is -1..12 (default -1).\n"
        << "  OBJ output contains signed-integer vertices and indexed faces only.\n";
}

template <typename Integer>
bool parse_integer(std::string_view text, Integer& value) {
    if (text.empty()) {
        return false;
    }
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

bool parse_options(int argc, char** argv, Options& options) {
    if (argc < 3 || argc > 6 || std::string_view(argv[1]) == "--help") {
        usage(argc >= 1 ? std::cout : std::cerr, argv[0]);
        return false;
    }
    options.archive = argv[1];
    if (!parse_integer(std::string_view(argv[2]), options.model_index)) {
        usage(std::cerr, argv[0]);
        return false;
    }
    int index = 3;
    if (index < argc && std::string_view(argv[index]) != "--obj") {
        if (!parse_integer(std::string_view(argv[index]), options.variant)) {
            usage(std::cerr, argv[0]);
            return false;
        }
        ++index;
    }
    if (index < argc) {
        if (std::string_view(argv[index]) != "--obj" || index + 1 >= argc ||
            index + 2 != argc) {
            usage(std::cerr, argv[0]);
            return false;
        }
        options.obj_path = argv[index + 1];
    }
    return true;
}

bool read_exact(std::ifstream& stream, std::span<std::byte> bytes) {
    stream.read(reinterpret_cast<char*>(bytes.data()),
                static_cast<std::streamsize>(bytes.size()));
    return stream.gcount() == static_cast<std::streamsize>(bytes.size());
}

bool read_payload(std::ifstream& stream, const DatfileExtent& extent,
                  std::vector<std::byte>& payload) {
    if (extent.offset > static_cast<std::uint64_t>(
                            std::numeric_limits<std::streamoff>::max()) ||
        extent.length > mcr::formats::asphalt_duell_mesh_max_payload_size) {
        return false;
    }
    payload.resize(extent.length);
    stream.clear();
    stream.seekg(static_cast<std::streamoff>(extent.offset), std::ios::beg);
    return stream && read_exact(stream, payload);
}

bool write_obj(const std::filesystem::path& path, std::size_t resource_id,
               const AsphaltDuellMeshPayloadView& mesh) {
    std::error_code error;
    if (std::filesystem::exists(path, error) || error) {
        std::cerr << "error: OBJ output already exists or cannot be inspected\n";
        return false;
    }
    std::ofstream output(path, std::ios::binary | std::ios::out);
    if (!output) {
        std::cerr << "error: could not create OBJ output\n";
        return false;
    }
    output << "# Local geometry view for DAT resource " << resource_id << ".\n"
           << "# Coordinates are emitted as stored signed-int32 values; axes, UVs, "
              "normals and materials are unresolved.\n"
           << "o asphalt_duell_resource_" << resource_id << '\n';
    for (std::size_t i = 0; i < mesh.vertex_count; ++i) {
        const auto point = mesh.vertex(i);
        if (!point) {
            return false;
        }
        output << "v " << point->x << ' ' << point->y << ' ' << point->z << '\n';
    }
    for (std::size_t i = 0; i < mesh.face_count; ++i) {
        const auto face = mesh.face(i);
        if (!face || (face->corner_count != 3 && face->corner_count != 4)) {
            return false;
        }
        output << 'f';
        for (std::size_t corner = 0; corner < face->corner_count; ++corner) {
            const auto vertex_index = face->vertex_indices[corner];
            if (vertex_index < 0 ||
                static_cast<std::uint32_t>(vertex_index) >= mesh.vertex_count) {
                return false;
            }
            output << ' ' << (static_cast<std::size_t>(vertex_index) + 1U);
        }
        output << '\n';
    }
    output.flush();
    return output.good();
}

} // namespace

int main(int argc, char** argv) {
    Options options;
    if (!parse_options(argc, argv, options)) {
        return argc == 2 && std::string_view(argv[1]) == "--help" ? 0 : 2;
    }
    const auto resource_id = mcr::formats::asphalt_duell_vehicle_model_resource_id(
        options.model_index, options.variant);
    if (!resource_id) {
        std::cerr << "error: model/variant is outside the observed table\n";
        return 2;
    }

    std::error_code error;
    const auto archive_size = std::filesystem::file_size(options.archive, error);
    if (error || archive_size != expected_archive_size) {
        std::cerr << "error: archive size does not match the pinned DAT build\n";
        return 1;
    }
    std::ifstream stream(options.archive, std::ios::binary);
    if (!stream) {
        std::cerr << "error: could not open the DAT archive\n";
        return 1;
    }
    std::array<std::byte, datfile_index_size> index_bytes{};
    if (!read_exact(stream, index_bytes)) {
        std::cerr << "error: could not read the archive index\n";
        return 1;
    }
    const auto index_result = parse_datfile_index(index_bytes, archive_size);
    const auto* index = std::get_if<DatfileIndex>(&index_result);
    const auto extent = index == nullptr ? std::nullopt : index->entry(*resource_id);
    if (!extent) {
        std::cerr << "error: selected DAT resource has no valid extent\n";
        return 1;
    }
    std::vector<std::byte> payload;
    if (!read_payload(stream, *extent, payload)) {
        std::cerr << "error: could not read the bounded DAT resource\n";
        return 1;
    }
    const auto parsed = decode_asphalt_duell_mesh_payload(payload);
    const auto* mesh = std::get_if<AsphaltDuellMeshPayloadView>(&parsed);
    const auto bounds = mesh == nullptr ? std::nullopt : mesh->vertex_bounds();
    if (mesh == nullptr || !bounds || mesh->mode != 1) {
        std::cerr << "error: selected resource did not parse as a mode-1 mesh\n";
        return 1;
    }
    std::size_t triangle_count = 0;
    std::size_t quad_count = 0;
    for (std::size_t i = 0; i < mesh->face_count; ++i) {
        const auto face = mesh->face(i);
        if (!face || (face->corner_count != 3 && face->corner_count != 4) ||
            (face->texture_selector != 0xffU &&
             face->texture_selector >= mesh->textures.size())) {
            std::cerr << "error: face fields are outside the observed local-data ranges\n";
            return 1;
        }
        face->corner_count == 3 ? ++triangle_count : ++quad_count;
        for (std::size_t corner = 0; corner < face->corner_count; ++corner) {
            const auto vertex_index = face->vertex_indices[corner];
            if (vertex_index < 0 ||
                static_cast<std::uint32_t>(vertex_index) >= mesh->vertex_count) {
                std::cerr << "error: face references an out-of-range vertex\n";
                return 1;
            }
        }
    }
    if (!options.obj_path.empty() &&
        !write_obj(options.obj_path, *resource_id, *mesh)) {
        return 1;
    }

    std::cout << "model_index=" << options.model_index
              << " variant=" << options.variant
              << " resource_id=" << *resource_id
              << " extent_offset=" << extent->offset
              << " extent_length=" << extent->length
              << " vertices=" << mesh->vertex_count
              << " faces=" << mesh->face_count
              << " triangles=" << triangle_count
              << " quads=" << quad_count
              << " bounds_x=" << bounds->minimum.x << ':' << bounds->maximum.x
              << " bounds_y=" << bounds->minimum.y << ':' << bounds->maximum.y
              << " bounds_z=" << bounds->minimum.z << ':' << bounds->maximum.z
              << " trailing_bytes=" << mesh->unconsumed_bytes().size() << '\n';
    if (!options.obj_path.empty()) {
        std::cout << "obj=" << options.obj_path.string() << '\n';
    }
    return 0;
}
