#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::formats {

// Asphalt Duell run-coded alpha sprite used for the race-HUD digits, labels
// and banners (DAT resources 198..252; see formats/ASPHALT-DUELL-HUD-SPRITE.md).
// `coverage` holds 0..8 per pixel (8 = solid colour, 0 = transparent).
//
// Header (little-endian u32 words): `rows + 1`, `width`, one word `X`
// (unexplained, preserved in the loader), then `rows + 1` row offsets; the
// last offset ends the final row. `height == rows == word0 - 1`.
// Evidence: the prepared runtime struct for resource 198 packs the header as
// `{38, 25}` and its row table has 38 entries, while the original full frame
// shows a 23 x 36 glyph; resource 218 (`LAP`) is `{18, 31}` and appears as a
// 29 x 17 glyph. The previous decoder swapped these and produced 38 x 25 and
// 18 x 31.
//
// Each row is a list of byte pairs `(x, v)`: `x` is the first pixel and
// `v = alpha << 5 | (run - 1)` with a 3-bit alpha code
// (0 = solid colour, otherwise colour weight (8 - alpha) / 8 over the background).
// The routine that draws it is `FUN_0043f760` (`0x43f760..0x43f9a0`).
struct HudSprite {
    std::uint32_t width{};
    std::uint32_t height{};
    std::vector<std::uint8_t> coverage;
};

[[nodiscard]] inline std::optional<HudSprite> decode_hud_sprite(std::span<const std::byte> blob) {
    auto u32 = [&](std::size_t off) -> std::uint32_t {
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i)
            v |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(blob[off + i])) << (8 * i);
        return v;
    };
    if (blob.size() < 16) return std::nullopt;
    const std::uint32_t rows_plus_one = u32(0);
    const std::uint32_t width = u32(4);
    if (rows_plus_one < 2U || rows_plus_one > 257U || width < 1U || width > 256U) {
        return std::nullopt;
    }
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
    if (offs.size() != static_cast<std::size_t>(rows_plus_one)) return std::nullopt;
    const std::uint32_t height = rows_plus_one - 1U;
    HudSprite s;
    s.width = width;
    s.height = height;
    s.coverage.assign(static_cast<std::size_t>(width) * height, 0);
    for (std::uint32_t r = 0; r < height; ++r) {
        const std::size_t begin = offs[r];
        const std::size_t end = offs[r + 1U];
        for (std::size_t k = begin; k + 1 < end; k += 2) {
            const std::uint32_t x = std::to_integer<std::uint8_t>(blob[k]);
            const std::uint32_t v = std::to_integer<std::uint8_t>(blob[k + 1]);
            const std::uint32_t alpha = v >> 5;
            const std::uint32_t run = (v & 0x1fU) + 1U;
            for (std::uint32_t t = 0; t < run; ++t) {
                if (x + t < width) s.coverage[static_cast<std::size_t>(r) * width + x + t] = static_cast<std::uint8_t>(8U - alpha);
            }
        }
    }
    return s;
}

}  // namespace mcr::formats
