#pragma once

#include "mcr/formats/asphalt_duell_hud_sprite.hpp"
#include "mcr/formats/asphalt_duell_minimap.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace mcr::render {

// Time Trial HUD reconstructed from the original full-frame captures
// (post-HUD 640x480 frames, canonical AsphaltDuell.exe). Every position below
// is measured on original frames; the sprites are the original run-coded DAT
// resources decoded with formats::decode_hud_sprite.
//
// Layout (640x480):
//  * `LAP` label (resource 218, 31x17) at (9, 1)
//  * lap number (big digits 198..207, 25x37) at (40, 1)
//  * minimap mask (155x155 coverage, 1:1) at (0, 0)
//  * vehicle marker diamond at the minimap world transform (top-left)
//  * `BZ:` label (resource 252, 21x15) at (480, 20)
//  * best time digits (small digits 208..217, 13x19) from x = 500, y = 20
//  * running time digits from x = 500, y = 40
//  * timer colon = resource 223 (8x13); digit advance 13, colon advance 8
//  * status strip covers rows 460..479; health slot at x 160..211,
//    rows 461..468, fill 161..210 x 462..467 (bevelled 1 px).
inline constexpr long kHudLapLabelX = 9;
inline constexpr long kHudLapLabelY = 1;
inline constexpr long kHudLapDigitX = 40;
inline constexpr long kHudLapDigitY = 1;
inline constexpr long kHudBestLabelX = 480;
inline constexpr long kHudBestLabelY = 20;
// False-start banner timing measured on the 6-tick capture
// `false-start-banner` (destruction/crossing at tick 35): the "False Start!"
// message (DAT 240) is off at tick 60, on from 66 through 114, off at 120, then
// blinks in 120-tick periods (on windows around 186..234, 306..354, 426..474)
// until the post-green respawn at tick 478. The observed phase is 26 ticks
// after the crossing with a 59-tick on window; the message persists even after
// the destroyed pass overwrites the HUD event code with 7.
inline constexpr std::int32_t kFalseStartBannerDelayTicks = 26;
inline constexpr std::int32_t kFalseStartBannerOnTicks = 59;
inline constexpr std::int32_t kFalseStartBannerPeriodTicks = 120;

[[nodiscard]] constexpr bool false_start_banner_visible_for(
    std::int32_t ticks_since_crossing) noexcept {
    if (ticks_since_crossing < kFalseStartBannerDelayTicks) return false;
    return (ticks_since_crossing - kFalseStartBannerDelayTicks) %
               kFalseStartBannerPeriodTicks <
           kFalseStartBannerOnTicks;
}

inline constexpr long kHudTimerX = 500;
inline constexpr long kHudBestTimeY = 20;
inline constexpr long kHudRunningTimeY = 40;
inline constexpr long kHudDigitAdvance = 13;
inline constexpr long kHudColonAdvance = 8;
inline constexpr std::size_t kHudStatusTop = 460;
inline constexpr std::size_t kHudStatusRows = 20;

[[nodiscard]] constexpr std::uint16_t hud_rgb565(std::uint8_t r, std::uint8_t g,
                                                 std::uint8_t b) noexcept {
    return static_cast<std::uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

// Expands an RGB565 value back to 8-bit channels with bit replication.
[[nodiscard]] constexpr std::array<std::uint8_t, 3U> hud_expand_rgb565(
    std::uint16_t value) noexcept {
    const std::uint8_t r = static_cast<std::uint8_t>((value >> 11) & 31U);
    const std::uint8_t g = static_cast<std::uint8_t>((value >> 5) & 63U);
    const std::uint8_t b = static_cast<std::uint8_t>(value & 31U);
    return {static_cast<std::uint8_t>((r << 3) | (r >> 2)),
            static_cast<std::uint8_t>((g << 2) | (g >> 4)),
            static_cast<std::uint8_t>((b << 3) | (b >> 2))};
}

inline void hud_put(std::vector<std::uint16_t>& pixels, std::size_t width,
                    std::size_t height, long x, long y, std::uint16_t color) {
    if (x < 0 || y < 0 || static_cast<std::size_t>(x) >= width ||
        static_cast<std::size_t>(y) >= height) {
        return;
    }
    pixels[static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)] = color;
}

