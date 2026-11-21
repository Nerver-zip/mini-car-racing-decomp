#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

namespace mcr::formats {

// Five generic debris meshes registered by the scene setup at FUN_004102a0:
// FUN_00424900 calls FUN_00416a30 for parts 0..4, which builds each mesh from
// the static vertex/face blocks below. The blocks are adjacent in the pinned
// executable's .data section and are decoded at runtime from the user's
// original executable; no mesh data is stored in this repository.
//
// Face records are 34 bytes:
//   +0x00  4 x int16 vertex indices
//   +0x08  4 x uint32 packed corner words
//   +0x18  red, +0x1a green, +0x1c blue (one byte each, odd bytes unused)
//   +0x1e  corner count (3 or 4)
// Vertices are 3 x int16 source units.
inline constexpr std::uint32_t asphalt_duell_destruction_image_base = 0x400000U;
inline constexpr std::size_t asphalt_duell_destruction_face_record_size = 34U;
inline constexpr std::size_t asphalt_duell_destruction_vertex_record_size = 6U;
inline constexpr std::size_t asphalt_duell_destruction_mesh_count = 5U;

struct AsphaltDuellDestructionMeshRecord {
    std::size_t object_index{};
    std::size_t vertex_count{};
    std::size_t face_count{};
    std::uint32_t vertex_data_va{};
    std::uint32_t face_data_va{};
};

// FUN_00416a30 part order. Object indices 5..9 are the five scene objects the
// function registers after the vehicle body; the destruction records consume
// entries 7..9 directly.
inline constexpr std::array<AsphaltDuellDestructionMeshRecord,
                            asphalt_duell_destruction_mesh_count>
    asphalt_duell_destruction_mesh_records{{
        {5U, 42U, 47U, 0x00462354U, 0x00462450U},
        {6U, 48U, 47U, 0x00462a98U, 0x00462bb8U},
        {7U, 52U, 53U, 0x00463200U, 0x00463338U},
        {8U, 6U, 7U, 0x00463a4cU, 0x00463a70U},
        {9U, 42U, 39U, 0x00461d20U, 0x00461e1cU},
    }};

struct AsphaltDuellDestructionMeshVertex {
    std::int16_t x{};
    std::int16_t y{};
    std::int16_t z{};
};

struct AsphaltDuellDestructionMeshFace {
    std::array<std::uint16_t, 4> vertex_indices{};
    std::array<std::uint32_t, 4> packed_corner_words{};
    std::uint8_t red{};
    std::uint8_t green{};
    std::uint8_t blue{};
    std::uint8_t corner_count{};
};

struct AsphaltDuellDestructionMesh {
    std::size_t object_index{};
    std::vector<AsphaltDuellDestructionMeshVertex> vertices;
    std::vector<AsphaltDuellDestructionMeshFace> faces;
};

enum class AsphaltDuellDestructionMeshErrorCode {
    executable_too_small,
    face_index_out_of_range,
    invalid_corner_count,
};

struct AsphaltDuellDestructionMeshError {
    AsphaltDuellDestructionMeshErrorCode code{};
    std::size_t mesh_index{};
    std::size_t face_index{};
};

using AsphaltDuellDestructionMeshParseResult = std::variant<
    std::array<AsphaltDuellDestructionMesh,
               asphalt_duell_destruction_mesh_count>,
    AsphaltDuellDestructionMeshError>;

// Reads the five static mesh blocks from the pinned executable image. The
// caller may supply a full file or any span containing the .data tables; the
// required extent is max(vertex_data_va, face_data_va+face_count*34)-base.
[[nodiscard]] AsphaltDuellDestructionMeshParseResult
parse_asphalt_duell_destruction_meshes(
    std::span<const std::byte> executable) noexcept;

} // namespace mcr::formats
