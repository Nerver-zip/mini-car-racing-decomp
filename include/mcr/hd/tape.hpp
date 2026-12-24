#pragma once

#include "mcr/formats/art_id.hpp"
#include "mcr/formats/asphalt_duell_hud_sprite.hpp"
#include "mcr/formats/asphalt_duell_minimap.hpp"
#include "mcr/formats/asphalt_duell_system_font.hpp"
#include "mcr/render/frontend_canvas.hpp"
#include "mcr/render/frontend_course_preview.hpp"
#include "mcr/render/race_viewport.hpp"
#include "mcr/render/time_trial_hud.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::hd {

// Flat pictures as a list of drawing steps in game pixels. The game composes
// its menus and HUD from the same few operations, so replaying the list at the
// output size gives the same picture with better art and sharp text.
struct Tape {
    enum class Kind : std::uint8_t {
        picture,  // `art`, or `pixels` when no better source is known
        fill,
        modulate, // multiply and add, for tinted panels and dark plates
        text,
        minimap,
        disc,     // round vehicle marker
        cross,    // flag marker
        route,    // course preview line: moment and direction in `color`, and in
                  // `add` how far its two colors are mixed with white
        custom    // drawn by the caller
    };
    // Original RGB565 pixels without a known source.
    struct Pixels {
        int width{}, height{};
        std::vector<std::uint16_t> data;
    };
    struct Step {
        Kind kind{};
        double x{}, y{}, width{}, height{};
        double scale{1}; // of a route
        // Part of the picture that is shown, from 0 to 1.
        std::array<double, 4> source{0, 0, 1, 1};
        std::array<float, 4> color{1, 1, 1, 1};
        std::array<float, 3> add{};
        formats::ArtId art{};
        bool keyed{};  // black is transparent
        bool opaque{}; // black covers what is below, also where the art has it as clear
        bool part{};   // `source` borders on other art, which must not show
        bool turned{}; // art rows run along the target's columns
        // A slice of leaning letters: its lower edge lies this many game pixels
        // further left, and `source` counts game pixels of the art.
        double lean{};
        int tag{};     // of a custom step
        const formats::SystemFont *font{};
        std::string text{};
        std::shared_ptr<const Pixels> pixels{};
        const formats::CourseMinimapMask *mask{};
    };
    std::vector<Step> steps;
};

// Records a race HUD that was laid out for 640x480 and moves its parts to the
// matching edge of a wider picture.
struct HudTape : Tape {
    double width{640};
    render::NativeRaceViewport view{0, 0, 640, 460, 20, 460, 0, 1};
    render::HudPlace place{render::HudPlace::left};
    [[nodiscard]] double shift() const noexcept;
};

inline void hud_place(HudTape &tape, render::HudPlace place) noexcept { tape.place = place; }
void hud_put(HudTape &tape, std::size_t width, std::size_t height, long x, long y,
             std::uint16_t color);
void hud_draw_sprite(HudTape &tape, std::size_t width, std::size_t height, long x, long y,
                     const formats::HudSprite &sprite, std::uint8_t r, std::uint8_t g,
                     std::uint8_t b);
void hud_draw_minimap(HudTape &tape, std::size_t width, std::size_t height, long x, long y,
                      const formats::CourseMinimapMask &mask);
void hud_draw_marker(HudTape &tape, std::size_t width, std::size_t height, long x, long y,
                     const formats::MinimapPixel &at, std::array<std::uint8_t, 3> rgb);
void hud_draw_flag(HudTape &tape, std::size_t width, std::size_t height, long x, long y,
                   const formats::MinimapPixel &at);
void hud_copy_tile(HudTape &tape, std::size_t width, std::size_t height,
                   const formats::HudImage &image, std::size_t left, std::size_t top,
                   bool keyed = false);
void hud_copy_tile(HudTape &tape, std::size_t width, std::size_t height,
                   const formats::TextureBankFrame &image, std::size_t left, std::size_t top,
                   bool keyed = false);
void hud_name(HudTape &tape, const formats::SystemFont &font, std::string_view name, int x, int y,
              int text_y, int width);
void hud_dividers(HudTape &tape, std::size_t count);

// Where the pixels that menus draw come from. Fill it once and play any
// number of recorded canvases.
class MenuArt {
  public:
    // `count` pictures of the same size, one below the other.
    void add(std::span<const std::uint16_t> pixels, int width, int height, formats::ArtId art);
    void add(std::span<const std::uint8_t> letters, formats::ArtId art);

    // Pictures that change while a screen is open.
    struct Preview {
        const void *pixels{};
        formats::ArtId landscape{}, route{};
        float phase{}; // 0 to 1
        bool reverse{};
        // For a smaller map on a ground that is not from the archive.
        std::shared_ptr<const Tape::Pixels> ground{};
        render::FrontendRouteLight light{};
    } preview;
    const void *backdrop{}; // the picture behind the first step

    enum Tag : int { rendered_object = 1, behind, pointer };
    [[nodiscard]] Tape tape(std::span<const render::FrontendStep> steps) const;

  private:
    struct Source {
        const std::uint16_t *end{};
        int width{}, height{};
        formats::ArtId art;
    };
    std::map<const std::uint16_t *, Source> pixels_; // by first pixel
    std::map<const std::uint8_t *, formats::ArtId> letters_;
};

} // namespace mcr::hd
