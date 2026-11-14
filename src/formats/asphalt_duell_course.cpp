#include "mcr/formats/asphalt_duell_course.hpp"

#include <bit>
#include <cmath>
#include <limits>

namespace mcr::formats {
namespace {

constexpr std::size_t word_size = sizeof(std::uint32_t);
constexpr std::size_t header_word_count = 8U;
constexpr std::size_t geometry_prefix_offset = 0x100U;
constexpr std::size_t geometry_data_offset = 0x104U;
constexpr std::size_t start_grid_end_offset =
    0xc0U + asphalt_duell_course_start_slot_count * sizeof(float);
static_assert(start_grid_end_offset <= geometry_data_offset);
constexpr std::size_t opaque_metadata_prefix_size =
    asphalt_duell_course_metadata_word_count * word_size;
constexpr std::uint32_t maximum_height_grid_dimension = 4096U;

[[nodiscard]] std::uint32_t read_u32_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    const auto b0 = std::to_integer<std::uint32_t>(bytes[offset]);
    const auto b1 = std::to_integer<std::uint32_t>(bytes[offset + 1U]);
    const auto b2 = std::to_integer<std::uint32_t>(bytes[offset + 2U]);
    const auto b3 = std::to_integer<std::uint32_t>(bytes[offset + 3U]);
    return b0 | (b1 << 8U) | (b2 << 16U) | (b3 << 24U);
}

[[nodiscard]] std::int32_t read_i32_le(std::span<const std::byte> bytes,
                                       std::size_t offset) noexcept {
    return std::bit_cast<std::int32_t>(read_u32_le(bytes, offset));
}

[[nodiscard]] std::uint16_t read_u16_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    const auto b0 = std::to_integer<std::uint16_t>(bytes[offset]);
    const auto b1 = std::to_integer<std::uint16_t>(bytes[offset + 1U]);
    return static_cast<std::uint16_t>(b0 | (b1 << 8U));
}

[[nodiscard]] bool range_fits(std::size_t payload_size, std::size_t offset,
                              std::uint32_t count,
                              std::size_t element_size) noexcept {
    return offset <= payload_size &&
           count <= (payload_size - offset) / element_size;
}

