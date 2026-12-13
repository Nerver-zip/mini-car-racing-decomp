#include "compositor.hpp"
#include "projection.hpp"

#include "mcr/render/frontend_canvas.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

namespace mcr::app::race {

void RaceCompositor::load_hud_sprites() {
    // HUD sprites and minimap decode once per race.
    if ((hud.active || (viewer.options.sandbox_course && viewer.options.frontend_session)) &&
        !hud.sprites_tried) {
        hud.sprites_tried = true;
        try {
            for (std::size_t d = 0; d < 10U; ++d) {
                hud.big_digits[d] =
                    formats::decode_hud_sprite(viewer.dat.read(198U + d, 4096U, "HUD digit"));
                hud.small_digits[d] =
                    formats::decode_hud_sprite(viewer.dat.read(208U + d, 4096U, "HUD digit"));
            }
            hud.lap_label = formats::decode_hud_sprite(viewer.dat.read(218U, 4096U, "HUD label"));
            for (std::size_t suffix = 0U; suffix < hud.ordinal_suffixes.size(); ++suffix) {
                hud.ordinal_suffixes[suffix] = formats::decode_hud_sprite(
                    viewer.dat.read(219U + suffix, 4096U, "HUD ordinal suffix"));
            }
            hud.fun_first_suffix = hud.ordinal_suffixes[0U];
            hud.colon = formats::decode_hud_sprite(viewer.dat.read(223U, 4096U, "HUD colon"));
            hud.status_strip = formats::decode_hud_image(viewer.dat.read(227U, 8192U, "HUD strip"));
            hud.health_frames =
                formats::decode_hud_image_set(viewer.dat.read(228U, 4096U, "HUD health"))
                    .value_or(std::vector<formats::HudImage>{});
            hud.fun_ammo_frames =
                formats::decode_hud_image_set(viewer.dat.read(229U, 4096U, "Fun ammunition"))
                    .value_or(std::vector<formats::HudImage>{});
            hud.fun_weapon_icons =
                formats::decode_texture_bank(viewer.dat.read(230U, 8192U, "Fun weapon icons"));
            hud.fun_rear_icons =
                formats::decode_texture_bank(viewer.dat.read(231U, 8192U, "Fun rear icons"));
            hud.fun_extra_icons =
                formats::decode_texture_bank(viewer.dat.read(232U, 8192U, "Fun extra icons"));
            hud.bt_label = formats::decode_hud_sprite(viewer.dat.read(242U, 4096U, "HUD label"));
            hud.fun_pts_label =
                formats::decode_hud_sprite(viewer.dat.read(241U, 4096U, "Fun points label"));
            hud.fun_dot_sprite =
                formats::decode_hud_sprite(viewer.dat.read(225U, 4096U, "Fun decimal dot"));
            hud.last_lap_banner =
                formats::decode_hud_sprite(viewer.dat.read(233U, 4096U, "Last lap banner"));
            hud.cash_banner =
                formats::decode_hud_sprite(viewer.dat.read(238U, 4096U, "Cash banner"));
            hud.wrong_way_banner =
                formats::decode_hud_sprite(viewer.dat.read(235U, 4096U, "HUD banner"));
            hud.false_start_banner =
                formats::decode_hud_sprite(viewer.dat.read(240U, 4096U, "HUD banner"));
            try {
                destruction.particle_textures = formats::decode_texture_bank(
                    viewer.dat.read(138U, 16384U, "particle textures"));
            } catch (const std::exception &) {
                destruction.particle_textures.reset();
            }
        } catch (const std::exception &) {
            hud.bt_label.reset();
            hud.lap_label.reset();
            hud.fun_first_suffix.reset();
            hud.ordinal_suffixes = {};
            hud.colon.reset();
            hud.status_strip.reset();
            hud.health_frames.clear();
            hud.big_digits = {};
            hud.small_digits = {};
        }
    }
}

void RaceCompositor::load_minimap() {
    if ((hud.active || (viewer.options.sandbox_course && viewer.options.frontend_session)) &&
        !hud.minimap) {
        hud.minimap =
            formats::decode_course_minimap_mask(viewer.course.payload.minimap_rle_bytes());
        if (hud.minimap != std::nullopt) {
            if (const char *mask_path = std::getenv("MCR_DEBUG_MINIMAP_MASK")) {
                std::ofstream out(mask_path, std::ios::binary);
                if (out) {
                    out << "P5\n" << hud.minimap->width << ' ' << hud.minimap->height << "\n255\n";
                    for (const auto coverage : hud.minimap->pixels) {
                        out.put(static_cast<char>(coverage * 31U));
                    }
                }
            }
        }
    }
}

void RaceCompositor::upload_with_hud() {
    // Full 640x480 presentation: the original renders the race
    // scene into the top 640x460 viewport and the HUD (including
    // the 20-px bottom status strip) into the 640x480 surface.
    std::size_t upload_width = viewer.course.raster.width;
    std::size_t upload_height = viewer.course.raster.height;
    const std::vector<std::uint16_t> *upload_pixels = &composited_raster_pixels;
    if (hud.active && viewer.course.raster.width == 640U) {
        if (std::getenv("MCR_DEBUG_HUD_FRAME") != nullptr) {
            std::cout << "hud_frame raster=" << viewer.course.raster.width << 'x'
                      << viewer.course.raster.height
                      << " composited=" << composited_raster_pixels.size() << "\n";
        }
        constexpr std::size_t full_width = 640U;
        constexpr std::size_t full_height = 480U;
        full_frame_pixels.assign(full_width * full_height, 0U);
        std::copy(composited_raster_pixels.begin(),
                  composited_raster_pixels.begin() + static_cast<std::ptrdiff_t>(full_width * 460U),
                  full_frame_pixels.begin());
        render::TimeTrialHudSprites sprites;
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
        render::TimeTrialHudState hud_state;
        hud_state.lap = hud.lap;
        hud_state.time_centis = hud.time_centis;
        hud_state.best_centis = viewer.record_centis;
        hud_state.time_trial_details_visible = viewer.options.time_trial;
        if (viewer.versus_session && fleet.player_rank < fleet.scene_for_driver.size()) {
            hud_state.ordinal_place = fleet.player_rank;
            hud_state.ordinal_color565 =
                render::versus_rank_color565(fleet.player_rank, fleet.scene_for_driver.size());
        }
        // The session's shadow car owns destruction/respawn; the
        // replayed state owns damage already present when the
        // replay starts. The lower value is the displayed health.
        hud_state.health = std::min(hud.health, static_cast<int>(active_state.current_health));
        hud_state.max_health = hud.max_health;
        if (const char *forced_health = std::getenv("MCR_DEBUG_FORCE_HEALTH")) {
            hud_state.health = std::atoi(forced_health); // QA aid only
        }
        const auto marker = formats::course_minimap_marker_pixel(
            active_state.pos_x, active_state.pos_y, viewer.course.payload.minimap_world_scale());
        hud_state.marker_x = marker.x;
        hud_state.marker_y = marker.y;
        hud_state.marker_rgb = viewer.vehicle.mesh.minimap_rgb;
        // FUN_0043c390 skips the marker of a destroyed driver
        // (+0x795 == 0, 0x43d1bb..0x43d1c3).
        hud_state.marker_visible =
            hud.minimap.has_value() && !hud.display_destroyed && !viewer.versus_session;
        if (std::getenv("MCR_DEBUG_MINIMAP_MARKER") != nullptr) {
            std::cout << "marker tick=" << active_state.tick << " x=" << marker.x
                      << " y=" << marker.y << " pos=" << active_state.pos_x << ','
                      << active_state.pos_y << '\n';
        }
        hud_state.wrong_way_banner_visible = !viewer.versus_session && hud.wrong_way_banner_visible;
        hud_state.false_start_banner_visible =
            !viewer.versus_session && hud.false_start_banner_visible;
        auto draw_hud = [&, hud_state,
                         sprites = std::move(sprites)](std::vector<std::uint16_t> &canvas) {
            render::draw_time_trial_hud(canvas, full_width, full_height, sprites, hud_state,
                                        hud.minimap ? &*hud.minimap : nullptr);
            if (viewer.versus_session) {
                const render::FunBannerSprites banners{art.fun_attack_bonus_banner,
                                                       art.fun_combo_x_sprite,
                                                       art.fun_armor_banner,
                                                       {},
                                                       hud.small_digits,
                                                       hud.wrong_way_banner,
                                                       hud.last_lap_banner,
                                                       hud.false_start_banner,
                                                       hud.cash_banner};
                render::hud_draw_fun_banners(canvas, full_width, full_height, banners,
                                             hud.versus_banners);
                if (hud.fun_weapon_icons)
                    render::hud_draw_fun_front_equipment(canvas, full_width, full_height,
                                                         *hud.fun_weapon_icons, hud.fun_ammo_frames,
                                                         hud.fun_weapon_ids, hud.fun_ammo);
                if (hud.fun_rear_icons)
                    render::hud_draw_fun_rear_equipment(canvas, full_width, full_height,
                                                        *hud.fun_rear_icons, hud.fun_ammo_frames,
                                                        hud.fun_rear_id, hud.fun_rear_ammo);
                if (hud.fun_extra_icons)
                    render::hud_draw_fun_extra_equipment(canvas, full_width, full_height,
                                                         *hud.fun_extra_icons, hud.fun_ammo_frames,
                                                         hud.fun_extra_id, hud.fun_extra_ammo);
            }
            if (viewer.versus_session && hud.minimap) {
                for (std::size_t i = 0; i < fleet.states.size(); ++i) {
                    const auto &driver = fleet.states[i];
                    if (!driver.car_active) continue;
                    const auto &model =
                        i == 0 ? viewer.vehicle : fleet.scenes[fleet.scene_for_driver[i]];
                    const auto marker = formats::course_minimap_marker_pixel(
                        driver.pos_x, driver.pos_y, viewer.course.payload.minimap_world_scale());
                    render::hud_draw_minimap_marker(canvas, full_width, full_height, marker.x,
                                                    marker.y, model.mesh.minimap_rgb);
                }
            }
            if (std::getenv("MCR_DEBUG_HUD_FRAME_DUMP") != nullptr) {
                {
                    std::vector<std::uint8_t> rgba(full_width * full_height * 4U);
                    for (std::size_t i = 0; i < canvas.size(); ++i) {
                        const auto v = canvas[i];
                        rgba[i * 4U + 0U] = static_cast<std::uint8_t>(((v >> 11) & 31U) << 3);
                        rgba[i * 4U + 1U] = static_cast<std::uint8_t>(((v >> 5) & 63U) << 2);
                        rgba[i * 4U + 2U] = static_cast<std::uint8_t>((v & 31U) << 3);
                        rgba[i * 4U + 3U] = 255U;
                    }
                    write_ppm(std::filesystem::path(std::getenv("MCR_DEBUG_HUD_FRAME_DUMP")),
                              static_cast<int>(full_width), static_cast<int>(full_height), rgba);
                }
            }
        };
        if (viewer.versus_session) {
            // FUN_0043c390 runs after the sorted scene. At V14
            // tick 540 a rotating pickup passes behind the rank.
            viewer.frame.race_hud = {};
            if (!std::getenv("MCR_QA_CAPTURE_PRE_HUD")) viewer.frame.race_hud = std::move(draw_hud);
        } else {
            draw_hud(full_frame_pixels);
        }
        upload_width = full_width;
        upload_height = full_height;
        upload_pixels = &full_frame_pixels;
    }
    // Frontend dialogs use a 640x480 canvas. Unlike Time Trial,
    // the sandbox has no HUD yet, so pad its 460-line race view.
    if (viewer.options.sandbox_course && viewer.options.frontend_session && upload_width == 640U &&
        upload_height == 460U) {
        full_frame_pixels.assign(640U * 480U, 0U);
        std::copy(composited_raster_pixels.begin(), composited_raster_pixels.end(),
                  full_frame_pixels.begin());
        if (viewer.dialogs && std::getenv("MCR_DEBUG_FUN_HUD")) {
            render::FrontendCanvas hud_canvas;
            std::copy(full_frame_pixels.begin(), full_frame_pixels.end(),
                      hud_canvas.pixels().begin());
            auto status = hud.fun_text;
            if (visuals.ground_flag ||
                (visuals.flag_carried && visuals.capture_mode && visuals.capture_line)) {
                const double target_x =
                    visuals.ground_flag
                        ? visuals.ground_flag->position.x
                        : (visuals.capture_line->start.x + visuals.capture_line->end.x) * 0.5;
                const double target_y =
                    visuals.ground_flag
                        ? visuals.ground_flag->position.y
                        : (visuals.capture_line->start.y + visuals.capture_line->end.y) * 0.5;
                const double dx = target_x - active_state.pos_x;
                const double dy = target_y - active_state.pos_y;
                const double forward =
                    dx * std::cos(active_state.yaw) + dy * std::sin(active_state.yaw);
                const double side =
                    -dx * std::sin(active_state.yaw) + dy * std::cos(active_state.yaw);
                const char *direction = std::abs(forward) >= std::abs(side)
                                            ? (forward >= 0 ? "AHEAD" : "BEHIND")
                                            : (side >= 0 ? "LEFT" : "RIGHT");
                status +=
                    " " + std::to_string(static_cast<int>(std::hypot(dx, dy))) + " " + direction;
            }
            hud_canvas.text(viewer.dialogs->font, status, 6, 462, 0xffffU);
            std::copy(hud_canvas.pixels().begin(), hud_canvas.pixels().end(),
                      full_frame_pixels.begin());
        }
        if (hud.minimap) {
            render::hud_draw_minimap(full_frame_pixels, 640U, 480U, 0, -1, *hud.minimap);
            if (active_state.car_active) {
                const auto marker = formats::course_minimap_marker_pixel(
                    active_state.pos_x, active_state.pos_y,
                    viewer.course.payload.minimap_world_scale());
                render::hud_draw_minimap_marker(full_frame_pixels, 640U, 480U, marker.x, marker.y,
                                                viewer.vehicle.mesh.minimap_rgb);
            }
            if (visuals.ground_flag ||
                (visuals.flag_carried && viewer.frontend_record &&
                 viewer.frontend_record->fun_session &&
                 viewer.frontend_record->fun_session->mode != simulation::FunMode::deathmatch)) {
                const double fx =
                    visuals.ground_flag ? visuals.ground_flag->position.x : active_state.pos_x;
                const double fy =
                    visuals.ground_flag ? visuals.ground_flag->position.y : active_state.pos_y;
                const auto flag_marker = formats::course_minimap_marker_pixel(
                    fx, fy, viewer.course.payload.minimap_world_scale());
                render::hud_draw_minimap_flag_marker(full_frame_pixels, 640U, 480U, flag_marker.x,
                                                     flag_marker.y);
            }
        }
        if (viewer.frontend_record && viewer.frontend_record->fun_session &&
            viewer.frontend_record->fun_session->participants == 1U && hud.big_digits[1] &&
            hud.fun_first_suffix)
            render::hud_draw_fun_solo_rank(full_frame_pixels, 640U, 480U, *hud.big_digits[1],
                                           *hud.fun_first_suffix);
        if (hud.status_strip)
            render::hud_draw_status_strip(full_frame_pixels, 640U, 480U, *hud.status_strip);
        if (hud.fun_weapon_icons)
            render::hud_draw_fun_front_equipment(full_frame_pixels, 640U, 480U,
                                                 *hud.fun_weapon_icons, hud.fun_ammo_frames,
                                                 hud.fun_weapon_ids, hud.fun_ammo);
        if (hud.fun_rear_icons)
            render::hud_draw_fun_rear_equipment(full_frame_pixels, 640U, 480U, *hud.fun_rear_icons,
                                                hud.fun_ammo_frames, hud.fun_rear_id,
                                                hud.fun_rear_ammo);
        if (hud.fun_extra_icons)
            render::hud_draw_fun_extra_equipment(full_frame_pixels, 640U, 480U,
                                                 *hud.fun_extra_icons, hud.fun_ammo_frames,
                                                 hud.fun_extra_id, hud.fun_extra_ammo);
        render::hud_draw_status_health(full_frame_pixels, 640U, 480U, hud.health_frames,
                                       static_cast<int>(active_state.current_health),
                                       static_cast<int>(drive.vehicle_parameters.max_health));
        const bool keep_flag_mode =
            viewer.frontend_record && viewer.frontend_record->fun_session &&
            viewer.frontend_record->fun_session->mode == simulation::FunMode::keep_flag;
        render::hud_draw_fun_score(full_frame_pixels, 640U, 480U, hud.fun_pts_label,
                                   hud.fun_dot_sprite, hud.small_digits, hud.fun_score,
                                   keep_flag_mode);
        // FUN_0043be10 (0x43c0d8..0x43c0df): 1-player Fun timer at (500, 44).
        if (hud.fun_remaining_centis)
            render::hud_draw_timer(full_frame_pixels, 640U, 480U, 500, 44,
                                   *hud.fun_remaining_centis, hud.small_digits, hud.colon);
        const render::FunBannerSprites banner_sprites{art.fun_attack_bonus_banner,
                                                      art.fun_combo_x_sprite, art.fun_armor_banner,
                                                      art.fun_ammo_banner, hud.small_digits};
        render::hud_draw_fun_banners(full_frame_pixels, 640U, 480U, banner_sprites,
                                     hud.fun_banners);
        if (std::getenv("MCR_QA_CAPTURE_PRE_HUD") != nullptr) {
            // Restore the pre-HUD race canvas for differential capture.
            std::fill(full_frame_pixels.begin(), full_frame_pixels.end(), 0U);
            std::copy(composited_raster_pixels.begin(), composited_raster_pixels.end(),
                      full_frame_pixels.begin());
        }
        upload_height = 480U;
        upload_pixels = &full_frame_pixels;
    }
    const auto background_upload_start = std::chrono::steady_clock::now();
    viewer.renderer.replace_background_rgb565(upload_width, upload_height, *upload_pixels);
    drive.scene_profile.background_upload_nanoseconds +=
        elapsed_nanoseconds(background_upload_start);
    ++drive.scene_profile.raster_updates;
    skids.background_uploaded = true;
}

} // namespace mcr::app::race
