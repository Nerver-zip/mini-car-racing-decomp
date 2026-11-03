#include "mcr/formats/asphalt_duell_mesh_payload.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <variant>
#include <vector>

namespace {

using mcr::formats::AsphaltDuellMeshPayloadError;
using mcr::formats::AsphaltDuellMeshPayloadErrorCode;
using mcr::formats::AsphaltDuellMeshPayloadParseResult;
using mcr::formats::AsphaltDuellMeshPayloadView;
using mcr::formats::asphalt_duell_mesh_max_payload_size;
using mcr::formats::decode_asphalt_duell_mesh_payload;

void append_u16(std::vector<std::byte>& bytes, std::uint16_t value) {
    bytes.push_back(static_cast<std::byte>(value & 0xffU));
    bytes.push_back(static_cast<std::byte>((value >> 8U) & 0xffU));
}

void append_u32(std::vector<std::byte>& bytes, std::uint32_t value) {
    for (std::size_t i = 0; i < sizeof(value); ++i) {
        bytes.push_back(static_cast<std::byte>((value >> (8U * i)) & 0xffU));
    }
}

void write_u32(std::vector<std::byte>& bytes, std::size_t offset,
               std::uint32_t value) {
    for (std::size_t i = 0; i < sizeof(value); ++i) {
        bytes[offset + i] =
            static_cast<std::byte>((value >> (8U * i)) & 0xffU);
    }
}

[[nodiscard]] std::vector<std::byte> make_valid_payload(std::uint32_t mode = 1) {
    const std::size_t header_words = mode == 1 ? 10U : 9U;
    std::vector<std::byte> bytes(header_words * sizeof(std::uint32_t));
    write_u32(bytes, 0, mode);
    write_u32(bytes, sizeof(std::uint32_t), 1);
    write_u32(bytes, (header_words - 1U) * sizeof(std::uint32_t), 1);

    append_u32(bytes, 1);
    append_u32(bytes, static_cast<std::uint32_t>(-2));
    append_u32(bytes, 3);
    append_u32(bytes, 1); // face count
    for (std::size_t i = 0; i < 4; ++i) {
        append_u16(bytes, 0);
    }
    append_u32(bytes, 0x01020304U);
    append_u32(bytes, 0x11121314U);
    append_u32(bytes, 0x21222324U);
    append_u32(bytes, 0x31323334U);
    bytes.push_back(std::byte{0x11}); // three raw color components
    bytes.push_back(std::byte{0x22});
    bytes.push_back(std::byte{0x33});
    bytes.push_back(std::byte{3}); // corner count
    bytes.push_back(std::byte{0}); // texture selector
    append_u16(bytes, 0x1234U); // unknown 16-bit field
    bytes.push_back(std::byte{0xaa}); // not copied by FUN_00417ae0
    append_u32(bytes, 2); // palette entry count
    append_u32(bytes, 0x00112233U);
    append_u32(bytes, 0x00445566U);
    append_u32(bytes, 1); // texture count
    append_u32(bytes, 2); // width
    append_u32(bytes, 2); // height
    append_u32(bytes, 0x12345678U); // opaque texture word
    bytes.insert(bytes.end(), {std::byte{0}, std::byte{1}, std::byte{1}, std::byte{0}});
    bytes.push_back(std::byte{0xee}); // one per-face component-group byte
    return bytes;
}

[[nodiscard]] bool has_error(const AsphaltDuellMeshPayloadParseResult& result,
                             AsphaltDuellMeshPayloadErrorCode code) {
    const auto* parse_error = std::get_if<AsphaltDuellMeshPayloadError>(&result);
    return parse_error != nullptr && parse_error->code == code;
}

[[nodiscard]] std::vector<std::byte> make_empty_mesh(std::uint32_t mode = 1) {
    const std::size_t header_words = mode == 1 ? 10U : 9U;
    std::vector<std::byte> bytes(header_words * sizeof(std::uint32_t) + 4U);
    write_u32(bytes, 0, mode);
    write_u32(bytes, (header_words - 1U) * sizeof(std::uint32_t), 0);
    write_u32(bytes, header_words * sizeof(std::uint32_t), 0); // face count
    return bytes;
}

} // namespace

