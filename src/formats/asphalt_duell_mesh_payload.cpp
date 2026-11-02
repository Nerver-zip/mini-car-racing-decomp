#include "mcr/formats/asphalt_duell_mesh_payload.hpp"

#include <algorithm>
#include <bit>

namespace mcr::formats {
namespace {

inline constexpr std::size_t mode_word_size = sizeof(std::uint32_t);
inline constexpr std::size_t vertex_word_count = 3;
inline constexpr std::size_t vertex_size = vertex_word_count * sizeof(std::uint32_t);
inline constexpr std::size_t maximum_palette_entries = 1U << 20U;
inline constexpr std::uint32_t maximum_texture_count = 4096;

[[nodiscard]] std::uint32_t read_u32_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    const auto b0 = std::to_integer<std::uint32_t>(bytes[offset]);
    const auto b1 = std::to_integer<std::uint32_t>(bytes[offset + 1U]);
    const auto b2 = std::to_integer<std::uint32_t>(bytes[offset + 2U]);
    const auto b3 = std::to_integer<std::uint32_t>(bytes[offset + 3U]);
    return b0 | (b1 << 8U) | (b2 << 16U) | (b3 << 24U);
}

[[nodiscard]] std::uint16_t read_u16_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    const auto b0 = std::to_integer<std::uint16_t>(bytes[offset]);
    const auto b1 = std::to_integer<std::uint16_t>(bytes[offset + 1U]);
    return static_cast<std::uint16_t>(b0 | (b1 << 8U));
}

[[nodiscard]] bool range_fits(std::size_t payload_size, std::size_t offset,
                              std::uint32_t count,
                              std::size_t element_size) noexcept {
    if (offset > payload_size) {
        return false;
    }
    return count <= (payload_size - offset) / element_size;
}

[[nodiscard]] AsphaltDuellMeshPayloadError error(
    AsphaltDuellMeshPayloadErrorCode code, std::size_t offset) noexcept {
    return AsphaltDuellMeshPayloadError{code, offset};
}

} // namespace

std::optional<AsphaltDuellMeshVertex> AsphaltDuellMeshPayloadView::vertex(
    std::size_t index) const noexcept {
    if (index >= vertex_count || vertices_offset > encoded.size() ||
        index >= (encoded.size() - vertices_offset) / vertex_size) {
        return std::nullopt;
    }
    const auto offset = vertices_offset + index * vertex_size;
    return AsphaltDuellMeshVertex{
        std::bit_cast<std::int32_t>(read_u32_le(encoded, offset)),
        std::bit_cast<std::int32_t>(read_u32_le(encoded, offset + 4U)),
        std::bit_cast<std::int32_t>(read_u32_le(encoded, offset + 8U)),
    };
}

std::optional<AsphaltDuellMeshBounds>
AsphaltDuellMeshPayloadView::vertex_bounds() const noexcept {
    if (vertex_count == 0) {
        return std::nullopt;
    }
    const auto first = vertex(0);
    if (!first) {
        return std::nullopt;
    }
    AsphaltDuellMeshBounds bounds{*first, *first};
    for (std::size_t index = 1; index < vertex_count; ++index) {
        const auto point = vertex(index);
        if (!point) {
            return std::nullopt;
        }
        bounds.minimum.x = std::min(bounds.minimum.x, point->x);
        bounds.minimum.y = std::min(bounds.minimum.y, point->y);
        bounds.minimum.z = std::min(bounds.minimum.z, point->z);
        bounds.maximum.x = std::max(bounds.maximum.x, point->x);
        bounds.maximum.y = std::max(bounds.maximum.y, point->y);
        bounds.maximum.z = std::max(bounds.maximum.z, point->z);
    }
    return bounds;
}

std::optional<AsphaltDuellMeshFaceView> AsphaltDuellMeshPayloadView::face(
    std::size_t index) const noexcept {
    if (index >= face_count || faces_offset > encoded.size() ||
        index >= (encoded.size() - faces_offset) /
                    asphalt_duell_mesh_face_record_size) {
        return std::nullopt;
    }
    const auto offset = faces_offset + index * asphalt_duell_mesh_face_record_size;
    std::array<std::int16_t, 4> indices{};
    for (std::size_t i = 0; i < indices.size(); ++i) {
        indices[i] = std::bit_cast<std::int16_t>(read_u16_le(encoded, offset + i * 2U));
    }
    std::array<std::uint32_t, 4> packed_corner_words{};
    for (std::size_t i = 0; i < packed_corner_words.size(); ++i) {
        packed_corner_words[i] = read_u32_le(encoded, offset + 8U + i * 4U);
    }
    std::array<std::uint8_t, 3> color_components{};
    for (std::size_t i = 0; i < color_components.size(); ++i) {
        color_components[i] = std::to_integer<std::uint8_t>(encoded[offset + 24U + i]);
    }
    return AsphaltDuellMeshFaceView{
        indices,
        packed_corner_words,
        color_components,
        std::to_integer<std::uint8_t>(encoded[offset + 27U]),
        std::to_integer<std::uint8_t>(encoded[offset + 28U]),
        read_u16_le(encoded, offset + 29U),
        std::to_integer<std::uint8_t>(encoded[offset + 31U]),
        encoded.subspan(offset + 8U, asphalt_duell_mesh_face_record_size - 8U),
    };
}

std::optional<std::uint32_t> AsphaltDuellMeshPayloadView::palette_entry(
    std::size_t index) const noexcept {
    if (index >= palette_count || palette_offset > encoded.size() ||
        index >= (encoded.size() - palette_offset) / sizeof(std::uint32_t)) {
        return std::nullopt;
    }
    return read_u32_le(encoded, palette_offset + index * sizeof(std::uint32_t));
}