// Blends a decoded run-coded sprite into an RGB565 raster: coverage / 8 of the
// requested colour over the existing pixel (FUN_0043f760's blend table).
inline void hud_draw_sprite(std::vector<std::uint16_t>& pixels, std::size_t width,
                            std::size_t height, long x, long y,
                            const formats::HudSprite& sprite, std::uint8_t r,
                            std::uint8_t g, std::uint8_t b) {
    for (std::uint32_t row = 0; row < sprite.height; ++row) {
        for (std::uint32_t col = 0; col < sprite.width; ++col) {
            const unsigned cov =
                sprite.coverage[static_cast<std::size_t>(row) * sprite.width + col];
            if (cov == 0U) continue;
            const long px = x + static_cast<long>(col);
            const long py = y + static_cast<long>(row);
            if (px < 0 || py < 0 || static_cast<std::size_t>(px) >= width ||
                static_cast<std::size_t>(py) >= height) {
                continue;
            }
            auto& dst = pixels[static_cast<std::size_t>(py) * width +
                               static_cast<std::size_t>(px)];
            const unsigned dr = (dst >> 11) & 31U;
            const unsigned dg = (dst >> 5) & 63U;
            const unsigned db = dst & 31U;
            // Measured on the valid-start HUD digits: coverage 8 is a solid
            // source fill, while coverage 1..7 blend with source weight
            // (8 - coverage)/8 (the inverse of the earlier formula). Fitting
            // the original timer pixels against the pre-HUD background gives
            // effective weights 0.80/0.71/0.59/0.45/0.33/0.23/0.10 for
            // coverage 1..7, matching that mapping.
            const unsigned source_weight = cov == 8U ? 8U : (8U - cov);
            const unsigned dest_weight = 8U - source_weight;
            const unsigned nr =
                (dr * dest_weight + (r >> 3) * source_weight) / 8U;
            const unsigned ng =
                (dg * dest_weight + (g >> 2) * source_weight) / 8U;
            const unsigned nb =
                (db * dest_weight + (b >> 3) * source_weight) / 8U;
            dst = static_cast<std::uint16_t>((nr << 11) | (ng << 5) | nb);
        }
    }
}

// Blits the original minimap coverage mask at 1:1 (the original draws it at
// the frame origin; the visible outline spans roughly x 36..118, y 55..98).
inline void hud_draw_minimap(std::vector<std::uint16_t>& pixels, std::size_t width,
                             std::size_t height, long x, long y,
                             const formats::CourseMinimapMask& mask) {
    for (std::uint32_t row = 0; row < mask.height; ++row) {
        for (std::uint32_t col = 0; col < mask.width; ++col) {
            const unsigned cov =
                mask.pixels[static_cast<std::size_t>(row) * mask.width + col];
            if (cov == 0U) continue;
            const long px = x + static_cast<long>(col);
            const long py = y + static_cast<long>(row);
            if (px < 0 || py < 0 || static_cast<std::size_t>(px) >= width ||
                static_cast<std::size_t>(py) >= height) {
                continue;
            }
            auto& dst = pixels[static_cast<std::size_t>(py) * width +
                               static_cast<std::size_t>(px)];
            const unsigned dr = (dst >> 11) & 31U;
            const unsigned dg = (dst >> 5) & 63U;
            const unsigned db = dst & 31U;
            // Same measured coverage blend as the HUD sprite blitter: 8 is a
            // solid source fill; 1..7 use source weight (8 - coverage)/8.
            const unsigned source_weight = cov == 8U ? 8U : (8U - cov);
            const unsigned dest_weight = 8U - source_weight;
            const unsigned nr =
                (dr * dest_weight + 31U * source_weight) / 8U;
            const unsigned ng =
                (dg * dest_weight + 63U * source_weight) / 8U;
            const unsigned nb =
                (db * dest_weight + 31U * source_weight) / 8U;
            dst = static_cast<std::uint16_t>((nr << 11) | (ng << 5) | nb);
        }
    }
}

// Vehicle marker: the six-shade yellow-green diamond observed at the start
// position of course 0 (top-left at the fitted minimap transform result).
inline void hud_draw_minimap_marker(std::vector<std::uint16_t>& pixels,
                                    std::size_t width, std::size_t height,
                                    long x, long y) {
    static constexpr std::array<std::array<std::uint8_t, 6U>, 5U> kRows{{
        {0, 0, 0, 0xde, 0xbd, 0x9c},
        {0, 0, 0xde, 0xde, 0xbd, 0x9c},
        {0, 0xbd, 0xbd, 0xbd, 0x7b, 0x5a},
        {0, 0x9c, 0x9c, 0x7b, 0x5a, 0x39},
        {0x7b, 0x5a, 0x39, 0x18, 0, 0},
    }};
    for (std::size_t row = 0; row < kRows.size(); ++row) {
        for (std::size_t col = 0; col < kRows[row].size(); ++col) {
            const std::uint8_t v = kRows[row][col];
            if (v == 0U) continue;
            // The sampled marker shades are green/yellow: map the g channel
            // ramp onto the observed RGB565 colours.
            std::uint16_t color = 0;
            switch (v) {
            case 0xde: color = hud_rgb565(222, 223, 24); break;
            case 0xbd: color = hud_rgb565(189, 190, 24); break;
            case 0x9c: color = hud_rgb565(156, 158, 16); break;
            case 0x7b: color = hud_rgb565(123, 125, 16); break;
            case 0x5a: color = hud_rgb565(90, 93, 8); break;
            default: color = hud_rgb565(57, 60, 8); break;
            }
            hud_put(pixels, width, height, x + static_cast<long>(col),
                    y + static_cast<long>(row), color);
        }
    }
}

