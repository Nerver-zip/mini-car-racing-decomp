#include "hud_frame.hpp"

#include "race/diagnostics.hpp"
#include "mcr/render/race_viewport.hpp"

#include <cstdlib>
#include <filesystem>

namespace mcr::app::race {

HudFrame::HudFrame(const HudState &hud) : hud(hud) {
    sprites.lap_label = hud.lap_label;
    sprites.best_label = hud.bt_label;
    sprites.ordinal_suffixes = hud.ordinal_suffixes;
    sprites.false_start_banner = hud.false_start_banner;
    sprites.wrong_way_banner = hud.wrong_way_banner;
    sprites.colon = hud.colon;
    sprites.status_strip = hud.status_strip;
    sprites.health_frames = hud.health_frames;
    sprites.big_digits = hud.big_digits;
    sprites.small_digits = hud.small_digits;
}

void HudFrame::operator()(std::vector<std::uint16_t> &canvas) const {
    if (quadrant && canvas.size() == width * height)
        render::frame_quadrant_world(std::span(canvas).first<width * 220>());
    render::draw_time_trial_hud(canvas, width, height, sprites, state,
                                hud.minimap ? &*hud.minimap : nullptr);
    if (versus) {
        render::hud_draw_fun_banners(canvas, width, height, *versus, hud.versus_banners);
        if (hud.fun_weapon_icons)
            render::hud_draw_fun_front_equipment(canvas, width, height, *hud.fun_weapon_icons,
                                                 hud.fun_ammo_frames, hud.fun_weapon_ids,
                                                 hud.fun_ammo);
        if (hud.fun_rear_icons)
            render::hud_draw_fun_rear_equipment(canvas, width, height, *hud.fun_rear_icons,
                                                hud.fun_ammo_frames, hud.fun_rear_id,
                                                hud.fun_rear_ammo);
        if (hud.fun_extra_icons)
            render::hud_draw_fun_extra_equipment(canvas, width, height, *hud.fun_extra_icons,
                                                 hud.fun_ammo_frames, hud.fun_extra_id,
                                                 hud.fun_extra_ammo);
        for (const auto &marker : markers) {
            render::hud_draw_minimap_marker(canvas, width, height, marker.position.x,
                                            marker.position.y, marker.color);
        }
    }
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

} // namespace mcr::app::race
