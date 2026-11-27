#pragma once

#include <cstdint>
#include <initializer_list>

namespace mcr::render {

// Pinned-binary ordinary button path: FUN_004458a0 at 0x445981..0x445afe.
// Returns the source X in the 112-pixel skin, or -1 outside supported bounds.
// The middle is computed on the x87 stack at 53-bit precision as
// i / (width - 10) * 102.0 (0x445a83..0x445a91, constant -102.0f at 0x45d8d8)
// and truncated, so a few columns repeat even at the native 112-pixel width.
[[nodiscard]] constexpr int frontend_button_source_x(int x, int width) noexcept {
    if (width < 10 || x < 0 || x >= width) return -1;
    if (x < 5) return x;
    if (x >= width - 5) return 112 - (width - x);
    return 5 + static_cast<int>(static_cast<double>(x - 5) /
                                static_cast<double>(width - 10) * 102.0);
}

// FUN_00445fa0 at 0x445fdc..0x446113: 24 fixed pixels on each
// side of the 189x25 slider image, with a 141-pixel sampled middle.
[[nodiscard]] constexpr int frontend_slider_source_x(int x, int width) noexcept {
    if (width <= 48 || x < 0 || x >= width) return -1;
    if (x < 24) return x;
    if (x >= width - 24) return 189 - (width - x);
    return 24 + (x - 24) * 141 / (width - 48);
}

// Frame renderer instruction block 0x446d61..0x4470dc samples DAT 114,
// a 200x20 image with four 5-pixel strips. Interior is not drawn. The strip
// position is i / (extent - 10) * length evaluated in double precision and
// truncated, which repeats a few samples (pixel-matched on a 308x250 panel).
[[nodiscard]] constexpr int frontend_list_frame_source_index(
    int x, int y, int width, int height) noexcept {
    if (width <= 10 || height <= 10 || x < 0 || y < 0 ||
        x >= width || y >= height) return -1;
    const auto scaled = [](int i, int extent, double length) {
        return static_cast<int>(static_cast<double>(i) /
                                static_cast<double>(extent) * length);
    };
    if (y < 5 || y >= height - 5) {
        const int source_y = y < 5 ? y : y - (height - 5) + 5;
        const int source_x = x < 5 ? x : (x >= width - 5 ? x - (width - 5) + 195 :
            5 + scaled(x - 5, width - 10, 190.0));
        return source_y * 200 + source_x;
    }
    if (x < 5 || x >= width - 5) {
        const int source_y = x < 5 ? x + 10 : x - (width - 5) + 15;
        return source_y * 200 + scaled(y - 5, height - 10, 200.0);
    }
    return -1;
}

// FUN_0043f9a0 darkening modes: each channel is shifted right.
[[nodiscard]] constexpr std::uint16_t frontend_darken_rgb565(
    std::uint16_t color, unsigned red_shift, unsigned green_shift,
    unsigned blue_shift) noexcept {
    const unsigned red = ((color >> 11U) & 31U) >> red_shift;
    const unsigned green = ((color >> 5U) & 63U) >> green_shift;
    const unsigned blue = (color & 31U) >> blue_shift;
    return static_cast<std::uint16_t>((red << 11U) | (green << 5U) | blue);
}

// The option checkbox path at 0x4466e8 selects a DAT 118 image and
// calls FUN_0043f9a0 mode 0 (off) or 3 (on).
[[nodiscard]] constexpr std::uint16_t frontend_checkbox_tint_rgb565(
    std::uint16_t color, bool selected) noexcept {
    const unsigned red = ((color >> 11U) & 31U) >> (selected ? 1U : 2U);
    const unsigned green = ((color >> 5U) & 63U) >> (selected ? 0U : 2U);
    const unsigned blue = (color & 31U) >> (selected ? 1U : 2U);
    return static_cast<std::uint16_t>((red << 11U) | (green << 5U) | blue);
}

// FUN_0043f080 at 0x43f181..0x43f23e interpolates each packed mask and
// truncates division by 15 before masking it back to the destination.
[[nodiscard]] constexpr std::uint16_t frontend_glyph_blend_rgb565(
    std::uint16_t background, std::uint16_t foreground,
    unsigned coverage) noexcept {
    if (coverage > 15U) coverage = 15U;
    unsigned result = 0U;
    for (const unsigned mask : {0xf800U, 0x07e0U, 0x001fU}) {
        result |= (((foreground & mask) * coverage +
                    (background & mask) * (15U - coverage)) / 15U) & mask;
    }
    return static_cast<std::uint16_t>(result);
}

// Inferred from the captured English Main panel; not yet tied to x86.
[[nodiscard]] constexpr std::uint16_t frontend_panel_tint_rgb565(
    std::uint16_t color) noexcept {
    const auto red = ((color >> 11U) & 31U) >> 2U;
    const auto green = ((color >> 5U) & 63U) >> 3U;
    const auto blue = (color & 31U) >> 1U;
    return static_cast<std::uint16_t>((red << 11U) | (green << 5U) | blue);
}

}  // namespace mcr::render