int main() {
    const auto valid_payload = make_valid_payload();
    const auto parsed = decode_asphalt_duell_mesh_payload(valid_payload);
    const auto* mesh = std::get_if<AsphaltDuellMeshPayloadView>(&parsed);
    if (mesh == nullptr || mesh->mode != 1 || mesh->header_word_count != 10 ||
        mesh->vertex_count != 1 || mesh->face_count != 1 ||
        mesh->palette_count != 2 || mesh->textures.size() != 1 ||
        mesh->consumed_size + 1U != valid_payload.size()) {
        return 1;
    }

    const auto vertex = mesh->vertex(0);
    if (!vertex || vertex->x != 1 || vertex->y != -2 ||
        vertex->z != 3 || mesh->vertex(1)) {
        return 2;
    }
    const auto bounds = mesh->vertex_bounds();
    if (!bounds || bounds->minimum.x != 1 || bounds->minimum.y != -2 ||
        bounds->minimum.z != 3 || bounds->maximum.x != 1 ||
        bounds->maximum.y != -2 || bounds->maximum.z != 3) {
        return 21;
    }
    const auto face = mesh->face(0);
    if (!face || face->vertex_indices != std::array<std::int16_t, 4>{0, 0, 0, 0} ||
        face->packed_corner_words != std::array<std::uint32_t, 4>{
            0x01020304U, 0x11121314U, 0x21222324U, 0x31323334U} ||
        face->color_components != std::array<std::uint8_t, 3>{0x11, 0x22, 0x33} ||
        face->corner_count != 3 || face->texture_selector != 0 ||
        face->unknown_word != 0x1234 || face->source_byte_31 != 0xaa ||
        face->raw_fields.size() != 24 || face->raw_fields.front() != std::byte{0x04} ||
        mesh->face(1)) {
        return 3;
    }
    if (mesh->palette_entry(0) != 0x00112233U ||
        mesh->palette_entry(1) != 0x00445566U || mesh->palette_entry(2)) {
        return 4;
    }
    if (mesh->component_group_id(0) != 0xee || mesh->component_group_id(1)) {
        return 22;
    }
    const auto& texture = mesh->textures.front();
    if (texture.width != 2 || texture.height != 2 ||
        texture.opaque_word != 0x12345678U || texture.samples.size() != 4 ||
        texture.samples[0] != std::byte{0} || texture.samples[1] != std::byte{1} ||
        mesh->unconsumed_bytes().size() != 1 ||
        mesh->unconsumed_bytes().front() != std::byte{0xee}) {
        return 5;
    }

    const auto mode_zero = make_valid_payload(0);
    const auto mode_zero_result = decode_asphalt_duell_mesh_payload(mode_zero);
    const auto* mode_zero_mesh =
        std::get_if<AsphaltDuellMeshPayloadView>(&mode_zero_result);
    if (mode_zero_mesh == nullptr || mode_zero_mesh->mode != 0 ||
        mode_zero_mesh->header_word_count != 9 ||
        mode_zero_mesh->vertices_offset != 36 || mode_zero_mesh->vertex(0)->x != 1 ||
        mode_zero_mesh->component_group_id(0)) {
        return 6;
    }

    const std::vector<std::byte> short_mode(3);
    if (!has_error(decode_asphalt_duell_mesh_payload(short_mode),
                   AsphaltDuellMeshPayloadErrorCode::truncated_mode_word)) {
        return 7;
    }
    auto unsupported_mode = std::vector<std::byte>(4);
    write_u32(unsupported_mode, 0, 2);
    if (!has_error(decode_asphalt_duell_mesh_payload(unsupported_mode),
                   AsphaltDuellMeshPayloadErrorCode::unsupported_mode)) {
        return 8;
    }
    auto truncated_header = make_valid_payload();
    truncated_header.resize(39);
    if (!has_error(decode_asphalt_duell_mesh_payload(truncated_header),
                   AsphaltDuellMeshPayloadErrorCode::truncated_header)) {
        return 9;
    }

    auto truncated_vertices = make_empty_mesh();
    write_u32(truncated_vertices, 36, std::numeric_limits<std::uint32_t>::max());
    if (!has_error(decode_asphalt_duell_mesh_payload(truncated_vertices),
                   AsphaltDuellMeshPayloadErrorCode::truncated_vertices)) {
        return 10;
    }
    auto truncated_face_count = make_empty_mesh();
    truncated_face_count.resize(40);
    if (!has_error(decode_asphalt_duell_mesh_payload(truncated_face_count),
                   AsphaltDuellMeshPayloadErrorCode::truncated_face_count)) {
        return 11;
    }
    auto truncated_faces = make_empty_mesh();
    write_u32(truncated_faces, 40, 1);
    if (!has_error(decode_asphalt_duell_mesh_payload(truncated_faces),
                   AsphaltDuellMeshPayloadErrorCode::truncated_faces)) {
        return 12;
    }

    auto truncated_palette_count = make_empty_mesh();
    if (!has_error(decode_asphalt_duell_mesh_payload(truncated_palette_count),
                   AsphaltDuellMeshPayloadErrorCode::truncated_palette_count)) {
        return 13;
    }
    auto truncated_palette = make_empty_mesh();
    truncated_palette.resize(48);
    write_u32(truncated_palette, 44, 1);
    if (!has_error(decode_asphalt_duell_mesh_payload(truncated_palette),
                   AsphaltDuellMeshPayloadErrorCode::truncated_palette)) {
        return 14;
    }
    auto excessive_palette = make_empty_mesh();
    excessive_palette.resize(48);
    write_u32(excessive_palette, 44, (1U << 20U) + 1U);
    if (!has_error(decode_asphalt_duell_mesh_payload(excessive_palette),
                   AsphaltDuellMeshPayloadErrorCode::palette_count_exceeds_limit)) {
        return 15;
    }
    auto truncated_texture_count = make_empty_mesh();
    truncated_texture_count.resize(48);
    if (!has_error(decode_asphalt_duell_mesh_payload(truncated_texture_count),
                   AsphaltDuellMeshPayloadErrorCode::truncated_texture_count)) {
        return 16;
    }
    auto excessive_textures = make_empty_mesh();
    excessive_textures.resize(52);
    write_u32(excessive_textures, 48, 4097);
    if (!has_error(decode_asphalt_duell_mesh_payload(excessive_textures),
                   AsphaltDuellMeshPayloadErrorCode::texture_count_exceeds_limit)) {
        return 17;
    }
    auto truncated_texture_header = make_empty_mesh();
    truncated_texture_header.resize(52);
    write_u32(truncated_texture_header, 48, 1);
    if (!has_error(decode_asphalt_duell_mesh_payload(truncated_texture_header),
                   AsphaltDuellMeshPayloadErrorCode::truncated_texture_header)) {
        return 18;
    }
    auto truncated_texture_samples = make_empty_mesh();
    truncated_texture_samples.resize(52);
    write_u32(truncated_texture_samples, 48, 1);
    append_u32(truncated_texture_samples, std::numeric_limits<std::uint32_t>::max());
    append_u32(truncated_texture_samples, 2);
    append_u32(truncated_texture_samples, 0);
    if (!has_error(decode_asphalt_duell_mesh_payload(truncated_texture_samples),
                   AsphaltDuellMeshPayloadErrorCode::truncated_texture_samples)) {
        return 19;
    }

    std::vector<std::byte> oversized(asphalt_duell_mesh_max_payload_size + 1U);
    if (!has_error(decode_asphalt_duell_mesh_payload(oversized),
                   AsphaltDuellMeshPayloadErrorCode::payload_too_large)) {
        return 20;
    }
    return 0;
}
