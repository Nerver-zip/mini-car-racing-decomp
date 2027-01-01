#include "mcr/formats/asphalt_duell_minimap.hpp"
#include "mcr/render/time_trial_hud.hpp"
#include "mcr/render/vehicle_indicator.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <utility>
#include <vector>

namespace {
int failures = 0;
#define CHECK(c) do { if (!(c)) { std::cerr << __FILE__ << ':' << __LINE__ << " CHECK failed: " #c "\n"; ++failures; } } while (false)

mcr::formats::HudSprite solid(std::uint32_t w, std::uint32_t h) {
    mcr::formats::HudSprite s;
    s.width = w;
    s.height = h;
    s.coverage.assign(static_cast<std::size_t>(w) * h, 8U);
    return s;
}
}

int main() {
    using namespace mcr::render;

    // Measured HUD anchors. The original full frames place the LAP label and
    // lap digit with their first sprite row at y=0, and the English `BT:`
    // label (its first ink row is row 1) at y=19. The earlier y=1/20 constants
    // put the glyphs one pixel low (lap-region MAE 8.09 -> 1.14).
    CHECK(kHudLapLabelX == 9);
    CHECK(kHudLapLabelY == 0);
    CHECK(kHudLapDigitX == 40);
    CHECK(kHudLapDigitY == 0);
    CHECK(kHudBestLabelX == 480);
    CHECK(kHudBestLabelY == 19);

    // Health-level quantisation measured on the original course-30 damage
    // frames: 80/80 -> 50 px (level 10), 60/80 -> 40 px (8), 40/80 -> 25 px (5),
    // 20/80 -> 10 px (2). The course-0 finish frame is 58/80 -> 35 px (7).
    // 0x43e0d4..0x43e129 gives trunc((health - 1) * 11 / max): the phase-matched
    // course-0 pause shows a full bar at 75/80.
    CHECK(hud_health_level(80, 80) == 10);
    CHECK(hud_health_level(78, 80) == 10);
    CHECK(hud_health_level(75, 80) == 10);
    CHECK(hud_health_level(73, 80) == 9);
    CHECK(hud_health_level(65, 80) == 8);
    CHECK(hud_health_level(1, 80) == 0);
    CHECK(hud_health_level(60, 80) == 8);
    CHECK(hud_health_level(58, 80) == 7);
    CHECK(hud_health_level(40, 80) == 5);
    CHECK(hud_health_level(20, 80) == 2);
    CHECK(hud_health_level(0, 80) == 0);
    CHECK(hud_health_level(-999920, 80) == 0);

    // Palette run image: three colours need two index bits; runs are the
    // upper bits plus one, and zero entries leave the frame untouched.
    const std::array<unsigned char, 32U> coded{
        1, 0, 0, 0, 4, 0, 0, 0, 1, 0, 0, 0, 32, 0, 0, 0, 0, 0, 0, 0,
        3, 0, 0, 0, 0x11, 0x11, 0x22, 0x22, 0x05, 0x00, 0x06, 0x00};
    const auto image = mcr::formats::decode_hud_image(std::as_bytes(std::span{coded}));
    CHECK(image && image->width == 4U && image->height == 1U);
    CHECK(image && image->pixels ==
                       (std::vector<std::uint16_t>{0x1111, 0x1111, 0x2222, 0x2222}));
    CHECK(!mcr::formats::decode_hud_image(
        std::as_bytes(std::span{coded}.first(28U))));

    // Full 640x480 frame: strip rows are written at y = 460..479 only.
    const mcr::formats::HudImage strip{
        640U, 20U, std::vector<std::uint16_t>(640U * 20U, 0x2104U)};
    std::vector<std::uint16_t> frame(640U * 480U, 0U);
    {
        const mcr::formats::HudSprite digit{2U, 1U, {8U, 8U}};
        const mcr::formats::HudSprite suffix{1U, 1U, {8U}};
        hud_draw_fun_solo_rank(frame, 640U, 480U, digit, suffix);
        CHECK(frame[158U] == 0x67ecU && frame[159U] == 0x67ecU &&
              frame[9U * 640U + 160U] == 0x67ecU && frame[160U] == 0U &&
              frame[157U] == 0U && frame[161U] == 0U);
        std::fill(frame.begin(), frame.end(), 0U);
    }
    {
        std::array<std::optional<mcr::formats::HudSprite>, 10U> digits{};
        std::array<std::optional<mcr::formats::HudSprite>, 4U> suffixes{};
        CHECK(versus_rank_color565(0, 1) == 0x67ecU);
        CHECK(versus_rank_color565(1, 2) == 0xffecU);
        CHECK(versus_rank_color565(2, 3) == 0xf904U);
        CHECK(versus_rank_color565(2, 4) == 0xffecU);
        CHECK(versus_rank_color565(3, 5) == 0xf904U);
        CHECK(versus_rank_color565(1, 6) == 0x67ecU);
        CHECK(versus_rank_color565(3, 8) == 0xffecU);
        CHECK(versus_rank_color565(4, 8) == 0xf904U);
        digits[2U] = solid(3U, 1U); // place 1 uses digit 2 / DAT 200
        suffixes[0U] = solid(1U, 1U);
        suffixes[1U] = solid(2U, 1U); // DAT 220 (`ND`)
        suffixes[2U] = solid(3U, 1U);
        suffixes[3U] = solid(4U, 1U); // DAT 222 (`TH`), reused for 4th..8th
        hud_draw_ordinal_rank(frame, 640U, 480U, digits, suffixes, 1U,
                              0xffecU);
        CHECK(frame[157U] == 0xffecU && frame[158U] == 0xffecU &&
              frame[159U] == 0xffecU);
        CHECK(frame[9U * 640U + 160U] == 0xffecU &&
              frame[9U * 640U + 161U] == 0xffecU &&
              frame[9U * 640U + 162U] == 0U);
        std::fill(frame.begin(), frame.end(), 0U);
        digits[8U] = solid(1U, 1U);
        hud_draw_ordinal_rank(frame, 640U, 480U, digits, suffixes, 7U,
                              0xf904U);
        CHECK(frame[159U] == 0xf904U);
        CHECK(frame[9U * 640U + 160U] == 0xf904U &&
              frame[9U * 640U + 163U] == 0xf904U &&
              frame[9U * 640U + 164U] == 0U);
        std::fill(frame.begin(), frame.end(), 0U);
        hud_draw_ordinal_rank(frame, 640U, 480U, digits, suffixes, 8U,
                              0xf904U);
        CHECK(std::all_of(frame.begin(), frame.end(),
                          [](std::uint16_t pixel) { return pixel == 0U; }));
    }
    hud_draw_status_strip(frame, 640U, 480U, strip);
    CHECK(frame[459U * 640U + 10U] == 0U);
    CHECK(frame[460U * 640U + 10U] == 0x2104U);
    CHECK(frame[479U * 640U + 10U] == 0x2104U);

    // Versus keeps the common lap HUD but suppresses Time-Trial-only best and
    // running-time labels/digits at the top right.
    {
        std::vector<std::uint16_t> versus_frame(640U * 480U, 0U);
        TimeTrialHudSprites sprites;
        sprites.lap_label = solid(1U, 1U);
        sprites.best_label = solid(1U, 1U);
        sprites.colon = solid(1U, 1U);
        sprites.big_digits[1U] = solid(1U, 1U);
        sprites.big_digits[2U] = solid(3U, 1U);
        sprites.ordinal_suffixes[1U] = solid(2U, 1U);
        for (auto& digit : sprites.small_digits) digit = solid(1U, 1U);
        TimeTrialHudState state;
        state.lap = 1;
        state.best_centis = 1234;
        state.time_centis = 5678;
        state.time_trial_details_visible = false;
        state.ordinal_place = 1U;
        state.ordinal_color565 = 0xffecU;
        draw_time_trial_hud(versus_frame, 640U, 480U, sprites, state, nullptr);
        CHECK(versus_frame[9U] == 0xffffU); // common LAP label remains
        CHECK(versus_frame[40U] == 0xffffU); // common lap digit remains
        CHECK(versus_frame[157U] == 0xffecU &&
              versus_frame[159U] == 0xffecU); // versus rank remains visible
        CHECK(versus_frame[9U * 640U + 160U] == 0xffecU);
        CHECK(versus_frame[19U * 640U + 480U] == 0U); // no BT label
        CHECK(versus_frame[20U * 640U + 500U] == 0U); // no best-time digits
        CHECK(versus_frame[40U * 640U + 500U] == 0U); // no running-time digits
    }

    // The health slot takes the frame of its level, opaque.
    std::vector<mcr::formats::HudImage> bars;
    for (std::uint16_t level = 0U; level <= 10U; ++level) {
        bars.push_back({50U, 6U, std::vector<std::uint16_t>(300U, level)});
    }
    std::fill(frame.begin(), frame.end(), 0xffffU);
    hud_draw_status_health(frame, 640U, 480U, bars, 70, 80);
    CHECK(frame[462U * 640U + 161U] == 9U);
    CHECK(frame[467U * 640U + 210U] == 9U);
    CHECK(frame[461U * 640U + 161U] == 0xffffU);
    CHECK(frame[462U * 640U + 211U] == 0xffffU);
    hud_draw_status_health(frame, 640U, 480U, bars, 0, 80);
    CHECK(frame[464U * 640U + 170U] == 0U);

    // An image set holds a count, runtime pointers and sized images.
    const std::array<unsigned char, 38U> set{
        0x41, 0x52, 2, 3, 1, 0, 0, 0, 0, 0, 0, 0,
        1, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0, 26, 0, 0, 0, 0, 0, 0, 0,
        1, 0, 0x34, 0x12, 0x02, 0x00};
    const auto images =
        mcr::formats::decode_hud_image_set(std::as_bytes(std::span{set}));
    CHECK(images && images->size() == 1U &&
          images->front().pixels == (std::vector<std::uint16_t>{0x1234, 0x1234}));

    // Pinned Fun strip: three 16px icons and three 8px count frames.
    mcr::formats::TextureBank weapon_icons;
    for (std::uint16_t i = 0; i < 9U; ++i)
        weapon_icons.frames.push_back({0U, 1U, 1U, {static_cast<std::uint16_t>(100U + i)}});
    std::vector<mcr::formats::HudImage> ammo_frames;
    for (std::uint16_t i = 0; i < 6U; ++i)
        ammo_frames.push_back({1U, 1U, {static_cast<std::uint16_t>(200U + i)}});
    std::vector<std::uint16_t> equipment_frame(640U * 480U, 7U);
    hud_draw_fun_front_equipment(equipment_frame, 640U, 480U, weapon_icons, ammo_frames,
                                 {8, 0, -1}, {0U, 11U, 4U});
    CHECK(equipment_frame[462U * 640U + 2U] == 108U);
    CHECK(equipment_frame[462U * 640U + 18U] == 200U);

    mcr::formats::TextureBank rear_icons;
    for (std::uint16_t i = 0; i < 5U; ++i)
        rear_icons.frames.push_back({0U, 1U, 1U, {static_cast<std::uint16_t>(300U + i)}});
    hud_draw_fun_rear_equipment(equipment_frame, 640U, 480U, rear_icons, ammo_frames, 3, 1U);
    CHECK(equipment_frame[462U * 640U + 90U] == 303U);
    CHECK(equipment_frame[462U * 640U + 106U] == 201U);
    hud_draw_fun_rear_equipment(equipment_frame, 640U, 480U, rear_icons, ammo_frames, 4, 0U);
    CHECK(equipment_frame[462U * 640U + 90U] == 304U);
    hud_draw_fun_extra_equipment(equipment_frame, 640U, 480U, rear_icons, ammo_frames, 1, 2U);
    CHECK(equipment_frame[462U * 640U + 120U] == 303U);
    CHECK(equipment_frame[462U * 640U + 136U] == 202U);
    hud_draw_fun_extra_equipment(equipment_frame, 640U, 480U, rear_icons, ammo_frames, -1, 0U);
    CHECK(equipment_frame[462U * 640U + 120U] == 303U);
    CHECK(equipment_frame[462U * 640U + 106U] == 200U);
    hud_draw_fun_rear_equipment(equipment_frame, 640U, 480U, rear_icons, ammo_frames, -1, 4U);
    CHECK(equipment_frame[462U * 640U + 90U] == 304U);
    CHECK(equipment_frame[462U * 640U + 28U] == 100U);
    CHECK(equipment_frame[462U * 640U + 44U] == 202U);
    CHECK(equipment_frame[462U * 640U + 54U] == 7U);
    hud_draw_fun_front_equipment(equipment_frame, 640U, 480U, weapon_icons, ammo_frames,
                                 {0, -1, -1}, {10U, 0U, 0U});
    CHECK(equipment_frame[462U * 640U + 18U] == 201U);
    hud_draw_fun_front_equipment(equipment_frame, 640U, 480U, weapon_icons, ammo_frames,
                                 {0, -1, -1}, {0U, 0U, 0U});
    CHECK(equipment_frame[462U * 640U + 18U] == 200U);

    // Timer layout: 6 digits of 13 px and 2 colons of 8 px, starting at x = 500.
    std::vector<std::uint16_t> timer(640U * 80U, 0U);
    std::array<std::optional<mcr::formats::HudSprite>, 10U> digits;
    for (auto& d : digits) d = solid(1U, 1U);
    const auto colon = solid(1U, 1U);
    hud_draw_timer(timer, 640U, 80U, kHudTimerX, 40, 123456, digits, colon);
    // 01:23:45 -> digits at 500/513/534/547/568/581 and colons at 526/560.
    // The 8x13 colon is centred in the 19-px digit row: the original frames
    // place it three pixels below the digit top.
    const std::array<long, 6U> digit_columns{500, 513, 534, 547, 568, 581};
    for (const long x : digit_columns) {
        CHECK(timer[40U * 640U + static_cast<std::size_t>(x)] ==
              hud_rgb565(255, 255, 255));
    }
    for (const long x : {526L, 560L}) {
        CHECK(timer[40U * 640U + static_cast<std::size_t>(x)] == 0U);
        CHECK(timer[(40U + static_cast<std::size_t>(kHudTimerColonYOffset)) * 640U +
                    static_cast<std::size_t>(x)] == hud_rgb565(255, 255, 255));
    }
    CHECK(timer[40U * 640U + 594U] == 0U);

    // Sprite blend weights fitted from the original timer pixels against the
    // pre-HUD background: coverage 8 is solid; coverage 1..7 use source weight
    // (8 - coverage)/8 (the inverse of the earlier formula).
    {
        auto draw_one = [](std::uint8_t cov) {
            mcr::formats::HudSprite sprite;
            sprite.width = 1;
            sprite.height = 1;
            sprite.coverage.assign(1U, cov);
            std::vector<std::uint16_t> pixel(1U, 0U);
            hud_draw_sprite(pixel, 1U, 1U, 0, 0, sprite, 255, 255, 255);
            return pixel[0];
        };
        CHECK(draw_one(0U) == 0U);
        CHECK(draw_one(1U) == static_cast<std::uint16_t>(
                                  (27U << 11) | (55U << 5) | 27U));
        CHECK(draw_one(7U) == static_cast<std::uint16_t>(
                                  (3U << 11) | (7U << 5) | 3U));
        CHECK(draw_one(8U) == static_cast<std::uint16_t>(
                                  (31U << 11) | (63U << 5) | 31U));
    }

    // The minimap mask uses the same measured coverage blend (coverage 8
    // solid; 1..7 source weight (8 - coverage)/8).
    {
        auto draw_minimap_one = [](std::uint8_t cov) {
            mcr::formats::CourseMinimapMask mask;
            mask.width = 1;
            mask.height = 1;
            mask.pixels.assign(1U, cov);
            std::vector<std::uint16_t> pixel(1U, 0U);
            hud_draw_minimap(pixel, 1U, 1U, 0, 0, mask);
            return pixel[0];
        };
        CHECK(draw_minimap_one(0U) == 0U);
        CHECK(draw_minimap_one(1U) == static_cast<std::uint16_t>(
                                         (27U << 11) | (55U << 5) | 27U));
        CHECK(draw_minimap_one(7U) == static_cast<std::uint16_t>(
                                         (3U << 11) | (7U << 5) | 3U));
        CHECK(draw_minimap_one(8U) == static_cast<std::uint16_t>(
                                         (31U << 11) | (63U << 5) | 31U));
    }

    // Minimap marker: the exact 21-pixel original sprite (identical at the
    // course-0 start and finish, yaw 0.78..3.03). Shades:
    // 0xde=(222,223,24), 0xbd=(189,190,24), 0x9c=(156,158,16),
    // 0x7b=(123,125,16), 0x5a=(90,93,8), 0x39=(57,60,8), 0x18=(24,28,0).
    {
        const auto de = hud_rgb565(222, 223, 24);
        const auto bd = hud_rgb565(189, 190, 24);
        const auto n9 = hud_rgb565(156, 158, 16);
        const auto n7 = hud_rgb565(123, 125, 16);
        const auto n5 = hud_rgb565(90, 93, 8);
        const auto n3 = hud_rgb565(57, 60, 8);
        const auto n1 = hud_rgb565(24, 28, 0);
        const std::array<std::array<std::uint16_t, 5U>, 5U> expect{{
            {{0, de, bd, n9, 0}},
            {{de, de, bd, n9, n7}},
            {{bd, bd, bd, n7, n5}},
            {{n9, n9, n7, n5, n1}},
            {{0, n7, n5, n3, 0}},
        }};
        std::vector<std::uint16_t> marker(5U * 5U, 0U);
        hud_draw_minimap_marker(marker, 5U, 5U, 0, 0);
        bool match = true;
        std::size_t painted = 0;
        for (std::size_t y = 0; y < 5U; ++y) {
            for (std::size_t x = 0; x < 5U; ++x) {
                const auto got = marker[y * 5U + x];
                if (got != expect[y][x]) match = false;
                if (got != 0U) ++painted;
            }
        }
        CHECK(match);
        CHECK(painted == 21U);

        // A black CPU marker still covers the player's marker. Corners
        // outside the 21-pixel footprint must keep the underlying map.
        std::fill(marker.begin(), marker.end(), 0xffffU);
        hud_draw_minimap_marker(marker, 5U, 5U, 0, 0, {0, 0, 0});
        CHECK(std::count(marker.begin(), marker.end(), 0U) == 21);
        CHECK(marker[0] == 0xffffU && marker[24] == 0xffffU);
        hud_draw_minimap_marker(marker, 5U, 5U, 0, 0, {191, 65, 231});
        CHECK(marker[1] == hud_rgb565(167, 56, 202));
        CHECK(marker[19] == hud_rgb565(23, 8, 28));
    }

    // Marker placement (RVA 0x3c390): rounding adds 0.5 and truncates toward
    // zero, so a negative term rounds toward the centre, unlike floor.
    {
        const auto centre = mcr::formats::course_minimap_marker_pixel(0.0, 0.0, 5.16667F);
        CHECK(centre.x == 75 && centre.y == 75);
        const auto east = mcr::formats::course_minimap_marker_pixel(10.0, 0.0, 5.16667F);
        CHECK(east.x == 112 && east.y == 112);
        const auto west = mcr::formats::course_minimap_marker_pixel(-10.0, 0.0, 5.16667F);
        CHECK(west.x == 39 && west.y == 39);
        const auto corner = mcr::formats::course_minimap_marker_pixel(-100.0, 0.0, 5.16667F);
        CHECK(corner.x == 0 && corner.y == 0);
    }

    // False-start banner blink follows the race clock (0x43d757..0x43d764):
    // hidden through tick modulo 120 == 60, shown above it.
    CHECK(!false_start_banner_visible_for(60));
    CHECK(false_start_banner_visible_for(61));
    CHECK(false_start_banner_visible_for(119));
    CHECK(!false_start_banner_visible_for(120));
    CHECK(!false_start_banner_visible_for(150));
    CHECK(false_start_banner_visible_for(210));
    CHECK(!false_start_banner_visible_for(240));

    // False-start banner: DAT 240 at (256,40) in pure red only when visible.
    {
        std::vector<std::uint16_t> banner_frame(640U * 480U, 0U);
        TimeTrialHudSprites sprites;
        sprites.false_start_banner = solid(4U, 3U);
        TimeTrialHudState state;
        state.false_start_banner_visible = true;
        draw_time_trial_hud(banner_frame, 640U, 480U, sprites, state, nullptr);
        const auto red = hud_rgb565(255, 0, 0);
        CHECK(banner_frame[40U * 640U + 256U] == red);
        CHECK(banner_frame[41U * 640U + 259U] == red);
        CHECK(banner_frame[43U * 640U + 256U] == 0U);  // below the 3-row sprite
        std::fill(banner_frame.begin(), banner_frame.end(), 0U);
        state.false_start_banner_visible = false;
        draw_time_trial_hud(banner_frame, 640U, 480U, sprites, state, nullptr);
        CHECK(banner_frame[40U * 640U + 256U] != red);
    }

    // Even a map with ink in its first row must clear the large lap digit.
    {
        std::vector<std::uint16_t> frame(640U * 480U, 0U);
        TimeTrialHudSprites sprites;
        sprites.big_digits[2] = solid(25U, 38U);
        const auto layout = race_hud_layout({}, 155, mcr::formats::MinimapInk{});
        mcr::formats::CourseMinimapMask map{155, 155, std::vector<std::uint8_t>(155 * 155, 8)};
        TimeTrialHudState state;
        state.lap = 2;
        state.marker_visible = true;
        state.marker_rgb = {255, 0, 0};
        state.marker = {30, -12};
        const auto at = [&](std::size_t x, std::size_t y) { return frame[y * 640U + x]; };
        draw_time_trial_hud(frame, 640U, 480U, sprites, state, &map, layout);
        CHECK(at(41, 34) == 0xffffU && at(41, 40) == 0U && at(41, 42) == 0xffffU);
        state.marker = mcr::formats::authored_course_minimap_marker(0, 0, 5.F);
        draw_time_trial_hud(frame, 640U, 480U, sprites, state, &map, layout);
        CHECK(at(12 + 75, 42 + 75) == hud_rgb565(255 * 6 / 8, 0, 0));
        // A small drawing in the middle of its map starts at the same place.
        const auto small = race_hud_layout({}, 155, mcr::formats::MinimapInk{30, 25});
        CHECK(small.map_x + 30 == layout.map_x && small.map_y + 25 == layout.map_y);
        CHECK(small.inset_map && !race_hud_layout({}, 155).inset_map);
    }

    // Wrong-way message uses the original banner, centred, and yields to
    // false start when both messages are active.
    {
        std::vector<std::uint16_t> frame(640U * 480U, 0U);
        TimeTrialHudSprites sprites;
        sprites.wrong_way_banner = solid(4U, 3U);
        TimeTrialHudState state;
        state.wrong_way_banner_visible = true;
        draw_time_trial_hud(frame, 640U, 480U, sprites, state, nullptr);
        CHECK(frame[40U * 640U + 318U] == hud_rgb565(255, 0, 0));
        std::fill(frame.begin(), frame.end(), 0U);
        state.wrong_way_banner_visible = false;
        draw_time_trial_hud(frame, 640U, 480U, sprites, state, nullptr);
        CHECK(frame[40U * 640U + 318U] == 0U);
    }

    // The shortcut warning of Enhanced has two lines in the place of Wrong Way.
    {
        const auto red = hud_rgb565(255, 0, 0);
        TimeTrialHudSprites sprites;
        sprites.wrong_way_banner = solid(4U, 3U);
        sprites.false_start_banner = solid(4U, 3U);
        sprites.shortcut_banner = ShortcutBanner{solid(40U, 3U), solid(20U, 3U)};
        TimeTrialHudState state;
        state.wrong_way_banner_visible = state.shortcut_banner_visible = true;
        const auto at = [&](std::size_t x, std::size_t y) {
            std::vector<std::uint16_t> frame(640U * 480U, 0U);
            draw_time_trial_hud(frame, 640U, 480U, sprites, state, nullptr);
            return frame[y * 640U + x];
        };
        CHECK(at(300U, 40U) == red && at(299U, 40U) == 0U && at(339U, 42U) == red);
        CHECK(at(310U, 45U) == red && at(309U, 45U) == 0U && at(318U, 43U) == 0U);
        state.false_start_banner_visible = true;
        CHECK(at(300U, 40U) == 0U && at(256U, 40U) == red);
        state.false_start_banner_visible = false;
        sprites.shortcut_banner.reset(); // without the letters Wrong Way stays
        CHECK(at(318U, 40U) == red && at(300U, 40U) == 0U);

        FunBannerSprites banners;
        banners.wrong_way = solid(4U, 3U);
        banners.last_lap = solid(4U, 3U);
        banners.illegal_shortcut = ShortcutBanner{solid(40U, 3U), solid(20U, 3U)};
        FunBannerState race{};
        race.race_tick = 61;
        race.wrong_way = race.illegal_shortcut = true;
        race.last_lap_ticks = 180;
        const auto view = [&](std::size_t x, std::size_t y, const RaceHudLayout &layout) {
            std::vector<std::uint16_t> frame(640U * 480U, 0U);
            hud_draw_fun_banners(frame, 640U, 480U, banners, race, layout);
            return frame[y * 640U + x];
        };
        const RaceHudLayout whole{};
        CHECK(view(300U, 40U, whole) == red && view(310U, 45U, whole) == red &&
              view(309U, 45U, whole) == 0U);
        CHECK(view(318U, 50U, whole) == red); // the next message is below both
        const auto lower = race_hud_layout({320, 240, 320, 240, 0, 240, 3, 4}, 0);
        CHECK(view(static_cast<std::size_t>(lower.center_x) - 20U,
                   static_cast<std::size_t>(lower.banner_y), lower) == red);
        race.race_tick = 1; // the dark half of a blink
        CHECK(view(300U, 40U, whole) == 0U && view(318U, 40U, whole) == 0U);
        race.race_tick = 61;
        race.illegal_shortcut = false;
        CHECK(view(318U, 40U, whole) == red && view(300U, 40U, whole) == 0U &&
              view(318U, 45U, whole) == red);
    }

    // FUN_004142e0 sets object+0x2d0 for any positive body span that survives
    // the visibility mask; a single visible span suppresses the arrow.
    CHECK(hidden_vehicle_arrow_should_draw(0U, true));
    CHECK(!hidden_vehicle_arrow_should_draw(1U, true));
    CHECK(!hidden_vehicle_arrow_should_draw(0U, false));
    CHECK(!hidden_vehicle_arrow_should_draw(0U, true, true));
    CHECK(!hidden_vehicle_arrow_should_draw(1U, true, true));
    CHECK(hidden_vehicle_arrow_next_alpha(-1, true) == 3);
    CHECK(hidden_vehicle_arrow_next_alpha(3, true) == 7);
    CHECK(hidden_vehicle_arrow_next_alpha(251, true) == 255);
    CHECK(hidden_vehicle_arrow_next_alpha(255, false) == 247);
    CHECK(hidden_vehicle_arrow_next_alpha(3, false) == -5);
    CHECK(hidden_vehicle_arrow_next_alpha(-5, false) == -5);
    CHECK(hidden_vehicle_arrow_next_alpha(-5, true) == -1);

    // 3D VehicleIndicator (FUN_00438800..FUN_00439090): foreshortening,
    // pitch/roll inclination, exact quarter-turn constant, paint color,
    // RGB565 blend, and viewport-local FUN_004389b0/FUN_00438f70 bounds.
    {
        CHECK(kVehicleIndicatorQuarterTurn == std::bit_cast<float>(0x3fc90fdaU));
        std::array<float, 16> tilted_cam{};
        tilted_cam[0] = 256.0F;
        tilted_cam[5] = 179.2F; // foreshortened Y axis (0.7) mimicking tilted race camera
        tilted_cam[6] = -102.4F;
        tilted_cam[9] = 102.4F;
        tilted_cam[10] = 179.2F;
        tilted_cam[15] = 1.0F;

        auto extent_of = [&](std::array<float, 3> angles) {
            VehicleIndicator ind;
            ind.project(tilted_cam, angles, {320, 230});
            const auto& v = *ind.candidate;
            std::int32_t min_x = v[0].x_16_16, max_x = v[0].x_16_16;
            std::int32_t min_y = v[0].y, max_y = v[0].y;
            for (const auto& p : v) {
                min_x = std::min(min_x, p.x_16_16);
                max_x = std::max(max_x, p.x_16_16);
                min_y = std::min(min_y, static_cast<std::int32_t>(p.y));
                max_y = std::max(max_y, static_cast<std::int32_t>(p.y));
            }
            return std::array<std::int32_t, 2>{(max_x - min_x) >> 16, max_y - min_y};
        };
        const auto yaw_vertical = extent_of({0.0F, 0.0F, 0.0F});
        const auto yaw_horizontal = extent_of({-kVehicleIndicatorQuarterTurn, 0.0F, 0.0F});
        // Because FUN_004388e0 adds +pi/2, yaw=0 points vertically (Y, foreshortened)
        // while yaw=-pi/2 points horizontally (X).
        CHECK(yaw_horizontal[0] > yaw_vertical[0]);
        CHECK(yaw_vertical[1] > yaw_horizontal[1]);

        // Pitch and roll alter the projected 3D vertices relative to flat ground.
        VehicleIndicator flat, pitched, rolled;
        flat.project(tilted_cam, {0.3F, 0.0F, 0.0F}, {320, 230});
        pitched.project(tilted_cam, {0.3F, 0.35F, 0.0F}, {320, 230});
        rolled.project(tilted_cam, {0.3F, 0.0F, 0.35F}, {320, 230});
        bool pitch_changed = false, roll_changed = false;
        for (std::size_t i = 0; i < 7U; ++i) {
            if ((*flat.candidate)[i].x_16_16 != (*pitched.candidate)[i].x_16_16 ||
                (*flat.candidate)[i].y != (*pitched.candidate)[i].y)
                pitch_changed = true;
            if ((*flat.candidate)[i].x_16_16 != (*rolled.candidate)[i].x_16_16 ||
                (*flat.candidate)[i].y != (*rolled.candidate)[i].y)
                roll_changed = true;
        }
        CHECK(pitch_changed && roll_changed);

        // Split-screen viewport bounds test: arrow centered at x=495 on 640-wide
        // surface shifts to x_local=335 in a 320-wide quadrant -> outside [0, 320)!
        // (Previously checked against 640 instead of view.width.)
        VehicleIndicator split_ind;
        std::array<float, 16> id_cam{};
        id_cam[0] = id_cam[5] = id_cam[10] = 256.0F;
        id_cam[15] = 1.0F;
        split_ind.project(id_cam, {-kVehicleIndicatorQuarterTurn, 0.0F, 0.0F}, {530, 110});
        const NativeRaceViewport quadrant{0, 0, 320, 220, 20, 460, 0, 4};
        std::vector<std::uint16_t> canvas(640U * 480U, 0x1234U);
        split_ind.composite(canvas, 640U, quadrant, 0U, 0x047fU);
        CHECK(!split_ind.hidden);

        // An arrow that is not shown has no opacity, though its state rests at -1 or below.
        for (const auto [alpha, seen] : {std::pair{-1, 0}, {-5, 0}, {0, 0}, {3, 3}, {255, 255}}) {
            VehicleIndicator shown;
            shown.alpha = alpha;
            CHECK(shown.opacity() == seen);
        }

        // Full-screen single-view draw with arbitrary paint color and exact RGB565 blend.
        VehicleIndicator full_ind;
        const NativeRaceViewport full_view{0, 0, 640, 460, 20, 460, 0, 1};
        full_ind.project(id_cam, {-kVehicleIndicatorQuarterTurn, 0.0F, 0.0F}, {320, 230});
        full_ind.alpha = 255;
        full_ind.composite(canvas, 640U, full_view, 0U, 0xf800U);
        CHECK(full_ind.hidden);
        // At alpha=255 over 0x1234 with pure red 0xf800:
        // R: ((2*0 + 31*255) >> 8) = 30 -> 0xf000
        // G: ((17*0 + 0*255) >> 8) = 0
        // B: ((20*0 + 0*255) >> 8) = 0
        CHECK(canvas[230U * 640U + 320U] == 0xf000U);
        // Destroyed car (candidate reset) clears hidden and fades out last mesh.
        full_ind.candidate.reset();
        full_ind.advance_alpha();
        CHECK(full_ind.alpha == 255);
        full_ind.composite(canvas, 640U, full_view, 0U, 0xf800U);
        CHECK(!full_ind.hidden);
        full_ind.advance_alpha();
        CHECK(full_ind.alpha == 247);
        full_ind.reset();
        CHECK(full_ind.alpha == -1 && !full_ind.hidden && !full_ind.vertices);

        // Golden vertex & pixel parity check pinned against Unicorn execution of
        // AsphaltDuell.exe (75df2508...) FUN_004388e0/004389b0/00438f70/00438970/00438b40.
        VehicleIndicator golden;
        golden.project(tilted_cam, {-0.85F, 0.42F, -0.28F}, {320, 230});
        const std::array<std::pair<std::int32_t, std::int16_t>, 7> expected_verts{{
            {19864185, 238}, {19469255, 235}, {21139399, 226}, {21534329, 229},
            {20744469, 223}, {22954816, 219}, {21929259, 232},
        }};
        for (std::size_t i = 0; i < 7U; ++i) {
            CHECK((*golden.candidate)[i].x_16_16 == expected_verts[i].first);
            CHECK((*golden.candidate)[i].y == expected_verts[i].second);
        }
        std::vector<std::uint16_t> gfb(640U * 480U, 0x1234U);
        golden.alpha = 255;
        golden.composite(gfb, 640U, full_view, 0U, 0x047fU);
        const auto lit = static_cast<std::size_t>(
            std::count_if(gfb.begin(), gfb.end(), [](std::uint16_t px) { return px != 0x1234U; }));
        CHECK(golden.hidden && lit == 319U);
    }

    // Fun minimap 5x5 blue 'x' flag marker (FUN_0043c390 0x43d340..0x43d447).
    {
        std::vector<std::uint16_t> map(640U * 480U, 0U);
        hud_draw_minimap_flag_marker(map, 640U, 480U, 74L, 101L);
        std::size_t lit = 0U;
        for (const auto px : map) {
            if (px != 0U) ++lit;
        }
        CHECK(lit == 9U);
        CHECK(map[101U * 640U + 74U] == 0x001bU);
        CHECK(map[101U * 640U + 78U] == 0x001bU);
        CHECK(map[102U * 640U + 75U] == 0x001fU);
        CHECK(map[102U * 640U + 77U] == 0x001bU);
        CHECK(map[103U * 640U + 76U] == 0x001bU);
        CHECK(map[104U * 640U + 75U] == 0x001bU);
        CHECK(map[104U * 640U + 77U] == 0x001fU);
        CHECK(map[105U * 640U + 74U] == 0x001bU);
        CHECK(map[105U * 640U + 78U] == 0x001bU);
    }

    // Fun score formatting: integer for Deathmatch/CTF, X.Y decimal for Keep.
    {
        std::array<std::optional<mcr::formats::HudSprite>, 10U> score_digits;
        for (std::uint8_t d = 0U; d < 10U; ++d) {
            // Distinct opaque 13x1 alpha value per digit so we can verify placement.
            score_digits[d] = mcr::formats::HudSprite{13U, 1U, std::vector<std::uint8_t>(13U, 8U)};
        }
        const mcr::formats::HudSprite pts_label{27U, 1U, std::vector<std::uint8_t>(27U, 8U)};
        const mcr::formats::HudSprite dot_sprite{2U, 1U, {8U, 8U}};

        std::vector<std::uint16_t> dm_frame(640U * 80U, 0U);
        hud_draw_fun_score(dm_frame, 640U, 80U, pts_label, dot_sprite, score_digits, 105, false);
        // PTS: at 500..526, pen_x=529: '1' at 529, '0' at 542, '5' at 555.
        CHECK(dm_frame[19U * 640U + 500U] == 0xffffU);
        CHECK(dm_frame[20U * 640U + 529U] == 0xffffU);
        CHECK(dm_frame[20U * 640U + 567U] == 0xffffU);
        CHECK(dm_frame[27U * 640U + 536U] == 0U);

        std::vector<std::uint16_t> keep_frame(640U * 80U, 0U);
        hud_draw_fun_score(keep_frame, 640U, 80U, pts_label, dot_sprite, score_digits, 2, true);
        // Keep score 2 -> '0' at 529, pen_x += 13 - 6 = 536 -> dot at (536, 34), '2' at (543, 20).
        CHECK(keep_frame[20U * 640U + 529U] == 0xffffU);
        CHECK(keep_frame[34U * 640U + 536U] == 0xffffU);
        CHECK(keep_frame[34U * 640U + 537U] == 0xffffU);
        CHECK(keep_frame[20U * 640U + 543U] == 0xffffU);
        CHECK(keep_frame[20U * 640U + 555U] == 0xffffU);

        std::fill(keep_frame.begin(), keep_frame.end(), 0U);
        hud_draw_fun_score(keep_frame, 640U, 80U, pts_label, dot_sprite, score_digits, 105, true);
        // Keep score 105 -> '1' at 529, '0' at 542, dot at (549, 34), '5' at (556, 20).
        CHECK(keep_frame[20U * 640U + 529U] == 0xffffU);
        CHECK(keep_frame[34U * 640U + 549U] == 0xffffU);
        CHECK(keep_frame[20U * 640U + 556U] == 0xffffU);
        CHECK(keep_frame[20U * 640U + 568U] == 0xffffU);
    }

    // Fun banner color lerp (FUN_0043fdd0) and vertical stacking (FUN_0043d5a0).
    {
        const auto c_max = hud_lerp_banner_color(180, 180);
        CHECK(c_max.r == 254U && c_max.g == 175U && c_max.b == 0U);
        const auto c_min = hud_lerp_banner_color(1, 180);
        CHECK(c_min.r == 254U && c_min.g == 253U && c_min.b == 253U);
        const auto c_mid = hud_lerp_banner_color(90, 180);
        CHECK(c_mid.r == 254U && c_mid.g == 214U && c_mid.b == 127U);

        FunBannerSprites banners;
        banners.attack_bonus = mcr::formats::HudSprite{40U, 20U, std::vector<std::uint8_t>(40U * 20U, 8U)};
        banners.combo_x = mcr::formats::HudSprite{10U, 10U, std::vector<std::uint8_t>(10U * 10U, 8U)};
        banners.armor_up = mcr::formats::HudSprite{40U, 20U, std::vector<std::uint8_t>(40U * 20U, 8U)};
        banners.ammo_up = mcr::formats::HudSprite{40U, 20U, std::vector<std::uint8_t>(40U * 20U, 8U)};
        for (std::size_t d = 0U; d < 10U; ++d) {
            banners.small_digits[d] = mcr::formats::HudSprite{10U, 14U, std::vector<std::uint8_t>(10U * 14U, 8U)};
        }

        // DAT 233 is 99 pixels across. At tick 560 its left edge is
        // x=271. Lapping Bonus (DAT 237, 172x26) sits between False Start
        // and Cash Bonus with orange-to-white fade and no combo digit.
        banners.last_lap = solid(99, 26);
        banners.lapping_bonus = solid(172, 26);
        banners.cash = solid(85, 36);
        std::vector<std::uint16_t> race_frame(640U * 300U);
        FunBannerState race_state{};
        race_state.race_tick = 560;
        race_state.last_lap_ticks = 40;
        race_state.lapping_bonus_ticks = 180;
        race_state.cash_ticks = 180;
        hud_draw_fun_banners(race_frame, 640U, 300U, banners, race_state);
        CHECK(race_frame[40U * 640U + 270U] == 0);
        CHECK(race_frame[40U * 640U + 271U] == hud_rgb565(255, 0, 0));
        // Lapping Bonus at y=68 (40 + 26 + 2), centered at 320 - 86 = 234.
        CHECK(race_frame[68U * 640U + 233U] == 0);
        CHECK(race_frame[68U * 640U + 234U] == hud_rgb565(254, 175, 0));
        // Cash Bonus pushed down to y=96 (68 + 26 + 2), centered at 320 - 42 = 278.
        CHECK(race_frame[96U * 640U + 278U] == hud_rgb565(254, 175, 0));
        std::fill(race_frame.begin(), race_frame.end(), 0);
        race_state.race_tick = 660;
        race_state.lapping_bonus_ticks = 0;
        hud_draw_fun_banners(race_frame, 640U, 300U, banners, race_state);
        CHECK(race_frame[40U * 640U + 271U] == 0 && race_frame[68U * 640U + 278U] != 0);

        // Full FUN_0043d5a0 stack order check: Attack -> Wrong Way -> Last Lap ->
        // False Start -> Lapping Bonus -> Cash -> Armor Up -> Ammo Up.
        {
            FunBannerSprites order_banners;
            order_banners.wrong_way = solid(20, 10);
            order_banners.false_start = solid(20, 10);
            order_banners.last_lap = solid(20, 10);
            order_banners.lapping_bonus = solid(20, 10);
            order_banners.cash = solid(20, 10);
            order_banners.armor_up = solid(20, 10);
            order_banners.ammo_up = solid(20, 10);
            order_banners.attack_bonus = solid(20, 10);
            FunBannerState full_state{};
            full_state.race_tick = 61; // blinking red banners visible
            full_state.attack_bonus_ticks = 180;
            full_state.wrong_way = true;
            full_state.last_lap_ticks = 180;
            full_state.false_start = true;
            full_state.lapping_bonus_ticks = 180;
            full_state.cash_ticks = 90;
            full_state.armor_up_ticks = 1;
            full_state.ammo_up_ticks = 180;
            std::vector<std::uint16_t> order_frame(640U * 300U, 0U);
            hud_draw_fun_banners(order_frame, 640U, 300U, order_banners, full_state);
            const auto fade180 = hud_rgb565(254, 175, 0);
            const auto fade90 = hud_rgb565(254, 214, 127);
            const auto fade1 = hud_rgb565(254, 253, 253);
            const auto red = hud_rgb565(255, 0, 0);
            CHECK(order_frame[(40 + 0 * 12) * 640U + 320U] == fade180); // Attack
            CHECK(order_frame[(40 + 1 * 12) * 640U + 320U] == red);     // Wrong Way
            CHECK(order_frame[(40 + 2 * 12) * 640U + 320U] == red);     // Last Lap
            CHECK(order_frame[(40 + 3 * 12) * 640U + 320U] == red);     // False Start
            CHECK(order_frame[(40 + 4 * 12) * 640U + 320U] == fade180); // Lapping Bonus
            CHECK(order_frame[(40 + 5 * 12) * 640U + 320U] == fade90);  // Cash Bonus
            CHECK(order_frame[(40 + 6 * 12) * 640U + 320U] == fade1);   // Armor Up
            CHECK(order_frame[(40 + 7 * 12) * 640U + 320U] == fade180); // Ammo Up
        }

        // Armor Up + Ammo Up stack at y=40 and y=62 (40 + 20 + 2).
        std::vector<std::uint16_t> stack_frame(640U * 300U, 0U);
        FunBannerState stack_state{};
        stack_state.armor_up_ticks = 180;
        stack_state.ammo_up_ticks = 180;
        hud_draw_fun_banners(stack_frame, 640U, 300U, banners, stack_state);
        CHECK(stack_frame[40U * 640U + 300U] != 0U);
        CHECK(stack_frame[60U * 640U + 300U] == 0U);
        CHECK(stack_frame[62U * 640U + 300U] != 0U);

        // Attack Bonus alone (combo=1) draws no combo digit/x; combo=15 clamps to 9.
        std::vector<std::uint16_t> combo_frame(640U * 300U, 0U);
        FunBannerState single_state{};
        single_state.attack_bonus_ticks = 180;
        single_state.attack_bonus_combo = 1;
        hud_draw_fun_banners(combo_frame, 640U, 300U, banners, single_state);
        CHECK(combo_frame[40U * 640U + 300U] != 0U);
        CHECK(combo_frame[62U * 640U + 320U] == 0U);

        std::fill(combo_frame.begin(), combo_frame.end(), 0U);
        single_state.attack_bonus_combo = 15;
        single_state.armor_up_ticks = 180;
        hud_draw_fun_banners(combo_frame, 640U, 300U, banners, single_state);
        CHECK(combo_frame[62U * 640U + 320U] != 0U);  // clamped '9' at (320, 62)
        CHECK(combo_frame[66U * 640U + 310U] != 0U);  // 'x' at (310, 66)
        // Armor Up follows at 40 + 22 + 16 = 78.
        CHECK(combo_frame[78U * 640U + 300U] != 0U);

        // Vertical cap (y_offset + h + 2 <= 219): tall 220px banner is skipped.
        banners.ammo_up = mcr::formats::HudSprite{40U, 220U, std::vector<std::uint8_t>(40U * 220U, 8U)};
        std::vector<std::uint16_t> cap_frame(640U * 300U, 0U);
        FunBannerState cap_state{};
        cap_state.ammo_up_ticks = 180;
        hud_draw_fun_banners(cap_frame, 640U, 300U, banners, cap_state);
        CHECK(cap_frame[40U * 640U + 300U] == 0U);
    }

    if (failures) return EXIT_FAILURE;
    std::cout << "time_trial_hud_test passed\n";
}
