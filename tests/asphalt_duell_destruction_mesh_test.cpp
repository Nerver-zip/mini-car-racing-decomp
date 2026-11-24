#include "mcr/formats/asphalt_duell_destruction_mesh.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <variant>
#include <vector>

namespace {

using mcr::formats::AsphaltDuellDestructionMesh;
using mcr::formats::AsphaltDuellDestructionMeshError;
using mcr::formats::AsphaltDuellDestructionMeshErrorCode;
using mcr::formats::asphalt_duell_destruction_palette_count;
using mcr::formats::asphalt_duell_destruction_face_record_size;
using mcr::formats::asphalt_duell_destruction_image_base;
using mcr::formats::asphalt_duell_destruction_mesh_count;
using mcr::formats::asphalt_duell_destruction_mesh_records;
using mcr::formats::asphalt_duell_destruction_texture_descriptor_va;
using mcr::formats::asphalt_duell_destruction_texture_height;
using mcr::formats::asphalt_duell_destruction_texture_opaque_word;
using mcr::formats::asphalt_duell_destruction_texture_samples_va;
using mcr::formats::asphalt_duell_destruction_texture_width;
using mcr::formats::asphalt_duell_destruction_sphere_palette_count;
using mcr::formats::asphalt_duell_destruction_sphere_palette_va;
using mcr::formats::asphalt_duell_destruction_sphere_texture_descriptor_va;
using mcr::formats::asphalt_duell_destruction_sphere_texture_height;
using mcr::formats::asphalt_duell_destruction_sphere_texture_opaque_word;
using mcr::formats::asphalt_duell_destruction_sphere_texture_samples_va;
using mcr::formats::asphalt_duell_destruction_sphere_texture_width;
using mcr::formats::asphalt_duell_destruction_vertex_record_size;
using mcr::formats::parse_asphalt_duell_destruction_texture;
using mcr::formats::parse_asphalt_duell_destruction_sphere_texture;
using mcr::formats::parse_asphalt_duell_destruction_meshes;

constexpr int skip_code = 77;

void write_u16(std::vector<std::byte>& bytes, std::size_t offset,
               std::uint16_t value) {
    bytes[offset] = static_cast<std::byte>(value & 0xffU);
    bytes[offset + 1] = static_cast<std::byte>((value >> 8U) & 0xffU);
}

void write_u32(std::vector<std::byte>& bytes, std::size_t offset,
               std::uint32_t value) {
    for (std::size_t i = 0; i < 4; ++i) {
        bytes[offset + i] =
            static_cast<std::byte>((value >> (8U * i)) & 0xffU);
    }
}

std::size_t required_size() {
    std::size_t size = 0;
    for (const auto& record : asphalt_duell_destruction_mesh_records) {
        size = std::max(
            size, static_cast<std::size_t>(record.vertex_data_va -
                                           asphalt_duell_destruction_image_base) +
                      record.vertex_count *
                          asphalt_duell_destruction_vertex_record_size);
        size = std::max(
            size, static_cast<std::size_t>(record.face_data_va -
                                           asphalt_duell_destruction_image_base) +
                      record.face_count *
                          asphalt_duell_destruction_face_record_size);
    }
    size = std::max(
        size, static_cast<std::size_t>(
                  asphalt_duell_destruction_texture_samples_va -
                  asphalt_duell_destruction_image_base) +
                  static_cast<std::size_t>(
                      asphalt_duell_destruction_texture_width) *
                      asphalt_duell_destruction_texture_height);
    return size;
}

std::size_t offset_for_va(std::uint32_t va) {
    return static_cast<std::size_t>(va - asphalt_duell_destruction_image_base);
}

void write_synthetic_destruction_texture(std::vector<std::byte>& bytes) {
    const auto descriptor = offset_for_va(
        asphalt_duell_destruction_texture_descriptor_va);
    write_u32(bytes, descriptor, 6U);
    write_u32(bytes, descriptor + 4U, 5U);
    write_u32(bytes, descriptor + 8U,
              asphalt_duell_destruction_texture_opaque_word);
    write_u32(bytes, descriptor + 12U,
              static_cast<std::uint32_t>(asphalt_duell_destruction_palette_count));
    const auto palette = offset_for_va(
        mcr::formats::asphalt_duell_destruction_palette_va);
    for (std::size_t i = 0U; i < asphalt_duell_destruction_palette_count; ++i) {
        write_u32(bytes, palette + i * 4U,
                  0x00010203U + static_cast<std::uint32_t>(i));
    }
    const auto samples = offset_for_va(
        asphalt_duell_destruction_texture_samples_va);
    for (std::size_t i = 0U;
         i < static_cast<std::size_t>(asphalt_duell_destruction_texture_width) *
                 asphalt_duell_destruction_texture_height;
         ++i) {
        bytes[samples + i] = static_cast<std::byte>(i % asphalt_duell_destruction_palette_count);
    }
}

void write_synthetic_sphere_texture(std::vector<std::byte>& bytes) {
    const auto descriptor = offset_for_va(
        asphalt_duell_destruction_sphere_texture_descriptor_va);
    write_u32(bytes, descriptor, 6U);
    write_u32(bytes, descriptor + 4U, 4U);
    write_u32(bytes, descriptor + 8U,
              asphalt_duell_destruction_sphere_texture_opaque_word);
    write_u32(bytes, descriptor + 12U,
              static_cast<std::uint32_t>(
                  asphalt_duell_destruction_sphere_palette_count));
    const auto palette = offset_for_va(
        asphalt_duell_destruction_sphere_palette_va);
    for (std::size_t i = 0U;
         i < asphalt_duell_destruction_sphere_palette_count; ++i) {
        write_u32(bytes, palette + i * 4U,
                  0x00010203U + static_cast<std::uint32_t>(i));
    }
    const auto samples = offset_for_va(
        asphalt_duell_destruction_sphere_texture_samples_va);
    for (std::size_t i = 0U;
         i < static_cast<std::size_t>(
                 asphalt_duell_destruction_sphere_texture_width) *
                 asphalt_duell_destruction_sphere_texture_height;
         ++i) {
        bytes[samples + i] = static_cast<std::byte>(
            i % asphalt_duell_destruction_sphere_palette_count);
    }
}

std::vector<std::byte> make_synthetic_executable() {
    std::vector<std::byte> bytes(required_size());
    for (std::size_t mesh = 0; mesh < asphalt_duell_destruction_mesh_count;
         ++mesh) {
        const auto& record = asphalt_duell_destruction_mesh_records[mesh];
        const auto vertex_offset =
            record.vertex_data_va - asphalt_duell_destruction_image_base;
        for (std::size_t i = 0; i < record.vertex_count; ++i) {
            const auto offset =
                vertex_offset + i * asphalt_duell_destruction_vertex_record_size;
            write_u16(bytes, offset,
                      static_cast<std::uint16_t>(i + mesh * 100U));
            write_u16(bytes, offset + 2U,
                      static_cast<std::uint16_t>(i + mesh * 200U));
            write_u16(bytes, offset + 4U,
                      static_cast<std::uint16_t>(i + mesh * 300U));
        }
        const auto face_offset =
            record.face_data_va - asphalt_duell_destruction_image_base;
        for (std::size_t i = 0; i < record.face_count; ++i) {
            const auto offset =
                face_offset + i * asphalt_duell_destruction_face_record_size;
            const auto corner_count = (i % 2U == 0U) ? 4U : 3U;
            for (std::size_t corner = 0; corner < 4U; ++corner) {
                write_u16(bytes, offset + corner * 2U,
                          static_cast<std::uint16_t>(
                              (corner < corner_count) ? corner : 0U));
                write_u32(bytes, offset + 8U + corner * 4U,
                          0x10000000U * static_cast<std::uint32_t>(mesh + 1U) +
                              static_cast<std::uint32_t>(corner + 1U) * 0x100U +
                              static_cast<std::uint32_t>(i));
            }
            bytes[offset + 0x18U] = static_cast<std::byte>(10U + mesh);
            bytes[offset + 0x1aU] = static_cast<std::byte>(20U + mesh);
            bytes[offset + 0x1cU] = static_cast<std::byte>(30U + mesh);
            bytes[offset + 0x1eU] = static_cast<std::byte>(corner_count);
            bytes[offset + 0x20U] =
                (i % 2U == 0U) ? std::byte{0U} : std::byte{0xffU};
        }
    }
    write_synthetic_destruction_texture(bytes);
    write_synthetic_sphere_texture(bytes);
    return bytes;
}

bool has_error(const auto& result, AsphaltDuellDestructionMeshErrorCode code,
               std::size_t mesh_index) {
    const auto* error =
        std::get_if<AsphaltDuellDestructionMeshError>(&result);
    return error != nullptr && error->code == code &&
           error->mesh_index == mesh_index;
}

bool validate_real_executable(const char* path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::vector<std::byte> bytes;
    char byte = 0;
    while (file.get(byte)) {
        bytes.push_back(static_cast<std::byte>(byte));
    }
    if (bytes.empty()) return false;
    const auto parsed = parse_asphalt_duell_destruction_meshes(bytes);
    const auto* meshes =
        std::get_if<std::array<AsphaltDuellDestructionMesh,
                               asphalt_duell_destruction_mesh_count>>(&parsed);
    if (meshes == nullptr) return false;
    const auto parsed_texture = parse_asphalt_duell_destruction_texture(bytes);
    const auto* texture = std::get_if<mcr::formats::AsphaltDuellDestructionTexture>(
        &parsed_texture);
    if (texture == nullptr) return false;
    const auto parsed_sphere_texture =
        parse_asphalt_duell_destruction_sphere_texture(bytes);
    const auto* sphere_texture =
        std::get_if<mcr::formats::AsphaltDuellDestructionTexture>(
            &parsed_sphere_texture);
    if (sphere_texture == nullptr ||
        sphere_texture->width != asphalt_duell_destruction_sphere_texture_width ||
        sphere_texture->height != asphalt_duell_destruction_sphere_texture_height ||
        sphere_texture->opaque_word !=
            asphalt_duell_destruction_sphere_texture_opaque_word ||
        sphere_texture->palette_words.size() !=
            asphalt_duell_destruction_sphere_palette_count ||
        sphere_texture->sample_bytes.size() != 1024U) {
        return false;
    }
    bool ok = true;
    const auto check = [&](bool condition, const char* name) {
        if (!condition) {
            std::fprintf(stderr, "destruction mesh check failed: %s\n", name);
            ok = false;
        }
    };
    const auto& object7 = (*meshes)[2U];
    check(object7.object_index == 7U, "object7 index");
    check(object7.vertices.size() == 52U && object7.faces.size() == 53U,
          "object7 counts");
    check(object7.vertices[0U].x == -64 && object7.vertices[0U].y == -51 &&
              object7.vertices[0U].z == 13,
          "object7 vertex0");
    check(object7.faces[0U].vertex_indices[0U] == 1U &&
              object7.faces[0U].vertex_indices[1U] == 0U &&
              object7.faces[0U].vertex_indices[2U] == 3U &&
              object7.faces[0U].vertex_indices[3U] == 2U,
          "object7 face0 indices");
    check(object7.faces[0U].packed_corner_words[0U] == 0x0548a60dU,
          "object7 face0 packed0");
    check(object7.faces[0U].red == 100U && object7.faces[0U].green == 100U &&
              object7.faces[0U].blue == 100U &&
              object7.faces[0U].corner_count == 4U,
          "object7 face0 color");
    check(object7.faces[0U].texture_selector == 0U,
          "object7 face0 texture selector");
    const auto& object8 = (*meshes)[3U];
    check(object8.vertices.size() == 6U && object8.faces.size() == 7U,
          "object8 counts");
    check(object8.faces[0U].red == 255U, "object8 face0 red");
    check(object8.faces[1U].corner_count == 3U, "object8 face1 corners");
    const auto& object9 = (*meshes)[4U];
    check(object9.vertices.size() == 42U && object9.faces.size() == 39U,
          "object9 counts");
    check(object9.faces[0U].red == 80U, "object9 face0 red");
    const auto object9_textured = std::count_if(
        object9.faces.begin(), object9.faces.end(),
        [](const auto& face) { return face.texture_selector == 0U; });
    const auto object9_flat = std::count_if(
        object9.faces.begin(), object9.faces.end(),
        [](const auto& face) { return face.texture_selector == 0xffU; });
    check(object9_textured == 30U && object9_flat == 9U,
          "object9 texture selector distribution");
    check(texture->width == 64U && texture->height == 32U &&
              texture->opaque_word == 0x1fffU &&
              texture->palette_words.size() == 16U &&
              texture->sample_bytes.size() == 2048U,
          "static destruction texture dimensions");
    check(texture->palette_words.size() > 2U &&
              texture->palette_words[2U] == 0x00763c36U,
          "static destruction palette retains the pinned source word");
    check(texture->palette_words.front() != 0U &&
              texture->sample_bytes.front() < 16U,
          "static destruction texture data");
    const auto& object5 = (*meshes)[0U];
    check(object5.vertices.size() == 42U && object5.faces.size() == 47U,
          "object5 counts");
    check(object5.vertices[0U].x == -21 && object5.vertices[0U].y == 26 &&
              object5.vertices[0U].z == 7,
          "object5 vertex0");
    check(object5.faces[0U].red == 50U, "object5 face0 red");
    const auto& object6 = (*meshes)[1U];
    check(object6.vertices.size() == 48U && object6.faces.size() == 47U,
          "object6 counts");
    check(object6.vertices[0U].x == 1 && object6.vertices[0U].y == 145 &&
              object6.vertices[0U].z == 10,
          "object6 vertex0");
    return ok;
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1) {
        if (!std::filesystem::exists(argv[1])) return skip_code;
        if (!validate_real_executable(argv[1])) return 1;
    }

