#include "mcr/formats/asphalt_duell_destruction_mesh.hpp"

namespace mcr::formats {
namespace {

[[nodiscard]] std::uint32_t read_u32_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    const auto b0 = std::to_integer<std::uint32_t>(bytes[offset]);
    const auto b1 = std::to_integer<std::uint32_t>(bytes[offset + 1]);
    const auto b2 = std::to_integer<std::uint32_t>(bytes[offset + 2]);
    const auto b3 = std::to_integer<std::uint32_t>(bytes[offset + 3]);
    return b0 | (b1 << 8U) | (b2 << 16U) | (b3 << 24U);
}

[[nodiscard]] std::uint16_t read_u16_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    return static_cast<std::uint16_t>(
        std::to_integer<std::uint8_t>(bytes[offset]) |
        (std::to_integer<std::uint8_t>(bytes[offset + 1]) << 8U));
}

[[nodiscard]] std::int16_t read_i16_le(std::span<const std::byte> bytes,
                                       std::size_t offset) noexcept {
    return static_cast<std::int16_t>(read_u16_le(bytes, offset));
}

[[nodiscard]] bool fits(std::span<const std::byte> bytes, std::size_t offset,
                        std::size_t length) noexcept {
    return offset <= bytes.size() && length <= bytes.size() - offset;
}

} // namespace

AsphaltDuellDestructionMeshParseResult
parse_asphalt_duell_destruction_meshes(
    std::span<const std::byte> executable) noexcept {
    std::array<AsphaltDuellDestructionMesh,
               asphalt_duell_destruction_mesh_count>
        meshes{};

    for (std::size_t mesh_index = 0;
         mesh_index < asphalt_duell_destruction_mesh_count; ++mesh_index) {
        const auto& record =
            asphalt_duell_destruction_mesh_records[mesh_index];
        const auto vertex_offset = record.vertex_data_va -
                                   asphalt_duell_destruction_image_base;
        const auto face_offset = record.face_data_va -
                                 asphalt_duell_destruction_image_base;
        if (!fits(executable, vertex_offset,
                  record.vertex_count *
                      asphalt_duell_destruction_vertex_record_size) ||
            !fits(executable, face_offset,
                  record.face_count *
                      asphalt_duell_destruction_face_record_size)) {
            return AsphaltDuellDestructionMeshError{
                AsphaltDuellDestructionMeshErrorCode::executable_too_small,
                mesh_index, 0U};
        }

        auto& mesh = meshes[mesh_index];
        mesh.object_index = record.object_index;
        mesh.vertices.resize(record.vertex_count);
        for (std::size_t i = 0; i < record.vertex_count; ++i) {
            const auto offset =
                vertex_offset +
                i * asphalt_duell_destruction_vertex_record_size;
            mesh.vertices[i] = AsphaltDuellDestructionMeshVertex{
                read_i16_le(executable, offset),
                read_i16_le(executable, offset + 2U),
                read_i16_le(executable, offset + 4U)};
        }

        mesh.faces.resize(record.face_count);
        for (std::size_t i = 0; i < record.face_count; ++i) {
            const auto offset =
                face_offset + i * asphalt_duell_destruction_face_record_size;
            AsphaltDuellDestructionMeshFace face;
            for (std::size_t corner = 0; corner < 4U; ++corner) {
                face.vertex_indices[corner] =
                    read_u16_le(executable, offset + corner * 2U);
            }
            const auto corner_count =
                std::to_integer<std::uint8_t>(executable[offset + 0x1eU]);
            if (corner_count != 3U && corner_count != 4U) {
                return AsphaltDuellDestructionMeshError{
                    AsphaltDuellDestructionMeshErrorCode::invalid_corner_count,
                    mesh_index, i};
            }
            for (std::size_t corner = 0; corner < 4U; ++corner) {
                face.packed_corner_words[corner] =
                    read_u32_le(executable, offset + 8U + corner * 4U);
                if (corner >= corner_count) continue;
                if (face.vertex_indices[corner] >= record.vertex_count) {
                    return AsphaltDuellDestructionMeshError{
                        AsphaltDuellDestructionMeshErrorCode::
                            face_index_out_of_range,
                        mesh_index, i};
                }
            }
            face.red = std::to_integer<std::uint8_t>(executable[offset + 0x18U]);
            face.green =
                std::to_integer<std::uint8_t>(executable[offset + 0x1aU]);
            face.blue =
                std::to_integer<std::uint8_t>(executable[offset + 0x1cU]);
            face.corner_count = corner_count;
            mesh.faces[i] = face;
        }
    }

    return meshes;
}

} // namespace mcr::formats
