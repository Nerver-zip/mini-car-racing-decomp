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
            face.texture_selector =
                std::to_integer<std::uint8_t>(executable[offset + 0x20U]);
            mesh.faces[i] = face;
        }
    }

    return meshes;
}

AsphaltDuellDestructionTextureParseResult
parse_asphalt_duell_destruction_texture(
    std::span<const std::byte> executable) noexcept {
    constexpr auto image_base = asphalt_duell_destruction_image_base;
    const auto descriptor_offset =
        asphalt_duell_destruction_texture_descriptor_va - image_base;
    const auto palette_offset =
        asphalt_duell_destruction_palette_va - image_base;
    const auto samples_offset =
        asphalt_duell_destruction_texture_samples_va - image_base;
    constexpr auto sample_count =
        static_cast<std::size_t>(asphalt_duell_destruction_texture_width) *
        asphalt_duell_destruction_texture_height;

    if (!fits(executable, descriptor_offset, 16U) ||
        !fits(executable, palette_offset,
              asphalt_duell_destruction_palette_count * 4U) ||
        !fits(executable, samples_offset, sample_count)) {
        return AsphaltDuellDestructionMeshError{
            AsphaltDuellDestructionMeshErrorCode::
                destruction_texture_region_too_small,
            asphalt_duell_destruction_mesh_count, 0U};
    }

    const auto width_exponent = read_u32_le(executable, descriptor_offset);
    const auto height_exponent =
        read_u32_le(executable, descriptor_offset + 4U);
    const auto opaque_word = read_u32_le(executable, descriptor_offset + 8U);
    const auto palette_count = read_u32_le(executable, descriptor_offset + 12U);
    if (width_exponent != 6U || height_exponent != 5U ||
        opaque_word != asphalt_duell_destruction_texture_opaque_word ||
        palette_count != asphalt_duell_destruction_palette_count) {
        return AsphaltDuellDestructionMeshError{
            AsphaltDuellDestructionMeshErrorCode::
                invalid_destruction_texture_descriptor,
            asphalt_duell_destruction_mesh_count, 0U};
    }

    AsphaltDuellDestructionTexture texture;
    texture.width = asphalt_duell_destruction_texture_width;
    texture.height = asphalt_duell_destruction_texture_height;
    texture.opaque_word = opaque_word;
    texture.palette_words.reserve(asphalt_duell_destruction_palette_count);
    for (std::size_t i = 0U; i < asphalt_duell_destruction_palette_count;
         ++i) {
        texture.palette_words.push_back(read_u32_le(executable,
                                                    palette_offset + i * 4U));
    }
    texture.sample_bytes.reserve(sample_count);
    for (std::size_t i = 0U; i < sample_count; ++i) {
        const auto sample =
            std::to_integer<std::uint8_t>(executable[samples_offset + i]);
        if (sample >= palette_count) {
            return AsphaltDuellDestructionMeshError{
                AsphaltDuellDestructionMeshErrorCode::
                    destruction_texture_palette_index_out_of_range,
                asphalt_duell_destruction_mesh_count, i};
        }
        texture.sample_bytes.push_back(sample);
    }
    return texture;
}

AsphaltDuellDestructionTextureParseResult
parse_asphalt_duell_destruction_sphere_texture(
    std::span<const std::byte> executable) noexcept {
    constexpr auto image_base = asphalt_duell_destruction_image_base;
    const auto descriptor_offset =
        asphalt_duell_destruction_sphere_texture_descriptor_va - image_base;
    const auto palette_offset =
        asphalt_duell_destruction_sphere_palette_va - image_base;
    const auto samples_offset =
        asphalt_duell_destruction_sphere_texture_samples_va - image_base;
    constexpr auto sample_count = static_cast<std::size_t>(
        asphalt_duell_destruction_sphere_texture_width) *
        asphalt_duell_destruction_sphere_texture_height;

    if (!fits(executable, descriptor_offset, 16U) ||
        !fits(executable, palette_offset,
              asphalt_duell_destruction_sphere_palette_count * 4U) ||
        !fits(executable, samples_offset, sample_count)) {
        return AsphaltDuellDestructionMeshError{
            AsphaltDuellDestructionMeshErrorCode::
                destruction_texture_region_too_small,
            asphalt_duell_destruction_mesh_count, 0U};
    }

    const auto width_exponent = read_u32_le(executable, descriptor_offset);
    const auto height_exponent =
        read_u32_le(executable, descriptor_offset + 4U);
    const auto opaque_word = read_u32_le(executable, descriptor_offset + 8U);
    const auto palette_count =
        read_u32_le(executable, descriptor_offset + 12U);
    if (width_exponent != 6U || height_exponent != 4U ||
        opaque_word != asphalt_duell_destruction_sphere_texture_opaque_word ||
        palette_count != asphalt_duell_destruction_sphere_palette_count) {
        return AsphaltDuellDestructionMeshError{
            AsphaltDuellDestructionMeshErrorCode::
                invalid_destruction_texture_descriptor,
            asphalt_duell_destruction_mesh_count, 0U};
    }

    AsphaltDuellDestructionTexture texture;
    texture.width = asphalt_duell_destruction_sphere_texture_width;
    texture.height = asphalt_duell_destruction_sphere_texture_height;
    texture.opaque_word = opaque_word;
    texture.palette_words.reserve(
        asphalt_duell_destruction_sphere_palette_count);
    for (std::size_t i = 0U;
         i < asphalt_duell_destruction_sphere_palette_count; ++i) {
        texture.palette_words.push_back(
            read_u32_le(executable, palette_offset + i * 4U));
    }
    texture.sample_bytes.reserve(sample_count);
    for (std::size_t i = 0U; i < sample_count; ++i) {
        const auto sample = std::to_integer<std::uint8_t>(
            executable[samples_offset + i]);
        if (sample >= palette_count) {
            return AsphaltDuellDestructionMeshError{
                AsphaltDuellDestructionMeshErrorCode::
                    destruction_texture_palette_index_out_of_range,
                asphalt_duell_destruction_mesh_count, i};
        }
        texture.sample_bytes.push_back(sample);
    }
    return texture;
}

} // namespace mcr::formats