    bool ok = true;
    const auto bytes = make_synthetic_executable();
    const auto parsed = parse_asphalt_duell_destruction_meshes(bytes);
    const auto* meshes =
        std::get_if<std::array<AsphaltDuellDestructionMesh,
                               asphalt_duell_destruction_mesh_count>>(&parsed);
    ok &= meshes != nullptr;
    if (meshes == nullptr) return 1;

    for (std::size_t mesh = 0; mesh < asphalt_duell_destruction_mesh_count;
         ++mesh) {
        const auto& record = asphalt_duell_destruction_mesh_records[mesh];
        const auto& value = (*meshes)[mesh];
        ok &= value.object_index == record.object_index;
        ok &= value.vertices.size() == record.vertex_count;
        ok &= value.faces.size() == record.face_count;
        ok &= value.vertices[0U].x == static_cast<std::int16_t>(mesh * 100U);
        ok &= value.faces[0U].red == 10U + mesh;
        ok &= value.faces[0U].green == 20U + mesh;
        ok &= value.faces[0U].blue == 30U + mesh;
        ok &= value.faces[0U].corner_count == 4U;
        ok &= value.faces[1U].corner_count == 3U;
        ok &= value.faces[0U].texture_selector == 0U;
        ok &= value.faces[1U].texture_selector == 0xffU;
        ok &= value.faces[0U].packed_corner_words[1U] ==
              0x10000000U * static_cast<std::uint32_t>(mesh + 1U) + 0x200U;
    }

