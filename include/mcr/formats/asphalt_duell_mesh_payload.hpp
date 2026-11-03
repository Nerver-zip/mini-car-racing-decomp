#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace mcr::formats {

inline constexpr std::size_t asphalt_duell_mesh_face_record_size = 32;
inline constexpr std::size_t asphalt_duell_mesh_texture_header_size = 12;
inline constexpr std::size_t asphalt_duell_mesh_max_payload_size = 64U * 1024U * 1024U;

struct AsphaltDuellMeshVertex {
    // These names preserve payload word order; world-axis orientation/units
    // are not established by the current evidence.
    std::int32_t x{};
    std::int32_t y{};
    std::int32_t z{};
};

struct AsphaltDuellMeshBounds {
    AsphaltDuellMeshVertex minimum{};
    AsphaltDuellMeshVertex maximum{};
};

struct AsphaltDuellMeshFaceView {
    std::array<std::int16_t, 4> vertex_indices{};
    // Four raw dwords from source bytes +8..+23. Generated-face code writes
    // paired 16-bit coordinates at the corresponding internal fields, so
    // texture-coordinate meaning is plausible but remains an inference.
    std::array<std::uint32_t, 4> packed_corner_words{};
    std::array<std::uint8_t, 3> color_components{};
    std::uint8_t corner_count{};
    std::uint8_t texture_selector{};
    std::uint16_t unknown_word{};
    // Source byte +31 is preserved here; the native parser does not copy it.
    std::uint8_t source_byte_31{};
    // Complete source bytes +8..+31, retained for lossless inspection.
    std::span<const std::byte> raw_fields;
};

struct AsphaltDuellMeshTextureView {
    std::uint32_t width{};
    std::uint32_t height{};
    std::uint32_t opaque_word{};
    // One byte per sample in the observed payload layout.
    std::span<const std::byte> samples;
};

struct AsphaltDuellMeshPayloadView {
    // Borrows input storage; keep the payload alive while using this view.
    std::span<const std::byte> encoded;
    std::array<std::uint32_t, 10> header_words{};
    std::size_t header_word_count{};
    std::uint32_t mode{};
    std::uint32_t vertex_count{};
    std::size_t vertices_offset{};
    std::uint32_t face_count{};
    std::size_t faces_offset{};
    std::uint32_t palette_count{};
    std::size_t palette_offset{};
    std::size_t textures_offset{};
    std::vector<AsphaltDuellMeshTextureView> textures;
    // FUN_00417ae0 advances through texture samples and returns at this offset.
    std::size_t consumed_size{};

    [[nodiscard]] std::optional<AsphaltDuellMeshVertex> vertex(
        std::size_t index) const noexcept;
    [[nodiscard]] std::optional<AsphaltDuellMeshBounds> vertex_bounds() const noexcept;
    [[nodiscard]] std::optional<AsphaltDuellMeshFaceView> face(
        std::size_t index) const noexcept;
    [[nodiscard]] std::optional<std::uint32_t> palette_entry(
        std::size_t index) const noexcept;
    // Canonical vehicle payloads carry one component-group byte per face
    // after the texture samples. Other payload shapes remain opaque.
    [[nodiscard]] std::optional<std::uint8_t> component_group_id(
        std::size_t face_index) const noexcept;
    [[nodiscard]] std::span<const std::byte> unconsumed_bytes() const noexcept;
};

enum class AsphaltDuellMeshPayloadErrorCode {
    payload_too_large,
    truncated_mode_word,
    unsupported_mode,
    truncated_header,
    truncated_vertices,
    truncated_face_count,
    truncated_faces,
    truncated_palette_count,
    palette_count_exceeds_limit,
    truncated_palette,
    truncated_texture_count,
    texture_count_exceeds_limit,
    truncated_texture_header,
    truncated_texture_samples,
};

struct AsphaltDuellMeshPayloadError {
    AsphaltDuellMeshPayloadErrorCode code{};
    std::size_t offset{};
};

using AsphaltDuellMeshPayloadParseResult =
    std::variant<AsphaltDuellMeshPayloadView, AsphaltDuellMeshPayloadError>;

// Parses the bounded geometry, face, palette-table and texture-sample prefix
// read by FUN_00417ae0. Vertex words are signed integers as indicated by
// downstream FILD instructions. Unknown header/face/texture fields and any
// bytes after the parser's returned cursor remain available without assigning
// further roles.
[[nodiscard]] AsphaltDuellMeshPayloadParseResult
decode_asphalt_duell_mesh_payload(std::span<const std::byte> payload);

} // namespace mcr::formats