// Status strip background: the original 640x20 panel is a deterministic
// two-dimensional gradient (lighter top-left, darker bottom-right) with a
// fixed dither phase. The following 20 x 8 block means were fitted from the
// original full frames (block width 80 px); the renderer interpolates between
// block centres and converts to RGB565. The dither phase is a bounded residual
// (see docs/DEVIATIONS.md D-12), not a claim of pixel-exact agreement.
inline void hud_draw_status_strip(std::vector<std::uint16_t>& pixels,
                                  std::size_t width, std::size_t height) {
    static constexpr std::size_t kStripBlocks = 80U;
    static constexpr std::size_t kStripBlockWidth = 8U;
    static constexpr std::array<std::array<std::uint16_t, kStripBlocks>, 20U> kBlocks{{
        {0xdedb, 0xdebb, 0xdebb, 0xdeba, 0xdeba, 0xd67a, 0xd69a, 0xd69a, 0xd69a, 0xd67a, 0xd67a, 0xd659, 0xd67a, 0xd659, 0xd659, 0xd659, 0xce59, 0xce39, 0xce39, 0xce19, 0xd67a, 0xd67a, 0xd67a, 0xd679, 0xce59, 0xd659, 0xc5f8, 0xbdb7, 0xbd96, 0xbd96, 0xb575, 0xbd76, 0xb575, 0xb555, 0xb535, 0xb555, 0xad35, 0xad14, 0xad14, 0xacf4, 0xa4f4, 0xa4d3, 0xa4d3, 0xa4b3, 0xa492, 0xa492, 0x9c92, 0x9c71, 0x9c71, 0x9c51, 0x9c50, 0x9450, 0x9430, 0x9430, 0x8c10, 0x8bef, 0x8bef, 0x83cf, 0x83cf, 0x7baf, 0x7b8e, 0x7b8e, 0x7b8e, 0x7b8e, 0x7b6d, 0x732c, 0x732c, 0x732c, 0x732c, 0x730c, 0x72eb, 0x6aeb, 0x6acb, 0x6aeb, 0x6acb, 0x62aa, 0x62cb, 0x62ab, 0x5aab, 0x5aab},
        {0x9471, 0x736d, 0x736d, 0x6b4d, 0x6b4d, 0x6b4d, 0x6b4d, 0x6b4d, 0x6b4d, 0x6b4d, 0x6b4d, 0x6b2c, 0x6b2c, 0x6b2c, 0x630c, 0x632c, 0x630c, 0x630c, 0x630c, 0x5aeb, 0x5aeb, 0x5aeb, 0x5aeb, 0x5aeb, 0x5aeb, 0x5aeb, 0x5aeb, 0x62cb, 0x5acb, 0x5acb, 0x5acb, 0x5acb, 0x5acb, 0x5aab, 0x5aab, 0x5aab, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x528a, 0x52aa, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5249, 0x5249, 0x4a49, 0x4a49, 0x4a49, 0x4a49, 0x4a49, 0x4a29, 0x4a29, 0x4a28, 0x4a28, 0x4a08, 0x4a08, 0x4a08, 0x4a08, 0x4a07, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41c7, 0x41c7, 0x4a49},
        {0x738d, 0x5269, 0x5269, 0x4a49, 0x4a49, 0x4a49, 0x4a49, 0x4a49, 0x4a49, 0x4a49, 0x4a49, 0x4a49, 0x4a29, 0x4a29, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x41e8, 0x41e8, 0x41e8, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x39e7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39a7, 0x39a7, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x3986, 0x3186, 0x3186, 0x3186, 0x3186, 0x3186, 0x3186, 0x3186, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x4a48},
        {0x7bce, 0x6b4d, 0x6b4d, 0x6b4d, 0x6b4c, 0x6b2d, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x62ec, 0x62ec, 0x630c, 0x5aeb, 0x5aeb, 0x5aeb, 0x5aeb, 0x5aeb, 0x5aeb, 0x5aeb, 0x5aeb, 0x5acb, 0x5acb, 0x5acb, 0x5acb, 0x5aab, 0x5aab, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5a8a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x526a, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5249, 0x5249, 0x5249, 0x5249, 0x4a49, 0x5249, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a08, 0x4a08, 0x4a08, 0x4a08, 0x4a08, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x5269},
        {0x83cf, 0x7b8e, 0x7bae, 0x7b8e, 0x7b8e, 0x7b8e, 0x738e, 0x736e, 0x736e, 0x736e, 0x736e, 0x736d, 0x734d, 0x734d, 0x734d, 0x6b4d, 0x6b4d, 0x6b4d, 0x6b4d, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b0c, 0x6b0c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x62eb, 0x62eb, 0x62cb, 0x62cb, 0x62cb, 0x5aaa, 0x5aaa, 0x5aaa, 0x5a8a, 0x5a8a, 0x5a8a, 0x5a8a, 0x5269, 0x5a69, 0x5a89, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5249, 0x5249, 0x5249, 0x5249, 0x5249, 0x5248, 0x5228, 0x5228, 0x5228, 0x5228, 0x4a28, 0x4a28, 0x4a08, 0x4a08, 0x4a08, 0x4a08, 0x4a08, 0x4a07, 0x4a08, 0x41e7, 0x41c7, 0x41c7, 0x41c7, 0x5269},
        {0x7baf, 0x738e, 0x736e, 0x736e, 0x736d, 0x736d, 0x736d, 0x734d, 0x6b4d, 0x6b4d, 0x734d, 0x734d, 0x6b2d, 0x6b2d, 0x6b2d, 0x6b2d, 0x6b2d, 0x6b2c, 0x6b2c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x62ec, 0x62ec, 0x62eb, 0x62eb, 0x62eb, 0x62cb, 0x62cb, 0x5acb, 0x5aca, 0x5acb, 0x5aaa, 0x5aaa, 0x5aaa, 0x5a8a, 0x5a89, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5249, 0x5249, 0x5249, 0x5249, 0x5248, 0x5228, 0x5228, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a08, 0x4a08, 0x4a08, 0x4a07, 0x4a07, 0x49e7, 0x49e7, 0x49e7, 0x49e7, 0x49e7, 0x41e7, 0x41e7, 0x41e7, 0x41c7, 0x41c7, 0x41c7, 0x39a7, 0x5249},
        {0x738e, 0x6b4d, 0x6b4d, 0x6b4d, 0x6b2d, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b0c, 0x6b0c, 0x6b0c, 0x6b0c, 0x6b0c, 0x6b0c, 0x630c, 0x630c, 0x630c, 0x630c, 0x62ec, 0x62eb, 0x62eb, 0x62eb, 0x62eb, 0x62eb, 0x62eb, 0x62eb, 0x62eb, 0x62cb, 0x62cb, 0x62cb, 0x62cb, 0x5acb, 0x5acb, 0x5acb, 0x5acb, 0x5aab, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5a8a, 0x5a8a, 0x526a, 0x526a, 0x5269, 0x5269, 0x5269, 0x5249, 0x5249, 0x5249, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a08, 0x4a08, 0x4a08, 0x4a08, 0x4a07, 0x4a08, 0x4a08, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41c7, 0x41c7, 0x41c6, 0x41c6, 0x41c6, 0x41c6, 0x41c6, 0x41a6, 0x41a6, 0x39a6, 0x3986, 0x3986, 0x3986, 0x4a28},
        {0x734d, 0x6b0c, 0x6b0c, 0x6b0c, 0x62ec, 0x62eb, 0x62eb, 0x62eb, 0x62eb, 0x62eb, 0x62eb, 0x62eb, 0x62cb, 0x62eb, 0x62cb, 0x62cb, 0x62cb, 0x62cb, 0x5acb, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5a8a, 0x528a, 0x528a, 0x526a, 0x5269, 0x526a, 0x526a, 0x5269, 0x5269, 0x5269, 0x5269, 0x4a49, 0x5249, 0x4a49, 0x4a49, 0x4a49, 0x4a29, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a08, 0x4a08, 0x4a08, 0x4a08, 0x4a08, 0x4208, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41c7, 0x41c7, 0x41c6, 0x41a6, 0x41a6, 0x41a6, 0x41a6, 0x3986, 0x3986, 0x3986, 0x3986, 0x3986, 0x3985, 0x3985, 0x3965, 0x4a28},
        {0x6b0c, 0x62eb, 0x62eb, 0x62cb, 0x62cb, 0x62ab, 0x5aab, 0x5acb, 0x5aab, 0x5aab, 0x5aab, 0x5aab, 0x5aaa, 0x5aaa, 0x5aab, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5289, 0x5289, 0x5289, 0x5289, 0x5289, 0x5289, 0x5289, 0x5289, 0x526a, 0x526a, 0x5269, 0x5269, 0x5269, 0x5269, 0x5249, 0x5249, 0x4a49, 0x4a49, 0x4a49, 0x4a29, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a08, 0x4a28, 0x4a08, 0x4a08, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x41e8, 0x41e8, 0x41e8, 0x41e7, 0x41e7, 0x41c7, 0x41c7, 0x41c7, 0x39c7, 0x39a6, 0x39a6, 0x3986, 0x3986, 0x3986, 0x3986, 0x3985, 0x3985, 0x3985, 0x3985, 0x3965, 0x3965, 0x3965, 0x3145, 0x3145, 0x4207},
        {0x6aeb, 0x62aa, 0x62aa, 0x5aaa, 0x5a8a, 0x5a8a, 0x5a8a, 0x5a8a, 0x5a8a, 0x5a8a, 0x5a8a, 0x5a8a, 0x5a8a, 0x5a8a, 0x5a8a, 0x528a, 0x526a, 0x526a, 0x5269, 0x5289, 0x736d, 0x7baf, 0x7bae, 0x7bae, 0x7bae, 0x7bae, 0x62cb, 0x5249, 0x4a49, 0x4a29, 0x4a29, 0x4a29, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4208, 0x41e8, 0x4208, 0x4208, 0x4208, 0x41e8, 0x41e8, 0x41e8, 0x41e7, 0x41e7, 0x41e7, 0x41c7, 0x41c7, 0x41e7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x39a6, 0x39a7, 0x39a6, 0x3986, 0x3986, 0x3985, 0x3965, 0x3965, 0x3965, 0x3965, 0x3965, 0x3965, 0x3965, 0x3965, 0x3965, 0x3965, 0x3165, 0x3145, 0x3145, 0x3145, 0x3144, 0x3144, 0x41e7},
        {0x5aaa, 0x5a8a, 0x5a8a, 0x5a69, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5249, 0x5249, 0x5249, 0x5249, 0x5249, 0x5249, 0x5acb, 0x62eb, 0x62cb, 0x62cb, 0x62cb, 0x62cb, 0x5269, 0x4a28, 0x4a28, 0x4a28, 0x4a08, 0x4a08, 0x4208, 0x4a08, 0x4a08, 0x4208, 0x41e8, 0x41e8, 0x41e7, 0x41e7, 0x41e7, 0x41c7, 0x41c7, 0x41c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39a6, 0x39a7, 0x39a7, 0x39a7, 0x39a7, 0x39a7, 0x39a6, 0x3985, 0x3985, 0x3965, 0x3165, 0x3165, 0x3165, 0x3165, 0x3145, 0x3145, 0x3145, 0x3145, 0x3145, 0x3145, 0x3145, 0x3144, 0x3144, 0x3144, 0x3144, 0x2924, 0x2924, 0x2924, 0x2924, 0x2924, 0x41c7},
        {0x5269, 0x5249, 0x5249, 0x5249, 0x5249, 0x4a49, 0x5228, 0x4a28, 0x4a29, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x5249, 0x5249, 0x4a49, 0x4a49, 0x5249, 0x4a49, 0x4a08, 0x4208, 0x4208, 0x4208, 0x41e8, 0x41e8, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x39c7, 0x39c7, 0x39a6, 0x39a6, 0x3986, 0x3986, 0x3986, 0x3986, 0x3986, 0x3986, 0x3986, 0x3986, 0x3165, 0x3165, 0x3965, 0x3165, 0x3145, 0x3145, 0x3145, 0x3145, 0x3145, 0x3145, 0x3145, 0x3145, 0x3145, 0x3144, 0x3145, 0x3145, 0x2924, 0x2924, 0x2924, 0x2924, 0x2924, 0x2924, 0x2904, 0x2904, 0x2904, 0x2924, 0x2924, 0x39c6},
        {0x4a49, 0x4a28, 0x4a28, 0x4a28, 0x4a28, 0x4a08, 0x4a08, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x41e8, 0x4208, 0x41e8, 0x41e8, 0x41e7, 0x41e8, 0x41e7, 0x41e7, 0x41e7, 0x41e8, 0x41e7, 0x41c7, 0x41e7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39a6, 0x39a6, 0x3986, 0x3986, 0x3986, 0x3986, 0x3986, 0x3986, 0x3185, 0x3165, 0x3165, 0x3165, 0x3165, 0x3145, 0x3145, 0x3145, 0x3145, 0x3145, 0x3145, 0x3145, 0x3145, 0x3145, 0x3145, 0x3145, 0x2945, 0x2924, 0x2924, 0x2924, 0x2924, 0x2924, 0x2904, 0x2904, 0x2904, 0x2904, 0x2904, 0x2904, 0x2104, 0x2104, 0x2104, 0x2104, 0x39a6},
        {0x4207, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39a7, 0x39a6, 0x39a7, 0x39a7, 0x39a7, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a7, 0x39a7, 0x39a7, 0x39a6, 0x39a6, 0x39a6, 0x3986, 0x39a6, 0x39a6, 0x3986, 0x3186, 0x3186, 0x3986, 0x3186, 0x3186, 0x3186, 0x3165, 0x3165, 0x3145, 0x3165, 0x3145, 0x3145, 0x3145, 0x3145, 0x2945, 0x2945, 0x2945, 0x2945, 0x2945, 0x2945, 0x2925, 0x2945, 0x2945, 0x2945, 0x2924, 0x2924, 0x2924, 0x2924, 0x2924, 0x2904, 0x2904, 0x2904, 0x2904, 0x2904, 0x2104, 0x2104, 0x20e4, 0x20e3, 0x20e3, 0x3986},
        {0x41e7, 0x41c7, 0x41c7, 0x39c7, 0x39c7, 0x41c7, 0x39c7, 0x39c7, 0x39a6, 0x39a7, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x3986, 0x3986, 0x3986, 0x3986, 0x39a6, 0x3986, 0x3986, 0x3986, 0x3986, 0x3986, 0x3986, 0x3986, 0x3986, 0x3986, 0x3186, 0x3186, 0x3186, 0x3186, 0x3166, 0x3166, 0x3166, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3145, 0x2945, 0x3145, 0x2945, 0x2945, 0x2945, 0x2945, 0x2945, 0x2945, 0x2945, 0x2925, 0x2925, 0x2925, 0x2924, 0x2924, 0x2924, 0x2924, 0x2924, 0x2904, 0x2904, 0x2104, 0x2104, 0x2104, 0x20e4, 0x20e4, 0x3186},
        {0x41e8, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x4208, 0x41e8, 0x41e8, 0x41e8, 0x41e8, 0x41e8, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41e7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x41c7, 0x39c7, 0x41c7, 0x41c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39c7, 0x39a7, 0x39a7, 0x39a7, 0x39a7, 0x39a7, 0x39a6, 0x39a7, 0x39a6, 0x39a7, 0x39a7, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x39a6, 0x3986, 0x3186, 0x3186, 0x3186, 0x3186, 0x3186, 0x3186, 0x3186, 0x3186, 0x3186, 0x3186, 0x3166, 0x3186, 0x3166, 0x3165, 0x3165, 0x3165, 0x3145, 0x3145, 0x2945, 0x31a6},
        {0x4a49, 0x5acb, 0x5aab, 0x5aab, 0x5aab, 0x5aab, 0x5aab, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5aaa, 0x5a8a, 0x5a8a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x526a, 0x5269, 0x526a, 0x526a, 0x526a, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x4a49, 0x4a69, 0x4a49, 0x4a49, 0x4a49, 0x4a49, 0x4a49, 0x4a49, 0x4a49, 0x4a29, 0x4a29, 0x41e7},
        {0x528a, 0x6b4d, 0x6b4d, 0x6b4d, 0x6b4d, 0x6b4d, 0x6b4d, 0x6b2d, 0x6b2d, 0x6b2d, 0x6b2d, 0x6b2d, 0x6b2c, 0x6b2c, 0x6b2d, 0x6b2d, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x6b2c, 0x632c, 0x632c, 0x630c, 0x632c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x630c, 0x62eb, 0x62ec, 0x62ec, 0x62ec, 0x62eb, 0x62eb, 0x62eb, 0x62eb, 0x5aeb, 0x5aeb, 0x5acb, 0x5acb, 0x4208},
        {0x4a28, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x528a, 0x526a, 0x528a, 0x526a, 0x526a, 0x526a, 0x526a, 0x526a, 0x526a, 0x526a, 0x526a, 0x526a, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x5269, 0x4a49, 0x5249, 0x5269, 0x5269, 0x5249, 0x4a49, 0x4a49, 0x5249, 0x4a49, 0x4a49, 0x4a49, 0x4a49, 0x4a49, 0x4a49, 0x4a29, 0x4a29, 0x4a29, 0x4a08, 0x4a08, 0x4a08, 0x4a08, 0x4208, 0x4208, 0x4208, 0x41e8, 0x3986},
        {0x3165, 0x3186, 0x3186, 0x3166, 0x3166, 0x3166, 0x3166, 0x3166, 0x3166, 0x3166, 0x3166, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x3165, 0x2945, 0x3145, 0x3145, 0x2945, 0x3145, 0x2945, 0x2945, 0x2945, 0x2945, 0x2945, 0x2945, 0x2945, 0x2945, 0x2925, 0x2925, 0x2925, 0x2925, 0x2925, 0x2925, 0x2945, 0x2945, 0x2925, 0x2945, 0x2925, 0x2925, 0x2925, 0x2945, 0x2945, 0x2945, 0x2925, 0x2924, 0x2945, 0x2945, 0x2925, 0x2904, 0x2924, 0x2924, 0x2925, 0x2925, 0x2925, 0x2924, 0x2904, 0x2904, 0x2904, 0x2104, 0x20e3, 0x20e3, 0x20c3, 0x20c3, 0x20c3, 0x18c3, 0x18c3, 0x18a3, 0x18a3, 0x18a3},
    }};
    if (height < kHudStatusTop + kHudStatusRows || width < 640U) return;
    for (std::size_t row = 0; row < kHudStatusRows; ++row) {
        for (std::size_t x = 0; x < 640U; ++x) {
            const double fx = static_cast<double>(x) /
                                  static_cast<double>(kStripBlockWidth) - 0.5;
            const long b0 = static_cast<long>(std::floor(fx));
            const double t = fx - static_cast<double>(b0);
            const auto c0 = hud_expand_rgb565(kBlocks[row][static_cast<std::size_t>(
                std::clamp<long>(b0, 0, static_cast<long>(kStripBlocks) - 1))]);
            const auto c1 = hud_expand_rgb565(kBlocks[row][static_cast<std::size_t>(
                std::clamp<long>(b0 + 1, 0, static_cast<long>(kStripBlocks) - 1))]);
            const auto mix = [&](std::size_t ch) {
                return static_cast<std::uint8_t>(
                    static_cast<double>(c0[ch]) + (static_cast<double>(c1[ch]) -
                                                   static_cast<double>(c0[ch])) * t);
            };
            pixels[(kHudStatusTop + row) * width + x] =
                hud_rgb565(mix(0), mix(1), mix(2));
        }
    }
}

