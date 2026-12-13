#include "mcr/formats/datfile_index.hpp"

#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

namespace {

using mcr::formats::DatfileExtent;
using mcr::formats::DatfileIndex;
using mcr::formats::DatfileIndexError;
using mcr::formats::DatfileIndexErrorCode;
using mcr::formats::DatfileIndexParseResult;
using mcr::formats::datfile_entry_count;
using mcr::formats::datfile_index_size;
using mcr::formats::parse_datfile_index;

void write_u32_le(std::vector<std::byte>& bytes, std::size_t offset,
                  std::uint32_t value) {
    for (std::size_t i = 0; i < 4; ++i) {
        bytes[offset + i] = static_cast<std::byte>((value >> (8U * i)) & 0xffU);
    }
}

std::vector<std::byte> make_valid_index() {
    std::vector<std::byte> bytes(datfile_index_size);
    for (std::size_t i = 0; i < datfile_entry_count; ++i) {
        const auto offset = static_cast<std::uint32_t>(datfile_index_size + i * 4);
        write_u32_le(bytes, i * 8, offset);
        write_u32_le(bytes, i * 8 + 4, 4);
    }
    return bytes;
}

bool has_error(const DatfileIndexParseResult& result, DatfileIndexErrorCode code,
               std::size_t entry_index = datfile_entry_count) {
    const auto* error = std::get_if<DatfileIndexError>(&result);
    return error != nullptr && error->code == code && error->entry_index == entry_index;
}

} // namespace

int main() {
    const auto valid_bytes = make_valid_index();
    const auto valid = parse_datfile_index(valid_bytes, datfile_index_size + 4 * datfile_entry_count);
    const auto* index = std::get_if<DatfileIndex>(&valid);
    if (index == nullptr) {
        return 1;
    }
    const auto first = index->entry(0);
    const auto last = index->entry(datfile_entry_count - 1);
    if (!first || *first != DatfileExtent{static_cast<std::uint32_t>(datfile_index_size), 4} ||
        !last || last->offset != datfile_index_size + 4 * (datfile_entry_count - 1) ||
        last->length != 4 || index->entry(datfile_entry_count)) {
        return 2;
    }

    auto little_endian_bytes = make_valid_index();
    constexpr std::size_t selected = 7;
    constexpr std::uint32_t expected_offset = 0x12345678;
    constexpr std::uint32_t expected_length = 0x01020304;
    write_u32_le(little_endian_bytes, selected * 8, expected_offset);
    write_u32_le(little_endian_bytes, selected * 8 + 4, expected_length);
    const auto little_endian = parse_datfile_index(
        little_endian_bytes,
        static_cast<std::uint64_t>(expected_offset) + expected_length);
    const auto* decoded = std::get_if<DatfileIndex>(&little_endian);
    if (decoded == nullptr ||
        decoded->entry(selected) != std::optional<DatfileExtent>{{expected_offset, expected_length}}) {
        return 3;
    }

    auto short_index = valid_bytes;
    short_index.resize(datfile_index_size - 1);
    if (!has_error(parse_datfile_index(short_index, 5100),
                   DatfileIndexErrorCode::index_too_small)) {
        return 4;
    }
    if (!has_error(parse_datfile_index(valid_bytes, datfile_index_size - 1),
                   DatfileIndexErrorCode::archive_too_small)) {
        return 5;
    }

    auto before_payload = make_valid_index();
    write_u32_le(before_payload, 9 * 8, static_cast<std::uint32_t>(datfile_index_size - 1));
    if (!has_error(parse_datfile_index(before_payload, 5100),
                   DatfileIndexErrorCode::extent_before_payload, 9)) {
        return 6;
    }

    auto exceeds_archive = make_valid_index();
    write_u32_le(exceeds_archive, 9 * 8, 5100);
    write_u32_le(exceeds_archive, 9 * 8 + 4, 1);
    if (!has_error(parse_datfile_index(exceeds_archive, 5100),
                   DatfileIndexErrorCode::extent_out_of_bounds, 9)) {
        return 7;
    }

    auto widened_end = make_valid_index();
    write_u32_le(widened_end, 9 * 8, 0xfffffff0U);
    write_u32_le(widened_end, 9 * 8 + 4, 0x30U);
    if (!has_error(parse_datfile_index(widened_end, 0xffffffffULL),
                   DatfileIndexErrorCode::extent_out_of_bounds, 9)) {
        return 8;
    }

    auto empty_extent = make_valid_index();
    write_u32_le(empty_extent, 9 * 8, 5100);
    write_u32_le(empty_extent, 9 * 8 + 4, 0);
    if (!std::holds_alternative<DatfileIndex>(parse_datfile_index(empty_extent, 5100))) {
        return 9;
    }

    return 0;
}
