#pragma once

#include "mcr/formats/asphalt_duell_system_font.hpp"
#include "mcr/render/frontend_skin.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace mcr::render {

inline constexpr int frontend_width = 640;
inline constexpr int frontend_height = 480;
inline constexpr int frontend_button_art_width = 112;
inline constexpr int frontend_button_art_height = 23;
inline constexpr std::size_t frontend_button_art_pixels = 112U * 23U;
inline constexpr std::size_t frontend_list_frame_pixels = 200U * 20U;

// Borrowed RGB565 artwork from the pinned DAT. `button` is resource 111,
// `button_focused` 113, `list_frame` 114 and `button_pressed` 112.
struct FrontendWidgetArt {
    std::span<const std::uint16_t> button;
    std::span<const std::uint16_t> button_focused;
    std::span<const std::uint16_t> list_frame;
    std::span<const std::uint16_t> button_pressed{};
};

struct FrontendRect {
    int x{};
    int y{};
    int width{};
    int height{};

    [[nodiscard]] constexpr bool contains(int px, int py) const noexcept {
        return px >= x && py >= y && px < x + width && py < y + height;
    }
};

// The reference display expands 5/6/5 channels to the nearest 8-bit
// value. SDL backends may replicate high bits instead. In particular,
// green 51 maps to 206 on the observed Wine display (MCR-16-NETWORK).
[[nodiscard]] constexpr std::uint32_t frontend_argb8888(std::uint16_t pixel) noexcept {
    const auto red = ((pixel >> 11U) * 255U + 15U) / 31U;
    const auto green = (((pixel >> 5U) & 63U) * 255U + 31U) / 63U;
    const auto blue = ((pixel & 31U) * 255U + 15U) / 31U;
    return 0xff000000U | (red << 16U) | (green << 8U) | blue;
}

// Converts the 24-bit RGB triplets used by DAT 110..119 to RGB565.
[[nodiscard]] inline std::vector<std::uint16_t> frontend_rgb24_to_rgb565(
    std::span<const std::byte> bytes) {
    std::vector<std::uint16_t> pixels(bytes.size() / 3U);
    for (std::size_t i = 0U; i < pixels.size(); ++i) {
        const auto red = std::to_integer<unsigned>(bytes[i * 3U]);
        const auto green = std::to_integer<unsigned>(bytes[i * 3U + 1U]);
        const auto blue = std::to_integer<unsigned>(bytes[i * 3U + 2U]);
        pixels[i] = static_cast<std::uint16_t>(
            ((red >> 3U) << 11U) | ((green >> 2U) << 5U) | (blue >> 3U));
    }
    return pixels;
}

// Software RGB565 composition at the original 640x480 logical resolution.
// Every primitive clips to the canvas.
class FrontendCanvas {
public:
    FrontendCanvas()
        : pixels_(static_cast<std::size_t>(frontend_width * frontend_height)) {}

    [[nodiscard]] std::span<const std::uint16_t> pixels() const noexcept {
        return pixels_;
    }
    [[nodiscard]] std::span<std::uint16_t> pixels() noexcept { return pixels_; }

    [[nodiscard]] std::uint16_t at(int x, int y) const noexcept {
        return inside(x, y) ? pixels_[offset(x, y)] : std::uint16_t{0U};
    }
    void put(int x, int y, std::uint16_t color) noexcept {
        if (inside(x, y)) pixels_[offset(x, y)] = color;
    }

    void fill(FrontendRect area, std::uint16_t color) noexcept {
        for (int y = area.y; y < area.y + area.height; ++y)
            for (int x = area.x; x < area.x + area.width; ++x) put(x, y, color);
    }

    void tint(FrontendRect area) noexcept {
        for (int y = area.y; y < area.y + area.height; ++y)
            for (int x = area.x; x < area.x + area.width; ++x)
                if (inside(x, y))
                    pixels_[offset(x, y)] =
                        frontend_panel_tint_rgb565(pixels_[offset(x, y)]);
    }

