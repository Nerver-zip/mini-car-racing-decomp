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
//   +0x1e  corner count (3 or 4), +0x20 texture selector (0xff is flat)
// Vertices are 3 x int16 source units.
inline constexpr std::uint32_t asphalt_duell_destruction_image_base = 0x400000U;
inline constexpr std::size_t asphalt_duell_destruction_face_record_size = 34U;
inline constexpr std::size_t asphalt_duell_destruction_vertex_record_size = 6U;
inline constexpr std::size_t asphalt_duell_destruction_mesh_count = 5U;
inline constexpr std::uint32_t asphalt_duell_destruction_texture_descriptor_va =
    0x004614c8U;
inline constexpr std::uint32_t asphalt_duell_destruction_palette_va =
    0x004614d8U;
inline constexpr std::uint32_t asphalt_duell_destruction_texture_samples_va =
    0x00461518U;
inline constexpr std::uint32_t asphalt_duell_destruction_texture_width = 64U;
inline constexpr std::uint32_t asphalt_duell_destruction_texture_height = 32U;
inline constexpr std::uint32_t asphalt_duell_destruction_texture_opaque_word =
    0x1fffU;
inline constexpr std::size_t asphalt_duell_destruction_palette_count = 16U;

// FUN_00416930's generated object-10 end-cap material. Unlike the five
// adjacent debris meshes, this 64x16 indexed texture and palette are separate
// initialized data in the pinned executable.
inline constexpr std::uint32_t
    asphalt_duell_destruction_sphere_texture_descriptor_va = 0x00461078U;
inline constexpr std::uint32_t
    asphalt_duell_destruction_sphere_palette_va = 0x00461088U;
inline constexpr std::uint32_t
    asphalt_duell_destruction_sphere_texture_samples_va = 0x004610c8U;
inline constexpr std::uint32_t
    asphalt_duell_destruction_sphere_texture_width = 64U;
inline constexpr std::uint32_t
    asphalt_duell_destruction_sphere_texture_height = 16U;
inline constexpr std::uint32_t
    asphalt_duell_destruction_sphere_texture_opaque_word = 0x0fffU;
inline constexpr std::size_t
    asphalt_duell_destruction_sphere_palette_count = 16U;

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
    std::uint8_t texture_selector{0xffU};
};

// The pinned executable owns the indexed material used by static destruction
// meshes. The bytes are decoded on demand and are never stored in the repo.
// Palette entries retain their source 32-bit words verbatim. FUN_004153d0
// maps each word's high/middle/low bytes to red/green/blue.
struct AsphaltDuellDestructionTexture {
    std::uint32_t width{};
    std::uint32_t height{};
    std::uint32_t opaque_word{};
    std::vector<std::uint32_t> palette_words;
    std::vector<std::uint8_t> sample_bytes;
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
    destruction_texture_region_too_small,
    invalid_destruction_texture_descriptor,
    destruction_texture_palette_index_out_of_range,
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

using AsphaltDuellDestructionTextureParseResult = std::variant<
    AsphaltDuellDestructionTexture, AsphaltDuellDestructionMeshError>;

// Reads the executable-owned 64x32 indexed texture at VA 0x461518 and its
// 16-entry descriptor palette at 0x4614d8. The descriptor at 0x4614c8 is
// checked against the hash-pinned build's observed dimensions and mask.
[[nodiscard]] AsphaltDuellDestructionTextureParseResult
parse_asphalt_duell_destruction_texture(
    std::span<const std::byte> executable) noexcept;

// Reads the procedural object-10 indexed material initialized by
// FUN_00416930/FUN_00416620 from the separate pinned executable data block.
[[nodiscard]] AsphaltDuellDestructionTextureParseResult
parse_asphalt_duell_destruction_sphere_texture(
    std::span<const std::byte> executable) noexcept;

} // namespace mcr::formats
