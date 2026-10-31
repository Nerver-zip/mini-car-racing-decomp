#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>

namespace mcr::formats {

inline constexpr std::size_t datfile_entry_count = 425;
inline constexpr std::size_t datfile_index_size = datfile_entry_count * 8;

struct DatfileExtent {
    std::uint32_t offset{};
    std::uint32_t length{};

    friend bool operator==(const DatfileExtent&, const DatfileExtent&) = default;
};

struct DatfileIndex {
    std::array<DatfileExtent, datfile_entry_count> entries{};

    [[nodiscard]] std::optional<DatfileExtent> entry(std::size_t index) const noexcept;
};

enum class DatfileIndexErrorCode {
    index_too_small,
    archive_too_small,
    extent_before_payload,
    extent_out_of_bounds,
};

struct DatfileIndexError {
    DatfileIndexErrorCode code{};
    std::size_t entry_index{datfile_entry_count};
};

using DatfileIndexParseResult = std::variant<DatfileIndex, DatfileIndexError>;

// Decodes the observed 425-entry Asphalt Duell index at the beginning of
// datfile.dat. This validates bounds but deliberately does not require the
// payloads to be contiguous or aligned.
[[nodiscard]] DatfileIndexParseResult parse_datfile_index(
    std::span<const std::byte> index_bytes,
    std::uint64_t archive_size) noexcept;

} // namespace mcr::formats
