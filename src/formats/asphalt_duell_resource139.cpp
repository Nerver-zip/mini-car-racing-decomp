#include "mcr/formats/asphalt_duell_resource139.hpp"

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
    const auto b0 = std::to_integer<std::uint16_t>(bytes[offset]);
    const auto b1 = std::to_integer<std::uint16_t>(bytes[offset + 1]);
    return static_cast<std::uint16_t>(b0 | (b1 << 8U));
}

} // namespace

std::optional<Resource139RowView> Resource139View::row(
    std::size_t group_index, std::size_t row_index) const noexcept {
    if (group_index >= resource139_group_count ||
        row_index >= resource139_rows_per_group) {
        return std::nullopt;
    }
    return rows[group_index * resource139_rows_per_group + row_index];
}

std::optional<Resource139RecordView> Resource139View::record(
    std::size_t group_index, std::size_t row_index,
    std::size_t record_index) const noexcept {
    const auto row_view = row(group_index, row_index);
    if (!row_view || record_index >= row_view->record_count) {
        return std::nullopt;
    }

    if (row_view->first_record_offset > encoded.size()) {
        return std::nullopt;
    }
    const auto remaining = encoded.size() - row_view->first_record_offset;
    if (record_index >= remaining / 3U) {
        return std::nullopt;
    }
    const auto record_offset =
        row_view->first_record_offset + record_index * 3U;
    return Resource139RecordView{
        std::to_integer<std::uint8_t>(encoded[record_offset]),
        read_u16_le(encoded, record_offset + 1U),
    };
}

Resource139ParseResult decode_asphalt_duell_resource139(
    std::span<const std::byte> payload) noexcept {
    if (payload.size() < resource139_header_size) {
        return Resource139Error{Resource139ErrorCode::truncated_header,
                                payload.size()};
    }

    Resource139View result;
    result.encoded = payload;
    for (std::size_t i = 0; i < resource139_header_word_count; ++i) {
        result.header_words[i] = read_u32_le(payload, i * sizeof(std::uint32_t));
    }

    if (result.header_words[0] != resource139_group_count) {
        return Resource139Error{Resource139ErrorCode::unexpected_group_count, 0};
    }
    if (result.header_words[2] != resource139_rows_per_group) {
        return Resource139Error{Resource139ErrorCode::unexpected_row_count,
                                2U * sizeof(std::uint32_t)};
    }

    constexpr auto row_data_offset =
        resource139_header_size + resource139_group_slots_size;
    if (payload.size() < row_data_offset) {
        return Resource139Error{Resource139ErrorCode::truncated_group_slots,
                                payload.size()};
    }
    for (std::size_t i = 0; i < resource139_group_slot_count; ++i) {
        result.group_slot_words[i] =
            read_u32_le(payload, resource139_header_size + i * sizeof(std::uint32_t));
    }

    auto cursor = row_data_offset;
    for (std::size_t group = 0; group < resource139_group_count; ++group) {
        for (std::size_t row_index = 0;
             row_index < resource139_rows_per_group; ++row_index) {
            if (cursor >= payload.size()) {
                return Resource139Error{Resource139ErrorCode::truncated_row_count,
                                        cursor, group, row_index};
            }

            const auto count = std::to_integer<std::uint8_t>(payload[cursor]);
            ++cursor;
            const auto remaining = payload.size() - cursor;
            const auto record_bytes = static_cast<std::size_t>(count) * 3U;
            if (record_bytes > remaining) {
                return Resource139Error{Resource139ErrorCode::truncated_records,
                                        cursor, group, row_index};
            }

            result.rows[group * resource139_rows_per_group + row_index] =
                Resource139RowView{count, cursor};
            cursor += record_bytes;
        }
    }

    if (cursor != payload.size()) {
        return Resource139Error{Resource139ErrorCode::trailing_bytes, cursor};
    }
    result.encoded_size = cursor;
    return result;
}

} // namespace mcr::formats
