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

struct AsphaltDuellCoursePoint {
    float x{};
    float y{};
    float z{};
};

struct AsphaltDuellCourseFaceView {
    std::array<std::int16_t, 4> index_words{};
    // Bytes +8..+27 are retained without assigning material or normal meaning.
    std::span<const std::byte> opaque_fields;
};

struct AsphaltDuellCoursePayloadView {
    // Borrows input storage; retain encoded while using this view.
    std::span<const std::byte> encoded;
    std::array<std::uint32_t, 8> header_words{};

    std::uint32_t opaque_prefix_record_count{};
    std::size_t opaque_prefix_records_offset{};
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
    [[nodiscard]] std::optional<AsphaltDuellCoursePoint> vertex(
        std::size_t index) const noexcept;
    [[nodiscard]] std::optional<AsphaltDuellCourseFaceView> face(
        std::size_t index) const noexcept;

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

// Parses the height grid and triangle prefix reached from DAT resource words
// 5 and 6 by FUN_0044c6f0. The visibility payload and later resource bytes
// remain available through encoded but are not decoded here.
[[nodiscard]] AsphaltDuellCourseParseResult decode_asphalt_duell_course_payload(
    std::span<const std::byte> payload);

} // namespace mcr::formats