    auto short_bytes = bytes;
    short_bytes.resize(short_bytes.size() - 1U);
    ok &= has_error(parse_asphalt_duell_destruction_meshes(short_bytes),
                    AsphaltDuellDestructionMeshErrorCode::executable_too_small,
                    3U);

    auto bad_index = make_synthetic_executable();
    {
        const auto& record = asphalt_duell_destruction_mesh_records[2U];
        const auto face_offset =
            record.face_data_va - asphalt_duell_destruction_image_base;
        write_u16(bad_index, face_offset,
                  static_cast<std::uint16_t>(record.vertex_count));
    }
    ok &= has_error(parse_asphalt_duell_destruction_meshes(bad_index),
                    AsphaltDuellDestructionMeshErrorCode::face_index_out_of_range,
                    2U);

    auto bad_corner = make_synthetic_executable();
    {
        const auto& record = asphalt_duell_destruction_mesh_records[1U];
        const auto face_offset =
            record.face_data_va - asphalt_duell_destruction_image_base;
        bad_corner[face_offset + 0x1eU] = std::byte{5};
    }
    ok &= has_error(parse_asphalt_duell_destruction_meshes(bad_corner),
                    AsphaltDuellDestructionMeshErrorCode::invalid_corner_count,
                    1U);

    const auto parsed_texture = parse_asphalt_duell_destruction_texture(bytes);
    const auto* texture =
        std::get_if<mcr::formats::AsphaltDuellDestructionTexture>(
            &parsed_texture);
    ok &= texture != nullptr;
    if (texture != nullptr) {
        ok &= texture->width == asphalt_duell_destruction_texture_width;
        ok &= texture->height == asphalt_duell_destruction_texture_height;
        ok &= texture->opaque_word == asphalt_duell_destruction_texture_opaque_word;
        ok &= texture->palette_words.size() == asphalt_duell_destruction_palette_count;
        ok &= texture->sample_bytes.size() == 2048U;
        ok &= texture->palette_words[0U] == 0x00010203U;
        ok &= texture->sample_bytes[17U] == 1U;
    }