std::span<const std::byte>
AsphaltDuellMeshPayloadView::unconsumed_bytes() const noexcept {
    if (consumed_size > encoded.size()) {
        return {};
    }
    return encoded.subspan(consumed_size);
}

std::optional<std::uint8_t> AsphaltDuellMeshPayloadView::component_group_id(
    std::size_t face_index) const noexcept {
    const auto tail = unconsumed_bytes();
    if (mode != 1U || face_index >= face_count || tail.size() != face_count) {
        return std::nullopt;
    }
    return std::to_integer<std::uint8_t>(tail[face_index]);
}

AsphaltDuellMeshPayloadParseResult decode_asphalt_duell_mesh_payload(
    std::span<const std::byte> payload) {
    if (payload.size() > asphalt_duell_mesh_max_payload_size) {
        return error(AsphaltDuellMeshPayloadErrorCode::payload_too_large, 0);
    }
    if (payload.size() < mode_word_size) {
        return error(AsphaltDuellMeshPayloadErrorCode::truncated_mode_word,
                     payload.size());
    }

    const auto mode = read_u32_le(payload, 0);
    if (mode > 1U) {
        return error(AsphaltDuellMeshPayloadErrorCode::unsupported_mode, 0);
    }

    const std::size_t header_word_count = mode == 1U ? 10U : 9U;
    const std::size_t header_size = header_word_count * sizeof(std::uint32_t);
    if (payload.size() < header_size) {
        return error(AsphaltDuellMeshPayloadErrorCode::truncated_header,
                     payload.size());
    }

    AsphaltDuellMeshPayloadView result;
    result.encoded = payload;
    result.mode = mode;
    result.header_word_count = header_word_count;
    for (std::size_t i = 0; i < header_word_count; ++i) {
        result.header_words[i] = read_u32_le(payload, i * sizeof(std::uint32_t));
    }
    result.vertex_count = result.header_words[header_word_count - 1U];
    result.vertices_offset = header_size;
    if (!range_fits(payload.size(), result.vertices_offset, result.vertex_count,
                    vertex_size)) {
        return error(AsphaltDuellMeshPayloadErrorCode::truncated_vertices,
                     result.vertices_offset);
    }

    const auto face_count_offset =
        result.vertices_offset + static_cast<std::size_t>(result.vertex_count) * vertex_size;
    if (payload.size() - face_count_offset < sizeof(std::uint32_t)) {
        return error(AsphaltDuellMeshPayloadErrorCode::truncated_face_count,
                     face_count_offset);
    }
    result.face_count = read_u32_le(payload, face_count_offset);
    result.faces_offset = face_count_offset + sizeof(std::uint32_t);
    if (!range_fits(payload.size(), result.faces_offset, result.face_count,
                    asphalt_duell_mesh_face_record_size)) {
        return error(AsphaltDuellMeshPayloadErrorCode::truncated_faces,
                     result.faces_offset);
    }

    const auto palette_count_offset =
        result.faces_offset + static_cast<std::size_t>(result.face_count) *
                                  asphalt_duell_mesh_face_record_size;
    if (payload.size() - palette_count_offset < sizeof(std::uint32_t)) {
        return error(AsphaltDuellMeshPayloadErrorCode::truncated_palette_count,
                     palette_count_offset);
    }
    result.palette_count = read_u32_le(payload, palette_count_offset);
    if (result.palette_count > maximum_palette_entries) {
        return error(AsphaltDuellMeshPayloadErrorCode::palette_count_exceeds_limit,
                     palette_count_offset);
    }
    result.palette_offset = palette_count_offset + sizeof(std::uint32_t);
    if (!range_fits(payload.size(), result.palette_offset, result.palette_count,
                    sizeof(std::uint32_t))) {
        return error(AsphaltDuellMeshPayloadErrorCode::truncated_palette,
                     result.palette_offset);
    }

    const auto texture_count_offset =
        result.palette_offset + static_cast<std::size_t>(result.palette_count) *
                                    sizeof(std::uint32_t);
    if (payload.size() - texture_count_offset < sizeof(std::uint32_t)) {
        return error(AsphaltDuellMeshPayloadErrorCode::truncated_texture_count,
                     texture_count_offset);
    }
    const auto texture_count = read_u32_le(payload, texture_count_offset);
    if (texture_count > maximum_texture_count) {
        return error(AsphaltDuellMeshPayloadErrorCode::texture_count_exceeds_limit,
                     texture_count_offset);
    }

    auto cursor = texture_count_offset + sizeof(std::uint32_t);
    result.textures_offset = cursor;
    result.textures.reserve(texture_count);
    for (std::uint32_t i = 0; i < texture_count; ++i) {
        if (payload.size() - cursor < asphalt_duell_mesh_texture_header_size) {
            return error(AsphaltDuellMeshPayloadErrorCode::truncated_texture_header,
                         cursor);
        }
        const auto width = read_u32_le(payload, cursor);
        const auto height = read_u32_le(payload, cursor + 4U);
        const auto opaque_word = read_u32_le(payload, cursor + 8U);
        cursor += asphalt_duell_mesh_texture_header_size;

        if (height != 0U && width > (payload.size() - cursor) / height) {
            return error(AsphaltDuellMeshPayloadErrorCode::truncated_texture_samples,
                         cursor);
        }
        const auto sample_count = static_cast<std::size_t>(width) * height;
        if (sample_count > payload.size() - cursor) {
            return error(AsphaltDuellMeshPayloadErrorCode::truncated_texture_samples,
                         cursor);
        }
        result.textures.push_back(AsphaltDuellMeshTextureView{
            width, height, opaque_word, payload.subspan(cursor, sample_count)});
        cursor += sample_count;
    }

    result.consumed_size = cursor;
    return result;
}

} // namespace mcr::formats