    // The 5-pixel bevel around a list box or dialog (DAT 114). Interior
    // pixels are left untouched.
    void frame(const FrontendWidgetArt& art, FrontendRect area) noexcept {
        if (art.list_frame.size() < frontend_list_frame_pixels) return;
        for (int y = 0; y < area.height; ++y) {
            for (int x = 0; x < area.width; ++x) {
                const int source = frontend_list_frame_source_index(
                    x, y, area.width, area.height);
                if (source >= 0)
                    put(area.x + x, area.y + y,
                        art.list_frame[static_cast<std::size_t>(source)]);
            }
        }
    }

    void text(const formats::SystemFont& font, std::string_view value, int x,
              int y, std::uint16_t color) noexcept {
        text_on(pixels_, font, value, x, y, color);
    }

    // Race overlays share the frontend font and the 640x480 RGB565 format.
    static void text_on(std::span<std::uint16_t> pixels, const formats::SystemFont& font,
                        std::string_view value, int x, int y, std::uint16_t color) noexcept {
        if (pixels.size() != frontend_width * frontend_height) return;
        for (const unsigned char c : value) {
            const auto& glyph = font.glyphs[c];
            for (std::uint32_t gy = 0U; gy < glyph.height; ++gy) {
                for (std::uint32_t gx = 0U; gx < glyph.width; ++gx) {
                    const unsigned coverage = font.coverage(c, gx, gy);
                    if (coverage == 0U) continue;
                    const int px = x + static_cast<int>(gx);
                    const int py = y + static_cast<int>(glyph.y_offset + gy);
                    if (inside(px, py))
                        pixels[offset(px, py)] = frontend_glyph_blend_rgb565(
                            pixels[offset(px, py)], color, coverage);
                }
            }
            x += static_cast<int>(glyph.width + glyph.spacing);
        }
    }

    [[nodiscard]] static int text_width(const formats::SystemFont& font,
                                        std::string_view value) noexcept {
        int width = 0;
        for (const unsigned char c : value)
            width += static_cast<int>(font.glyphs[c].width +
                                      font.glyphs[c].spacing);
        return width;
    }

    // Centring observed on the original "Yes no Box": two pixels left of the
    // arithmetic centre, truncating division. Text wider than its control
    // lands two pixels further left again, with the division rounding down
    // (observed on the two over-long About lines).
    void centered_text(const formats::SystemFont& font, std::string_view value,
                       FrontendRect area, std::uint16_t color) noexcept {
        const int spare = area.width - text_width(font, value);
        const int x = spare < 0 ? area.x - (1 - spare) / 2 - 4
                                : area.x + spare / 2 - 2;
        text(font, value, x,
             area.y + (area.height - static_cast<int>(font.line_height)) / 2,
             color);
    }

    // Text rule shared by controls: centred (see centered_text) with a black
    // copy underneath, offset by `shadow` pixels in both directions.
    void label(const formats::SystemFont& font, std::string_view value,
               FrontendRect area, std::uint16_t color = 0xffffU,
               int shadow = 2) noexcept {
        centered_text(font, value,
                      {area.x + shadow, area.y + shadow, area.width,
                       area.height},
                      0x0000U);
        centered_text(font, value, area, color);
    }

    void darken(FrontendRect area, unsigned red_shift, unsigned green_shift,
                unsigned blue_shift) noexcept {
        darken_on(pixels_, area, red_shift, green_shift, blue_shift);
    }

    static void darken_on(std::span<std::uint16_t> pixels, FrontendRect area,
                          unsigned red_shift, unsigned green_shift, unsigned blue_shift) noexcept {
        if (pixels.size() != frontend_width * frontend_height) return;
        for (int y = area.y; y < area.y + area.height; ++y)
            for (int x = area.x; x < area.x + area.width; ++x)
                if (inside(x, y))
                    pixels[offset(x, y)] = frontend_darken_rgb565(
                        pixels[offset(x, y)], red_shift, green_shift,
                        blue_shift);
    }

    // Quarter-brightness plate behind captions and disabled controls.
    void plate(FrontendRect area) noexcept { darken(area, 2U, 2U, 2U); }

    // As blit, skipping black source pixels.
    void blit_keyed(std::span<const std::uint16_t> source, int width,
                    int height, int x, int y) noexcept {
        if (width <= 0 || height <= 0 ||
            source.size() < static_cast<std::size_t>(width) *
                                static_cast<std::size_t>(height))
            return;
        for (int row = 0; row < height; ++row)
            for (int column = 0; column < width; ++column) {
                const auto color =
                    source[static_cast<std::size_t>(row * width + column)];
                if (color != 0U) put(x + column, y + row, color);
            }
    }