    auto bad_texture_descriptor = bytes;
    write_u32(bad_texture_descriptor,
              offset_for_va(asphalt_duell_destruction_texture_descriptor_va),
              7U);
    const auto invalid_descriptor =
        parse_asphalt_duell_destruction_texture(bad_texture_descriptor);
    ok &= std::get_if<AsphaltDuellDestructionMeshError>(&invalid_descriptor) !=
              nullptr &&
          std::get<AsphaltDuellDestructionMeshError>(invalid_descriptor).code ==
              AsphaltDuellDestructionMeshErrorCode::
                  invalid_destruction_texture_descriptor;

    auto bad_texture_sample = bytes;
    bad_texture_sample[offset_for_va(asphalt_duell_destruction_texture_samples_va)] =
        std::byte{16U};
    const auto invalid_sample =
        parse_asphalt_duell_destruction_texture(bad_texture_sample);
    ok &= std::get_if<AsphaltDuellDestructionMeshError>(&invalid_sample) !=
              nullptr &&
          std::get<AsphaltDuellDestructionMeshError>(invalid_sample).code ==
              AsphaltDuellDestructionMeshErrorCode::
                  destruction_texture_palette_index_out_of_range;

    auto short_texture = bytes;
    short_texture.resize(
        offset_for_va(asphalt_duell_destruction_texture_samples_va) + 2047U);
    const auto truncated_texture =
        parse_asphalt_duell_destruction_texture(short_texture);
    ok &= std::get_if<AsphaltDuellDestructionMeshError>(&truncated_texture) !=
              nullptr &&
          std::get<AsphaltDuellDestructionMeshError>(truncated_texture).code ==
              AsphaltDuellDestructionMeshErrorCode::
                  destruction_texture_region_too_small;

