#include "mcr/formats/asphalt_duell_record_chain.hpp"

#include <limits>

namespace mcr::formats {
namespace {

[[nodiscard]] std::uint32_t read_u32_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    const auto b0 = std::to_integer<std::uint32_t>(bytes[offset]);
    const auto b1 = std::to_integer<std::uint32_t>(bytes[offset + 1U]);
    const auto b2 = std::to_integer<std::uint32_t>(bytes[offset + 2U]);
    const auto b3 = std::to_integer<std::uint32_t>(bytes[offset + 3U]);
    return b0 | (b1 << 8U) | (b2 << 16U) | (b3 << 24U);
}

} // namespace

std::optional<AsphaltDuellRecordChainRecordView>
AsphaltDuellRecordChainView::record(std::size_t index) const noexcept {
    if (index >= static_cast<std::size_t>(record_count) ||
        records_offset > encoded.size()) {
        return std::nullopt;
    }

    auto cursor = records_offset;
    for (std::size_t record_index = 0; record_index <= index; ++record_index) {
        if (cursor > encoded.size() ||
            encoded.size() - cursor < asphalt_duell_record_chain_minimum_record_size) {
            return std::nullopt;
        }

        const auto step = read_u32_le(encoded,
                                      cursor + asphalt_duell_record_chain_step_offset);
        const auto remaining = encoded.size() - cursor;
        if (step < asphalt_duell_record_chain_minimum_record_size ||
            static_cast<std::uint64_t>(step) > remaining) {
            return std::nullopt;
        }

        if (record_index == index) {
            const auto step_size = static_cast<std::size_t>(step);
            return AsphaltDuellRecordChainRecordView{
                cursor, step, encoded.subspan(cursor, step_size)};
        }
        cursor += static_cast<std::size_t>(step);
    }
    return std::nullopt;
}

AsphaltDuellRecordChainParseResult decode_asphalt_duell_record_chain(
    std::span<const std::byte> payload) noexcept {
    if (payload.size() < asphalt_duell_record_chain_header_size) {
        return AsphaltDuellRecordChainError{
            AsphaltDuellRecordChainErrorCode::truncated_header, payload.size()};
    }

    const auto count = read_u32_le(payload, 4U);
    if (count > static_cast<std::uint32_t>(
                    std::numeric_limits<std::int32_t>::max())) {
        return AsphaltDuellRecordChainError{
            AsphaltDuellRecordChainErrorCode::count_exceeds_signed_positive_range,
            4U};
    }

    const auto remaining_after_header =
        payload.size() - asphalt_duell_record_chain_header_size;
    const auto available_slots =
        remaining_after_header / asphalt_duell_record_chain_slot_size;
    if (static_cast<std::uint64_t>(count) > available_slots) {
        return AsphaltDuellRecordChainError{
            AsphaltDuellRecordChainErrorCode::pointer_table_exceeds_payload, 4U};
    }

    const auto slot_bytes = static_cast<std::size_t>(count) *
                            asphalt_duell_record_chain_slot_size;
    const auto records_offset =
        asphalt_duell_record_chain_header_size + slot_bytes;
    auto cursor = records_offset;
    const auto record_count = static_cast<std::size_t>(count);

    for (std::size_t record_index = 0; record_index < record_count;
         ++record_index) {
        if (cursor > payload.size() ||
            payload.size() - cursor < asphalt_duell_record_chain_minimum_record_size) {
            return AsphaltDuellRecordChainError{
                AsphaltDuellRecordChainErrorCode::truncated_record_header,
                cursor, record_index};
        }

        const auto step = read_u32_le(
            payload, cursor + asphalt_duell_record_chain_step_offset);
        const auto remaining = payload.size() - cursor;
        if (step < asphalt_duell_record_chain_minimum_record_size) {
            return AsphaltDuellRecordChainError{
                AsphaltDuellRecordChainErrorCode::record_step_too_small,
                cursor + asphalt_duell_record_chain_step_offset, record_index};
        }
        if (static_cast<std::uint64_t>(step) > remaining) {
            return AsphaltDuellRecordChainError{
                AsphaltDuellRecordChainErrorCode::record_step_out_of_bounds,
                cursor + asphalt_duell_record_chain_step_offset, record_index};
        }

        cursor += static_cast<std::size_t>(step);
    }

    if (cursor != payload.size()) {
        return AsphaltDuellRecordChainError{
            AsphaltDuellRecordChainErrorCode::trailing_bytes, cursor,
            record_count};
    }

    return AsphaltDuellRecordChainView{
        payload,
        payload.subspan(asphalt_duell_record_chain_header_size, slot_bytes),
        read_u32_le(payload, 0U),
        count,
        records_offset,
        cursor,
    };
}

} // namespace mcr::formats