    // Left-anchored sliding window of DAT 110 (604x42): tinted interior,
    // 14-pixel top, bottom and right borders between y=72 and y=447.
    void window(std::span<const std::uint16_t> art, int width) noexcept {
        constexpr int art_width = 604;
        if (art.size() < static_cast<std::size_t>(art_width) * 42U ||
            width < 14 || width > art_width)
            return;
        tint({0, 86, width - 14, 347});
        for (int y = 0; y < 361; ++y)
            for (int x = 0; x < 14; ++x)
                put(width - 14 + x, 86 + y,
                    art[static_cast<std::size_t>((28 + x) * art_width +
                                                 y * 424 / 347)]);
        // Rows are read as one linear run, so the last column of each row
        // comes from the start of the following art row, as in the original.
        for (int row = 0; row < 14; ++row)
            for (int x = 0; x < width; ++x) {
                const int source = row * art_width + art_width + 1 - width + x;
                put(x, 72 + row, art[static_cast<std::size_t>(source)]);
                put(x, 433 + row,
                    art[static_cast<std::size_t>(source + 14 * art_width)]);
            }
    }

    // 189x25 slider track / text field artwork stretched to `area.width`.
    void strip(std::span<const std::uint16_t> art, FrontendRect area) noexcept {
        if (art.size() < 189U * 25U) return;
        for (int column = 0; column < area.width; ++column) {
            const int source_x = frontend_slider_source_x(column, area.width);
            if (source_x < 0) continue;
            for (int row = 0; row < 25; ++row)
                put(area.x + column, area.y + row,
                    art[static_cast<std::size_t>(row * 189 + source_x)]);
        }
    }

    // Opaque RGB565 copy of a width*height image.
    void blit(std::span<const std::uint16_t> source, int width, int height,
              int x, int y) noexcept {
        if (width <= 0 || height <= 0 ||
            source.size() < static_cast<std::size_t>(width) *
                                static_cast<std::size_t>(height))
            return;
        for (int row = 0; row < height; ++row)
            for (int column = 0; column < width; ++column)
                put(x + column, y + row,
                    source[static_cast<std::size_t>(row * width + column)]);
    }

    // Ordinary push button: fixed 23-pixel-high artwork at the top of the
    // control rectangle, label centred on it with a black shadow at +2,+2.
    void button(const FrontendWidgetArt& art, const formats::SystemFont& font,
                std::string_view caption, int x, int y, int width,
                bool focused, bool pressed = false) noexcept {
        const auto source = pressed   ? art.button_pressed
                            : focused ? art.button_focused
                                      : art.button;
        if (source.size() < frontend_button_art_pixels) return;
        for (int column = 0; column < width; ++column) {
            const int source_x = frontend_button_source_x(column, width);
            if (source_x < 0) continue;
            for (int row = 0; row < frontend_button_art_height; ++row)
                put(x + column, y + row,
                    source[static_cast<std::size_t>(
                        row * frontend_button_art_width + source_x)]);
        }
        // The pressed caption moves one pixel down-right over a 1-pixel shadow.
        const int push = pressed ? 1 : 0;
        this->label(font, caption,
                    {x + push, y + push, width, frontend_button_art_height},
                    0xffffU, pressed ? 1 : 2);
    }

private:
    [[nodiscard]] static constexpr bool inside(int x, int y) noexcept {
        return x >= 0 && y >= 0 && x < frontend_width && y < frontend_height;
    }
    [[nodiscard]] static constexpr std::size_t offset(int x, int y) noexcept {
        return static_cast<std::size_t>(y * frontend_width + x);
    }

    std::vector<std::uint16_t> pixels_;
};

// Dialog template 0xD1 ("Yes no Box", 370x204), centred on the screen. Control
// rectangles come from the pinned executable's RT_DIALOG resource.
inline constexpr FrontendRect yes_no_box{135, 138, 370, 204};
inline constexpr FrontendRect yes_no_box_question{145, 171, 350, 62};
inline constexpr FrontendRect yes_no_box_yes{174, 289, 118, 23};
inline constexpr FrontendRect yes_no_box_no{347, 289, 118, 23};

