#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::formats {

// Asphalt Duell run-coded alpha sprite used for the race-HUD digits and words (DAT resources
// 198..225; see formats/ASPHALT-DUELL-HUD-SPRITE.md). `coverage` holds 0..8 per pixel
// (8 = solid colour, 0 = transparent).
struct HudSprite {
    std::uint32_t width{};
    std::uint32_t height{};
    std::vector<std::uint8_t> coverage;
};

// Two header layouts exist (little-endian u32 words). Digits (198..225): `width`, `height`, one word `X` (unexplained; 356 for the
// 38x25 digit `0`, 98 for the 18x10 digit `1`), then `height + 1` offsets: the start of each row
// and finally the end of the last row; later tables are not interpreted. A row is a list of byte
// pairs `(x, v)`: `x` is the first pixel and `v = alpha << 5 | (run - 1)` with a 3-bit alpha code
// (0 = solid colour, otherwise colour weight (8 - alpha) / 8 over the background). The routine
// that draws it is `FUN_0043f760` (`0x43f760..0x43f9a0`). Banners (233..252: `Last Lap!`, `BZ:`, ...)
// use `{rows + 1, width, X, rows + 1 offsets...}` with the same row coding; the decoder tells them
// apart by the offset-table length.
[[nodiscard]] inline std::optional<HudSprite> decode_hud_sprite(std::span<const std::byte> blob) {
    auto u32 = [&](std::size_t off) -> std::uint32_t {
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i)
            v |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(blob[off + i])) << (8 * i);
        return v;
    };
    if (blob.size() < 16) return std::nullopt;
    const std::uint32_t w0 = u32(0);
    const std::uint32_t w1 = u32(4);
    // Greedy offset table from word 3: non-decreasing values that point past the table start.
    std::vector<std::uint32_t> offs;
    {
        std::uint32_t prev = 0;
        for (std::size_t k = 12; k + 4 <= blob.size(); k += 4) {
            const std::uint32_t v = u32(k);
            if (v < prev || v > blob.size() || v < k) break;
            offs.push_back(v);
            prev = v;
        }
    }
    std::uint32_t w = 0, h = 0;
    if (w1 >= 1 && w1 <= 256 && w0 >= 1 && w0 <= 256 && offs.size() >= static_cast<std::size_t>(w1) + 1U &&
        offs[0] >= 12U + 4U * (w1 + 1U)) {
        w = w0; h = w1;                        // digit layout: {width, height, X, rows...}
    } else if (w0 >= 2 && w0 <= 257 && w1 >= 1 && w1 <= 256 && offs.size() == w0) {
        w = w1; h = w0 - 1U;                   // banner layout: {rows + 1, width, X, rows...}
    } else {
        return std::nullopt;
    }
    HudSprite s;
    s.width = w;
    s.height = h;
    s.coverage.assign(static_cast<std::size_t>(w) * h, 0);
    for (std::uint32_t r = 0; r < h; ++r) {
        const std::size_t begin = offs[r];
        const std::size_t end = offs[r + 1];
        for (std::size_t k = begin; k + 1 < end; k += 2) {
            const std::uint32_t x = std::to_integer<std::uint8_t>(blob[k]);
            const std::uint32_t v = std::to_integer<std::uint8_t>(blob[k + 1]);
            const std::uint32_t alpha = v >> 5;
            const std::uint32_t run = (v & 0x1fU) + 1U;
            for (std::uint32_t t = 0; t < run; ++t) {
                if (x + t < w) s.coverage[static_cast<std::size_t>(r) * w + x + t] = static_cast<std::uint8_t>(8U - alpha);
            }
        }
    }
    return s;
}

}  // namespace mcr::formats