[[nodiscard]] std::optional<std::size_t> add_signed_relative(
    std::size_t base, std::int32_t relative) noexcept {
    const auto result = static_cast<std::int64_t>(base) + relative;
    if (result < 0 || static_cast<std::uint64_t>(result) >
                          std::numeric_limits<std::size_t>::max()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(result);
}

[[nodiscard]] std::size_t align_u32(std::size_t value) noexcept {
    return (value + 3U) & ~std::size_t{3U};
}

[[nodiscard]] AsphaltDuellCourseError fail(AsphaltDuellCourseErrorCode code,
                                           std::size_t offset) noexcept {
    return {code, offset};
}

[[nodiscard]] std::optional<AsphaltDuellCourseError> decode_tile_map(
    AsphaltDuellCoursePayloadView& result) noexcept {
    constexpr auto row_table_bytes =
        asphalt_duell_course_tile_map_row_count * sizeof(std::uint32_t);
    const auto bounds_offset =
        static_cast<std::size_t>(result.header_words[4]);
    if (!range_fits(result.encoded.size(), bounds_offset,
                    static_cast<std::uint32_t>(
                        asphalt_duell_course_tile_map_row_count * 2U),
                    sizeof(std::uint32_t))) {
        return fail(AsphaltDuellCourseErrorCode::
                        invalid_course_tile_map_bounds,
                    bounds_offset);
    }

    auto cell_cursor = static_cast<std::size_t>(result.header_words[3]);
    if (cell_cursor > result.encoded.size()) {
        return fail(AsphaltDuellCourseErrorCode::
                        truncated_course_tile_map_cells,
                    cell_cursor);
    }

    for (std::size_t row_index = 0;
         row_index < asphalt_duell_course_tile_map_row_count; ++row_index) {
        auto& row = result.tile_map_rows[row_index];
        const auto minimum_offset = bounds_offset + row_index * sizeof(std::uint32_t);
        const auto maximum_offset = bounds_offset + row_table_bytes +
                                   row_index * sizeof(std::uint32_t);
        row.minimum_column = read_i32_le(result.encoded, minimum_offset);
        row.maximum_column = read_i32_le(result.encoded, maximum_offset);
        row.cell_offsets_offset = cell_cursor;

        // The original loader marks a negative minimum as an empty row. For a
        // non-negative but inverted range, its cell loop also consumes no
        // entries; preserve the bounds and model that row as empty.
        if (row.minimum_column < 0 ||
            row.maximum_column < row.minimum_column) {
            continue;
        }

        const auto count = static_cast<std::uint64_t>(
            static_cast<std::int64_t>(row.maximum_column) -
            static_cast<std::int64_t>(row.minimum_column) + 1);
        if (count > (result.encoded.size() - cell_cursor) /
                        sizeof(std::uint32_t)) {
            return fail(AsphaltDuellCourseErrorCode::
                            truncated_course_tile_map_cells,
                        cell_cursor);
        }
        row.cell_count = static_cast<std::size_t>(count);
        for (std::size_t cell_index = 0; cell_index < row.cell_count;
             ++cell_index) {
            const auto cell_offset =
                cell_cursor + cell_index * sizeof(std::uint32_t);
            const auto pattern_offset =
                read_i32_le(result.encoded, cell_offset);
            if (pattern_offset >= 0 &&
                static_cast<std::size_t>(pattern_offset) >=
                    result.encoded.size()) {
                return fail(AsphaltDuellCourseErrorCode::
                                course_tile_pattern_offset_out_of_bounds,
                            static_cast<std::size_t>(pattern_offset));
            }
        }
        const auto row_bytes = row.cell_count * sizeof(std::uint32_t);
        cell_cursor += row_bytes;
        result.tile_map_cell_count += row.cell_count;
    }
    return std::nullopt;
}

} // namespace

std::optional<float> AsphaltDuellCoursePayloadView::height_sample(
    std::size_t row, std::size_t column) const noexcept {
    if (row >= height_grid_dimension || column >= height_grid_dimension ||
        height_samples_offset > encoded.size()) {
        return std::nullopt;
    }
    const auto dimension = static_cast<std::size_t>(height_grid_dimension);
    const auto sample_index = row * dimension + column;
    if (sample_index > (encoded.size() - height_samples_offset) / word_size ||
        (encoded.size() - height_samples_offset) / word_size <= sample_index) {
        return std::nullopt;
    }
    return std::bit_cast<float>(read_u32_le(
        encoded, height_samples_offset + sample_index * word_size));
}

std::optional<AsphaltDuellCourseStartSlot>
AsphaltDuellCoursePayloadView::start_slot(std::size_t index) const noexcept {
    if (index >= start_grid.size()) return std::nullopt;
    return start_grid[index];
}

std::optional<AsphaltDuellCoursePoint> AsphaltDuellCoursePayloadView::vertex(
    std::size_t index) const noexcept {
    constexpr std::size_t vertex_size = 3U * word_size;
    if (index >= vertex_count || vertices_offset > encoded.size() ||
        index >= (encoded.size() - vertices_offset) / vertex_size) {
        return std::nullopt;
    }
    const auto offset = vertices_offset + index * vertex_size;
    return AsphaltDuellCoursePoint{
        std::bit_cast<float>(read_u32_le(encoded, offset)),
        std::bit_cast<float>(read_u32_le(encoded, offset + word_size)),
        std::bit_cast<float>(read_u32_le(encoded, offset + 2U * word_size)),
    };
}

