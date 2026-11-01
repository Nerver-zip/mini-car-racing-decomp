#include "mcr/render/vehicle_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>

namespace mcr::render {
namespace {

[[nodiscard]] std::uint64_t edge_key(std::uint32_t first,
                                     std::uint32_t second) noexcept {
    if (first > second) {
        std::swap(first, second);
    }
    return (static_cast<std::uint64_t>(first) << 32U) | second;
}

[[nodiscard]] std::array<double, 3> as_double(
    const formats::AsphaltDuellMeshVertex& vertex) noexcept {
    return {static_cast<double>(vertex.x), static_cast<double>(vertex.y),
            static_cast<double>(vertex.z)};
}

[[nodiscard]] bool is_degenerate(const formats::AsphaltDuellMeshVertex& a,
                                 const formats::AsphaltDuellMeshVertex& b,
                                 const formats::AsphaltDuellMeshVertex& c) noexcept {
    const auto abx = static_cast<double>(b.x) - a.x;
    const auto aby = static_cast<double>(b.y) - a.y;
    const auto abz = static_cast<double>(b.z) - a.z;
    const auto acx = static_cast<double>(c.x) - a.x;
    const auto acy = static_cast<double>(c.y) - a.y;
    const auto acz = static_cast<double>(c.z) - a.z;
    const auto nx = aby * acz - abz * acy;
    const auto ny = abz * acx - abx * acz;
    const auto nz = abx * acy - aby * acx;
    return nx == 0.0 && ny == 0.0 && nz == 0.0;
}

} // namespace

NativeTextureCoordinate native_texture_coordinate(
    std::uint32_t packed_corner_word) noexcept {
    const auto u = static_cast<std::int16_t>(packed_corner_word & 0xffffU);
    const auto v = static_cast<std::int16_t>(packed_corner_word >> 16U);
    return {static_cast<float>(u) / 256.0F,
            static_cast<float>(v) / 64.0F};
}

std::optional<std::size_t> native_texture_sample_index(
    std::uint32_t packed_corner_word, std::uint32_t opaque_word,
    std::size_t sample_count) noexcept {
    if (sample_count == 0U) return std::nullopt;
    const auto u = static_cast<std::uint16_t>(packed_corner_word & 0xffffU);
    const auto v = static_cast<std::uint16_t>(packed_corner_word >> 16U);
    const auto address =
        ((static_cast<std::uint32_t>(v >> 6U) & 0xffU) << 6U) |
        (static_cast<std::uint32_t>(u >> 8U) & 0x3fU);
    const auto index = static_cast<std::size_t>(address & (opaque_word >> 2U));
    if (index >= sample_count) return std::nullopt;
    return index;
}

bool native_face_uses_texture(const VehicleFace& face) noexcept {
    // FUN_00417ae0 copies source byte +28 into internal face byte +44. The
    // visible-face path uses a signed-char selector in FUN_00413e40; negative
    // values take the flat-color path, while nonnegative selectors index the
    // texture descriptor table in FUN_004142e0. Compare the byte directly so
    // the signed-byte meaning does not depend on implementation-defined casts.
    return face.texture_selector < 0x80U;
}

VehicleMeshResult prepare_vehicle_mesh(
    const formats::AsphaltDuellMeshPayloadView& payload) {
    if (payload.vertex_count == 0U) {
        return VehicleMeshError{VehicleMeshErrorCode::no_vertices, 0, 0};
    }
    if (payload.face_count == 0U) {
        return VehicleMeshError{VehicleMeshErrorCode::no_faces, 0, 0};
    }
    const auto bounds = payload.vertex_bounds();
    if (!bounds) {
        return VehicleMeshError{VehicleMeshErrorCode::missing_bounds, 0, 0};
    }

    VehicleMesh result;
    result.source_bounds = *bounds;
    result.source_vertices.reserve(payload.vertex_count);
    for (std::size_t i = 0; i < payload.vertex_count; ++i) {
        const auto vertex = payload.vertex(i);
        if (!vertex) {
            return VehicleMeshError{VehicleMeshErrorCode::missing_bounds, 0, i};
        }
        result.source_vertices.push_back(*vertex);
    }

    result.display_center = {
        (static_cast<double>(bounds->minimum.x) + bounds->maximum.x) * 0.5,
        (static_cast<double>(bounds->minimum.y) + bounds->maximum.y) * 0.5,
        (static_cast<double>(bounds->minimum.z) + bounds->maximum.z) * 0.5,
    };
    const auto extent_x = static_cast<double>(bounds->maximum.x) - bounds->minimum.x;
    const auto extent_y = static_cast<double>(bounds->maximum.y) - bounds->minimum.y;
    const auto extent_z = static_cast<double>(bounds->maximum.z) - bounds->minimum.z;
    const auto largest_extent = std::max({extent_x, extent_y, extent_z});
    result.display_scale = largest_extent > 0.0 ? 1.0 / largest_extent : 1.0;
    result.display_minimum = {
        (static_cast<double>(bounds->minimum.x) - result.display_center[0]) * result.display_scale,
        (static_cast<double>(bounds->minimum.y) - result.display_center[1]) * result.display_scale,
        (static_cast<double>(bounds->minimum.z) - result.display_center[2]) * result.display_scale,
    };
    result.display_maximum = {
        (static_cast<double>(bounds->maximum.x) - result.display_center[0]) * result.display_scale,
        (static_cast<double>(bounds->maximum.y) - result.display_center[1]) * result.display_scale,
        (static_cast<double>(bounds->maximum.z) - result.display_center[2]) * result.display_scale,
    };

    result.faces.reserve(payload.face_count);
    result.triangle_indices.reserve(static_cast<std::size_t>(payload.face_count) * 6U);
    std::set<std::uint64_t> seen_edges;
    for (std::size_t face_index = 0; face_index < payload.face_count; ++face_index) {
        const auto source_face = payload.face(face_index);
        if (!source_face) {
            return VehicleMeshError{VehicleMeshErrorCode::invalid_corner_count,
                                    face_index, 0};
        }
        if (source_face->corner_count != 3U && source_face->corner_count != 4U) {
            return VehicleMeshError{VehicleMeshErrorCode::invalid_corner_count,
                                    face_index, 0};
        }

        VehicleFace face;
        face.packed_corner_words = source_face->packed_corner_words;
        face.raw_color_components = source_face->color_components;
        face.corner_count = source_face->corner_count;
        face.texture_selector = source_face->texture_selector;
        face.unknown_word = source_face->unknown_word;
        face.source_byte_31 = source_face->source_byte_31;
        for (std::size_t corner = 0; corner < source_face->corner_count; ++corner) {
            const auto source_index = source_face->vertex_indices[corner];
            if (source_index < 0) {
                return VehicleMeshError{VehicleMeshErrorCode::negative_vertex_index,
                                        face_index, corner};
            }
            const auto index = static_cast<std::uint32_t>(source_index);
            if (index >= payload.vertex_count) {
                return VehicleMeshError{VehicleMeshErrorCode::vertex_index_out_of_range,
                                        face_index, corner};
            }
            face.vertex_indices[corner] = index;
        }

        if (face.corner_count == 3U) {
            ++result.triangle_count;
            result.triangle_indices.insert(result.triangle_indices.end(),
                {face.vertex_indices[0], face.vertex_indices[1], face.vertex_indices[2]});
            if (is_degenerate(result.source_vertices[face.vertex_indices[0]],
                              result.source_vertices[face.vertex_indices[1]],
                              result.source_vertices[face.vertex_indices[2]])) {
                ++result.degenerate_triangle_count;
            }
        } else {
            ++result.quad_count;
            result.triangle_indices.insert(result.triangle_indices.end(),
                {face.vertex_indices[0], face.vertex_indices[1], face.vertex_indices[2],
                 face.vertex_indices[0], face.vertex_indices[2], face.vertex_indices[3]});
            if (is_degenerate(result.source_vertices[face.vertex_indices[0]],
                              result.source_vertices[face.vertex_indices[1]],
                              result.source_vertices[face.vertex_indices[2]])) {
                ++result.degenerate_triangle_count;
            }
            if (is_degenerate(result.source_vertices[face.vertex_indices[0]],
                              result.source_vertices[face.vertex_indices[2]],
                              result.source_vertices[face.vertex_indices[3]])) {
                ++result.degenerate_triangle_count;
            }
        }

        for (std::size_t corner = 0; corner < face.corner_count; ++corner) {
            const auto first = face.vertex_indices[corner];
            const auto second = face.vertex_indices[(corner + 1U) % face.corner_count];
            if (seen_edges.insert(edge_key(first, second)).second) {
                result.wire_indices.push_back(first);
                result.wire_indices.push_back(second);
            }
        }
        result.faces.push_back(face);
    }
    return result;
}

std::array<float, 3> viewer_position(const VehicleMesh& mesh,
                                     std::size_t vertex_index) noexcept {
    if (vertex_index >= mesh.source_vertices.size()) {
        return {};
    }
    const auto point = as_double(mesh.source_vertices[vertex_index]);
    return {
        static_cast<float>((point[0] - mesh.display_center[0]) * mesh.display_scale),
        static_cast<float>((point[1] - mesh.display_center[1]) * mesh.display_scale),
        static_cast<float>((point[2] - mesh.display_center[2]) * mesh.display_scale),
    };
}

} // namespace mcr::render
