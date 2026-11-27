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
// `button_focused` 113 and `list_frame` 114.
struct FrontendWidgetArt {
    std::span<const std::uint16_t> button;
    std::span<const std::uint16_t> button_focused;
    std::span<const std::uint16_t> list_frame;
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
        for (const unsigned char c : value) {
            const auto& glyph = font.glyphs[c];
            for (std::uint32_t gy = 0U; gy < glyph.height; ++gy) {
                for (std::uint32_t gx = 0U; gx < glyph.width; ++gx) {
                    const unsigned coverage = font.coverage(c, gx, gy);
                    if (coverage == 0U) continue;
                    const int px = x + static_cast<int>(gx);
                    const int py = y + static_cast<int>(glyph.y_offset + gy);
                    if (inside(px, py))
                        pixels_[offset(px, py)] = frontend_glyph_blend_rgb565(
                            pixels_[offset(px, py)], color, coverage);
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
    // arithmetic centre, truncating division.
    void centered_text(const formats::SystemFont& font, std::string_view value,
                       FrontendRect area, std::uint16_t color) noexcept {
        text(font, value,
             area.x + (area.width - text_width(font, value)) / 2 - 2,
             area.y + (area.height - static_cast<int>(font.line_height)) / 2,
             color);
    }

    // Text rule shared by every control: centred (see centered_text) with a
    // black copy offset by +2,+2 underneath.
    void label(const formats::SystemFont& font, std::string_view value,
               FrontendRect area, std::uint16_t color = 0xffffU) noexcept {
        FrontendRect shadow = area;
        shadow.x += 2;
        shadow.y += 2;
        centered_text(font, value, shadow, 0x0000U);
        centered_text(font, value, area, color);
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
                bool focused) noexcept {
        const auto source = focused ? art.button_focused : art.button;
        if (source.size() < frontend_button_art_pixels) return;
        for (int column = 0; column < width; ++column) {
            const int source_x = frontend_button_source_x(column, width);
            if (source_x < 0) continue;
            for (int row = 0; row < frontend_button_art_height; ++row)
                put(x + column, y + row,
                    source[static_cast<std::size_t>(
                        row * frontend_button_art_width + source_x)]);
        }
        this->label(font, caption, {x, y, width, frontend_button_art_height});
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
                            std::string_view question, int focused) noexcept {
    canvas.tint(yes_no_box);
    canvas.frame(art, yes_no_box);
    // The black question panel covers one pixel beyond the template rectangle.
    canvas.fill({yes_no_box_question.x, yes_no_box_question.y,
                 yes_no_box_question.width + 1,
                 yes_no_box_question.height + 1}, 0x0000U);
    canvas.centered_text(font, question, yes_no_box_question, 0xffffU);
    canvas.button(art, font, "Yes", yes_no_box_yes.x, yes_no_box_yes.y,
                  yes_no_box_yes.width, focused == 0);
    canvas.button(art, font, "No", yes_no_box_no.x, yes_no_box_no.y,
                  yes_no_box_no.width, focused == 1);
}

// Dialog template 0x8F (253x152): the race Pause box with "Start again",
// "Cancel race" and "Ok". Template 0x65 is its two-button variant.
inline constexpr FrontendRect pause_box{193, 164, 253, 152};
inline constexpr FrontendRect pause_box_title{200, 171, 239, 27};
inline constexpr std::array<FrontendRect, 3U> pause_box_buttons{{
    {225, 215, 188, 23}, {225, 250, 188, 23}, {225, 285, 188, 23}}};

inline void draw_pause_box(FrontendCanvas& canvas, const FrontendWidgetArt& art,
                           const formats::SystemFont& font,
                           int focused) noexcept {
    constexpr std::array<std::string_view, 3U> labels{"Start again",
                                                      "Cancel race", "Ok"};
    canvas.tint(pause_box);
    canvas.frame(art, pause_box);
    canvas.label(font, "Pause", pause_box_title);
    for (std::size_t i = 0U; i < labels.size(); ++i) {
        const auto& button = pause_box_buttons[i];
        canvas.button(art, font, labels[i], button.x, button.y, button.width,
                      focused == static_cast<int>(i));
    }
}

}  // namespace mcr::render