    const auto parsed_sphere_texture =
        parse_asphalt_duell_destruction_sphere_texture(bytes);
    const auto* sphere_texture =
        std::get_if<mcr::formats::AsphaltDuellDestructionTexture>(
            &parsed_sphere_texture);
    ok &= sphere_texture != nullptr;
    if (sphere_texture != nullptr) {
        ok &= sphere_texture->width ==
              asphalt_duell_destruction_sphere_texture_width;
        ok &= sphere_texture->height ==
              asphalt_duell_destruction_sphere_texture_height;
        ok &= sphere_texture->opaque_word ==
              asphalt_duell_destruction_sphere_texture_opaque_word;
        ok &= sphere_texture->palette_words.size() ==
              asphalt_duell_destruction_sphere_palette_count;
        ok &= sphere_texture->sample_bytes.size() == 1024U;
        ok &= sphere_texture->palette_words[0U] == 0x00010203U;
        ok &= sphere_texture->sample_bytes[17U] == 1U;
    }

    auto bad_sphere_descriptor = bytes;
    write_u32(bad_sphere_descriptor,
              offset_for_va(
                  asphalt_duell_destruction_sphere_texture_descriptor_va),
              7U);
    const auto invalid_sphere_descriptor =
        parse_asphalt_duell_destruction_sphere_texture(
            bad_sphere_descriptor);
    ok &= std::get_if<AsphaltDuellDestructionMeshError>(
              &invalid_sphere_descriptor) != nullptr &&
          std::get<AsphaltDuellDestructionMeshError>(
              invalid_sphere_descriptor).code ==
              AsphaltDuellDestructionMeshErrorCode::
                  invalid_destruction_texture_descriptor;

    auto bad_sphere_sample = bytes;
    bad_sphere_sample[offset_for_va(
        asphalt_duell_destruction_sphere_texture_samples_va)] = std::byte{16U};
    const auto invalid_sphere_sample =
        parse_asphalt_duell_destruction_sphere_texture(bad_sphere_sample);
    ok &= std::get_if<AsphaltDuellDestructionMeshError>(
              &invalid_sphere_sample) != nullptr &&
          std::get<AsphaltDuellDestructionMeshError>(invalid_sphere_sample)
                  .code == AsphaltDuellDestructionMeshErrorCode::
                               destruction_texture_palette_index_out_of_range;

    auto short_sphere_texture = bytes;
    short_sphere_texture.resize(
        offset_for_va(asphalt_duell_destruction_sphere_texture_samples_va) +
        1023U);
    const auto truncated_sphere_texture =
        parse_asphalt_duell_destruction_sphere_texture(
            short_sphere_texture);
    ok &= std::get_if<AsphaltDuellDestructionMeshError>(
              &truncated_sphere_texture) != nullptr &&
          std::get<AsphaltDuellDestructionMeshError>(
              truncated_sphere_texture).code ==
              AsphaltDuellDestructionMeshErrorCode::
                  destruction_texture_region_too_small;

    return ok ? 0 : 1;
}