// Bevel + fill of the health slot. Observed on the original frames
// (course 30 damage sequence, 80 -> 60 -> 40 -> 20 health):
//  * dark top/left bevel (row 461, column 160), light bottom/right
//    (row 468, column 211), slot interior 161..210 x 462..467;
//  * the fill is quantised to ten 5-px steps: 80/80 -> 50 px,
//    60/80 -> 40 px, 40/80 -> 25 px, 20/80 -> 10 px, which is exactly
//    round-half-to-even(health * 10 / max) * 5;
//  * the fill colour follows the level: 10 = #00ff00, 8 = #84ff18,
//    5 = #f7ff21, 2 = #ff4518 (intermediate levels interpolated);
//  * the unfilled part is black; a negative health (destruction) fills the
//    whole slot black.
inline constexpr std::array<std::array<std::uint8_t, 3U>, 11U>
    kHealthBarColors{{
        {{255, 0, 0}},
        {{255, 35, 20}},
        {{255, 69, 24}},
        {{253, 112, 26}},
        {{251, 180, 29}},
        {{247, 255, 33}},
        {{212, 255, 31}},
        {{176, 255, 28}},
        {{132, 255, 24}},
        {{74, 255, 24}},
        {{0, 255, 0}},
    }};

[[nodiscard]] inline int hud_health_level(int health, int max_health) noexcept {
    if (max_health <= 0 || health <= 0) return 0;
    const long long num = static_cast<long long>(health) * 10;
    const long long den = max_health;
    long long q = num / den;
    const long long r = num % den;
    if (2 * r > den || (2 * r == den && (q & 1) != 0)) ++q;
    return static_cast<int>(std::clamp<long long>(q, 0, 10));
}

