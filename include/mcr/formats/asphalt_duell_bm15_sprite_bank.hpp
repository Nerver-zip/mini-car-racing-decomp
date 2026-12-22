#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace mcr::formats {

// "BM15" sprite bank decoded by FUN_00401410. The bank starts with the magic,
// a 16-bit frame count at +4, a 16-bit palette count at +0xe, a palette of
// RGB555 words at +0x10, then per-frame records:
//   +0  4 x uint16: width, height, x offset, y offset
//   +8  width*height 8-bit palette indices
//   +8+wh ceil(wh/2) bytes of packed 4-bit alpha (high nibble = even x)
//
// The original converts each RGB555 palette word to the active display format
// with the component widths/masks read from the DirectDraw surface. The pinned
// capture uses RGB565, so the conversion is:
//   r5 = (src >> 10) & 31
//   g6 = (src >> 4) & 0x3e
//   b5 = src & 31
//   rgb565 = (r5 << 11) | (g6 << 5) | b5
inline constexpr std::uint32_t bm15_magic = 0x35314d42U;  // "BM15"
inline constexpr std::size_t bm15_header_size = 0x10U;

struct Bm15SpriteFrame {
    std::uint16_t width{};
    std::uint16_t height{};
    std::int16_t x_offset{};
    std::int16_t y_offset{};
    std::span<const std::byte> color_indices;
    std::span<const std::byte> alpha_nibbles;
};

struct Bm15SpriteBank {
    std::uint16_t frame_count{};
    std::vector<std::uint16_t> palette;
    std::vector<Bm15SpriteFrame> frames;
    // Where the bank starts in its resource, set by whoever looked it up.
    std::size_t offset{};
};

enum class Bm15SpriteBankErrorCode {
    too_small,
    bad_magic,
    invalid_frame,
    invalid_palette,
};

struct Bm15SpriteBankError {
    Bm15SpriteBankErrorCode code{};
    std::size_t offset{};
};

using Bm15SpriteBankParseResult =
    std::variant<Bm15SpriteBank, Bm15SpriteBankError>;

// Parses one bank starting at bytes[0].
[[nodiscard]] Bm15SpriteBankParseResult parse_bm15_sprite_bank(
    std::span<const std::byte> bytes) noexcept;

// Scans a resource for the 25-frame destruction fire bank. The selected bank
// contains the captured 74x81 frame 4 and 96x96 frame 7; this identity check
// keeps the lookup tied to the observed fire animation rather than a fixed
// byte offset inside the 1.1 MiB resource.
[[nodiscard]] std::optional<Bm15SpriteBank> find_bm15_fire_bank(
    std::span<const std::byte> resource) noexcept;

// The ten-frame collision animation observed in resource 357 at tick 795.
// The starting-lamp bank of DAT 357: two 14x13 frames anchored at (-7,-6),
// frame 0 red and frame 1 green, each an 11x11 disc.
[[nodiscard]] std::optional<Bm15SpriteBank> find_bm15_lamp_bank(
    std::span<const std::byte> resource) noexcept;

[[nodiscard]] std::optional<Bm15SpriteBank> find_bm15_spark_bank(
    std::span<const std::byte> resource) noexcept;

} // namespace mcr::formats
