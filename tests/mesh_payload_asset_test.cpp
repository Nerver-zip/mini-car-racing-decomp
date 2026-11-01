#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <span>
#include <variant>
#include <vector>

namespace {

constexpr int skip_code = 77;
constexpr std::uint64_t expected_archive_size = 475'009'693;

struct Family {
    std::size_t model_index;
    std::size_t first_id;
    std::uint32_t offset;
    std::uint32_t length;
    std::uint32_t vertex_count;
    std::uint32_t face_count;
    std::size_t texture_count;
};

constexpr std::array<Family, 8> families{{
    {0, 266, 305'859'398, 37'064, 68, 132, 8},
    {1, 279, 306'341'230, 45'651, 126, 247, 8},
    {2, 253, 305'363'188, 38'170, 134, 266, 7},
    {3, 292, 306'934'693, 41'331, 146, 295, 8},
    {4, 305, 307'471'996, 35'004, 68, 132, 7},
    {5, 344, 309'267'309, 40'140, 135, 264, 5},
    {6, 318, 307'927'048, 64'965, 194, 249, 8},
    {7, 331, 308'771'593, 38'132, 156, 180, 5},
}};

int fail(const char* message) {
    std::cerr << "FAIL: " << message << '\n';
    return 1;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        return fail("expected the local datfile.dat path");
    }

    const std::filesystem::path path(argv[1]);
    std::error_code error;
    const bool exists = std::filesystem::exists(path, error);
    if (error) {
        return fail("could not inspect the local archive path");
    }
    if (!exists) {
        std::cerr << "SKIP: local game data is missing: " << path << '\n';
        return skip_code;
    }
    if (!std::filesystem::is_regular_file(path, error) || error) {
        return fail("the local archive path is not a readable regular file");
    }
    const auto archive_size = std::filesystem::file_size(path, error);
    if (error || archive_size != expected_archive_size) {
        return fail("archive size does not match the documented Asphalt Duell build");
    }

    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return fail("could not open the local archive");
    }
    std::array<std::byte, mcr::formats::datfile_index_size> index_bytes{};
    stream.read(reinterpret_cast<char*>(index_bytes.data()),
                static_cast<std::streamsize>(index_bytes.size()));
    if (stream.gcount() != static_cast<std::streamsize>(index_bytes.size())) {
        return fail("could not read the complete index table");
    }
    const auto index_result =
        mcr::formats::parse_datfile_index(index_bytes, archive_size);
    const auto* index =
        std::get_if<mcr::formats::DatfileIndex>(&index_result);
    if (index == nullptr) {
        return fail("the index parser rejected the local archive");
    }

    std::size_t parsed_resources = 0;
    for (const auto& family : families) {
        const auto default_id = mcr::formats::asphalt_duell_vehicle_model_resource_id(
            family.model_index,
            mcr::formats::asphalt_duell_default_vehicle_variant);
        if (!default_id || *default_id != family.first_id) {
            return fail("a vehicle model's default resource ID changed");
        }
        const auto first_extent = index->entry(family.first_id);
        if (!first_extent || first_extent->offset != family.offset ||
            first_extent->length != family.length) {
            return fail("a documented geometry-payload extent changed");
        }

        std::vector<std::uint32_t> first_variant_palette;
        std::vector<std::byte> first_variant_geometry_prefix;
        for (std::size_t variant = 0; variant < 13; ++variant) {
            const auto mapped_id = mcr::formats::asphalt_duell_vehicle_model_resource_id(
                family.model_index, static_cast<std::int32_t>(variant));
            if (!mapped_id || *mapped_id != family.first_id + variant) {
                return fail("a vehicle model variant mapped to the wrong DAT resource ID");
            }
            const auto id = *mapped_id;
            const auto extent = index->entry(id);
            if (!extent || extent->length != family.length) {
                return fail("a 13-entry payload family changed its extent length");
            }

            std::vector<std::byte> payload(extent->length);
            stream.clear();
            stream.seekg(static_cast<std::streamoff>(extent->offset),
                         std::ios::beg);
            if (!stream) {
                return fail("could not seek to a bounded mesh payload");
            }
            stream.read(reinterpret_cast<char*>(payload.data()),
                        static_cast<std::streamsize>(payload.size()));
            if (stream.gcount() != static_cast<std::streamsize>(payload.size())) {
                return fail("could not read a bounded mesh payload");
            }

            const auto decoded =
                mcr::formats::decode_asphalt_duell_mesh_payload(payload);
            const auto* mesh =
                std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(&decoded);
            if (mesh == nullptr || mesh->mode != 1 ||
                mesh->vertex_count != family.vertex_count ||
                mesh->face_count != family.face_count ||
                mesh->palette_count != 256 ||
                mesh->textures.size() != family.texture_count ||
                mesh->unconsumed_bytes().size() != family.face_count) {
                return fail("a candidate resource did not match its Ghidra-derived layout");
            }

            for (std::size_t face_index = 0; face_index < mesh->face_count;
                 ++face_index) {
                const auto face = mesh->face(face_index);
                if (!face) {
                    return fail("a face view exceeded the validated mesh extent");
                }
                for (const auto vertex_index : face->vertex_indices) {
                    if (vertex_index < 0 ||
                        static_cast<std::uint32_t>(vertex_index) >= mesh->vertex_count) {
                        return fail("a face index is outside the decoded vertex table");
                    }
                }
            }
            for (const auto& texture : mesh->textures) {
                const auto pixel_count =
                    static_cast<std::uint64_t>(texture.width) * texture.height;
                if (texture.width > 128 || texture.height > 128 ||
                    pixel_count != texture.samples.size()) {
                    return fail("a texture sample span did not match its dimensions");
                }
            }

            const auto geometry_prefix_size =
                mesh->palette_offset - sizeof(std::uint32_t);
            const auto geometry_prefix = std::span<const std::byte>(
                payload.data(), geometry_prefix_size);
            if (variant == 0) {
                first_variant_geometry_prefix.assign(geometry_prefix.begin(),
                                                     geometry_prefix.end());
            } else {
                const auto mismatch = std::mismatch(
                    geometry_prefix.begin(), geometry_prefix.end(),
                    first_variant_geometry_prefix.begin(),
                    first_variant_geometry_prefix.end());
                const bool prefixes_match =
                    mismatch.first == geometry_prefix.end() &&
                    mismatch.second == first_variant_geometry_prefix.end();
                if (family.first_id == 331) {
                    if (prefixes_match ||
                        std::distance(geometry_prefix.begin(), mismatch.first) != 1940) {
                        return fail("the 331-343 prefix divergence changed");
                    }
                } else if (!prefixes_match) {
                    return fail("a repeated geometry prefix changed");
                }
            }

            if (variant == 0) {
                first_variant_palette.reserve(mesh->palette_count);
                for (std::size_t i = 0; i < mesh->palette_count; ++i) {
                    const auto entry = mesh->palette_entry(i);
                    if (!entry) {
                        return fail("a palette entry exceeded the validated payload");
                    }
                    first_variant_palette.push_back(*entry);
                }
            } else {
                bool same_palette = mesh->palette_count == first_variant_palette.size();
                for (std::size_t i = 0; same_palette && i < first_variant_palette.size();
                     ++i) {
                    same_palette = mesh->palette_entry(i) == first_variant_palette[i];
                }
                if (same_palette) {
                    return fail("a candidate appearance variant repeated its palette");
                }
            }
            ++parsed_resources;
        }
    }

    if (parsed_resources != 104) {
        return fail("the candidate geometry-payload count did not match");
    }
    std::cout << "validated 104 mapped vehicle-model resources in eight "
                 "13-variant rows\n";
    return 0;
}