inline void hud_draw_status_health(std::vector<std::uint16_t>& pixels,
                                   std::size_t width, std::size_t height,
                                   int health, int max_health) {
    if (height < kHudStatusTop + kHudStatusRows || width < 212U) return;
    const long y0 = static_cast<long>(kHudStatusTop);
    const std::uint16_t dark = hud_rgb565(66, 61, 58);
    const std::uint16_t light = hud_rgb565(156, 158, 156);
    const std::uint16_t mid = hud_rgb565(140, 138, 140);
    const std::uint16_t black = hud_rgb565(0, 0, 0);
    // Slot bevel.
    for (long x = 160; x <= 211; ++x) {
        hud_put(pixels, width, height, x, y0 + 1, dark);
    }
    for (long y = 1; y <= 8; ++y) {
        hud_put(pixels, width, height, 160, y0 + y, dark);
    }
    for (long x = 161; x <= 211; ++x) {
        hud_put(pixels, width, height, x, y0 + 8, light);
    }
    for (long y = 2; y <= 7; ++y) {
        hud_put(pixels, width, height, 211, y0 + y, mid);
    }
    const int level = hud_health_level(health, max_health);
    const std::uint16_t fill =
        level > 0 ? hud_rgb565(kHealthBarColors[static_cast<std::size_t>(level)][0],
                               kHealthBarColors[static_cast<std::size_t>(level)][1],
                               kHealthBarColors[static_cast<std::size_t>(level)][2])
                  : black;
    const long filled = static_cast<long>(level) * 5;
    for (long row = 2; row <= 7; ++row) {
        for (long x = 161; x <= 210; ++x) {
            hud_put(pixels, width, height, x, y0 + row,
                    (x - 161) < filled ? fill : black);
        }
    }
}

