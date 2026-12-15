#include "drive.hpp"
#include "compositor.hpp"
#include "projection.hpp"

#include "mcr/app/championship_viewports.hpp"
#include "mcr/render/time_trial_hud.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>

namespace mcr::app::race {

void DriveScene::render_player_view(std::size_t subject_row,
                                    const app::ChampionshipViewportTarget &viewport,
                                    std::uint64_t rendered_tick) {
    if (subject_row >= fleet.states.size() || subject_row >= fleet.championship_view_states.size() ||
        subject_row >= fleet.scene_for_driver.size() || render_smoke_pool == nullptr)
        throw std::runtime_error("Championship viewport has no participant render state");
    const auto scene_index = fleet.scene_for_driver.at(subject_row);
    if (scene_index >= fleet.scenes.size())
        throw std::runtime_error("Championship viewport has no participant vehicle scene");
    const auto &subject_vehicle = fleet.scenes.at(scene_index);

    auto &view_course = championship_courses.at(subject_row);
    const auto active_state = fleet.states.at(subject_row);
    const auto saved_camera = viewer.course.camera;
    auto saved_raster = std::move(viewer.course.raster);
    auto saved_cache = std::move(viewer.course.render_cache);
    const auto saved_background_camera = viewer.scene.background_raster_camera;
    const auto saved_camera_center = camera_center;
    const auto saved_anchor = captured_vehicle_anchor;
    const auto saved_parameters = vehicle_parameters;
    const auto saved_viewport_height = viewport_height;
    const auto saved_subject_row = viewport_subject_row;
    const auto saved_projection = viewer.active_race_projection;
    bool course_state_installed = false;

    const auto restore = [&] {
        if (course_state_installed) {
            view_course.raster = std::move(viewer.course.raster);
            view_course.camera = viewer.course.camera;
            view_course.cache = std::move(viewer.course.render_cache);
        }
        viewer.course.raster = std::move(saved_raster);
        viewer.course.camera = saved_camera;
        viewer.course.render_cache = std::move(saved_cache);
        viewer.scene.background_raster_camera = saved_background_camera;
        camera_center = saved_camera_center;
        captured_vehicle_anchor = saved_anchor;
        vehicle_parameters = saved_parameters;
        viewport_height = saved_viewport_height;
        viewport_subject_row = saved_subject_row;
        viewer.active_race_projection = saved_projection;
        viewer.frame.race_viewport.reset();
        viewer.frame.race_viewport_height = static_cast<int>(raster_height);
        viewer.frame.race_hud = {};
        viewer.renderer.clear_race_projection();
        viewer.renderer.clear_race_visibility();
        viewer.renderer.clear_race_ground_shadow();
    };

    try {
        camera_center = simulation::original_model_start_camera_center(subject_vehicle.payload);
        captured_vehicle_anchor = {320.0, static_cast<double>(viewport.world_height) / 2.0};
        viewport_height = viewport.world_height;
        vehicle_parameters = fleet.parameters.at(subject_row);
        auto next_camera = camera_origin_for_state(active_state);
        if (!next_camera)
            throw std::runtime_error("Championship participant cannot be framed by the race camera");
        if (!view_course.raster) {
            view_course.raster = render_course_raster_at(
                viewer.course.payload, *next_camera, view_course.cache);
        } else if (view_course.camera != *next_camera) {
            view_course.raster = scroll_course_raster(
                viewer.course.payload, *view_course.raster, view_course.camera, *next_camera,
                view_course.cache);
        }
        view_course.camera = *next_camera;

        viewer.course.camera = view_course.camera;
        viewer.course.raster = std::move(view_course.raster.value());
        view_course.raster.reset();
        viewer.course.render_cache = std::move(view_course.cache);
        view_course.cache = {};
        course_state_installed = true;
        viewer.scene.background_raster_camera = viewer.course.camera;
        viewer.renderer.replace_background_rgb565(
            viewer.course.raster.width, viewer.course.raster.height,
            viewer.course.raster.pixels);
        viewport_subject_row = subject_row;

        auto &view_hud = fleet.championship_view_states.at(subject_row);
        hud.active = true;
        hud.lamps = view_hud.lamps;
        hud.lap = view_hud.lap;
        hud.time_centis = view_hud.time_centis;
        hud.health = view_hud.health;
        hud.max_health = view_hud.max_health;
        hud.explosion_age = view_hud.explosion_age;
        hud.display_destroyed = view_hud.display_destroyed;
        hud.fun_weapon_ids = view_hud.front_ids;
        hud.fun_ammo = view_hud.front_ammo;
        hud.fun_rear_id = view_hud.rear_id;
        hud.fun_rear_ammo = view_hud.rear_ammo;
        hud.fun_extra_id = view_hud.extra_id;
        hud.fun_extra_ammo = view_hud.extra_ammo;
        if (viewer.options.sandbox_course) {
            hud.fun_score = view_hud.score;
            hud.fun_banners = {};
            hud.fun_banners.attack_bonus_ticks = view_hud.attack_bonus_ticks;
            hud.fun_banners.attack_bonus_combo = view_hud.attack_bonus_combo;
            hud.fun_banners.ammo_up_ticks = view_hud.ammo_ticks;
            hud.fun_banners.armor_up_ticks = view_hud.armor_ticks;
            hud.fun_banners.race_tick = static_cast<int>(rendered_tick);
        }
        hud.versus_banners = {};
        hud.versus_banners.race_tick = static_cast<int>(rendered_tick);
        hud.versus_banners.wrong_way = view_hud.wrong_way;
        hud.versus_banners.false_start = view_hud.false_start;
        hud.versus_banners.last_lap_ticks = view_hud.last_lap_ticks;
        hud.versus_banners.cash_ticks = view_hud.cash_ticks;
        hud.versus_banners.armor_up_ticks = view_hud.armor_ticks;
        hud.versus_banners.attack_bonus_ticks = view_hud.attack_bonus_ticks;
        hud.versus_banners.attack_bonus_combo = view_hud.attack_bonus_combo;
        fleet.player_rank = view_hud.rank;

        viewer.frame.race_viewport_height = viewport.world_height;
        viewer.frame.race_viewport = viewport;
        viewer.frame.show_texture_atlas = false;
        viewer.renderer.replace_race_tracers({});
        viewer.renderer.replace_race_weapon_quads({});
        viewer.renderer.replace_race_weapon_meshes({});
        viewer.renderer.replace_race_debris({});
        viewer.renderer.replace_race_effect_sprites({});
        project_vehicle(active_state);
        // The legacy renderer requires a local scene projection. Championship
        // participant bodies all use the stable race-opponent scenes so each
        // view can select a different car without rebuilding GPU resources.
        // Keep that required projection invisible and draw its shadow through
        // the participant path below.
        if (viewer.active_race_projection) {
            auto hidden = *viewer.active_race_projection;
            for (auto &vertex : hidden.vertices) vertex.y += 100000;
            std::fill(hidden.native_face_visibility.begin(),
                      hidden.native_face_visibility.end(), std::uint8_t{0});
            viewer.renderer.replace_race_projection(hidden, true);
            viewer.active_race_projection = std::move(hidden);
        }
        viewer.renderer.clear_race_ground_shadow();
        project_smoke(active_state, *render_smoke_pool);
        update_ghost_car();
        update_versus_opponents(subject_row, true);
        RaceCompositor(*this, active_state, active_state).compose();
        viewer.renderer.draw(viewer.camera, viewer.frame);
    } catch (...) {
        restore();
        throw;
    }
    restore();
}

void DriveScene::render_frame(std::uint64_t rendered_tick, bool present_frame) {
    viewer.fit_frame_to_window();
    const bool split = uses_player_views();
    if (split) {
        const auto views = app::championship_viewports(viewer.frontend_record->local_inputs);
        if (!views || views->count == 0U)
            throw std::runtime_error("Championship split-screen has no active viewports");
        for (std::size_t i = 0; i < views->count; ++i)
            render_player_view(views->players[i].race_row, views->players[i].target, rendered_tick);
    } else {
        update_versus_opponents();
        viewer.renderer.draw(viewer.camera, viewer.frame);
    }
    if (!split && hud.arrow_position_valid && viewer.active_race_projection) {
        const auto vehicle_pixels = viewer.renderer.read_geometry_coverage_pixels(
            static_cast<int>(viewer.course.raster.width),
            static_cast<int>(viewer.course.raster.height));
        const auto vehicle_spans = viewer.renderer.read_visible_geometry_span_count(
            static_cast<int>(viewer.course.raster.width),
            static_cast<int>(viewer.course.raster.height));
        const auto anchor_x = static_cast<int>(std::lround(hud.arrow_x));
        const auto anchor_y = static_cast<int>(std::lround(hud.arrow_y));
        const bool anchor_visible = render::hidden_vehicle_arrow_anchor_visible(
            anchor_x, anchor_y, static_cast<int>(viewer.course.raster.width),
            static_cast<int>(viewer.course.raster.height));
        const bool view_flag = render::hidden_vehicle_arrow_should_draw(
            vehicle_spans, anchor_visible, hud.explosion_age >= 0);
        hud.arrow_previous_view_flag = view_flag;
        render::hidden_vehicle_arrow_update_pose_cache(hud.arrow_cached_pose, hud.arrow_x,
                                                       hud.arrow_y, hud.arrow_angle, view_flag,
                                                       hud.arrow_alpha);
        const double draw_x =
            hud.arrow_cached_pose.valid ? hud.arrow_cached_pose.center_x : hud.arrow_x;
        const double draw_y =
            hud.arrow_cached_pose.valid ? hud.arrow_cached_pose.center_y : hud.arrow_y;
        const double draw_heading =
            hud.arrow_cached_pose.valid ? hud.arrow_cached_pose.heading : hud.arrow_angle;
        const int draw_anchor_x = static_cast<int>(std::lround(draw_x));
        const int draw_anchor_y = static_cast<int>(std::lround(draw_y));
        const bool draw_anchor_visible = render::hidden_vehicle_arrow_anchor_visible(
            draw_anchor_x, draw_anchor_y, static_cast<int>(viewer.course.raster.width),
            static_cast<int>(viewer.course.raster.height));
        hud.arrow_visible = hud.arrow_alpha > 0 && draw_anchor_visible;
        if (hud.arrow_visible && std::getenv("MCR_QA_CAPTURE_PRE_HUD") == nullptr) {
            const std::size_t overlay_width = viewer.course.raster.width;
            const std::size_t overlay_height = hud.active && viewer.course.raster.width == 640U
                                                   ? 480U
                                                   : viewer.course.raster.height;
            std::vector<std::uint16_t> overlay(overlay_width * overlay_height, 0U);
            render::hud_draw_hidden_vehicle_arrow(overlay, overlay_width, overlay_height, draw_x,
                                                  draw_y, draw_heading);
            viewer.renderer.draw_screen_overlay_rgb565_alpha(
                overlay_width, overlay_height, overlay,
                static_cast<std::uint16_t>(hud.arrow_alpha));
        }
        if (std::getenv("MCR_DEBUG_ARROW_DUMP") != nullptr) {
            std::cout << "arrow tick=" << rendered_tick
                      << " visible=" << (hud.arrow_visible ? 1 : 0)
                      << " view_flag=" << (view_flag ? 1 : 0) << " alpha=" << hud.arrow_alpha
                      << " vehicle_pixels=" << vehicle_pixels << " vehicle_spans=" << vehicle_spans
                      << " anchor=" << draw_anchor_x << ',' << draw_anchor_y
                      << " anchor_visible=" << (draw_anchor_visible ? 1 : 0)
                      << " angle=" << draw_heading << '\n';
        }
    }
    for (auto &capture : drive_captures) {
        if (capture.captured || rendered_tick < capture.tick) {
            continue;
        }
        int capture_width{};
        int capture_height{};
        const auto pixels = viewer.renderer.read_rgba(capture_width, capture_height);
        write_ppm(capture.path, capture_width, capture_height, pixels);
        capture.captured = true;
        std::cout << "drive_capture=target_tick=" << capture.tick
                  << " actual_tick=" << rendered_tick << " path=" << capture.path.string() << '\n';
    }
    if (present_frame) viewer.renderer.present();
}

void DriveScene::report_captures_and_timings() const {
    const auto average_milliseconds = [](std::uint64_t total, std::uint64_t count) {
        return count == 0U ? 0.0
                           : static_cast<double>(total) / static_cast<double>(count) / 1'000'000.0;
    };
    std::cout << std::fixed << std::setprecision(2)
              << "drive_scene_perf=updates=" << scene_profile.scene_updates
              << " raster_refreshes=" << scene_profile.raster_updates << " avg_raster_scroll_ms="
              << average_milliseconds(scene_profile.raster_scroll_nanoseconds,
                                      scene_profile.raster_updates)
              << " avg_background_upload_ms="
              << average_milliseconds(scene_profile.background_upload_nanoseconds,
                                      scene_profile.raster_updates)
              << " avg_projection_ms="
              << average_milliseconds(scene_profile.projection_nanoseconds,
                                      scene_profile.scene_updates)
              << " avg_visibility_ms="
              << average_milliseconds(scene_profile.visibility_nanoseconds,
                                      scene_profile.scene_updates)
              << " avg_shadow_ms="
              << average_milliseconds(scene_profile.shadow_nanoseconds, scene_profile.scene_updates)
              << '\n';
    for (const auto &capture : drive_captures) {
        if (!capture.captured) {
            std::cout << "drive_capture=not_reached target_tick=" << capture.tick
                      << " path=" << capture.path.string() << '\n';
        }
    }
    if (viewer.drive_profile_enabled) {
        const auto profile = viewer.renderer.render_profile();
        std::cout << std::fixed << std::setprecision(3)
                  << "drive_render_profile=frames=" << profile.draw_frames
                  << " scanline_frames=" << profile.scanline_frames << " setup_ms_per_frame="
                  << average_milliseconds(profile.scanline_setup_cpu_nanoseconds,
                                          profile.draw_frames)
                  << " face_raster_ms_per_frame="
                  << average_milliseconds(profile.face_raster_cpu_nanoseconds, profile.draw_frames)
                  << " resolve_convert_ms_per_frame="
                  << average_milliseconds(profile.scanline_resolve_cpu_nanoseconds,
                                          profile.draw_frames)
                  << " rgba_upload_ms_per_frame="
                  << average_milliseconds(profile.scanline_texture_upload_cpu_nanoseconds,
                                          profile.draw_frames)
                  << " draw_submit_ms_per_frame="
                  << average_milliseconds(profile.draw_call_cpu_nanoseconds, profile.draw_frames)
                  << " gpu_draw_ms_per_sample="
                  << average_milliseconds(profile.gpu_draw_call_nanoseconds,
                                          profile.gpu_draw_call_samples)
                  << " gpu_draw_samples=" << profile.gpu_draw_call_samples
                  << " gpu_draw_pending=" << profile.gpu_draw_call_samples_pending
                  << " gpu_draw_skipped=" << profile.gpu_draw_call_samples_skipped
                  << " gpu_timer_queries="
                  << (profile.gpu_draw_timer_queries_available ? "available" : "unavailable")
                  << " swap_ms_per_frame="
                  << average_milliseconds(profile.present_swap_nanoseconds, profile.present_calls)
                  << '\n';
    }
}

} // namespace mcr::app::race
