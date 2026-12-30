#include "hud_frame.hpp"
#include "drive.hpp"

#include "race/diagnostics.hpp"
#include "mcr/render/race_viewport.hpp"
#include "mcr/render/frontend_canvas.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>

namespace mcr::app::race {
namespace {

// Names found here for pixels and by argument for the recorder.
using render::hud_draw_flag;
using render::hud_draw_marker;
using render::hud_draw_minimap;
using render::hud_place;

// FUN_0043ed20 accumulates the largest bottom and the smallest top of
// nonempty glyphs. FUN_0043ef70 centers using their sum, with signed /2.
int name_vertical_offset(const formats::SystemFont &font) {
    int top = 0x7d00;
    int bottom = 0;
    for (const auto &glyph : font.glyphs) {
        bottom = std::max(bottom, static_cast<int>(glyph.y_offset + glyph.height));
        if (glyph.height) top = std::min(top, static_cast<int>(glyph.y_offset));
    }
    return top == 0x7d00 ? 0 : (20 - bottom - top) / 2;
}

// FUN_0043e170 darkens a 20-row rectangle in mode 0, then
// writes the name with five pixels of padding on each side.
void hud_name(std::vector<std::uint16_t> &canvas, const formats::SystemFont &font,
              std::string_view name, int x, int y, int text_y, int width) {
    render::FrontendCanvas::darken_on(canvas, {x - 5, y, width + 10, 20}, 2, 2, 2);
    render::FrontendCanvas::text_on(canvas, font, name, x, text_y, 0xffffU);
}

void hud_dividers(std::vector<std::uint16_t> &canvas, std::size_t count) {
    render::draw_race_dividers(canvas, count);
}

} // namespace

HudFrame::HudFrame(const HudState &hud) : hud(hud) {
    sprites.lap_label = hud.lap_label;
    sprites.best_label = hud.bt_label;
    sprites.ordinal_suffixes = hud.ordinal_suffixes;
    sprites.false_start_banner = hud.false_start_banner;
    sprites.wrong_way_banner = hud.wrong_way_banner;
    sprites.shortcut_banner = hud.shortcut_banner;
    sprites.colon = hud.colon;
    sprites.status_strip = hud.status_strip;
    sprites.health_frames = hud.health_frames;
    sprites.big_digits = hud.big_digits;
    sprites.small_digits = hud.small_digits;
}

template <class Canvas> void HudFrame::compose(Canvas &canvas) const {
    const bool split = viewport && viewport->count > 1;
    const render::NativeRaceViewport active_view =
        viewport.value_or(render::NativeRaceViewport{0, 0, 640, 460, 20, 460, 0, 1});
    const auto layout =
        render::race_hud_layout(active_view, hud.minimap ? hud.minimap->height : 0,
                                authored_map ? std::optional(hud.minimap_ink) : std::nullopt);
    render::draw_time_trial_hud(canvas, width, height, sprites, state,
                                !split && hud.minimap ? &*hud.minimap : nullptr, layout);
    if (versus) {
        if (!state.lap_visible) {
            // Single-view positions follow the paired Fun captures. Keep
            // both values inside their own view on smaller layouts.
            const long x = !split ? 500L : layout.lap_x + 8;
            const long y = !split ? 20L : layout.counter_y;
            hud_place(canvas, !split || layout.lap_x ? render::HudPlace::right
                                                     : render::HudPlace::left);
            render::hud_draw_fun_score(canvas, width, height, hud.fun_pts_label, hud.fun_dot_sprite,
                                       hud.small_digits, hud.fun_score, keep_flag, x, y);
            if (hud.fun_remaining_centis)
                render::hud_draw_timer(canvas, width, height, x,
                                       y + (split && layout.status_y ? -24 : 24),
                                       *hud.fun_remaining_centis, hud.small_digits, hud.colon);
        }
        render::hud_draw_fun_banners(canvas, width, height, *versus,
                                     state.lap_visible ? hud.versus_banners : hud.fun_banners,
                                     layout);
        hud_place(canvas, render::HudPlace::strip);
        if (hud.fun_weapon_icons)
            render::hud_draw_fun_front_equipment(canvas, width, height, *hud.fun_weapon_icons,
                                                 hud.fun_ammo_frames, hud.fun_weapon_ids,
                                                 hud.fun_ammo, layout);
        if (hud.fun_rear_icons)
            render::hud_draw_fun_rear_equipment(canvas, width, height, *hud.fun_rear_icons,
                                                hud.fun_ammo_frames, hud.fun_rear_id,
                                                hud.fun_rear_ammo, 90U, layout);
        if (hud.fun_extra_icons)
            render::hud_draw_fun_extra_equipment(canvas, width, height, *hud.fun_extra_icons,
                                                 hud.fun_ammo_frames, hud.fun_extra_id,
                                                 hud.fun_extra_ammo, layout);
        if (split) {
            if (tag_font && !local_name.empty()) {
                const int w = render::FrontendCanvas::text_width(*tag_font, local_name);
                const int x = static_cast<int>(layout.center_x) - w / 2;
                const int y = layout.status_y ? 360 : 120;
                hud_name(canvas, *tag_font, local_name, x, y, y + name_vertical_offset(*tag_font),
                         w);
            }
            if (!viewport->last()) return;
            hud_dividers(canvas, viewport->count);
            hud_place(canvas, render::HudPlace::map);
            if (hud.minimap)
                hud_draw_minimap(canvas, width, height, layout.map_x, layout.map_y - 1, *hud.minimap);
        }
        hud_place(canvas, render::HudPlace::map);
        if (flag) hud_draw_flag(canvas, width, height, layout.map_x, layout.map_y, *flag);
        for (const auto &marker : markers) {
            hud_draw_marker(canvas, width, height, layout.map_x, layout.map_y, marker.position,
                            marker.color);
        }
    }
}

template void HudFrame::compose(std::vector<std::uint16_t> &) const;
template void HudFrame::compose(mcr::hd::HudTape &) const;

void HudFrame::operator()(std::vector<std::uint16_t> &canvas, std::size_t visible_spans) const {
    if (indicator) {
        const auto &rgb = state.marker_rgb;
        indicator->composite(
            canvas, width,
            viewport.value_or(render::NativeRaceViewport{0, 0, 640, 460, 20, 460, 0, 1}),
            visible_spans, render::hud_rgb565(rgb[0], rgb[1], rgb[2]));
    }
    compose(canvas);
    if (const char *path = std::getenv("MCR_DEBUG_HUD_FRAME_DUMP")) {
        std::vector<std::uint8_t> rgba(width * height * 4U);
        for (std::size_t i = 0; i < width * height; ++i) {
            const auto v = canvas[i];
            rgba[i * 4U + 0U] = static_cast<std::uint8_t>(((v >> 11) & 31U) << 3);
            rgba[i * 4U + 1U] = static_cast<std::uint8_t>(((v >> 5) & 63U) << 2);
            rgba[i * 4U + 2U] = static_cast<std::uint8_t>((v & 31U) << 3);
            rgba[i * 4U + 3U] = 255U;
        }
        write_ppm(std::filesystem::path(path), static_cast<int>(width),
                  static_cast<int>(height), rgba);
    }
}

template <class Canvas> void SoloFunHudFrame::compose(Canvas &canvas) const {
    constexpr std::size_t width = HudFrame::width, height = HudFrame::height;
    if (hud.minimap) {
        hud_place(canvas, render::HudPlace::map);
        hud_draw_minimap(canvas, width, height, 0, -1, *hud.minimap);
        if (marker) hud_draw_marker(canvas, width, height, 0, 0, *marker, marker_rgb);
        if (flag) hud_draw_flag(canvas, width, height, 0, 0, *flag);
    }
    hud_place(canvas, render::HudPlace::left);
    if (ranked && hud.big_digits[1] && hud.fun_first_suffix)
        render::hud_draw_fun_solo_rank(canvas, width, height, *hud.big_digits[1],
                                       *hud.fun_first_suffix);
    hud_place(canvas, render::HudPlace::strip);
    if (hud.status_strip) render::hud_draw_status_strip(canvas, width, height, *hud.status_strip);
    if (hud.fun_weapon_icons)
        render::hud_draw_fun_front_equipment(canvas, width, height, *hud.fun_weapon_icons,
                                             hud.fun_ammo_frames, hud.fun_weapon_ids, hud.fun_ammo);
    if (hud.fun_rear_icons)
        render::hud_draw_fun_rear_equipment(canvas, width, height, *hud.fun_rear_icons,
                                            hud.fun_ammo_frames, hud.fun_rear_id,
                                            hud.fun_rear_ammo);
    if (hud.fun_extra_icons)
        render::hud_draw_fun_extra_equipment(canvas, width, height, *hud.fun_extra_icons,
                                             hud.fun_ammo_frames, hud.fun_extra_id,
                                             hud.fun_extra_ammo);
    render::hud_draw_status_health(canvas, width, height, hud.health_frames, health, max_health);
    hud_place(canvas, render::HudPlace::right);
    render::hud_draw_fun_score(canvas, width, height, hud.fun_pts_label, hud.fun_dot_sprite,
                               hud.small_digits, hud.fun_score, keep_flag);
    // FUN_0043be10 (0x43c0d8..0x43c0df): 1-player Fun timer at (500, 44).
    if (hud.fun_remaining_centis)
        render::hud_draw_timer(canvas, width, height, 500, 44, *hud.fun_remaining_centis,
                               hud.small_digits, hud.colon);
    render::hud_draw_fun_banners(canvas, width, height, banners, hud.fun_banners);
}

template void SoloFunHudFrame::compose(std::vector<std::uint16_t> &) const;
template void SoloFunHudFrame::compose(mcr::hd::HudTape &) const;

void SoloFunHudFrame::operator()(std::vector<std::uint16_t> &canvas,
                                 std::size_t visible_spans) const {
    if (indicator)
        indicator->composite(canvas, HudFrame::width,
                             render::NativeRaceViewport{0, 0, 640, 460, 20, 460, 0, 1},
                             visible_spans,
                             render::hud_rgb565(marker_rgb[0], marker_rgb[1], marker_rgb[2]));
    if (debug_font)
        render::FrontendCanvas::text_on(canvas, *debug_font, debug_text, 6, 462, 0xffffU);
    compose(canvas);
}

} // namespace mcr::app::race