// Draws a `mm:ss:cc` timer using the original small digits and colon sprites.
// `centis` is the value converted with the original `ticks * 100 / 120`.
inline void hud_draw_timer(std::vector<std::uint16_t>& pixels, std::size_t width,
                           std::size_t height, long x, long y, int centis,
                           const std::array<std::optional<formats::HudSprite>, 10>& digits,
                           const std::optional<formats::HudSprite>& colon) {
    if (centis < 0) centis = 0;
    const int cc = centis % 100;
    const int ss = (centis / 100) % 60;
    const int mm = centis / 6000;
    const std::array<int, 6U> values{mm / 10, mm % 10, ss / 10, ss % 10, cc / 10, cc % 10};
    long pen = x;
    for (std::size_t i = 0; i < values.size(); ++i) {
        const auto& sprite = digits[static_cast<std::size_t>(values[i])];
        if (sprite) {
            hud_draw_sprite(pixels, width, height, pen, y, *sprite, 255, 255, 255);
        }
        pen += kHudDigitAdvance;
        if (i == 1U || i == 3U) {
            if (colon) {
                hud_draw_sprite(pixels, width, height, pen, y, *colon, 255, 255, 255);
            }
            pen += kHudColonAdvance;
        }
    }
}

struct TimeTrialHudSprites {
    std::optional<formats::HudSprite> lap_label;      // DAT 218
    std::optional<formats::HudSprite> best_label;     // DAT 252 (BZ:)
    std::optional<formats::HudSprite> colon;          // DAT 223
    std::optional<formats::HudSprite> false_start_banner;  // DAT 240 (English)
    std::array<std::optional<formats::HudSprite>, 10U> big_digits{};   // 198..207
    std::array<std::optional<formats::HudSprite>, 10U> small_digits{}; // 208..217
};

