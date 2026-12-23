#pragma once

#include "mcr/formats/asphalt_duell_system_font.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace mcr::render {

struct FrontendRect {
    int x{};
    int y{};
    int width{};
    int height{};

    [[nodiscard]] constexpr bool contains(int px, int py) const noexcept {
        return px >= x && py >= y && px < x + width && py < y + height;
    }
};

// One drawing step of a canvas, so the same screen can be drawn again at
// another size. Art and fonts are borrowed: use a step while they live.
struct FrontendStep {
    enum class Kind : std::uint8_t {
        picture, // `from` in `pixels` stretched over `to`
        cutout,  // a rendered object, which every renderer makes for itself
        letters, // `coverage` of a HUD letter picture in `color`
        fill,
        shade, // every channel shifted right
        text,
        pointer
    };
    Kind kind{};
    FrontendRect to{};
    FrontendRect from{};
    int source_width{};
    const std::uint16_t *pixels{};
    const std::uint8_t *coverage{};
    bool keyed{};  // black pixels are left out
    bool turned{}; // art rows run along the target's columns
    std::uint16_t color{};
    std::array<unsigned, 3> shifts{};
    const formats::SystemFont *font{};
    std::string text{};
    unsigned frame{}; // of the pointer
};

// A race that a menu panel is opened over.
struct FrontendBackdrop {
    std::span<const std::uint16_t> pixels; // 640x480
    // In Enhanced graphics: the whole window as RGBA, top row first.
    std::span<const std::uint8_t> window;
    int width{}, height{};
};

} // namespace mcr::render
