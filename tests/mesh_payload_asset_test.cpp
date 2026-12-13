#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <span>
#include <utility>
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
    std::array<std::int32_t, 6> bounds;
};

constexpr std::array<Family, 8> families{{
    {0, 266, 305'859'398, 37'064, 68, 132, 8,
     {-191, 192, -371, 384, 0, 314}},
    {1, 279, 306'341'230, 45'651, 126, 247, 8,
     {-224, 225, -515, 521, 0, 302}},
    {2, 253, 305'363'188, 38'170, 134, 266, 7,
     {-256, 255, -594, 675, 31, 313}},
    {3, 292, 306'934'693, 41'331, 146, 295, 8,
     {-255, 256, -568, 583, 4, 459}},
    {4, 305, 307'471'996, 35'004, 68, 132, 7,
     {-239, 244, -559, 594, 0, 367}},
    {5, 344, 309'267'309, 40'140, 135, 264, 5,
     {-248, 250, -549, 662, 27, 311}},
    {6, 318, 307'927'048, 64'965, 194, 249, 8,
     {-276, 277, -577, 603, -172, 85}},
    {7, 331, 308'771'593, 38'132, 156, 180, 5,
     {-268, 270, -561, 580, -89, 238}},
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

    // DAT 357 effect entry 3 selects the Swarmer mode-1 mesh. The original
    // scene dump independently matches its vertices and faces (round 134).
    {
        const auto extent = index->entry(357U);
        if (!extent || extent->length <= 6946U || extent->length > 8U * 1024U * 1024U)
            return fail("missing bounded effect resource 357");
        std::vector<std::byte> resource(extent->length);
        stream.clear(); stream.seekg(extent->offset);
        stream.read(reinterpret_cast<char*>(resource.data()), static_cast<std::streamsize>(resource.size()));
        if (stream.gcount() != static_cast<std::streamsize>(resource.size()))
            return fail("could not read effect resource 357");
        const auto parsed = mcr::formats::decode_asphalt_duell_mesh_payload(
            std::span<const std::byte>{resource}.subspan(6946U));
        const auto* mesh = std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(&parsed);
        if (!mesh || mesh->mode != 1U || mesh->vertex_count != 33U || mesh->face_count != 46U)
            return fail("Swarmer source mesh framing differs");
        const auto first = mesh->vertex(0U);
        if (!first || first->x != -77 || first->y != 11 || first->z != 11)
            return fail("Swarmer source mesh first captured vertex differs");
    }

    std::size_t parsed_resources = 0;
    std::size_t triangle_count = 0;
    std::size_t quad_count = 0;
    std::size_t nonzero_fourth_index_count = 0;
    std::size_t sentinel_texture_count = 0;
    std::size_t finite_start_half_extents = 0;
    std::size_t finite_start_camera_centers = 0;
    std::size_t finite_model_contact_anchor_sets = 0;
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
        std::vector<std::byte> first_variant_normalized_geometry_prefix;
        std::vector<std::uint8_t> first_variant_face_colors;
        std::vector<std::array<std::uint32_t, 3>> first_variant_texture_headers;
        std::vector<std::byte> first_variant_texture_samples;
        std::vector<std::byte> first_variant_tail;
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

            const auto bounds = mesh->vertex_bounds();
            if (!bounds || bounds->minimum.x != family.bounds[0] ||
                bounds->maximum.x != family.bounds[1] ||
                bounds->minimum.y != family.bounds[2] ||
                bounds->maximum.y != family.bounds[3] ||
                bounds->minimum.z != family.bounds[4] ||
                bounds->maximum.z != family.bounds[5]) {
                return fail("signed-int32 geometry bounds disagree with the independent raw parse");
            }

            const auto start_half_extent =
                mcr::simulation::original_model_start_half_extent(*mesh);
            if (family.model_index == 1) {
                // 0x4081bd..e3 stores the two signed offsets independently.
                const auto start = mcr::simulation::make_original_vehicle_start_state({}, *mesh);
                if (start_half_extent != 0.12241797149181366F ||
                    start.rear_probe_offset != -0.12241797894239426F) {
                    return fail("model 1 has asymmetric front and rear route probes");
                }
            }
            const auto start_camera_center =
                mcr::simulation::original_model_start_camera_center(*mesh);
            const auto contact_anchors =
                mcr::simulation::original_model_contact_anchors(*mesh);
            if (!std::isfinite(start_half_extent) || start_half_extent < 0.0F ||
                !std::isfinite(start_camera_center)) {
                return fail("a model variant did not produce finite start camera/extent values");
            }
            if (!contact_anchors) {
                return fail("a model variant did not produce contact anchor geometry");
            }
            for (const auto& point : contact_anchors->local_points) {
                for (const float coordinate : point) {
                    if (!std::isfinite(coordinate)) {
                        return fail("a model variant produced a non-finite contact anchor");
                    }
                }
            }
            ++finite_start_half_extents;
            ++finite_start_camera_centers;
            ++finite_model_contact_anchor_sets;

            std::array<bool, 9> components{};
            for (std::size_t face_index = 0; face_index < mesh->face_count;
                 ++face_index) {
                const auto group = mesh->component_group_id(face_index);
                if (!group) return fail("missing destruction group");
                if (*group >= 1 && *group <= components.size()) components[*group - 1] = true;
                const auto face = mesh->face(face_index);
                if (!face) {
                    return fail("a face view exceeded the validated mesh extent");
                }
                if (face->corner_count == 3) {
                    ++triangle_count;
                    if (face->vertex_indices[3] != 0) {
                        return fail("a triangle had a nonzero fourth index");
                    }
                } else if (face->corner_count == 4) {
                    ++quad_count;
                    if (face->vertex_indices[3] != 0) {
                        ++nonzero_fourth_index_count;
                    }
                } else {
                    return fail("a face corner-count byte was not 3 or 4");
                }
                for (std::size_t corner = 0; corner < face->corner_count; ++corner) {
                    const auto vertex_index = face->vertex_indices[corner];
                    if (vertex_index < 0 ||
                        static_cast<std::uint32_t>(vertex_index) >= mesh->vertex_count) {
                        return fail("a face index is outside the decoded vertex table");
                    }
                }
                if (face->texture_selector == 0xffU) {
                    ++sentinel_texture_count;
                } else if (face->texture_selector >= mesh->textures.size()) {
                    return fail("a face texture selector is outside the texture table");
                }
            }
            constexpr std::array<std::size_t, 8> component_counts{3, 3, 3, 2, 3, 4, 3, 4};
            for (std::size_t group = 0; group < components.size(); ++group)
                if (components[group] != (group < component_counts[family.model_index]))
                    return fail("unexpected vehicle destruction group membership");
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
            std::vector<std::byte> normalized_geometry_prefix(
                geometry_prefix.begin(), geometry_prefix.end());
            std::vector<std::uint8_t> face_colors;
            face_colors.reserve(static_cast<std::size_t>(mesh->face_count) * 3U);
            for (std::size_t face_index = 0; face_index < mesh->face_count;
                 ++face_index) {
                const auto color_offset = mesh->faces_offset +
                    face_index * mcr::formats::asphalt_duell_mesh_face_record_size + 24U;
                for (std::size_t component = 0; component < 3; ++component) {
                    face_colors.push_back(std::to_integer<std::uint8_t>(
                        payload[color_offset + component]));
                    normalized_geometry_prefix[color_offset + component] = std::byte{0};
                }
            }
            std::vector<std::array<std::uint32_t, 3>> texture_headers;
            std::vector<std::byte> texture_samples;
            texture_headers.reserve(mesh->textures.size());
            for (const auto& texture : mesh->textures) {
                texture_headers.push_back(
                    {texture.width, texture.height, texture.opaque_word});
                texture_samples.insert(texture_samples.end(),
                                      texture.samples.begin(),
                                      texture.samples.end());
            }
            const auto tail = mesh->unconsumed_bytes();
            const std::vector<std::byte> tail_copy(tail.begin(), tail.end());
            if (variant == 0) {
                first_variant_geometry_prefix.assign(geometry_prefix.begin(),
                                                     geometry_prefix.end());
                first_variant_normalized_geometry_prefix =
                    std::move(normalized_geometry_prefix);
                first_variant_face_colors = std::move(face_colors);
                first_variant_texture_headers = std::move(texture_headers);
                first_variant_texture_samples = std::move(texture_samples);
                first_variant_tail = tail_copy;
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
                if (normalized_geometry_prefix !=
                    first_variant_normalized_geometry_prefix) {
                    return fail("variant geometry differs outside face color bytes");
                }
                const bool face_colors_changed =
                    face_colors != first_variant_face_colors;
                if (face_colors_changed != (family.first_id == 331)) {
                    return fail("face color-byte variation moved between model families");
                }
                if (texture_headers != first_variant_texture_headers ||
                    texture_samples == first_variant_texture_samples) {
                    return fail("texture sample variation or texture headers changed");
                }
                if (tail_copy != first_variant_tail) {
                    return fail("the post-texture tail changed between variants");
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
                    return fail("a candidate variant did not change its palette");
                }
            }
            ++parsed_resources;
        }
    }

    if (parsed_resources != 104 || triangle_count != 22'815U ||
        quad_count != 130U || nonzero_fourth_index_count != 39U ||
        sentinel_texture_count != 8'190U || finite_start_half_extents != 104U ||
        finite_start_camera_centers != 104U ||
        finite_model_contact_anchor_sets != 104U) {
        return fail("the candidate geometry-payload count did not match");
    }
    std::cout << "validated 104 mapped vehicle-model resources; integer bounds, "
                 "face fields, palette changes, texture variants, start half-extents, "
                 "and contact anchors decoded; "
              << "finite_start_half_extents=" << finite_start_half_extents
              << "/104 finite_start_camera_centers="
              << finite_start_camera_centers << "/104 finite_model_contact_anchor_sets="
              << finite_model_contact_anchor_sets << "/104\n";
    return 0;
}
