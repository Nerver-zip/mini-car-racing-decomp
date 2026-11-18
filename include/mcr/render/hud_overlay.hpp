#pragma once

#include "mcr/formats/asphalt_duell_minimap.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace mcr::render {

// Native approximation of the original in-race HUD (layout observed in an
// original full-screen race screenshot: "LAP n" top-left, track-outline minimap
// below it, "BZ: mm:ss:cc" best time and the running time "mm:ss:cc" top-right).
// The original draws these with its own italic bitmap font; these 5x7 glyphs are
// a placeholder, so only positions/contents, not glyph shapes, are comparable.
[[nodiscard]] constexpr std::array<std::uint8_t, 7U> hud_glyph(char c) noexcept {
    switch (c) {
    case '0': return {0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e};
    case '1': return {0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e};
    case '2': return {0x0e, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1f};
    case '3': return {0x1f, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0e};
    case '4': return {0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02};
    case '5': return {0x1f, 0x10, 0x1e, 0x01, 0x01, 0x11, 0x0e};
    case '6': return {0x06, 0x08, 0x10, 0x1e, 0x11, 0x11, 0x0e};
    case '7': return {0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08};
    case '8': return {0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e};
    case '9': return {0x0e, 0x11, 0x11, 0x0f, 0x01, 0x02, 0x0c};
    case ':': return {0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00};
    case 'L': return {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f};
    case 'A': return {0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11};
    case 'P': return {0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10, 0x10};
    case 'B': return {0x1e, 0x11, 0x11, 0x1e, 0x11, 0x11, 0x1e};
    case 'Z': return {0x1f, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1f};
    default: return {0, 0, 0, 0, 0, 0, 0};
    }
}

[[nodiscard]] constexpr std::uint16_t hud_rgb565(std::uint8_t r, std::uint8_t g,
                                                 std::uint8_t b) noexcept {
    return static_cast<std::uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

inline void hud_put(std::vector<std::uint16_t>& pixels, std::size_t width,
                    std::size_t height, long x, long y, std::uint16_t color) {
    if (x < 0 || y < 0 || static_cast<std::size_t>(x) >= width ||
        static_cast<std::size_t>(y) >= height) {
        return;
    }
    pixels[static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)] = color;
}

// Draws `text` with a 1-pixel dark shadow; returns the x after the last glyph.
inline long hud_draw_text(std::vector<std::uint16_t>& pixels, std::size_t width,
                          std::size_t height, long x, long y, int scale,
                          std::string_view text, std::uint16_t color) {
    const std::uint16_t shadow = hud_rgb565(0, 0, 0);
    for (const char c : text) {
        const auto glyph = hud_glyph(c);
        for (int pass = 0; pass < 2; ++pass) {
            const long ox = pass == 0 ? 1 : 0;
            const long oy = pass == 0 ? 1 : 0;
            for (int row = 0; row < 7; ++row) {
                for (int col = 0; col < 5; ++col) {
                    if ((glyph[static_cast<std::size_t>(row)] >> (4 - col)) & 1U) {
                        for (int sy = 0; sy < scale; ++sy) {
                            for (int sx = 0; sx < scale; ++sx) {
                                hud_put(pixels, width, height,
                                        x + col * scale + sx + ox,
                                        y + row * scale + sy + oy,
                                        pass == 0 ? shadow : color);
                            }
                        }
                    }
                }
            }
        }
        x += 6L * scale;
    }
    return x;
}

// Blits the decoded minimap outline (one white pixel per non-empty mask pixel,
// duplicated `scale` times) with its top-left corner at (x, y).
inline void hud_draw_minimap(std::vector<std::uint16_t>& pixels, std::size_t width,
                             std::size_t height, long x, long y, int scale,
                             const formats::CourseMinimapMask& mask,
                             std::uint16_t color) {
    for (std::uint32_t row = 0; row < mask.height; ++row) {
        for (std::uint32_t col = 0; col < mask.width; ++col) {
            if (mask.pixels[static_cast<std::size_t>(row) * mask.width + col] == 0U) continue;
            for (int sy = 0; sy < scale; ++sy) {
                for (int sx = 0; sx < scale; ++sx) {
                    hud_put(pixels, width, height, x + col * scale + sx,
                            y + row * scale + sy, color);
                }
            }
        }
    }
}

} // namespace mcr::render
