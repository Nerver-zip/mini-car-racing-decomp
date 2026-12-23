#pragma once

#include "mcr/render/presentation.hpp"

#include <algorithm>
#include <cstdint>

namespace mcr::hd {

// Every picture is 480 game pixels high. Wide ones show more to the sides, up
// to the shape of a 21:9 screen, and always at least the original 640.
struct Screen {
    double width{640}, height{480}; // game pixels
    render::Viewport at;            // in the output
};

inline constexpr double widest_screen = 1140;

// Where the original 640 pixels in the middle of a wider picture are shown.
[[nodiscard]] constexpr render::Viewport middle_of(const Screen &screen) noexcept {
    const double scale = screen.at.width / screen.width;
    const int left = static_cast<int>((screen.width - 640.0) / 2 * scale + 0.5);
    return {screen.at.x + left, screen.at.y, screen.at.width - 2 * left, screen.at.height};
}

// `whole` asks for a picture of whole game pixels, which `scale` then enlarges.
[[nodiscard]] constexpr Screen place_screen(render::Extent output, bool wide, bool whole,
                                            render::ScalePolicy scale,
                                            Screen screen = {}) noexcept {
    if (wide && !output.empty())
        screen.width = std::clamp(480.0 * output.width / output.height, 640.0, widest_screen);
    if (whole) {
        screen.width = static_cast<int>(screen.width) / 2 * 2;
        screen.at = render::place_picture({static_cast<int>(screen.width), static_cast<int>(screen.height)}, output, scale);
        return screen;
    }
    const double fit = std::min(output.width / screen.width, output.height / screen.height);
    const int width = std::min(output.width, static_cast<int>(screen.width * fit + 0.5));
    const int height = std::min(output.height, static_cast<int>(screen.height * fit + 0.5));
    screen.at = {(output.width - width) / 2, (output.height - height) / 2, width, height};
    return screen;
}

} // namespace mcr::hd