struct TimeTrialHudState {
    int lap{};             // displayed lap (laps_started + 1, 0 pre-start)
    int time_centis{};     // running time, ticks * 100 / 120
    int best_centis{};     // best time, 0 when the profile has no record
    int health{};
    int max_health{80};
    double marker_x{};
    double marker_y{};
    bool marker_visible{};
    bool false_start_banner_visible{};
};

inline void draw_time_trial_hud(std::vector<std::uint16_t>& pixels,
                                std::size_t width, std::size_t height,
                                const TimeTrialHudSprites& sprites,
                                const TimeTrialHudState& state,
                                const formats::CourseMinimapMask* minimap) {
    if (sprites.lap_label) {
        hud_draw_sprite(pixels, width, height, kHudLapLabelX, kHudLapLabelY,
                        *sprites.lap_label, 255, 255, 255);
    }
    const int lap = ((state.lap % 10) + 10) % 10;
    if (sprites.big_digits[static_cast<std::size_t>(lap)]) {
        hud_draw_sprite(pixels, width, height, kHudLapDigitX, kHudLapDigitY,
                        *sprites.big_digits[static_cast<std::size_t>(lap)],
                        255, 255, 255);
    }
    if (minimap) {
        hud_draw_minimap(pixels, width, height, 0, 0, *minimap);
        if (state.marker_visible) {
            hud_draw_minimap_marker(pixels, width, height,
                                    static_cast<long>(state.marker_x),
                                    static_cast<long>(state.marker_y));
        }
    }
    if (sprites.best_label) {
        hud_draw_sprite(pixels, width, height, kHudBestLabelX, kHudBestLabelY,
                        *sprites.best_label, 255, 255, 255);
    }
    hud_draw_timer(pixels, width, height, kHudTimerX, kHudBestTimeY,
                   state.best_centis, sprites.small_digits, sprites.colon);
    hud_draw_timer(pixels, width, height, kHudTimerX, kHudRunningTimeY,
                   state.time_centis, sprites.small_digits, sprites.colon);
    if (state.false_start_banner_visible && sprites.false_start_banner) {
        // Measured on the dense false-start capture: resource 240 at (256,40),
        // pure red, visible from tick 64 to the end of the 180-tick HUD event.
        hud_draw_sprite(pixels, width, height, 256, 40,
                        *sprites.false_start_banner, 255, 0, 0);
    }
    hud_draw_status_strip(pixels, width, height);
    hud_draw_status_health(pixels, width, height, state.health, state.max_health);
}

} // namespace mcr::render

