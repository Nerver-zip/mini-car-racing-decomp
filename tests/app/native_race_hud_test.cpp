#include "race/scene/hud_frame.hpp"
#include "race/scene/fleet.hpp"

#include "mcr/render/native_renderer.hpp"
#include "mcr/app/championship_viewports.hpp"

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
    {
        mcr::app::race::OpponentFleet fleet;
        mcr::simulation::OriginalVehicleState subject;
        const auto solo = fleet.effect_sources(subject);
        if (solo.size() != 1 || solo.data() != &subject) return 1;
        fleet.states.resize(8);
        for (const auto &owner : fleet.states) {
            const auto sources = fleet.effect_sources(owner);
            if (sources.data() != fleet.states.data() || sources.size() != fleet.states.size()) {
                std::cerr << "Camera owner duplicated or missing effect source\n";
                return 1;
            }
        }
    }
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
    {
        // Identity rotation, one screen pixel per local unit, lower-left camera.
        // The first hidden draw changes the gate, then the simulation fades in.
        mcr::app::race::VehicleIndicator arrow;
        std::array<float, 16> camera{};
        camera[0] = camera[5] = camera[10] = 256;
        camera[15] = 1;
        const mcr::render::NativeRaceViewport view{0, 240, 320, 220, 20, 460, 2, 4};
        std::vector<std::uint16_t> screen(width * height);
        arrow.project(camera, {-1.5707963F, 0, 0}, {320, 110});
        arrow.composite(screen, view, 0, 0x047f);
        if (!arrow.hidden || screen[350 * width + 160]) return 1;
        for (int i = 0; i < 64; ++i)
            arrow.alpha = mcr::render::hidden_vehicle_arrow_next_alpha(arrow.alpha, arrow.hidden);
        arrow.project(camera, {-1.5707963F, 0, 0}, {420, 110});
        arrow.composite(screen, view, 1, 0x047f);
        if (arrow.hidden || arrow.alpha != 255 || screen[350 * width + 135] != 0x045e ||
            screen[350 * width + 134] || screen[350 * width + 197] != 0x045e ||
            screen[350 * width + 198] || screen[350 * width + 260]) {
            std::cerr << "Last hidden pose, edge coverage or 565 opacity changed\n";
            return 1;
        }
        arrow.alpha = mcr::render::hidden_vehicle_arrow_next_alpha(arrow.alpha, arrow.hidden);
        arrow.project(camera, {-1.5707963F, 0, 0}, {478, 219});
        arrow.composite(screen, view, 0, 0x047f);
        if (arrow.alpha != 247 || !arrow.hidden || !screen[459 * width + 319] ||
            screen[459 * width + 320] || screen[460 * width + 319]) return 1;
    }

    // Single-view HudFrame must composite VehicleIndicator BEFORE HUD sprites
    // and draw Lapping Bonus (DAT 237) centered between False Start and Cash.
    {
        HudState single_hud;
        single_hud.big_digits[2] = mcr::formats::HudSprite{1, 1, {8}};
        single_hud.ordinal_suffixes[1] = mcr::formats::HudSprite{1, 1, {8}};
        single_hud.versus_banners.lapping_bonus_ticks = 180;
        HudFrame draw(single_hud);
        mcr::app::race::VehicleIndicator single_arrow;
        std::array<float, 16> camera{};
        camera[0] = camera[5] = camera[10] = 256.0F;
        camera[15] = 1.0F;
        single_arrow.project(camera, {-mcr::render::kVehicleIndicatorQuarterTurn, 0.0F, 0.0F},
                             {320, 45});
        single_arrow.alpha = 255;
        draw.indicator = &single_arrow;
        draw.state.time_trial_details_visible = false;
        draw.state.marker_rgb = {0, 128, 255};
        draw.versus.emplace().lapping_bonus = mcr::formats::HudSprite{20, 10, std::vector<std::uint8_t>(200, 8)};
        std::vector<std::uint16_t> pixels(width * height, 0x0000U);
        draw(pixels, 0U);
        // Overlapping pixel at (320, 45) must have the Lapping Bonus banner color
        // (drawn after indicator), while arrowhead pixel below at (327, 52) keeps arrow color.
        const auto banner_px = mcr::render::hud_rgb565(254, 175, 0);
        if (pixels[45 * width + 320] != banner_px || pixels[52 * width + 327] == 0U ||
            pixels[52 * width + 327] == banner_px) {
            std::cerr << "Single-view indicator layering or lapping bonus failed\n";
            return 1;
        }
    }
    for (const std::uint16_t background : {0x1234U, 0x5678U}) {
        std::vector<std::uint16_t> pixels(width * height, background);
        auto expected = pixels;
        expected[159] = 0xffecU;              // Second place
        expected[9 * width + 160] = 0xffecU;  // Ordinal suffix
        expected[40 * width + 320] = 0xf800U; // Wrong way
        // Overlapping markers must preserve driver order.
        mcr::render::hud_draw_minimap_marker(expected, width, height, 31, 27, {255, 0, 0});
        mcr::render::hud_draw_minimap_marker(expected, width, height, 33, 29, {0, 0, 255});
        frame.race_hud(pixels, 0U);
        if (pixels != expected) {
            std::cerr << "Deferred Versus HUD changed after frame preparation\n";
            return 1;
        }
    }

    // Each draw borrows its seat's HUD. Only the final seat draws the map.
    hud.big_digits[1] = mcr::formats::HudSprite{1, 1, {8}};
    hud.small_digits[1] = mcr::formats::HudSprite{2, 1, {8, 8}};
    hud.small_digits[2] = mcr::formats::HudSprite{2, 1, {8, 8}};
    hud.lap_label = mcr::formats::HudSprite{1, 1, {8}};
    hud.status_strip = mcr::formats::HudImage{2, 1, {1, 2}};
    hud.health_frames = {{1, 1, {3}}};
    hud.minimap = mcr::formats::CourseMinimapMask{155, 155, std::vector<std::uint8_t>(155 * 155)};
    hud.minimap->pixels[78 * 155 + 77] = 8;
    mcr::formats::SystemFont font;
    font.line_height = 22;
    font.glyphs['A'] = {1, 0, 1, 2, 0};
    font.glyphs['B'] = {1, 0, 14, 2, 0};
    font.pixels = {15};
    mcr::app::ChampionshipLocalInputMap seats{};
    seats[0] = {4, 0};
    for (std::size_t count = 2; count <= 4; ++count) {
        seats[count - 1] = {static_cast<std::uint8_t>(count - 1), 1};
        auto views = mcr::app::championship_viewports(seats).value();
        std::vector<std::uint16_t> screen;
        std::vector<std::uint16_t> world(width * height, 0x1234);
        for (std::size_t i = 0; i < count; ++i) {
            HudFrame draw(hud);
            draw.viewport = views.players[i].target;
            draw.tag_font = i == 0 ? &font : nullptr;
            draw.local_name = "A";
            draw.state.time_trial_details_visible = false;
            draw.state.ordinal_place = 1;
            draw.state.ordinal_color565 = 0xffec;
            draw.state.lap = 1;
            draw.state.health = 0;
            draw.versus.emplace().wrong_way = mcr::formats::HudSprite{1, 1, {8}};
            mcr::render::compose_race_view(screen, world, *draw.viewport);
            draw(screen);
        }
        auto at = [&](int x, int y) { return screen.at(y * width + x); };
        const bool compact = count > 2;
        const int center = compact ? 160 : 320;
        const int map_x = count == 2 ? 87 : count == 3 ? 480 : 320;
        const int map_y = count == 3 ? 360 : 240;
        if (at(0, 0) != 1 || at(1, 460) != 2 ||
            at(compact ? 162 : 161, compact ? 3 : 2) != 3 ||
            at(center, 123) != 0xffff || at(center, 363) != 0x1234 ||
            at(center - 5, 120) != 0x0085 || at(center - 6, 120) != 0x1234 ||
            at(map_x, map_y) != 0xffff || at(1, 240) != 0 ||
            at(center, 24) != 0xf800 || at(center, 264) != 0xf800 ||
            at(40, 22) != 0xffff || at(40, compact ? 440 : 418) != 0xffff ||
            at(compact ? 78 : 159, 22) != 0xffec ||
            (compact && (at(320, 20) != 0 || at(560, 22) != 0xffff ||
                         at(600, 22) != 0xffec || at(482, 3) != 3)) ||
            (count == 3 && at(560, 440) != 0) ||
            (count == 4 && at(560, 440) != 0xffff)) {
            std::cerr << "Split HUD placement failed for " << count << " seats\n";
            return 1;
        }
    }
}
