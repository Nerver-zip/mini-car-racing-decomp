#include "mcr/formats/asphalt_duell_record_chain.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <variant>
#include <vector>

namespace {

using mcr::formats::AsphaltDuellRecordChainError;
using mcr::formats::AsphaltDuellRecordChainErrorCode;
using mcr::formats::AsphaltDuellRecordChainParseResult;
using mcr::formats::AsphaltDuellRecordChainView;
using mcr::formats::asphalt_duell_record_chain_header_size;
using mcr::formats::asphalt_duell_record_chain_minimum_record_size;
using mcr::formats::decode_asphalt_duell_record_chain;

void write_u32_le(std::vector<std::byte>& bytes, std::size_t offset,
                  std::uint32_t value) {
    for (std::size_t index = 0; index < 4U; ++index) {
        bytes[offset + index] = static_cast<std::byte>(
            (value >> (8U * static_cast<unsigned int>(index))) & 0xffU);
    }
}

[[nodiscard]] std::vector<std::byte> make_header(std::uint32_t count) {
    std::vector<std::byte> bytes(asphalt_duell_record_chain_header_size);
    write_u32_le(bytes, 0U, 0x12345678U);
    write_u32_le(bytes, 4U, count);
    return bytes;
}

[[nodiscard]] bool has_error(const AsphaltDuellRecordChainParseResult& result,
                             AsphaltDuellRecordChainErrorCode code,
                             std::size_t record_index = 0U) {
    const auto* error = std::get_if<AsphaltDuellRecordChainError>(&result);
    return error != nullptr && error->code == code &&
           error->record_index == record_index;
}

[[nodiscard]] std::vector<std::byte> make_valid_payload() {
    constexpr std::size_t pointer_table_size = 2U * 4U;
    constexpr std::size_t records_offset =
        asphalt_duell_record_chain_header_size + pointer_table_size;
    constexpr std::size_t first_step = 20U;
    constexpr std::size_t second_step = 24U;

    auto bytes = make_header(2U);
    bytes.resize(records_offset + first_step + second_step, std::byte{0});
    write_u32_le(bytes, 8U, 0xaabbccddU);
    write_u32_le(bytes, 12U, 0x01020304U);
    write_u32_le(bytes, records_offset + 12U,
                 static_cast<std::uint32_t>(first_step));
    write_u32_le(bytes, records_offset + first_step + 12U,
                 static_cast<std::uint32_t>(second_step));
    return bytes;
}

} // namespace

int main() {
    const auto valid_payload = make_valid_payload();
    const auto parsed = decode_asphalt_duell_record_chain(valid_payload);
    const auto* view = std::get_if<AsphaltDuellRecordChainView>(&parsed);
    if (view == nullptr || view->unknown_header_word != 0x12345678U ||
        view->record_count != 2U || view->records_offset != 16U ||
        view->consumed_size != valid_payload.size() ||
        view->serialized_pointer_slots.size() != 8U) {
        return 1;
    }
    const auto first = view->record(0U);
    const auto second = view->record(1U);
    if (!first || first->offset != 16U || first->step_bytes != 20U ||
        first->encoded.size() != 20U || !second || second->offset != 36U ||
        second->step_bytes != 24U || second->encoded.size() != 24U ||
        view->record(2U)) {
        return 2;
    }

    const auto empty_chain = make_header(0U);
    const auto empty_parsed = decode_asphalt_duell_record_chain(empty_chain);
    const auto* empty_view =
        std::get_if<AsphaltDuellRecordChainView>(&empty_parsed);
    if (empty_view == nullptr || empty_view->record_count != 0U ||
        empty_view->records_offset != asphalt_duell_record_chain_header_size) {
        return 3;
    }

    std::vector<std::byte> short_header(
        asphalt_duell_record_chain_header_size - 1U);
    if (!has_error(decode_asphalt_duell_record_chain(short_header),
                   AsphaltDuellRecordChainErrorCode::truncated_header)) {
        return 4;
    }

    const auto negative_count = make_header(std::numeric_limits<std::uint32_t>::max());
    if (!has_error(decode_asphalt_duell_record_chain(negative_count),
                   AsphaltDuellRecordChainErrorCode::count_exceeds_signed_positive_range)) {
        return 5;
    }

    const auto overflowing_table_count = make_header(0x40000000U);
    if (!has_error(decode_asphalt_duell_record_chain(overflowing_table_count),
                   AsphaltDuellRecordChainErrorCode::pointer_table_exceeds_payload)) {
        return 6;
    }

    auto truncated_slots = make_header(1U);
    if (!has_error(decode_asphalt_duell_record_chain(truncated_slots),
                   AsphaltDuellRecordChainErrorCode::pointer_table_exceeds_payload)) {
        return 7;
    }

    auto truncated_record_header = make_header(1U);
    truncated_record_header.resize(8U + 4U +
                                   asphalt_duell_record_chain_minimum_record_size - 1U);
    if (!has_error(decode_asphalt_duell_record_chain(truncated_record_header),
                   AsphaltDuellRecordChainErrorCode::truncated_record_header)) {
        return 8;
    }

    auto short_step = make_header(1U);
    short_step.resize(8U + 4U + asphalt_duell_record_chain_minimum_record_size,
                      std::byte{0});
    write_u32_le(short_step, 8U + 4U + 12U, 15U);
    if (!has_error(decode_asphalt_duell_record_chain(short_step),
                   AsphaltDuellRecordChainErrorCode::record_step_too_small)) {
        return 9;
    }

    auto out_of_bounds_step = make_header(1U);
    out_of_bounds_step.resize(8U + 4U + asphalt_duell_record_chain_minimum_record_size,
                              std::byte{0});
    write_u32_le(out_of_bounds_step, 8U + 4U + 12U, 17U);
    if (!has_error(decode_asphalt_duell_record_chain(out_of_bounds_step),
                   AsphaltDuellRecordChainErrorCode::record_step_out_of_bounds)) {
        return 10;
    }

    auto overflowing_step = make_header(1U);
    overflowing_step.resize(8U + 4U + asphalt_duell_record_chain_minimum_record_size,
                            std::byte{0});
    write_u32_le(overflowing_step, 8U + 4U + 12U,
                 std::numeric_limits<std::uint32_t>::max());
    if (!has_error(decode_asphalt_duell_record_chain(overflowing_step),
                   AsphaltDuellRecordChainErrorCode::record_step_out_of_bounds)) {
        return 11;
    }

    auto truncated_second_record = make_header(2U);
    truncated_second_record.resize(8U + 8U + 16U + 15U, std::byte{0});
    write_u32_le(truncated_second_record, 8U + 8U + 12U, 16U);
    if (!has_error(decode_asphalt_duell_record_chain(truncated_second_record),
                   AsphaltDuellRecordChainErrorCode::truncated_record_header, 1U)) {
        return 12;
    }

    auto trailing_bytes = make_header(1U);
    trailing_bytes.resize(8U + 4U + 17U, std::byte{0});
    write_u32_le(trailing_bytes, 8U + 4U + 12U, 16U);
    if (!has_error(decode_asphalt_duell_record_chain(trailing_bytes),
                   AsphaltDuellRecordChainErrorCode::trailing_bytes, 1U)) {
        return 13;
    }

    return 0;
}
