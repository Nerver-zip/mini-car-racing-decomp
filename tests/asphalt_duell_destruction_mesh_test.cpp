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
using mcr::formats::asphalt_duell_destruction_face_record_size;
using mcr::formats::asphalt_duell_destruction_image_base;
using mcr::formats::asphalt_duell_destruction_mesh_count;
using mcr::formats::asphalt_duell_destruction_mesh_records;
using mcr::formats::asphalt_duell_destruction_vertex_record_size;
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
    return size;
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
        }
    }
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
    const auto& object8 = (*meshes)[3U];
    check(object8.vertices.size() == 6U && object8.faces.size() == 7U,
          "object8 counts");
    check(object8.faces[0U].red == 255U, "object8 face0 red");
    check(object8.faces[1U].corner_count == 3U, "object8 face1 corners");
    const auto& object9 = (*meshes)[4U];
    check(object9.vertices.size() == 42U && object9.faces.size() == 39U,
          "object9 counts");
    check(object9.faces[0U].red == 80U, "object9 face0 red");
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

    return ok ? 0 : 1;
}
