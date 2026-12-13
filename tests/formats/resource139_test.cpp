#include "mcr/formats/asphalt_duell_resource139.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

namespace {

using mcr::formats::Resource139Error;
using mcr::formats::Resource139ErrorCode;
using mcr::formats::Resource139ParseResult;
using mcr::formats::Resource139View;
using mcr::formats::decode_asphalt_duell_resource139;
using mcr::formats::resource139_group_slots_size;
using mcr::formats::resource139_header_size;
using mcr::formats::resource139_row_count;

void write_u32_le(std::vector<std::byte>& bytes, std::size_t offset,
                  std::uint32_t value) {
    for (std::size_t index = 0; index < 4; ++index) {
        bytes[offset + index] =
            static_cast<std::byte>((value >> (8U * index)) & 0xffU);
    }
}

[[nodiscard]] std::vector<std::byte> make_header(
    std::uint32_t groups = 16, std::uint32_t row_count_field = 32) {
    std::vector<std::byte> bytes(resource139_header_size);
    write_u32_le(bytes, 0, groups);
    write_u32_le(bytes, 4, 32);
    write_u32_le(bytes, 8, row_count_field);
    write_u32_le(bytes, 12, 0);
    write_u32_le(bytes, 16, 0);
    write_u32_le(bytes, 20, 10);
    return bytes;
}

[[nodiscard]] std::vector<std::byte> make_valid_payload() {
    auto bytes = make_header();
    bytes.resize(resource139_header_size + resource139_group_slots_size,
                 std::byte{0});

    for (std::size_t row = 0; row < resource139_row_count; ++row) {
        const auto count = static_cast<std::uint8_t>(row % 3);
        bytes.push_back(static_cast<std::byte>(count));
        for (std::size_t record = 0; record < count; ++record) {
            bytes.push_back(static_cast<std::byte>((row + record) & 0xffU));
            bytes.push_back(std::byte{0xef});
            bytes.push_back(std::byte{0x7b});
        }
    }
    return bytes;
}

[[nodiscard]] bool has_error(const Resource139ParseResult& result,
                             Resource139ErrorCode code,
                             std::size_t group = 16,
                             std::size_t row = 32) {
    const auto* error = std::get_if<Resource139Error>(&result);
    return error != nullptr && error->code == code &&
           error->group_index == group && error->row_index == row;
}

} // namespace

int main() {
    const auto valid_payload = make_valid_payload();
    const auto parsed = decode_asphalt_duell_resource139(valid_payload);
    const auto* view = std::get_if<Resource139View>(&parsed);
    if (view == nullptr || view->encoded_size != valid_payload.size() ||
        view->rows.size() != resource139_row_count ||
        view->header_words[0] != 16 || view->header_words[2] != 32) {
        return 1;
    }
    const auto empty_row = view->row(0, 0);
    const auto one_record_row = view->row(0, 1);
    const auto two_record_row = view->row(0, 2);
    if (!empty_row || empty_row->record_count != 0 ||
        !one_record_row || one_record_row->record_count != 1 ||
        !two_record_row || two_record_row->record_count != 2) {
        return 2;
    }
    const auto first_record = view->record(0, 1, 0);
    const auto second_record = view->record(0, 2, 1);
    if (!first_record || first_record->opaque_byte != 1 ||
        first_record->source_rgb565 != 0x7bef ||
        !second_record || second_record->opaque_byte != 3 ||
        second_record->source_rgb565 != 0x7bef) {
        return 3;
    }
    if (view->row(16, 0) || view->row(0, 32) ||
        view->record(0, 0, 0) || view->record(0, 1, 1)) {
        return 4;
    }

    auto invalid_view = *view;
    invalid_view.rows[1].first_record_offset = invalid_view.encoded.size();
    if (invalid_view.record(0, 1, 0)) {
        return 5;
    }

    std::vector<std::byte> short_header(resource139_header_size - 1);
    if (!has_error(decode_asphalt_duell_resource139(short_header),
                   Resource139ErrorCode::truncated_header)) {
        return 6;
    }

    auto bad_group_count = make_header(15, 32);
    if (!has_error(decode_asphalt_duell_resource139(bad_group_count),
                   Resource139ErrorCode::unexpected_group_count)) {
        return 7;
    }

    auto bad_row_count = make_header(16, 31);
    if (!has_error(decode_asphalt_duell_resource139(bad_row_count),
                   Resource139ErrorCode::unexpected_row_count)) {
        return 8;
    }

    auto truncated_slots = make_header();
    truncated_slots.resize(resource139_header_size +
                           resource139_group_slots_size - 1);
    if (!has_error(decode_asphalt_duell_resource139(truncated_slots),
                   Resource139ErrorCode::truncated_group_slots)) {
        return 9;
    }

    std::vector<std::byte> truncated_row_count(
        resource139_header_size + resource139_group_slots_size +
        resource139_row_count - 1);
    const auto empty_header = make_header();
    std::copy(empty_header.begin(), empty_header.end(), truncated_row_count.begin());
    if (!has_error(decode_asphalt_duell_resource139(truncated_row_count),
                   Resource139ErrorCode::truncated_row_count, 15, 31)) {
        return 10;
    }

    auto truncated_records = make_header();
    truncated_records.resize(resource139_header_size +
                             resource139_group_slots_size);
    truncated_records.push_back(std::byte{1});
    if (!has_error(decode_asphalt_duell_resource139(truncated_records),
                   Resource139ErrorCode::truncated_records, 0, 0)) {
        return 11;
    }

    auto large_count_truncated = make_header();
    large_count_truncated.resize(resource139_header_size +
                                 resource139_group_slots_size);
    large_count_truncated.push_back(std::byte{0xff});
    if (!has_error(decode_asphalt_duell_resource139(large_count_truncated),
                   Resource139ErrorCode::truncated_records, 0, 0)) {
        return 12;
    }

    auto trailing_bytes = valid_payload;
    trailing_bytes.push_back(std::byte{0});
    if (!has_error(decode_asphalt_duell_resource139(trailing_bytes),
                   Resource139ErrorCode::trailing_bytes)) {
        return 13;
    }

    return 0;
}
