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

namespace {

template <class Pictures> void identify(Pictures &pictures, std::uint16_t resource) {
    std::uint16_t frame = 0;
    for (auto &picture : pictures) picture.art = {resource, frame++};
}
void identify(std::optional<formats::TextureBank> &bank, std::uint16_t resource) {
    if (bank) identify(bank->frames, resource);
}

} // namespace

void RaceCompositor::load_hud_sprites() { load_race_hud(drive); }

void load_race_hud(DriveScene &drive) {
    auto &viewer = drive.viewer;
    auto &hud = drive.hud;
    auto &destruction = drive.destruction;
    // HUD sprites and minimap decode once per race.
    if ((hud.active || (viewer.options.sandbox_course && viewer.options.frontend_session)) &&
        !hud.sprites_tried) {
        hud.sprites_tried = true;
        const auto letters = [&](std::size_t resource, const char *what) {
            auto sprite = formats::decode_hud_sprite(viewer.dat.read(resource, 4096U, what));
            if (sprite) sprite->art = {static_cast<std::uint16_t>(resource), 0U};
            return sprite;
        };
        try {
            for (std::size_t d = 0; d < 10U; ++d) {
                hud.big_digits[d] = letters(198U + d, "HUD digit");
                hud.small_digits[d] = letters(208U + d, "HUD digit");
            }
            hud.lap_label = letters(218U, "HUD label");
            for (std::size_t suffix = 0U; suffix < hud.ordinal_suffixes.size(); ++suffix) {
                hud.ordinal_suffixes[suffix] = letters(219U + suffix, "HUD ordinal suffix");
            }
            hud.fun_first_suffix = hud.ordinal_suffixes[0U];
            hud.colon = letters(223U, "HUD colon");
            const auto *record = viewer.frontend_record;
            const bool compact = record && record->has_driver_scenes() &&
                                 record->local_inputs[2].race_row != championship_no_driver;
            const std::uint16_t strip = compact ? 226U : 227U;
            hud.status_strip =
                formats::decode_hud_image(viewer.dat.read(strip, 8192U, "HUD strip"));
            if (hud.status_strip) hud.status_strip->art = {strip, 0U};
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
            identify(hud.health_frames, 228U);
            identify(hud.fun_ammo_frames, 229U);
            identify(hud.fun_weapon_icons, 230U);
            identify(hud.fun_rear_icons, 231U);
            identify(hud.fun_extra_icons, 232U);
            hud.bt_label = letters(242U, "HUD label");
            hud.fun_pts_label = letters(241U, "Fun points label");
            hud.fun_dot_sprite = letters(225U, "Fun decimal dot");
            hud.last_lap_banner = letters(233U, "Last lap banner");
            hud.lapping_bonus_banner = letters(237U, "Lapping bonus banner");
            hud.cash_banner = letters(238U, "Cash banner");
            hud.wrong_way_banner = letters(235U, "HUD banner");
            hud.false_start_banner = letters(240U, "HUD banner");
            if (viewer.options.runtime.effective[Feature::shortcut_warning])
                hud.shortcut_banner = render::compose_shortcut_banner(
                    [&](std::uint16_t word) { return letters(word, "HUD banner"); });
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

void RaceCompositor::load_minimap() { load_race_minimap(drive); }

void load_race_minimap(DriveScene &drive) {
    auto &viewer = drive.viewer;
    auto &hud = drive.hud;
    if ((hud.active || (viewer.options.sandbox_course && viewer.options.frontend_session)) &&
        !hud.minimap) {
        hud.minimap =
            formats::decode_course_minimap_mask(viewer.course.payload.minimap_rle_bytes());
        if (hud.minimap != std::nullopt) {
            hud.minimap_ink = formats::course_minimap_ink(*hud.minimap);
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

HudFrame make_hud_frame(DriveScene &drive, const simulation::OriginalVehicleState &active_state) {
    auto &viewer = drive.viewer;
    auto &hud = drive.hud;
    auto &fleet = drive.fleet;
    const auto &visuals = drive.visuals;
    const auto &art = viewer.sprites;
    HudFrame draw_hud(hud);
    draw_hud.viewport = viewer.frame.race_viewport;
    if (draw_hud.viewport && draw_hud.viewport->count > 1 && viewer.dialogs &&
        hud.participant_labels) {
        draw_hud.tag_font = &viewer.dialogs->font;
        draw_hud.local_name = viewer.frontend_record->local_names.at(draw_hud.viewport->index);
    }
    draw_hud.authored_map = viewer.options.course_file && !viewer.options.frontend_session &&
                            (!draw_hud.viewport || draw_hud.viewport->count <= 1);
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
    const auto project_marker = draw_hud.authored_map
                                    ? formats::authored_course_minimap_marker
                                    : formats::course_minimap_marker_pixel;
    const auto marker = project_marker(active_state.pos_x, active_state.pos_y,
                                       viewer.course.payload.minimap_world_scale());
    hud_state.marker = marker;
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
    hud_state.shortcut_banner_visible = !viewer.grid_session && hud.shortcut_banner_visible;
    hud_state.false_start_banner_visible =
        !viewer.grid_session && hud.false_start_banner_visible;
    if (viewer.grid_session) {
        draw_hud.versus = render::FunBannerSprites{
            art.fun_attack_bonus_banner, art.fun_combo_x_sprite, art.fun_armor_banner,
            art.fun_ammo_banner,         hud.small_digits,       hud.wrong_way_banner,
            hud.last_lap_banner,         hud.false_start_banner, hud.lapping_bonus_banner,
            hud.cash_banner,             hud.shortcut_banner};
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
                const auto marker = project_marker(driver.pos_x, driver.pos_y,
                                                   viewer.course.payload.minimap_world_scale());
                draw_hud.markers.push_back({marker, model.mesh.minimap_rgb});
            }
        }
    }
    return draw_hud;
}

SoloFunHudFrame
make_solo_fun_hud_frame(DriveScene &drive,
                        const simulation::OriginalVehicleState &active_state) {
    auto &viewer = drive.viewer;
    auto &hud = drive.hud;
    const auto &visuals = drive.visuals;
    const auto &art = viewer.sprites;
    const auto *session = viewer.frontend_record && viewer.frontend_record->fun_session
                              ? &*viewer.frontend_record->fun_session
                              : nullptr;
    SoloFunHudFrame frame{hud,
                          {art.fun_attack_bonus_banner, art.fun_combo_x_sprite,
                           art.fun_armor_banner, art.fun_ammo_banner, hud.small_digits}};
    frame.indicator = &hud.indicator;
    frame.marker_rgb = viewer.vehicle.mesh.minimap_rgb;
    frame.health = static_cast<int>(active_state.current_health);
    frame.max_health = static_cast<int>(drive.vehicle_parameters.max_health);
    frame.ranked = session && session->participants == 1U;
    frame.keep_flag = session && session->mode == simulation::FunMode::keep_flag;
    const auto scale = viewer.course.payload.minimap_world_scale();
    const auto &ground = visuals.ground_flag;
    if (active_state.car_active)
        frame.marker =
            formats::course_minimap_marker_pixel(active_state.pos_x, active_state.pos_y, scale);
    if (ground)
        frame.flag =
            formats::course_minimap_marker_pixel(ground->position.x, ground->position.y, scale);
    else if (visuals.flag_carried && session && session->mode != simulation::FunMode::deathmatch)
        frame.flag =
            formats::course_minimap_marker_pixel(active_state.pos_x, active_state.pos_y, scale);
    if (viewer.dialogs && std::getenv("MCR_DEBUG_FUN_HUD")) {
        frame.debug_font = &viewer.dialogs->font;
        frame.debug_text = hud.fun_text;
        const auto &line = visuals.capture_line;
        if (ground || (visuals.flag_carried && visuals.capture_mode && line)) {
            const double target_x =
                ground ? ground->position.x : (line->start.x + line->end.x) * 0.5;
            const double target_y =
                ground ? ground->position.y : (line->start.y + line->end.y) * 0.5;
            const double dx = target_x - active_state.pos_x;
            const double dy = target_y - active_state.pos_y;
            const double forward = dx * std::cos(active_state.yaw) + dy * std::sin(active_state.yaw);
            const double side = -dx * std::sin(active_state.yaw) + dy * std::cos(active_state.yaw);
            const char *direction = std::abs(forward) >= std::abs(side)
                                        ? (forward >= 0 ? "AHEAD" : "BEHIND")
                                        : (side >= 0 ? "LEFT" : "RIGHT");
            frame.debug_text += " " + std::to_string(static_cast<int>(std::hypot(dx, dy))) + " " +
                                direction;
        }
    }
    return frame;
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
        // FUN_0043c390 and the 3D indicator arrow (0x4218b3 -> 0x421907) run
        // after the sorted scene pass so the indicator sees exact visible body spans.
        viewer.frame.race_hud = {};
        if (!std::getenv("MCR_QA_CAPTURE_PRE_HUD")) {
            viewer.frame.race_hud = make_hud_frame(drive, active_state);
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
            viewer.frame.race_hud = make_solo_fun_hud_frame(drive, active_state);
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
