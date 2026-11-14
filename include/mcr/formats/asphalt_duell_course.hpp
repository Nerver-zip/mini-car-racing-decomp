#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>

namespace mcr::formats {

inline constexpr std::size_t asphalt_duell_course_max_payload_size =
    64U * 1024U * 1024U;
inline constexpr std::size_t asphalt_duell_course_face_record_size = 28U;
inline constexpr std::size_t asphalt_duell_course_opaque_prefix_record_size = 28U;
inline constexpr std::size_t asphalt_duell_course_metadata_word_count = 41U;
inline constexpr std::size_t asphalt_duell_course_tile_map_row_count = 0x200U;

struct AsphaltDuellCourseTileMapRowView {
    // Signed course-map columns from the row-minimum/row-maximum tables.
    std::int32_t minimum_column{-1};
    std::int32_t maximum_column{};
    std::size_t cell_offsets_offset{};
    std::size_t cell_count{};

    [[nodiscard]] bool has_cells() const noexcept {
        return minimum_column >= 0 && maximum_column >= minimum_column &&
               cell_count != 0U;
    }
};

struct AsphaltDuellCourseTilePatternView {
    // Resource-relative offset and all remaining bytes in the borrowed payload.
    // The original map stores pointers but no per-pattern byte lengths.
    std::size_t resource_offset{};
    std::span<const std::byte> encoded;
};

struct AsphaltDuellCoursePoint {
    float x{};
    float y{};
    float z{};
};

inline constexpr std::size_t asphalt_duell_course_start_slot_count = 8U;

struct AsphaltDuellCourseStartSlot {
    AsphaltDuellCoursePoint position;
    float yaw{};
};

struct AsphaltDuellCourseFaceView {
    std::array<std::int16_t, 4> index_words{};
    // Bytes +8..+27 are retained without assigning material or normal meaning.
    std::span<const std::byte> opaque_fields;
};

// Decoded 28-byte face record per FUN_0040a0a0 / FUN_00409650 x86 evidence:
// +0x00..+0x05: 3 vertex indices; +0x06..+0x0b: 3 neighbor face indices
// (< 0 denotes a physical barrier edge); +0x0c: layer/material; +0x0d: flags
// (bit 0 selects offroad surface profile 1); +0x0e: face_id; +0x14: slope
// azimuth (rad); +0x18: slope magnitude.
struct AsphaltDuellCourseDecodedFace {
    std::array<std::int16_t, 3> vertices{};
    std::array<std::int16_t, 3> neighbors{};
    std::int8_t layer{};
    std::uint8_t flags{};
    std::int16_t face_id{};
    float slope_azimuth{};
    float slope_magnitude{};
};

struct AsphaltDuellCoursePayloadView {
    // Borrows input storage; retain encoded while using this view.
    std::span<const std::byte> encoded;
    std::array<std::uint32_t, 8> header_words{};

    // The loader expands 512 signed row bounds and a flattened list of
    // resource-relative pattern offsets from header words 3 and 4.
    std::array<AsphaltDuellCourseTileMapRowView,
               asphalt_duell_course_tile_map_row_count> tile_map_rows{};
    std::size_t tile_map_cell_count{};

    std::uint32_t opaque_prefix_record_count{};
    std::size_t opaque_prefix_records_offset{};
    // FUN_0044c6f0 publishes the resolved geometry base as the XYZ pointer
    // and base+0xc0 as the yaw pointer. This view decodes those first 0xe0
    // bytes; the intervening bytes are retained as opaque.
    std::size_t start_grid_offset{};
    std::array<AsphaltDuellCourseStartSlot,
               asphalt_duell_course_start_slot_count> start_grid{};
    std::uint32_t height_grid_dimension{};
    std::size_t height_samples_offset{};

    std::size_t metadata_offset{};
    std::array<std::uint32_t, asphalt_duell_course_metadata_word_count>
        metadata_words{};
    std::size_t aligned_metadata_offset{};
    std::array<std::uint32_t, 5> geometry_words{};

    std::uint32_t vertex_count{};
    std::size_t vertices_offset{};
    std::uint32_t face_count{};
    std::size_t faces_offset{};

    [[nodiscard]] std::optional<float> height_sample(
        std::size_t row, std::size_t column) const noexcept;
    [[nodiscard]] std::optional<AsphaltDuellCourseStartSlot> start_slot(
        std::size_t index) const noexcept;
    [[nodiscard]] std::optional<AsphaltDuellCoursePoint> vertex(
        std::size_t index) const noexcept;
    [[nodiscard]] std::optional<AsphaltDuellCourseFaceView> face(
        std::size_t index) const noexcept;
    [[nodiscard]] std::optional<AsphaltDuellCourseDecodedFace> decoded_face(
        std::size_t index) const noexcept;
    [[nodiscard]] std::optional<AsphaltDuellCourseTileMapRowView>
    tile_map_row(std::size_t row) const noexcept;
    [[nodiscard]] std::optional<AsphaltDuellCourseTilePatternView>
    tile_pattern(std::size_t row, std::int32_t column) const noexcept;

    // FUN_0044cf80 scales coordinates by this value when indexing the
    // height grid. It is stored as geometry_words[3] in the payload.
    [[nodiscard]] float world_half_extent() const noexcept;
    [[nodiscard]] std::uint32_t face_grid_dimension() const noexcept {
        return geometry_words[1];
    }
    // FUN_0044c640 divides course coordinates by this face-cell size.
    [[nodiscard]] float face_grid_cell_size() const noexcept;
};

enum class AsphaltDuellCourseErrorCode {
    payload_too_large,
    truncated_header,
    invalid_pointer_table,
    invalid_geometry_relative_offset,
    invalid_course_tile_map_bounds,
    truncated_course_tile_map_cells,
    course_tile_pattern_offset_out_of_bounds,
    truncated_opaque_prefix_records,
    invalid_height_grid_dimension,
    truncated_height_samples,
    truncated_geometry_metadata,
    truncated_vertices,
    truncated_face_count,
    truncated_faces,
    invalid_world_half_extent,
    face_index_out_of_range,
};

struct AsphaltDuellCourseError {
    AsphaltDuellCourseErrorCode code{};
    std::size_t offset{};
};

using AsphaltDuellCourseParseResult =
    std::variant<AsphaltDuellCoursePayloadView, AsphaltDuellCourseError>;

// Parses the course tile-map row/cell index and height/triangle prefix reached
// from the resource by FUN_0044c6f0. Visibility payloads and other later
// sections remain available through encoded but are not decoded here.
[[nodiscard]] AsphaltDuellCourseParseResult decode_asphalt_duell_course_payload(
    std::span<const std::byte> payload);

} // namespace mcr::formats