std::optional<AsphaltDuellCourseFaceView> AsphaltDuellCoursePayloadView::face(
    std::size_t index) const noexcept {
    if (index >= face_count || faces_offset > encoded.size() ||
        index >= (encoded.size() - faces_offset) /
                     asphalt_duell_course_face_record_size) {
        return std::nullopt;
    }
    const auto offset = faces_offset +
                        index * asphalt_duell_course_face_record_size;
    std::array<std::int16_t, 4> words{};
    for (std::size_t i = 0; i < words.size(); ++i) {
        words[i] = std::bit_cast<std::int16_t>(
            read_u16_le(encoded, offset + i * sizeof(std::uint16_t)));
    }
    return AsphaltDuellCourseFaceView{
        words, encoded.subspan(offset + 8U,
                               asphalt_duell_course_face_record_size - 8U)};
}

std::optional<AsphaltDuellCourseDecodedFace>
AsphaltDuellCoursePayloadView::decoded_face(std::size_t index) const noexcept {
    if (index >= face_count || faces_offset > encoded.size() ||
        index >= (encoded.size() - faces_offset) /
                     asphalt_duell_course_face_record_size) {
        return std::nullopt;
    }
    const auto offset = faces_offset +
                        index * asphalt_duell_course_face_record_size;
    AsphaltDuellCourseDecodedFace out{};
    out.vertices = {
        std::bit_cast<std::int16_t>(read_u16_le(encoded, offset + 0U)),
        std::bit_cast<std::int16_t>(read_u16_le(encoded, offset + 2U)),
        std::bit_cast<std::int16_t>(read_u16_le(encoded, offset + 4U)),
    };
    out.neighbors = {
        std::bit_cast<std::int16_t>(read_u16_le(encoded, offset + 6U)),
        std::bit_cast<std::int16_t>(read_u16_le(encoded, offset + 8U)),
        std::bit_cast<std::int16_t>(read_u16_le(encoded, offset + 10U)),
    };
    out.layer = static_cast<std::int8_t>(std::to_integer<std::uint8_t>(encoded[offset + 12U]));
    out.flags = std::to_integer<std::uint8_t>(encoded[offset + 13U]);
    out.face_id = std::bit_cast<std::int16_t>(read_u16_le(encoded, offset + 14U));
    out.slope_azimuth = std::bit_cast<float>(read_u32_le(encoded, offset + 20U));
    out.slope_magnitude = std::bit_cast<float>(read_u32_le(encoded, offset + 24U));
    return out;
}

std::optional<AsphaltDuellCourseTileMapRowView>
AsphaltDuellCoursePayloadView::tile_map_row(std::size_t row) const noexcept {
    if (row >= tile_map_rows.size()) return std::nullopt;
    return tile_map_rows[row];
}

std::optional<AsphaltDuellCourseTilePatternView>
AsphaltDuellCoursePayloadView::tile_pattern(
    std::size_t row_index, std::int32_t column) const noexcept {
    const auto row = tile_map_row(row_index);
    if (!row || !row->has_cells() || column < row->minimum_column ||
        column > row->maximum_column) {
        return std::nullopt;
    }

    const auto cell_index = static_cast<std::size_t>(
        static_cast<std::int64_t>(column) - row->minimum_column);
    if (cell_index >= row->cell_count ||
        row->cell_offsets_offset > encoded.size() ||
        cell_index > (encoded.size() - row->cell_offsets_offset) /
                         sizeof(std::uint32_t) ||
        (encoded.size() - row->cell_offsets_offset) /
                sizeof(std::uint32_t) <= cell_index) {
        return std::nullopt;
    }
    const auto cell_offset = row->cell_offsets_offset +
                             cell_index * sizeof(std::uint32_t);
    const auto pattern_offset = read_i32_le(encoded, cell_offset);
    if (pattern_offset < 0 ||
        static_cast<std::size_t>(pattern_offset) >= encoded.size()) {
        return std::nullopt;
    }
    const auto resource_offset = static_cast<std::size_t>(pattern_offset);
    return AsphaltDuellCourseTilePatternView{
        resource_offset, encoded.subspan(resource_offset)};
}

float AsphaltDuellCoursePayloadView::world_half_extent() const noexcept {
    return std::bit_cast<float>(geometry_words[3]);
}

float AsphaltDuellCoursePayloadView::face_grid_cell_size() const noexcept {
    return std::bit_cast<float>(geometry_words[2]);
}

