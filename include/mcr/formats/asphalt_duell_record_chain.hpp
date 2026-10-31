#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>

namespace mcr::formats {

inline constexpr std::size_t asphalt_duell_record_chain_header_size = 8;
inline constexpr std::size_t asphalt_duell_record_chain_slot_size = 4;
inline constexpr std::size_t asphalt_duell_record_chain_step_offset = 12;
inline constexpr std::size_t asphalt_duell_record_chain_minimum_record_size = 16;

struct AsphaltDuellRecordChainRecordView {
    std::size_t offset{};
    std::uint32_t step_bytes{};
    std::span<const std::byte> encoded;
};

struct AsphaltDuellRecordChainView {
    // These spans borrow the payload. Keep it alive and unchanged while using
    // the view. Serialized slot bytes are preserved but never rebased here.
    std::span<const std::byte> encoded;
    std::span<const std::byte> serialized_pointer_slots;
    std::uint32_t unknown_header_word{};
    std::uint32_t record_count{};
    std::size_t records_offset{};
    std::size_t consumed_size{};

    [[nodiscard]] std::optional<AsphaltDuellRecordChainRecordView> record(
        std::size_t index) const noexcept;
};

enum class AsphaltDuellRecordChainErrorCode {
    truncated_header,
    count_exceeds_signed_positive_range,
    pointer_table_exceeds_payload,
    truncated_record_header,
    record_step_too_small,
    record_step_out_of_bounds,
    trailing_bytes,
};

struct AsphaltDuellRecordChainError {
    AsphaltDuellRecordChainErrorCode code{};
    std::size_t offset{};
    std::size_t record_index{};
};

using AsphaltDuellRecordChainParseResult =
    std::variant<AsphaltDuellRecordChainView, AsphaltDuellRecordChainError>;

// Parses the observed Asphalt Duell variable-step record chain without
// interpreting records or converting serialized values into native pointers.
[[nodiscard]] AsphaltDuellRecordChainParseResult
decode_asphalt_duell_record_chain(std::span<const std::byte> payload) noexcept;

} // namespace mcr::formats
