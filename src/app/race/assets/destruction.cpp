#include "destruction.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>
#include <variant>

namespace mcr::app::race {

namespace {

void recenter_destruction_mesh(DestructionRenderMesh &mesh,
                               std::array<std::int32_t, 3U> pre_center_translation = {}) noexcept {
    if (mesh.vertices.empty()) return;
    std::array<std::int32_t, 3U> minimum{};
    std::array<std::int32_t, 3U> maximum{};
    for (std::size_t axis = 0U; axis < minimum.size(); ++axis) {
        const auto coordinate = static_cast<std::int32_t>(mesh.vertices.front().position[axis]);
        minimum[axis] = coordinate;
        maximum[axis] = coordinate;
    }
    for (const auto &vertex : mesh.vertices) {
        for (std::size_t axis = 0U; axis < minimum.size(); ++axis) {
            const auto coordinate = static_cast<std::int32_t>(vertex.position[axis]);
            minimum[axis] = std::min(minimum[axis], coordinate);
            maximum[axis] = std::max(maximum[axis], coordinate);
        }
    }
    for (auto &vertex : mesh.vertices) {
        for (std::size_t axis = 0U; axis < minimum.size(); ++axis) {
            const auto coordinate = static_cast<std::int32_t>(vertex.position[axis]);
            vertex.position[axis] =
                static_cast<double>(render::destruction_recenter_coordinate_after_input_translation(
                    coordinate, minimum[axis], maximum[axis], pre_center_translation[axis]));
        }
    }
}

} // namespace

[[nodiscard]] std::optional<DestructionAssets> load_destruction_assets(const Options &options) {
    if (!std::filesystem::is_regular_file(options.executable_path)) {
        if (options.executable_explicit)
            throw std::runtime_error("pinned executable is missing: " +
                                     options.executable_path.string());
        std::cerr << "destruction_assets=unavailable executable_missing\n";
        return std::nullopt;
    }
    std::ifstream file(options.executable_path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("could not open pinned executable for "
                                 "destruction meshes: " +
                                 options.executable_path.string());
    }
    std::vector<std::byte> bytes;
    char byte = 0;
    while (file.get(byte)) {
        bytes.push_back(static_cast<std::byte>(byte));
    }
    if (bytes.empty()) {
        throw std::runtime_error("pinned executable is empty: " + options.executable_path.string());
    }
    auto parsed = formats::parse_asphalt_duell_destruction_meshes(bytes);
    auto parsed_texture = formats::parse_asphalt_duell_destruction_texture(bytes);
    auto parsed_sphere_texture = formats::parse_asphalt_duell_destruction_sphere_texture(bytes);
    if (auto *meshes = std::get_if<DestructionMeshArray>(&parsed)) {
        auto *texture = std::get_if<formats::AsphaltDuellDestructionTexture>(&parsed_texture);
        if (texture == nullptr) {
            const auto &error = std::get<formats::AsphaltDuellDestructionMeshError>(parsed_texture);
            throw std::runtime_error("could not decode pinned executable destruction texture "
                                     "(error " +
                                     std::to_string(static_cast<int>(error.code)) + ")");
        }
        auto *sphere_texture =
            std::get_if<formats::AsphaltDuellDestructionTexture>(&parsed_sphere_texture);
        if (sphere_texture == nullptr) {
            const auto &error =
                std::get<formats::AsphaltDuellDestructionMeshError>(parsed_sphere_texture);
            throw std::runtime_error("could not decode pinned executable procedural sphere "
                                     "texture (error " +
                                     std::to_string(static_cast<int>(error.code)) + ")");
        }
        DestructionAssets assets;
        assets.meshes = std::move(*meshes);
        const auto make_material = [](formats::AsphaltDuellDestructionTexture &source) {
            render::DiagnosticMaterial material;
            render::DiagnosticTexture diagnostic_texture;
            diagnostic_texture.width = source.width;
            diagnostic_texture.height = source.height;
            diagnostic_texture.opaque_word = source.opaque_word;
            diagnostic_texture.palette_base = 0U;
            diagnostic_texture.palette_count =
                static_cast<std::uint32_t>(source.palette_words.size());
            diagnostic_texture.sample_bytes = std::move(source.sample_bytes);
            // FUN_004153d0 scales bytes low-to-high, then packs high/middle/
            // low into the red/green/blue masks. The native ramp helper uses
            // that same numeric 0x00RRGGBB order, so retain source words.
            material.raw_palette_words = std::move(source.palette_words);
            material.textures.push_back(std::move(diagnostic_texture));
            return material;
        };
        assets.static_material = make_material(*texture);
        assets.sphere_material = make_material(*sphere_texture);
        return assets;
    }
    const auto &error = std::get<formats::AsphaltDuellDestructionMeshError>(parsed);
    throw std::runtime_error("could not decode pinned executable destruction mesh " +
                             std::to_string(error.mesh_index) + " (error " +
                             std::to_string(static_cast<int>(error.code)) + ")");
}

[[nodiscard]] std::optional<DestructionGeometry>
build_destruction_geometry(const DestructionMeshArray &executable_meshes,
                           const LoadedVehicle &vehicle) {
    // Paint variants of a model share vertices, faces and component groups.
    if (!vehicle.prepared_race_body_source) {
        return std::nullopt;
    }

    const auto &body_translation = vehicle.prepared_race_body_source->prepared_vertices.translation;
    const std::array<std::int32_t, 3U> component_pre_center_translation{
        {body_translation.x, body_translation.y, body_translation.z}};

    DestructionGeometry geometry{};
    for (std::size_t object_index = 5U; object_index <= 9U; ++object_index) {
        auto &output = geometry[object_index - 5U];
        output.object_index = static_cast<std::uint16_t>(object_index);
        const auto &input = executable_meshes[object_index - 5U];
        output.vertices.reserve(input.vertices.size());
        for (const auto &vertex : input.vertices) {
            output.vertices.push_back(
                {{{static_cast<double>(vertex.x), static_cast<double>(vertex.y),
                   static_cast<double>(vertex.z)}}});
        }
        output.faces.reserve(input.faces.size());
        for (const auto &face : input.faces) {
            DestructionRenderFace render_face;
            render_face.vertex_indices = {static_cast<std::size_t>(face.vertex_indices[0U]),
                                          static_cast<std::size_t>(face.vertex_indices[1U]),
                                          static_cast<std::size_t>(face.vertex_indices[2U]),
                                          static_cast<std::size_t>(face.vertex_indices[3U])};
            render_face.color = {face.red, face.green, face.blue};
            render_face.corner_count = face.corner_count;
            render_face.packed_corner_words = face.packed_corner_words;
            render_face.texture_selector = face.texture_selector;
            // FUN_00416b40 copies source +0x20 to the signed runtime texture
            // selector at face +0x2c. Backface flags live in the separate
            // object +0x4c array.
            output.faces.push_back(render_face);
        }
        // FUN_00424900 calls FUN_004179d0(object, 1.0f) after construction.
        recenter_destruction_mesh(output);
    }

    // FUN_00424900 creates object 10 procedurally with a 16-vertex, 18-face
    // low-poly sphere. FUN_00415ec0 generates the face topology and selectors:
    // sixteen flat zero-color shell faces (selector 0xff) and two textured
    // end caps (selector 0) using the separate 64x16 data texture.
    {
        auto &sphere = geometry[10U - 5U];
        sphere.object_index = 10U;
        sphere.vertices.reserve(destruction_sphere_vertices.size());
        for (const auto &vertex : destruction_sphere_vertices) {
            sphere.vertices.push_back(
                {{{static_cast<double>(vertex[0U]), static_cast<double>(vertex[1U]),
                   static_cast<double>(vertex[2U])}}});
        }
        sphere.faces.reserve(18U);
        const auto add_face = [&](std::array<std::size_t, 4U> indices, std::uint8_t corners,
                                  std::uint8_t texture_selector,
                                  std::array<std::uint32_t, 4U> packed_uv = {}) {
            DestructionRenderFace face;
            face.vertex_indices = indices;
            face.corner_count = corners;
            face.packed_corner_words = packed_uv;
            face.texture_selector = texture_selector;
            sphere.faces.push_back(face);
        };
        for (std::size_t side = 0U; side < 8U; ++side) {
            const auto next = (side + 1U) % 8U;
            add_face({2U * side, 2U * side + 1U, 2U * next + 1U, 2U * next}, 4U, 0xffU);
        }
        for (std::size_t cap = 0U; cap < 4U; ++cap) {
            const auto first = 4U * cap;
            add_face({first, (first + 2U) % 16U, (first + 4U) % 16U, 0U}, 3U, 0xffU);
        }
        for (std::size_t cap = 0U; cap < 4U; ++cap) {
            const auto first = 1U + 4U * cap;
            const auto second = (first + 4U) % 16U;
            const auto third = (first + 2U) % 16U;
            add_face({first, second, third, 0U}, 3U, 0xffU);
        }
        constexpr auto u_max = static_cast<std::uint16_t>(
            formats::asphalt_duell_destruction_sphere_texture_width << 8U);
        constexpr auto v_max = static_cast<std::uint16_t>(
            formats::asphalt_duell_destruction_sphere_texture_height << 6U);
        const auto packed_uv = [](std::uint16_t u, std::uint16_t v) {
            return static_cast<std::uint32_t>(u) | (static_cast<std::uint32_t>(v) << 16U);
        };
        const std::array<std::uint32_t, 4U> cap_uv{{packed_uv(0U, 0U), packed_uv(u_max, 0U),
                                                    packed_uv(u_max, v_max), packed_uv(0U, v_max)}};
        // FUN_00415ec0 writes the opposite V orientation for the second cap
        // (captured object-10 face 17 at scene ticks 146, 170, 200 and 236).
        const std::array<std::uint32_t, 4U> reverse_cap_uv{{packed_uv(0U, 0U), packed_uv(0U, v_max),
                                                            packed_uv(u_max, v_max),
                                                            packed_uv(u_max, 0U)}};
        add_face({0U, 4U, 8U, 12U}, 4U, 0U, cap_uv);
        add_face({1U, 13U, 9U, 5U}, 4U, 0U, reverse_cap_uv);
        recenter_destruction_mesh(sphere);
    }

    // FUN_00424a70 checks groups 1..9 in order. The A1 reference body
    // has known vertex/face counts for groups 1..3.
    constexpr std::array<std::size_t, 3U> expected_vertices{{4U, 7U, 4U}};
    constexpr std::array<std::size_t, 3U> expected_faces{{2U, 4U, 2U}};
    for (std::size_t group = 1U; group <= 9U; ++group) {
        auto &output = geometry[10U + group - 5U];
        output.object_index = static_cast<std::uint16_t>(10U + group);
        std::vector<std::size_t> vertex_remap(vehicle.mesh.source_vertices.size(),
                                              std::numeric_limits<std::size_t>::max());
        for (const auto &input_face : vehicle.mesh.faces) {
            if (input_face.component_group_id != group) continue;
            if (input_face.corner_count < 3U || input_face.corner_count > 4U) {
                return std::nullopt;
            }
            DestructionRenderFace face;
            face.corner_count = input_face.corner_count;
            // The isolated scene-frame dumps show runtime object+0x4c flags
            // of 0xf0 for every face in objects 11..13 (all captured ticks
            // 137..369). FUN_00413e40 consults these flags for back-facing
            // faces; a flagged backface passes the visibility gate and takes
            // the flat-color branch, independently of the texture selector.
            face.backface_flags = 0xf0U;
            // The race loader already substituted each paint's face keys.
            // The A1 fixture also has an observed model-2 override.
            face.color = vehicle.model == canonical_vehicle_model &&
                                 vehicle.variant == canonical_vehicle_variant
                             ? render::canonical_a1_component_flat_rgb888
                             : input_face.raw_color_components;
            face.packed_corner_words = input_face.packed_corner_words;
            face.texture_selector = input_face.texture_selector;
            for (std::size_t corner = 0U; corner < face.corner_count; ++corner) {
                const auto source_index =
                    static_cast<std::size_t>(input_face.vertex_indices[corner]);
                if (source_index >= vehicle.mesh.source_vertices.size()) {
                    return std::nullopt;
                }
                auto &mapped = vertex_remap[source_index];
                if (mapped == std::numeric_limits<std::size_t>::max()) {
                    // FUN_00424a70 copies vertices after the mode-1 loader's
                    // FUN_004176d0 translation, then FUN_004179d0 recenters
                    // each fragment. Preserve that order: signed division of
                    // odd negative bounds makes group 3 differ by one unit if
                    // the shared translation is omitted before recentering.
                    const auto &source = vehicle.mesh.source_vertices[source_index];
                    mapped = output.vertices.size();
                    output.vertices.push_back(
                        {{{static_cast<double>(source.x), static_cast<double>(source.y),
                           static_cast<double>(source.z)}}});
                }
                face.vertex_indices[corner] = mapped;
            }
            output.faces.push_back(face);
        }
        const auto group_index = group - 1U;
        if (vehicle.model == canonical_vehicle_model && group_index < expected_vertices.size() &&
            (output.vertices.size() != expected_vertices[group_index] ||
             output.faces.size() != expected_faces[group_index])) {
            return std::nullopt;
        }
        if (output.faces.empty()) continue;
        // FUN_00424a70 clones the loaded body group, then calls
        // FUN_004179d0(object, 1.0f), which recenters that group's vertices.
        recenter_destruction_mesh(output, component_pre_center_translation);
    }
    return geometry;
}

// FUN_004156c0 for the race's sample grid.

} // namespace mcr::app::race