AsphaltDuellCourseParseResult decode_asphalt_duell_course_payload(
    std::span<const std::byte> payload) {
    if (payload.size() > asphalt_duell_course_max_payload_size) {
        return fail(AsphaltDuellCourseErrorCode::payload_too_large, 0U);
    }
    constexpr auto header_size = header_word_count * word_size;
    if (payload.size() < header_size) {
        return fail(AsphaltDuellCourseErrorCode::truncated_header,
                    payload.size());
    }

    AsphaltDuellCoursePayloadView result;
    result.encoded = payload;
    for (std::size_t i = 0; i < header_word_count; ++i) {
        result.header_words[i] = read_u32_le(payload, i * word_size);
    }

    if (const auto map_error = decode_tile_map(result)) {
        return *map_error;
    }

    const auto pointer_table_offset =
        static_cast<std::size_t>(result.header_words[5]);
    const auto pointer_count = result.header_words[6];
    if (!range_fits(payload.size(), pointer_table_offset, pointer_count,
                    word_size)) {
        return fail(AsphaltDuellCourseErrorCode::invalid_pointer_table,
                    pointer_table_offset);
    }
    const auto table_end = pointer_table_offset +
                          static_cast<std::size_t>(pointer_count) * word_size;
    if (table_end > payload.size() || payload.size() - table_end < 8U ||
        table_end < 0xf8U) {
        return fail(AsphaltDuellCourseErrorCode::invalid_pointer_table,
                    table_end);
    }
    const auto relative = read_i32_le(payload, table_end + word_size);
    const auto geometry_base = add_signed_relative(table_end - 0xf8U, relative);
    if (!geometry_base || *geometry_base > payload.size() ||
        payload.size() - *geometry_base < geometry_data_offset) {
        return fail(AsphaltDuellCourseErrorCode::invalid_geometry_relative_offset,
                    table_end + word_size);
    }

    constexpr std::size_t start_yaw_offset = 0xc0U;
    // The preceding geometry-base check requires 0x104 bytes from this
    // address; static_assert above proves the complete 0xe0 start block fits.
    result.start_grid_offset = *geometry_base;
    for (std::size_t slot = 0; slot < result.start_grid.size(); ++slot) {
        const auto xyz_offset = *geometry_base + slot * 3U * word_size;
        result.start_grid[slot].position = {
            std::bit_cast<float>(read_u32_le(payload, xyz_offset)),
            std::bit_cast<float>(read_u32_le(payload, xyz_offset + word_size)),
            std::bit_cast<float>(read_u32_le(payload, xyz_offset + 2U * word_size)),
        };
        const auto yaw_offset = *geometry_base + start_yaw_offset + slot * word_size;
        result.start_grid[slot].yaw =
            std::bit_cast<float>(read_u32_le(payload, yaw_offset));
    }
    result.opaque_prefix_record_count =
        read_u32_le(payload, *geometry_base + geometry_prefix_offset);
    result.opaque_prefix_records_offset = *geometry_base + geometry_data_offset;
    if (!range_fits(payload.size(), result.opaque_prefix_records_offset,
                    result.opaque_prefix_record_count,
                    asphalt_duell_course_opaque_prefix_record_size)) {
        return fail(AsphaltDuellCourseErrorCode::truncated_opaque_prefix_records,
                    result.opaque_prefix_records_offset);
    }

    const auto grid_dimension_offset = result.opaque_prefix_records_offset +
        static_cast<std::size_t>(result.opaque_prefix_record_count) *
            asphalt_duell_course_opaque_prefix_record_size;
    if (grid_dimension_offset > payload.size() ||
        payload.size() - grid_dimension_offset < word_size) {
        return fail(AsphaltDuellCourseErrorCode::invalid_height_grid_dimension,
                    grid_dimension_offset);
    }
    result.height_grid_dimension = read_u32_le(payload, grid_dimension_offset);
    if (result.height_grid_dimension == 0U ||
        result.height_grid_dimension > maximum_height_grid_dimension) {
        return fail(AsphaltDuellCourseErrorCode::invalid_height_grid_dimension,
                    grid_dimension_offset);
    }
    result.height_samples_offset = grid_dimension_offset + word_size;
    const auto height_sample_count = result.height_grid_dimension *
                                     result.height_grid_dimension;
    if (!range_fits(payload.size(), result.height_samples_offset,
                    height_sample_count, word_size)) {
        return fail(AsphaltDuellCourseErrorCode::truncated_height_samples,
                    result.height_samples_offset);
    }

    result.metadata_offset = result.height_samples_offset +
        static_cast<std::size_t>(height_sample_count) * word_size;
    if (result.metadata_offset > payload.size() ||
        payload.size() - result.metadata_offset < opaque_metadata_prefix_size) {
        return fail(AsphaltDuellCourseErrorCode::truncated_geometry_metadata,
                    result.metadata_offset);
    }
    for (std::size_t i = 0;
         i < asphalt_duell_course_metadata_word_count; ++i) {
        result.metadata_words[i] = read_u32_le(
            payload, result.metadata_offset + i * word_size);
    }

    result.aligned_metadata_offset = align_u32(
        result.metadata_offset + opaque_metadata_prefix_size);
    constexpr auto geometry_word_count = std::size_t{5U};
    constexpr auto geometry_word_bytes = geometry_word_count * word_size;
    if (result.aligned_metadata_offset > payload.size() ||
        payload.size() - result.aligned_metadata_offset < geometry_word_bytes) {
        return fail(AsphaltDuellCourseErrorCode::truncated_geometry_metadata,
                    result.aligned_metadata_offset);
    }
    for (std::size_t i = 0; i < geometry_word_count; ++i) {
        result.geometry_words[i] = read_u32_le(
            payload, result.aligned_metadata_offset + i * word_size);
    }

    result.vertex_count = result.geometry_words[4];
    result.vertices_offset = result.aligned_metadata_offset + geometry_word_bytes;
    constexpr std::size_t vertex_size = 3U * word_size;
    if (!range_fits(payload.size(), result.vertices_offset,
                    result.vertex_count, vertex_size)) {
        return fail(AsphaltDuellCourseErrorCode::truncated_vertices,
                    result.vertices_offset);
    }
    const auto face_count_offset = result.vertices_offset +
        static_cast<std::size_t>(result.vertex_count) * vertex_size;
    if (face_count_offset > payload.size() ||
        payload.size() - face_count_offset < word_size) {
        return fail(AsphaltDuellCourseErrorCode::truncated_face_count,
                    face_count_offset);
    }
    result.face_count = read_u32_le(payload, face_count_offset);
    result.faces_offset = face_count_offset + word_size;
    if (!range_fits(payload.size(), result.faces_offset, result.face_count,
                    asphalt_duell_course_face_record_size)) {
        return fail(AsphaltDuellCourseErrorCode::truncated_faces,
                    result.faces_offset);
    }

    const auto half_extent = result.world_half_extent();
    if (!std::isfinite(half_extent) || half_extent <= 0.0F) {
        return fail(AsphaltDuellCourseErrorCode::invalid_world_half_extent,
                    result.aligned_metadata_offset + 3U * word_size);
    }

    for (std::size_t face_index = 0; face_index < result.face_count;
         ++face_index) {
        const auto decoded_face = result.face(face_index);
        if (!decoded_face) {
            return fail(AsphaltDuellCourseErrorCode::truncated_faces,
                        result.faces_offset +
                            face_index * asphalt_duell_course_face_record_size);
        }
        for (std::size_t corner = 0; corner < 3U; ++corner) {
            const auto index = decoded_face->index_words[corner];
            if (index < 0 || static_cast<std::uint32_t>(index) >=
                                 result.vertex_count) {
                return fail(AsphaltDuellCourseErrorCode::face_index_out_of_range,
                            result.faces_offset + face_index *
                                asphalt_duell_course_face_record_size +
                                corner * sizeof(std::uint16_t));
            }
        }
    }
    return result;
}

} // namespace mcr::formats
