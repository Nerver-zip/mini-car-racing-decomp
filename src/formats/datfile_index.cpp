#include "mcr/formats/datfile_index.hpp"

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

} // namespace

std::optional<DatfileExtent> DatfileIndex::entry(std::size_t index) const noexcept {
    if (index >= entries.size()) {
        return std::nullopt;
    }
    return entries[index];
}

DatfileIndexParseResult parse_datfile_index(std::span<const std::byte> index_bytes,
                                            std::uint64_t archive_size) noexcept {
    if (index_bytes.size() < datfile_index_size) {
        return DatfileIndexError{DatfileIndexErrorCode::index_too_small,
                                 datfile_entry_count};
    }
    if (archive_size < datfile_index_size) {
        return DatfileIndexError{DatfileIndexErrorCode::archive_too_small,
                                 datfile_entry_count};
    }

    DatfileIndex index;
    for (std::size_t i = 0; i < datfile_entry_count; ++i) {
        const auto pair_offset = i * 8;
        const auto offset = read_u32_le(index_bytes, pair_offset);
        const auto length = read_u32_le(index_bytes, pair_offset + 4);

        if (offset < datfile_index_size) {
            return DatfileIndexError{DatfileIndexErrorCode::extent_before_payload, i};
        }

        const auto end = static_cast<std::uint64_t>(offset) +
                         static_cast<std::uint64_t>(length);
        if (end > archive_size) {
            return DatfileIndexError{DatfileIndexErrorCode::extent_out_of_bounds, i};
        }

        index.entries[i] = DatfileExtent{offset, length};
    }

    return index;
}

} // namespace mcr::formats
