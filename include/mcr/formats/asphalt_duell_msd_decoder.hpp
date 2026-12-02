#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

namespace mcr::formats {

inline constexpr std::uint16_t msd_intro_width = 320U;
inline constexpr std::uint16_t msd_intro_height = 168U;

struct MsdDecodedFrame {
    std::uint16_t width{msd_intro_width};
    std::uint16_t height{msd_intro_height};
    std::vector<std::uint16_t> rgb565;
};

enum class MsdDecodeError {
    short_frame,
    frame_size_mismatch,
    invalid_tail,
    truncated_coefficients,
    coefficient_out_of_range,
    tail_out_of_range,
};

using MsdFrameDecodeResult = std::variant<MsdDecodedFrame, MsdDecodeError>;

// Decode one observed 320x168 MSD frame into RGB565. The bitstream tables,
// block transform, tail updates and YUV lookup conversion follow the pinned
// executable's mapped path. Input bounds and out-of-domain sample clamping are
// native safety policies; see the evidence note for unresolved pixel parity.
[[nodiscard]] MsdFrameDecodeResult decode_msd_intro_frame(
    std::span<const std::byte> frame);

} // namespace mcr::formats
