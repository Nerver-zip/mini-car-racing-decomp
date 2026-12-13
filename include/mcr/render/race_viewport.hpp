#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace mcr::render {

// One participant's world rectangle and status strip on the shared surface.
// Logical positions count down from the top. GL targets count up from the bottom.
struct NativeRaceViewport {
    static constexpr int status_source_y = 460;
    int x{};
    int y{};
    int width{640};
    int world_height{220};
    int status_height{20};
    int status_y{460};
    bool preserve_framebuffer{};
};

// The scene renderer projects onto a 640-wide scratch surface centered at
// x=320. Keep the middle 320 columns for a quadrant. Expand pairs before
// the full-width HUD pass so the final 2:1 upload preserves world pixels.
inline void frame_quadrant_world(std::span<std::uint16_t, 640 * 220> world) {
    std::array<std::uint16_t, 640> row;
    for (int y = 0; y < 220; ++y) {
        auto pixels = world.subspan(y * 640, 640);
        for (int x = 0; x < 320; ++x)
            row[2 * x] = row[2 * x + 1] = pixels[160 + x];
        std::copy(row.begin(), row.end(), pixels.begin());
    }
}

} // namespace mcr::render
