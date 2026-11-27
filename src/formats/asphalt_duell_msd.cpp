#include "mcr/formats/asphalt_duell_msd.hpp"

#include <algorithm>

namespace mcr::formats {
namespace {
std::uint32_t u32(std::span<const std::byte> bytes, std::size_t at) {
    return std::to_integer<std::uint32_t>(bytes[at]) |
           (std::to_integer<std::uint32_t>(bytes[at + 1]) << 8U) |
           (std::to_integer<std::uint32_t>(bytes[at + 2]) << 16U) |
           (std::to_integer<std::uint32_t>(bytes[at + 3]) << 24U);
}
} // namespace

MsdParseResult parse_msd_container(std::span<const std::byte> bytes) {
    if (bytes.size() < 40) return MsdError::short_header;
    constexpr std::array magic{std::byte{'M'}, std::byte{'S'}, std::byte{'D'}, std::byte{'0'}};
    if (!std::equal(magic.begin(), magic.end(), bytes.begin())) return MsdError::bad_magic;
    MsdContainer result;
    std::copy_n(bytes.begin(), result.header.size(), result.header.begin());
    std::size_t pos = result.header.size();
    while (pos < bytes.size()) {
        if (bytes.size() - pos < 8) return MsdError::truncated_chunk_header;
        const auto first = u32(bytes, pos);
        const auto second = u32(bytes, pos + 4);
        pos += 8;
        if (first == 0 && second == 0) {
            if (pos != bytes.size()) return MsdError::trailing_bytes;
            return result;
        }
        // Subtract before adding to prevent integer overflow on all platforms.
        if (second > bytes.size() - pos) return MsdError::truncated_chunk;
        const auto second_offset = pos;
        pos += second;
        if (first > bytes.size() - pos) return MsdError::truncated_chunk;
        const auto first_offset = pos;
        pos += first;
        result.chunks.push_back({first_offset, first, second_offset, second});
    }
    return MsdError::missing_terminator;
}

MsdFramesResult parse_msd_frames(std::span<const std::byte> payload) {
    std::vector<MsdFrame> frames;
    std::size_t pos = 0;
    while (pos < payload.size()) {
        if (payload.size() - pos < 2) return MsdFrameError::truncated_length;
        const auto length = static_cast<std::uint16_t>(
            std::to_integer<unsigned>(payload[pos]) |
            (std::to_integer<unsigned>(payload[pos + 1]) << 8U));
        if (length < 2 || length > payload.size() - pos) return MsdFrameError::invalid_length;
        frames.push_back({pos, length});
        pos += length;
    }
    return frames;
}
} // namespace mcr::formats
