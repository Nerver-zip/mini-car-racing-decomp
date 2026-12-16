#include "hud_frame.hpp"

#include "race/diagnostics.hpp"
#include "mcr/render/race_viewport.hpp"
#include "mcr/render/frontend_canvas.hpp"
#include "mcr/render/native_projection.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>

namespace mcr::app::race {
namespace {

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

} // namespace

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

// FUN_00439090 stores seven 8.8 local coordinates. FUN_004388e0 undoes
// the car mesh's quarter turn before composing with the camera basis.
void VehicleIndicator::project(std::span<const float, 16> camera, std::array<float, 3> angles,
                               std::array<std::int32_t, 2> origin) {
    constexpr std::array<std::array<int, 3>, 7> local{{
        {-25, -5, 0}, {-25, 5, 0}, {7, 5, 0}, {7, -5, 0},
        {7, 15, 0}, {38, 0, 0}, {7, -15, 0}}};
    angles[0] += 1.5707963F;
    const auto transform = render::compose_original_scene_transform(camera, angles);
    std::array<std::int32_t, 12> fixed{};
    for (std::size_t i = 0; i < fixed.size(); ++i)
        fixed[i] = render::native_projection_coefficient_to_8_8(transform[i]);
    auto &shape = candidate.emplace();
    for (std::size_t i = 0; i < local.size(); ++i)
        shape[i] = render::project_original_weapon_visual_vertex(local[i], fixed, origin);
}

void VehicleIndicator::composite(std::vector<std::uint16_t> &canvas,
                                 const render::NativeRaceViewport &view,
                                 std::size_t visible_spans, std::uint16_t color) {
    // 0x42433e updates the mesh only when the subject drew no body spans.
    // 0x4218a1 can still draw the last mesh while its opacity decays.
    hidden = false;
    if (candidate && visible_spans == 0) {
        const auto [left, right] = std::minmax_element(candidate->begin(), candidate->end(),
            [](auto a, auto b) { return a.x_16_16 < b.x_16_16; });
        const auto [top, bottom] = std::minmax_element(candidate->begin(), candidate->end(),
            [](auto a, auto b) { return a.y < b.y; });
        hidden = left->x_16_16 < (640 << 16) && right->x_16_16 >= 0 &&
                 top->y < view.world_height && bottom->y >= 0;
        vertices = candidate;
    }
    if (alpha <= 0 || !vertices) return;
    const auto polygon = [&]<std::size_t N>(std::size_t start) {
        std::array<std::int32_t, N> x{}, y{};
        for (std::size_t i = 0; i < N; ++i) {
            const auto &p = (*vertices)[start + i];
            x[i] = p.x_16_16 - ((640 - view.width) / 2) * 65536;
            y[i] = p.y;
        }
        render::rasterize_hidden_vehicle_polygon(view.width, view.world_height, x, y,
            [&](int col, int row) {
                auto &dst = canvas[(row + view.y) * HudFrame::width + col + view.x];
                const auto blend = [&](unsigned mask) {
                    return (((dst & mask) * (255 - alpha) + (color & mask) * alpha) >> 8) & mask;
                };
                dst = static_cast<std::uint16_t>(blend(0xf800) | blend(0x07e0) | blend(0x001f));
            });
    };
    polygon.template operator()<4>(0);
    polygon.template operator()<3>(4);
}

void HudFrame::operator()(std::vector<std::uint16_t> &canvas, std::size_t visible_spans) const {
    const bool split = viewport && viewport->count > 1;
    if (split && indicator) {
        const auto &rgb = state.marker_rgb;
        indicator->composite(canvas, *viewport, visible_spans,
                             render::hud_rgb565(rgb[0], rgb[1], rgb[2]));
    }
    const auto layout = render::race_hud_layout(viewport.value_or(render::NativeRaceViewport{}),
                                                 hud.minimap ? hud.minimap->height : 0);
    render::draw_time_trial_hud(canvas, width, height, sprites, state,
                                !split && hud.minimap ? &*hud.minimap : nullptr, layout);
    if (versus) {
        if (!state.lap_visible) {
            // Single-view positions follow the paired Fun captures. Keep
            // both values inside their own view on smaller layouts.
            const long x = !split ? 500L : layout.lap_x + 8;
            const long y = !split ? 20L : layout.counter_y;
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
                // FUN_0043e170 darkens a 20-row rectangle in mode 0, then
                // writes the name with five pixels of padding on each side.
                using render::FrontendCanvas;
                const int w = FrontendCanvas::text_width(*tag_font, local_name);
                const int x = static_cast<int>(layout.center_x) - w / 2;
                const int y = layout.status_y ? 360 : 120;
                FrontendCanvas::darken_on(canvas, {x - 5, y, w + 10, 20}, 2, 2, 2);
                FrontendCanvas::text_on(canvas, *tag_font, local_name, x,
                                        y + name_vertical_offset(*tag_font),
                                        0xffffU);
            }
            if (!viewport->last()) return;
            render::draw_race_dividers(canvas, viewport->count);
            if (hud.minimap)
                render::hud_draw_minimap(canvas, width, height, layout.map_x, layout.map_y - 1,
                                         *hud.minimap);
        }
        if (flag)
            render::hud_draw_minimap_flag_marker(canvas, width, height, layout.map_x + flag->x,
                                                 layout.map_y + flag->y);
        for (const auto &marker : markers) {
            render::hud_draw_minimap_marker(canvas, width, height, layout.map_x + marker.position.x,
                                            layout.map_y + marker.position.y, marker.color);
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
