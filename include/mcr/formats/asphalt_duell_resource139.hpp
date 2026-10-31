#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>

namespace mcr::formats {

inline constexpr std::size_t resource139_group_count = 16;
inline constexpr std::size_t resource139_rows_per_group = 32;
inline constexpr std::size_t resource139_header_word_count = 6;
inline constexpr std::size_t resource139_group_slot_count = 16;
inline constexpr std::size_t resource139_header_size =
    resource139_header_word_count * sizeof(std::uint32_t);
inline constexpr std::size_t resource139_group_slots_size =
    resource139_group_slot_count * sizeof(std::uint32_t);
inline constexpr std::size_t resource139_row_count =
    resource139_group_count * resource139_rows_per_group;

struct Resource139RowView {
    std::uint8_t record_count{};
    std::size_t first_record_offset{};
};

struct Resource139RecordView {
    std::uint8_t opaque_byte{};
    std::uint16_t source_rgb565{};

    friend bool operator==(const Resource139RecordView&,
                           const Resource139RecordView&) = default;
};

struct Resource139View {
    // Borrows the input storage; keep the payload alive while using this view.
    std::span<const std::byte> encoded;
    std::array<std::uint32_t, resource139_header_word_count> header_words{};
    std::array<std::uint32_t, resource139_group_slot_count> group_slot_words{};
    std::array<Resource139RowView, resource139_row_count> rows{};
    std::size_t encoded_size{};

    [[nodiscard]] std::optional<Resource139RowView> row(
        std::size_t group_index, std::size_t row_index) const noexcept;
    [[nodiscard]] std::optional<Resource139RecordView> record(
        std::size_t group_index, std::size_t row_index,
        std::size_t record_index) const noexcept;
};

enum class Resource139ErrorCode {
    truncated_header,
    unexpected_group_count,
    unexpected_row_count,
    truncated_group_slots,
    truncated_row_count,
    truncated_records,
    trailing_bytes,
};

struct Resource139Error {
    Resource139ErrorCode code{};
    std::size_t offset{};
    std::size_t group_index{resource139_group_count};
    std::size_t row_index{resource139_rows_per_group};
};

using Resource139ParseResult = std::variant<Resource139View, Resource139Error>;

// Decodes the observed single-record Asphalt Duell resource-139 structure.
// The non-color byte in each three-byte record and all six header words are
// preserved without assigning meanings the original parser does not expose.
[[nodiscard]] Resource139ParseResult decode_asphalt_duell_resource139(
    std::span<const std::byte> payload) noexcept;

} // namespace mcr::formats
