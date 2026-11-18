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

// File layout (little-endian u32 words): `width`, `height`, one word `X` (unexplained; 356 for the
// 38x25 digit `0`, 98 for the 18x10 digit `1`), then `height + 1` offsets: the start of each row
// and finally the end of the last row; later tables are not interpreted. A row is a list of byte
// pairs `(x, v)`: `x` is the first pixel and `v = alpha << 5 | (run - 1)` with a 3-bit alpha code
// (0 = solid colour, otherwise colour weight (8 - alpha) / 8 over the background). The routine
// that draws it is `FUN_0043f760` (`0x43f760..0x43f9a0`).
[[nodiscard]] inline std::optional<HudSprite> decode_hud_sprite(std::span<const std::byte> blob) {
    auto u32 = [&](std::size_t off) -> std::uint32_t {
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i)
            v |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(blob[off + i])) << (8 * i);
        return v;
    };
    if (blob.size() < 8) return std::nullopt;
    const std::uint32_t w = u32(0);
    const std::uint32_t h = u32(4);
    if (w == 0 || h == 0 || w > 256 || h > 256) return std::nullopt;
    const std::size_t table = 12 + static_cast<std::size_t>(h) * 4 + 4;
    if (blob.size() < table) return std::nullopt;
    std::vector<std::uint32_t> rows(static_cast<std::size_t>(h) + 1U);
    for (std::uint32_t r = 0; r <= h; ++r) {
        rows[r] = u32(12 + static_cast<std::size_t>(r) * 4);
        if (rows[r] < table - 4 || rows[r] > blob.size()) return std::nullopt;
        if (r > 0 && rows[r] < rows[r - 1]) return std::nullopt;
    }
    HudSprite s;
    s.width = w;
    s.height = h;
    s.coverage.assign(static_cast<std::size_t>(w) * h, 0);
    for (std::uint32_t r = 0; r < h; ++r) {
        const std::size_t begin = rows[r];
        const std::size_t end = rows[r + 1];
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
