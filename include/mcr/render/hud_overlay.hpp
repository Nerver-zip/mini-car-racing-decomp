#pragma once

#include "mcr/formats/asphalt_duell_hud_sprite.hpp"
#include "mcr/formats/asphalt_duell_minimap.hpp"

#include <algorithm>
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

// Draws `text` with a 1-pixel dark shadow. Glyph cells are scaled by (sx, sy)
// and advance by `advance` pixels; returns the x after the last glyph.
inline long hud_draw_text(std::vector<std::uint16_t>& pixels, std::size_t width,
                          std::size_t height, long x, long y, double sx, double sy,
                          double advance, std::string_view text, std::uint16_t color) {
    const std::uint16_t shadow = hud_rgb565(0, 0, 0);
    double pen = static_cast<double>(x);
    for (const char c : text) {
        const auto glyph = hud_glyph(c);
        for (int pass = 0; pass < 2; ++pass) {
            const long off = pass == 0 ? 1 : 0;
            for (int row = 0; row < 7; ++row) {
                for (int col = 0; col < 5; ++col) {
                    if (!((glyph[static_cast<std::size_t>(row)] >> (4 - col)) & 1U)) continue;
                    const long x0 = static_cast<long>(pen + col * sx);
                    const long x1 = static_cast<long>(pen + (col + 1) * sx);
                    const long y0 = y + static_cast<long>(row * sy);
                    const long y1 = y + static_cast<long>((row + 1) * sy);
                    for (long yy = y0; yy < std::max(y1, y0 + 1); ++yy) {
                        for (long xx = x0; xx < std::max(x1, x0 + 1); ++xx) {
                            hud_put(pixels, width, height, xx + off, yy + off,
                                    pass == 0 ? shadow : color);
                        }
                    }
                }
            }
        }
        pen += advance;
    }
    return static_cast<long>(pen);
}

// Blends an original HUD sprite (coverage 0..8) into an RGB565 raster at (x, y): the colour
// weight is coverage / 8 over the existing pixel (FUN_0043f760).
inline void hud_draw_sprite(std::vector<std::uint16_t>& pixels, std::size_t width,
                            std::size_t height, long x, long y,
                            const formats::HudSprite& sprite, std::uint8_t r, std::uint8_t g,
                            std::uint8_t b) {
    for (std::uint32_t row = 0; row < sprite.height; ++row) {
        for (std::uint32_t col = 0; col < sprite.width; ++col) {
            const unsigned cov = sprite.coverage[static_cast<std::size_t>(row) * sprite.width + col];
            if (cov == 0U) continue;
            const long px = x + static_cast<long>(col);
            const long py = y + static_cast<long>(row);
            if (px < 0 || py < 0 || static_cast<std::size_t>(px) >= width ||
                static_cast<std::size_t>(py) >= height) continue;
            auto& dst = pixels[static_cast<std::size_t>(py) * width + static_cast<std::size_t>(px)];
            const unsigned dr = (dst >> 11) & 31U, dg = (dst >> 5) & 63U, db = dst & 31U;
            const unsigned nr = (dr * (8U - cov) + (r >> 3) * cov) / 8U;
            const unsigned ng = (dg * (8U - cov) + (g >> 2) * cov) / 8U;
            const unsigned nb = (db * (8U - cov) + (b >> 3) * cov) / 8U;
            dst = static_cast<std::uint16_t>((nr << 11) | (ng << 5) | nb);
        }
    }
}

