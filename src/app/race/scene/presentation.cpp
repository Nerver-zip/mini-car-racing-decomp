#include "drive.hpp"
#include "projection.hpp"

#include "mcr/render/native_scanline.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

namespace mcr::app::race {

void DriveScene::render_frame(std::uint64_t rendered_tick, bool present_frame) {
    viewer.fit_frame_to_window();
    update_versus_opponents();
    viewer.renderer.draw(viewer.camera, viewer.frame);
    if (hud.arrow_position_valid && viewer.active_race_projection) {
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
