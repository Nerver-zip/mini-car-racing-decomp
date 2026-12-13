#include "race/scene/hud_frame.hpp"

#include "mcr/render/native_renderer.hpp"

#include <cstdint>
#include <iostream>
#include <utility>
#include <vector>

namespace {
using mcr::app::race::HudFrame;
using mcr::app::race::HudState;

void prepare_frame(mcr::render::NativeFrameOptions &frame, const HudState &hud) {
    HudFrame draw(hud);
    draw.state.time_trial_details_visible = false;
    draw.state.ordinal_place = 1U;
    draw.state.ordinal_color565 = 0xffecU;
    draw.versus.emplace().wrong_way = mcr::formats::HudSprite{1, 1, {8}};
    draw.markers.push_back({{31, 27}, {255, 0, 0}});
    draw.markers.push_back({{33, 29}, {0, 0, 255}});
    frame.race_hud = std::move(draw);
}
} // namespace

int main() {
    // Only the scene's HUD storage survives preparation. Drawing can be
    // repeated for a capture or a paused frame without a new simulation tick.
    HudState hud;
    hud.big_digits[2] = mcr::formats::HudSprite{1, 1, {8}};
    hud.ordinal_suffixes[1] = mcr::formats::HudSprite{1, 1, {8}};
    hud.versus_banners.wrong_way = true;
    hud.versus_banners.race_tick = 61;
    mcr::render::NativeFrameOptions frame;
    prepare_frame(frame, hud);

    constexpr auto width = HudFrame::width;
    constexpr auto height = HudFrame::height;
    for (const std::uint16_t background : {0x1234U, 0x5678U}) {
        std::vector<std::uint16_t> pixels(width * height, background);
        auto expected = pixels;
        expected[159] = 0xffecU;              // Second place
        expected[9 * width + 160] = 0xffecU;  // Ordinal suffix
        expected[40 * width + 320] = 0xf800U; // Wrong way
        // Overlapping markers must preserve driver order.
        mcr::render::hud_draw_minimap_marker(expected, width, height, 31, 27, {255, 0, 0});
        mcr::render::hud_draw_minimap_marker(expected, width, height, 33, 29, {0, 0, 255});
        frame.race_hud(pixels);
        if (pixels != expected) {
            std::cerr << "Deferred Versus HUD changed after frame preparation\n";
            return 1;
        }
    }
}
