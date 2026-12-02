#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

namespace mcr::formats {

// The payload semantics and playback decoder remain unrecovered. Offsets are
// relative to the supplied archive entry; the caller owns its bytes.
struct MsdChunk {
    std::size_t first_offset{};
    std::uint32_t first_size{};
    std::size_t second_offset{};
    std::uint32_t second_size{};
};

struct MsdContainer {
    std::array<std::byte, 40> header{};
    std::vector<MsdChunk> chunks;
};

enum class MsdError { short_header, bad_magic, truncated_chunk_header,
                      truncated_chunk, missing_terminator, trailing_bytes };
using MsdParseResult = std::variant<MsdContainer, MsdError>;

// Bounded inspection of the observed MSD0 record framing. Requiring the zero
// terminator and exact end is a native validation policy, not an original
// error-handling claim. No media is decoded or copied.
[[nodiscard]] MsdParseResult parse_msd_container(std::span<const std::byte> bytes);

struct MsdFrame {
    std::size_t offset{}; // relative to the first payload passed to the parser
    std::uint16_t size{}; // includes the two-byte length word
};
enum class MsdFrameError { truncated_length, invalid_length };
using MsdFramesResult = std::variant<std::vector<MsdFrame>, MsdFrameError>;

// Inspect the observed length-prefixed frame records in a first payload.
// The checks are native safety policy; original malformed-input behavior is
// not established. Frame contents are not decoded.
[[nodiscard]] MsdFramesResult parse_msd_frames(std::span<const std::byte> payload);

} // namespace mcr::formats