// Blits the decoded minimap outline (one pixel per non-empty mask pixel) with its
// top-left corner at (x, y), nearest-neighbour scaled by (sx, sy).
inline void hud_draw_minimap(std::vector<std::uint16_t>& pixels, std::size_t width,
                             std::size_t height, long x, long y, double sx, double sy,
                             const formats::CourseMinimapMask& mask,
                             std::uint16_t color) {
    for (std::uint32_t row = 0; row < mask.height; ++row) {
        for (std::uint32_t col = 0; col < mask.width; ++col) {
            if (mask.pixels[static_cast<std::size_t>(row) * mask.width + col] == 0U) continue;
            const long x0 = x + static_cast<long>(col * sx);
            const long x1 = x + static_cast<long>((col + 1) * sx);
            const long y0 = y + static_cast<long>(row * sy);
            const long y1 = y + static_cast<long>((row + 1) * sy);
            for (long yy = y0; yy < std::max(y1, y0 + 1); ++yy) {
                for (long xx = x0; xx < std::max(x1, x0 + 1); ++xx) {
                    hud_put(pixels, width, height, xx, yy, color);
                }
            }
        }
    }
}

// Filled disc (the minimap car marker: small yellow-green dot in the original).
inline void hud_draw_disc(std::vector<std::uint16_t>& pixels, std::size_t width,
                          std::size_t height, double cx, double cy, double radius,
                          std::uint16_t color) {
    for (long y = static_cast<long>(cy - radius - 1); y <= static_cast<long>(cy + radius + 1); ++y) {
        for (long x = static_cast<long>(cx - radius - 1); x <= static_cast<long>(cx + radius + 1); ++x) {
            const double dx = x - cx;
            const double dy = y - cy;
            if (dx * dx + dy * dy <= radius * radius) hud_put(pixels, width, height, x, y, color);
        }
    }
}

// Bottom status bar sampled from an original 640x480 race screenshot (rows 460..479 of
// the screen, x = 300): a bevelled gray panel with an inset slot at x = 160..211
// (rows +2..+7) holding a green fill. The fill width follows health: in the original
// captures the fill is 50 px when undamaged and ~46 px after a small hit with the
// remainder black, so it is drawn as `health / max_health` of the 50 px slot.
// Drawn over the bottom 20 rows of the 460-row raster (the viewer has no separate strip).
inline void hud_draw_status_bar(std::vector<std::uint16_t>& pixels, std::size_t width,
                                std::size_t height, double health_fraction) {
    static constexpr std::array<std::array<std::uint8_t, 3U>, 20U> kRows{{
        {173, 162, 165}, {90, 85, 82}, {66, 61, 66}, {90, 81, 82}, {99, 89, 90},
        {90, 89, 82}, {90, 85, 82}, {82, 77, 82}, {74, 73, 74}, {74, 69, 66},
        {66, 61, 66}, {66, 57, 58}, {58, 57, 58}, {58, 53, 49}, {49, 49, 49},
        {58, 57, 58}, {82, 81, 82}, {99, 97, 99}, {82, 77, 74}, {41, 40, 41}}};
    if (height < 20U) return;
    const long y0 = static_cast<long>(height) - 20;
    for (long row = 0; row < 20; ++row) {
        const auto& c = kRows[static_cast<std::size_t>(row)];
        for (long x = 0; x < static_cast<long>(width); ++x) {
            hud_put(pixels, width, height, x, y0 + row, hud_rgb565(c[0], c[1], c[2]));
        }
    }
    const std::uint16_t dark = hud_rgb565(66, 61, 58);
    const std::uint16_t black = hud_rgb565(0, 0, 0);
    const std::uint16_t green = hud_rgb565(0, 255, 0);
    const long filled = static_cast<long>(std::clamp(health_fraction, 0.0, 1.0) * 50.0 + 0.5);
    for (long x = 160; x <= 212; ++x) {
        hud_put(pixels, width, height, x, y0 + 1, dark);
        hud_put(pixels, width, height, x, y0 + 8, dark);
    }
    for (long row = 2; row <= 7; ++row) {
        hud_put(pixels, width, height, 160, y0 + row, dark);
        hud_put(pixels, width, height, 212, y0 + row, dark);
        for (long x = 161; x <= 211; ++x) {
            hud_put(pixels, width, height, x, y0 + row, x - 161 < filled ? green : black);
        }
    }
}

} // namespace mcr::render