// `focused` is 0 for Yes, 1 for No and negative for neither.
inline void draw_yes_no_box(FrontendCanvas& canvas,
                            const FrontendWidgetArt& art,
                            const formats::SystemFont& font,
                            std::string_view question, int focused,
                            int pressed = -1) noexcept {
    canvas.tint(yes_no_box);
    canvas.frame(art, yes_no_box);
    // The black question panel covers one pixel beyond the template rectangle.
    canvas.fill({yes_no_box_question.x, yes_no_box_question.y,
                 yes_no_box_question.width + 1,
                 yes_no_box_question.height + 1}, 0x0000U);
    canvas.centered_text(font, question, yes_no_box_question, 0xffffU);
    canvas.button(art, font, "Yes", yes_no_box_yes.x, yes_no_box_yes.y,
                  yes_no_box_yes.width, focused == 0, pressed == 0);
    canvas.button(art, font, "No", yes_no_box_no.x, yes_no_box_no.y,
                  yes_no_box_no.width, focused == 1, pressed == 1);
}

// Dialog template 0xD2 ("Error", 452x204), centred on the screen: one message
// and an Ok button.
inline constexpr FrontendRect message_box{94, 138, 452, 204};
inline constexpr FrontendRect message_box_text{104, 176, 430, 59};
inline constexpr FrontendRect message_box_ok{261, 282, 118, 23};

inline void draw_message_box(FrontendCanvas& canvas,
                             const FrontendWidgetArt& art,
                             const formats::SystemFont& font,
                             std::string_view message, bool focused,
                             bool pressed = false) noexcept {
    canvas.tint(message_box);
    canvas.frame(art, message_box);
    canvas.fill({message_box_text.x, message_box_text.y,
                 message_box_text.width + 1, message_box_text.height + 1},
                0x0000U);
    canvas.centered_text(font, message, message_box_text, 0xffffU);
    canvas.button(art, font, "Ok", message_box_ok.x, message_box_ok.y,
                  message_box_ok.width, focused, pressed);
}

// Dialog template 0x8F (253x152): the race Pause box with "Start again",
// "Cancel race" and "Ok". Template 0x65 is its two-button variant.
inline constexpr FrontendRect pause_box{193, 164, 253, 152};
inline constexpr FrontendRect pause_box_title{200, 171, 239, 27};
inline constexpr std::array<FrontendRect, 3U> pause_box_buttons{{
    {225, 215, 188, 23}, {225, 250, 188, 23}, {225, 285, 188, 23}}};
inline constexpr std::array<FrontendRect, 2U> fun_pause_box_buttons{{
    {225, 250, 188, 23}, {225, 285, 188, 23}}};

inline void draw_pause_box(FrontendCanvas& canvas, const FrontendWidgetArt& art,
                           const formats::SystemFont& font,
                           int focused, int pressed = -1) noexcept {
    constexpr std::array<std::string_view, 3U> labels{"Start again",
                                                      "Cancel race", "Ok"};
    canvas.tint(pause_box);
    canvas.frame(art, pause_box);
    canvas.plate(pause_box_title);
    canvas.label(font, "Pause", pause_box_title);
    for (std::size_t i = 0U; i < labels.size(); ++i) {
        const auto& button = pause_box_buttons[i];
        canvas.button(art, font, labels[i], button.x, button.y, button.width,
                      focused == static_cast<int>(i),
                      pressed == static_cast<int>(i));
    }
}

inline void draw_fun_pause_box(FrontendCanvas& canvas, const FrontendWidgetArt& art,
                               const formats::SystemFont& font,
                               int focused, int pressed = -1) noexcept {
    constexpr std::array<std::string_view, 2U> labels{"Cancel race", "Ok"};
    canvas.tint(pause_box);
    canvas.frame(art, pause_box);
    canvas.plate(pause_box_title);
    canvas.label(font, "Pause", pause_box_title);
    for (std::size_t i = 0U; i < labels.size(); ++i) {
        const auto& button = fun_pause_box_buttons[i];
        canvas.button(art, font, labels[i], button.x, button.y, button.width,
                      focused == static_cast<int>(i),
                      pressed == static_cast<int>(i));
    }
}

}  // namespace mcr::render