namespace mcr::render {

// Hidden-vehicle direction indicator (owner-supplied course-10 bridge frame):
// a yellow chevron drawn at the projected vehicle position when the body is
// occluded by world geometry, pointing along the projected heading. The
// chevron geometry below is fitted to that screenshot (about 30 x 14 px); the
// occlusion condition itself is evidence-backed (see the visibility runs).
inline void hud_draw_hidden_vehicle_arrow(std::vector<std::uint16_t>& pixels,
                                          std::size_t width, std::size_t height,
                                          double cx, double cy, double angle) {
    // Chevron in local space: tip at (-14, 0), tail corners at (10, +/-7).
    static constexpr int kPoints = 5;
    const double local_x[kPoints] = {-14.0, 10.0, 4.0, 10.0, -14.0};
    const double local_y[kPoints] = {0.0, -8.0, 0.0, 8.0, 0.0};
    std::array<std::array<double, 2U>, kPoints> pts{};
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    for (int i = 0; i < kPoints; ++i) {
        pts[static_cast<std::size_t>(i)] = {
            cx + local_x[i] * c - local_y[i] * s,
            cy + local_x[i] * s + local_y[i] * c};
    }
    const std::uint16_t yellow = hud_rgb565(255, 232, 0);
    // Rasterise the two chevron arms as thick line segments.
    const auto draw_segment = [&](std::array<double, 2U> a, std::array<double, 2U> b,
                                  int half_width) {
        const double dx = b[0] - a[0];
        const double dy = b[1] - a[1];
        const double len = std::max(1.0, std::sqrt(dx * dx + dy * dy));
        const double nx = -dy / len;
        const double ny = dx / len;
        for (int o = -half_width; o <= half_width; ++o) {
            const double ox = nx * static_cast<double>(o);
            const double oy = ny * static_cast<double>(o);
            const double steps = len * 2.0;
            for (int i = 0; i <= static_cast<int>(steps); ++i) {
                const double t = static_cast<double>(i) / steps;
                hud_put(pixels, width, height,
                        static_cast<long>(a[0] + dx * t + ox + 0.5),
                        static_cast<long>(a[1] + dy * t + oy + 0.5), yellow);
            }
        }
    };
    draw_segment(pts[0], pts[1], 2);
    draw_segment(pts[0], pts[3], 2);
}

} // namespace mcr::render
