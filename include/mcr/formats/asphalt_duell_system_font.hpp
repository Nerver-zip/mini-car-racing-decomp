#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::formats {

// Asphalt Duell system bitmap font (PE resource type `GDATA`, names `CGSYSTEMFONT6` /
// `CGSYSTEMFONT8`), see formats/ASPHALT-DUELL-SYSTEM-FONT.md. 4-bit antialiased glyphs.
struct SystemFontGlyph {
    std::uint32_t width{};
    std::uint32_t spacing{};  // added after the bitmap width when advancing
    std::uint32_t height{};
    std::uint32_t y_offset{};
    std::uint32_t data_offset{};  // into `SystemFont::pixels` (in pixels, nibble units)
};

struct SystemFont {
    std::uint32_t line_height{};  // header word 1
    std::array<SystemFontGlyph, 256> glyphs{};
    std::vector<std::uint8_t> pixels;  // one 0..15 coverage value per pixel

    // Coverage 0..15 of pixel (x, y) of glyph `c`; 0 outside the glyph box.
    [[nodiscard]] std::uint8_t coverage(unsigned char c, std::uint32_t x, std::uint32_t y) const noexcept {
        const auto& g = glyphs[c];
        if (x >= g.width || y >= g.height) return 0;
        const std::size_t i = static_cast<std::size_t>(g.data_offset) + y * g.width + x;
        return i < pixels.size() ? pixels[i] : 0;
    }
};

// Header: 5 little-endian u32 {20 (table offset), 14, 12, 11, 4 (format tag)}, then 256 glyph
// records of 5 u32 {width, spacing, height, y_offset, data_offset+5120}, then packed nibbles
// (high nibble first) of width*height pixels per glyph. Returns nullopt on any inconsistency.
[[nodiscard]] inline std::optional<SystemFont> decode_system_font(std::span<const std::byte> blob) {
    auto u32 = [&](std::size_t off) -> std::uint32_t {
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(blob[off + i])) << (8 * i);
        return v;
    };
    constexpr std::size_t kHeader = 20, kRecord = 20, kGlyphs = 256;
    constexpr std::uint32_t kDataBias = 5120;  // 256 * 20: data offsets are relative to the table start
    if (blob.size() < kHeader + kGlyphs * kRecord) return std::nullopt;
    if (u32(0) != kHeader || u32(16) != 4U) return std::nullopt;
    SystemFont font;
    font.line_height = u32(4);
    const std::size_t data_start = kHeader + kGlyphs * kRecord;
    const std::size_t nibble_count = (blob.size() - data_start) * 2;
    font.pixels.assign(nibble_count, 0);
    for (std::size_t i = 0; i < nibble_count; ++i) {
        const auto b = std::to_integer<std::uint8_t>(blob[data_start + i / 2]);
        font.pixels[i] = (i % 2 == 0) ? static_cast<std::uint8_t>(b >> 4) : static_cast<std::uint8_t>(b & 15U);
    }
    for (std::size_t c = 0; c < kGlyphs; ++c) {
        const std::size_t o = kHeader + c * kRecord;
        SystemFontGlyph g{u32(o), u32(o + 4), u32(o + 8), u32(o + 12), u32(o + 16)};
        if (g.width == 0 || g.height == 0) {
            g.data_offset = 0;  // empty glyph: only the advance width is meaningful
        } else {
            if (g.data_offset < kDataBias) return std::nullopt;
            g.data_offset = (g.data_offset - kDataBias) * 2U;  // bytes -> nibbles
            if (static_cast<std::size_t>(g.data_offset) + static_cast<std::size_t>(g.width) * g.height > nibble_count) {
                return std::nullopt;
            }
        }
        font.glyphs[c] = g;
    }
    return font;
}

}  // namespace mcr::formats
