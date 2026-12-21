#include "compositor.hpp"
#include "hud_frame.hpp"
#include "projection.hpp"

#include "mcr/formats/asphalt_duell_hud_sprite.hpp"
#include "mcr/formats/asphalt_duell_minimap.hpp"
#include "mcr/formats/asphalt_duell_texture_bank.hpp"
#include "mcr/render/frontend_canvas.hpp"
#include "mcr/render/time_trial_hud.hpp"
#include "mcr/simulation/fun_mode_score.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <utility>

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
            const auto *record = viewer.frontend_record;
            const bool compact = record && record->has_driver_scenes() &&
                                 record->local_inputs[2].race_row != championship_no_driver;
            hud.status_strip = formats::decode_hud_image(
                viewer.dat.read(compact ? 226U : 227U, 8192U, "HUD strip"));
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
            hud.lapping_bonus_banner =
                formats::decode_hud_sprite(viewer.dat.read(237U, 4096U, "Lapping bonus banner"));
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
            hud.lapping_bonus_banner.reset();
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
        constexpr std::size_t full_width = HudFrame::width;
        constexpr std::size_t full_height = HudFrame::height;
        full_frame_pixels.assign(full_width * full_height, 0U);
        const auto world_rows = static_cast<std::size_t>(
            std::clamp(viewer.frame.race_viewport_height.value_or(460), 1, 460));
        std::copy(composited_raster_pixels.begin(),
                  composited_raster_pixels.begin() +
                      static_cast<std::ptrdiff_t>(full_width * world_rows),
                  full_frame_pixels.begin());
        HudFrame draw_hud(hud);
        draw_hud.viewport = viewer.frame.race_viewport;
        if (draw_hud.viewport && draw_hud.viewport->count > 1 && viewer.dialogs &&
            hud.participant_labels) {
            draw_hud.tag_font = &viewer.dialogs->font;
            draw_hud.local_name = viewer.frontend_record->local_names.at(draw_hud.viewport->index);
        }
        auto &hud_state = draw_hud.state;
        hud_state.lap = hud.lap;
        hud_state.lap_visible = !viewer.options.sandbox_course;
        if (viewer.options.sandbox_course && viewer.frontend_record &&
            viewer.frontend_record->fun_session) {
            draw_hud.keep_flag =
                viewer.frontend_record->fun_session->mode == simulation::FunMode::keep_flag;
            const auto scale = viewer.course.payload.minimap_world_scale();
            if (const auto &ground = visuals.ground_flag)
                draw_hud.flag = formats::course_minimap_marker_pixel(ground->position.x,
                                                                     ground->position.y, scale);
            else if (const auto &p = visuals.carried_position)
                draw_hud.flag = formats::course_minimap_marker_pixel(p->x, p->y, scale);
        }
        hud_state.time_centis = hud.time_centis;
        hud_state.best_centis = viewer.record_centis;
        hud_state.time_trial_details_visible = viewer.options.time_trial;
        if (viewer.grid_session && fleet.player_rank < fleet.scene_for_driver.size()) {
            hud_state.ordinal_place = fleet.player_rank;
            hud_state.ordinal_color565 =
                render::versus_rank_color565(fleet.player_rank, fleet.scene_for_driver.size());
        }
        // The session's shadow car owns destruction/respawn; the
        // replayed state owns damage already present when the
        // replay starts. The lower value is the displayed health.
        // A newly published grid has no post-step snapshot yet.
        hud_state.health = hud.max_health > 0
                               ? std::min(hud.health, static_cast<int>(active_state.current_health))
                               : active_state.current_health;
        hud_state.max_health = hud.max_health > 0 ? hud.max_health : active_state.max_health;
        if (const char *forced_health = std::getenv("MCR_DEBUG_FORCE_HEALTH")) {
            hud_state.health = std::atoi(forced_health); // QA aid only
        }
        const auto marker = formats::course_minimap_marker_pixel(
            active_state.pos_x, active_state.pos_y, viewer.course.payload.minimap_world_scale());
        hud_state.marker_x = marker.x;
        hud_state.marker_y = marker.y;
        const bool per_driver =
            viewer.frontend_record && viewer.frontend_record->has_driver_scenes();
        const auto &marker_vehicle =
            per_driver && drive.viewport_subject_row < fleet.scene_for_driver.size()
                ? fleet.scenes.at(fleet.scene_for_driver.at(drive.viewport_subject_row))
                : viewer.vehicle;
        hud_state.marker_rgb = marker_vehicle.mesh.minimap_rgb;
        draw_hud.indicator =
            drive.uses_player_views()
                ? &fleet.championship_view_states.at(drive.viewport_subject_row).indicator
                : &hud.indicator;
        // FUN_0043c390 skips the marker of a destroyed driver
        // (+0x795 == 0, 0x43d1bb..0x43d1c3).
        hud_state.marker_visible =
            hud.minimap.has_value() && !hud.display_destroyed && !viewer.grid_session;
        if (std::getenv("MCR_DEBUG_MINIMAP_MARKER") != nullptr) {
            std::cout << "marker tick=" << active_state.tick << " x=" << marker.x
                      << " y=" << marker.y << " pos=" << active_state.pos_x << ','
                      << active_state.pos_y << '\n';
        }
        hud_state.wrong_way_banner_visible = !viewer.grid_session && hud.wrong_way_banner_visible;
        hud_state.false_start_banner_visible =
            !viewer.grid_session && hud.false_start_banner_visible;
        // FUN_0043c390 and the 3D indicator arrow (0x4218b3 -> 0x421907) run
        // after the sorted scene pass so the indicator sees exact visible body spans.
        viewer.frame.race_hud = {};
        if (!std::getenv("MCR_QA_CAPTURE_PRE_HUD")) {
            if (viewer.grid_session) {
                draw_hud.versus = render::FunBannerSprites{
                    art.fun_attack_bonus_banner, art.fun_combo_x_sprite, art.fun_armor_banner,
                    art.fun_ammo_banner,         hud.small_digits,       hud.wrong_way_banner,
                    hud.last_lap_banner,         hud.false_start_banner, hud.lapping_bonus_banner,
                    hud.cash_banner};
                if (hud.minimap) {
                    for (std::size_t i = 0; i < fleet.states.size(); ++i) {
                        const auto &driver = fleet.states[i];
                        if (!driver.car_active) continue;
                        const auto &model =
                            viewer.frontend_record && viewer.frontend_record->has_driver_scenes()
                                ? fleet.scenes.at(fleet.scene_for_driver.at(i))
                            : i == drive.viewport_subject_row
                                ? viewer.vehicle
                                : fleet.scenes.at(fleet.scene_for_driver.at(i));
                        const auto marker = formats::course_minimap_marker_pixel(
                            driver.pos_x, driver.pos_y,
                            viewer.course.payload.minimap_world_scale());
                        draw_hud.markers.push_back({marker, model.mesh.minimap_rgb});
                    }
                }
            }
            viewer.frame.race_hud = std::move(draw_hud);
        }
        upload_width = full_width;
        upload_height = full_height;
        upload_pixels = &full_frame_pixels;
    }
    // Frontend dialogs use a 640x480 canvas. Pad the 460-line race view and
    // defer the 3D indicator arrow + solo Fun HUD until after body rasterization.
    if (viewer.options.sandbox_course && viewer.options.frontend_session && upload_width == 640U &&
        upload_height == 460U) {
        full_frame_pixels.assign(640U * 480U, 0U);
        std::copy(composited_raster_pixels.begin(), composited_raster_pixels.end(),
                  full_frame_pixels.begin());
        viewer.frame.race_hud = {};
        if (std::getenv("MCR_QA_CAPTURE_PRE_HUD") == nullptr) {
            const bool debug_fun_hud = std::getenv("MCR_DEBUG_FUN_HUD") != nullptr;
            const auto *dialogs = viewer.dialogs ? &*viewer.dialogs : nullptr;
            auto *hud_ptr = &hud;
            const auto *art_ptr = &art;
            const auto state_copy = active_state;
            const auto ground_flag = visuals.ground_flag;
            const bool flag_carried = visuals.flag_carried;
            const bool capture_mode = visuals.capture_mode;
            const auto capture_line = visuals.capture_line;
            const auto flag_placement_failed = visuals.flag_placement_failed;
            const auto minimap_scale = viewer.course.payload.minimap_world_scale();
            const auto marker_rgb = viewer.vehicle.mesh.minimap_rgb;
            const auto max_health = static_cast<int>(drive.vehicle_parameters.max_health);
            const bool solo_fun = viewer.frontend_record && viewer.frontend_record->fun_session &&
                                  viewer.frontend_record->fun_session->participants == 1U;
            const bool draw_flag_marker =
                ground_flag || (flag_carried && viewer.frontend_record &&
                                viewer.frontend_record->fun_session &&
                                viewer.frontend_record->fun_session->mode !=
                                    simulation::FunMode::deathmatch);
            const bool keep_flag_mode =
                viewer.frontend_record && viewer.frontend_record->fun_session &&
                viewer.frontend_record->fun_session->mode == simulation::FunMode::keep_flag;
            viewer.frame.race_hud = [dialogs, hud_ptr, art_ptr, state_copy, ground_flag,
                                     flag_carried, capture_mode, capture_line,
                                     flag_placement_failed, minimap_scale, marker_rgb, max_health,
                                     solo_fun, draw_flag_marker, keep_flag_mode, debug_fun_hud](
                                        std::vector<std::uint16_t> &canvas,
                                        std::size_t visible_spans) {
                hud_ptr->indicator.composite(
                    canvas, 640U, render::NativeRaceViewport{0, 0, 640, 460, 20, 460, 0, 1},
                    visible_spans,
                    render::hud_rgb565(marker_rgb[0], marker_rgb[1], marker_rgb[2]));
                if (dialogs && debug_fun_hud) {
                    render::FrontendCanvas hud_canvas;
                    std::copy(canvas.begin(), canvas.end(), hud_canvas.pixels().begin());
                    auto status = hud_ptr->fun_text;
                    if (ground_flag || (flag_carried && capture_mode && capture_line)) {
                        const double target_x =
                            ground_flag ? ground_flag->position.x
                                        : (capture_line->start.x + capture_line->end.x) * 0.5;
                        const double target_y =
                            ground_flag ? ground_flag->position.y
                                        : (capture_line->start.y + capture_line->end.y) * 0.5;
                        const double dx = target_x - state_copy.pos_x;
                        const double dy = target_y - state_copy.pos_y;
                        const double forward =
                            dx * std::cos(state_copy.yaw) + dy * std::sin(state_copy.yaw);
                        const double side =
                            -dx * std::sin(state_copy.yaw) + dy * std::cos(state_copy.yaw);
                        const char *direction = std::abs(forward) >= std::abs(side)
                                                    ? (forward >= 0 ? "AHEAD" : "BEHIND")
                                                    : (side >= 0 ? "LEFT" : "RIGHT");
                        status += " " + std::to_string(static_cast<int>(std::hypot(dx, dy))) + " " +
                                  direction;
                    }
                    (void)flag_placement_failed;
                    hud_canvas.text(dialogs->font, status, 6, 462, 0xffffU);
                    std::copy(hud_canvas.pixels().begin(), hud_canvas.pixels().end(),
                              canvas.begin());
                }
                if (hud_ptr->minimap) {
                    render::hud_draw_minimap(canvas, 640U, 480U, 0, -1, *hud_ptr->minimap);
                    if (state_copy.car_active) {
                        const auto marker = formats::course_minimap_marker_pixel(
                            state_copy.pos_x, state_copy.pos_y, minimap_scale);
                        render::hud_draw_minimap_marker(canvas, 640U, 480U, marker.x, marker.y,
                                                        marker_rgb);
                    }
                    if (draw_flag_marker) {
                        const double fx =
                            ground_flag ? ground_flag->position.x : state_copy.pos_x;
                        const double fy =
                            ground_flag ? ground_flag->position.y : state_copy.pos_y;
                        const auto flag_marker =
                            formats::course_minimap_marker_pixel(fx, fy, minimap_scale);
                        render::hud_draw_minimap_flag_marker(canvas, 640U, 480U, flag_marker.x,
                                                             flag_marker.y);
                    }
                }
                if (solo_fun && hud_ptr->big_digits[1] && hud_ptr->fun_first_suffix)
                    render::hud_draw_fun_solo_rank(canvas, 640U, 480U, *hud_ptr->big_digits[1],
                                                   *hud_ptr->fun_first_suffix);
                if (hud_ptr->status_strip)
                    render::hud_draw_status_strip(canvas, 640U, 480U, *hud_ptr->status_strip);
                if (hud_ptr->fun_weapon_icons)
                    render::hud_draw_fun_front_equipment(
                        canvas, 640U, 480U, *hud_ptr->fun_weapon_icons, hud_ptr->fun_ammo_frames,
                        hud_ptr->fun_weapon_ids, hud_ptr->fun_ammo);
                if (hud_ptr->fun_rear_icons)
                    render::hud_draw_fun_rear_equipment(
                        canvas, 640U, 480U, *hud_ptr->fun_rear_icons, hud_ptr->fun_ammo_frames,
                        hud_ptr->fun_rear_id, hud_ptr->fun_rear_ammo);
                if (hud_ptr->fun_extra_icons)
                    render::hud_draw_fun_extra_equipment(
                        canvas, 640U, 480U, *hud_ptr->fun_extra_icons, hud_ptr->fun_ammo_frames,
                        hud_ptr->fun_extra_id, hud_ptr->fun_extra_ammo);
                render::hud_draw_status_health(canvas, 640U, 480U, hud_ptr->health_frames,
                                               static_cast<int>(state_copy.current_health),
                                               max_health);
                render::hud_draw_fun_score(canvas, 640U, 480U, hud_ptr->fun_pts_label,
                                           hud_ptr->fun_dot_sprite, hud_ptr->small_digits,
                                           hud_ptr->fun_score, keep_flag_mode);
                // FUN_0043be10 (0x43c0d8..0x43c0df): 1-player Fun timer at (500, 44).
                if (hud_ptr->fun_remaining_centis)
                    render::hud_draw_timer(canvas, 640U, 480U, 500, 44,
                                           *hud_ptr->fun_remaining_centis, hud_ptr->small_digits,
                                           hud_ptr->colon);
                const render::FunBannerSprites banner_sprites{
                    art_ptr->fun_attack_bonus_banner, art_ptr->fun_combo_x_sprite,
                    art_ptr->fun_armor_banner,        art_ptr->fun_ammo_banner,
                    hud_ptr->small_digits};
                render::hud_draw_fun_banners(canvas, 640U, 480U, banner_sprites,
                                             hud_ptr->fun_banners);
            };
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
