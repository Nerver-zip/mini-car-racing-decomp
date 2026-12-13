#include "compositor.hpp"
#include "projection.hpp"

#include "mcr/render/destruction_effect.hpp"
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/native_scanline.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <variant>

namespace mcr::app::race {

// Keep the original call order. Some passes draw into the course pixels,
// while others enqueue work for the native renderer.
void RaceCompositor::compose() {
    composited_raster_pixels = viewer.course.raster.pixels;
    if (!skids.trails.pool.records().empty() &&
        !render::composite_native_skid_records_rgb565(
            composited_raster_pixels, static_cast<std::int32_t>(viewer.course.raster.width),
            static_cast<std::int32_t>(viewer.course.raster.height), viewer.course.camera[0],
            viewer.course.camera[1], skids.trails.pool.records())) {
        throw std::runtime_error(
            "skid raster records could not be composited into the course image");
    }

    draw_projectile_shadows();
    load_hud_sprites();
    load_object_textures();
    load_minimap();
    queue_versus_debris();
    // Versus publishes the world effect for every driver into
    // the scene queue, including P0. Avoid a second local blit.
    if (!viewer.versus_session && hud.explosion_age >= 0) draw_explosion();

    draw_lamps();
    draw_sparks();
    draw_flag();
    owner_depth = viewer.versus_session && !fleet.states.empty()
                      ? std::optional{drive.versus_body_depth(drive.viewport_subject_row)}
                      : std::nullopt;
    draw_plumes();
    draw_nitro();
    queue_impacts();
    draw_pickups_and_target();
    draw_projectiles();
    upload_with_hud();
}

void RaceCompositor::draw_projectile_shadows() {
    // Type-0 projectile ground shadows are drawn in the original
    // shadow pass before vehicle and projectile models (r139).
    if ((art.swarmer_mesh || art.missile_mesh || art.homing_mesh || art.emp_missile_mesh) &&
        viewer.sample_rows == 1 && viewer.course.visibility) {
        for (const auto &projectile : visuals.projectile_shots) {
            const auto &mesh = projectile.weapon_id == 5   ? art.swarmer_mesh
                               : projectile.weapon_id == 3 ? art.missile_mesh
                               : projectile.weapon_id == 1 ? art.homing_mesh
                                                           : art.emp_missile_mesh;
            if ((projectile.weapon_id != 5 && projectile.weapon_id != 3 &&
                 projectile.weapon_id != 1 && projectile.weapon_id != 6) ||
                !mesh)
                continue;
            const auto angles = render::original_weapon_mesh_angles(
                projectile.motion.direction, projectile.follows_ground,
                projectile.visual_ground_correction);
            const auto origin = render::project_original_race_world_point(
                {projectile.motion.position.x, projectile.motion.position.y,
                 projectile.motion.position.z},
                drive.camera_matrix, drive.course_camera_offsets());
            if (!angles || !origin) continue;
            const auto base_view = captured_a1_main_matrix();
            const auto basis = render::original_weapon_mesh_view_basis(
                base_view, projectile.weapon_id == 5 ? 0.9F : 1.4F);
            const auto posed = render::destruction_mesh_instance_matrix(basis, 1.0, *angles);
            std::array<std::int32_t, 12U> transform{};
            for (std::size_t j = 0; j < 12U; ++j)
                transform[j] = render::native_projection_coefficient_to_8_8(
                    static_cast<float>(posed[j]) * (j < 4U ? 0.5F : 1.0F));
            auto min_x = std::numeric_limits<std::int32_t>::max();
            auto min_y = min_x;
            auto max_x = std::numeric_limits<std::int32_t>::min();
            auto max_y = max_x;
            for (const auto &v : mesh->vertices) {
                min_x = std::min(min_x, v[0]);
                min_y = std::min(min_y, v[1]);
                max_x = std::max(max_x, v[0]);
                max_y = std::max(max_y, v[1]);
            }
            const auto h = std::max(0.0F, projectile.motion.position.z - projectile.ground_height);
            const auto v118 =
                static_cast<std::int32_t>(std::trunc(-static_cast<double>(h) * 2560.0 + 0.5));
            const auto polygon = render::project_original_weapon_shadow_mode1(
                {min_x, min_y, max_x, max_y}, 0, transform, v118,
                {(*origin)[0] - viewer.course.camera[0], (*origin)[1] - viewer.course.camera[1]});
            auto left = std::numeric_limits<std::int32_t>::max();
            auto top = left;
            auto right = std::numeric_limits<std::int32_t>::min();
            auto bottom = right;
            for (const auto &v : polygon) {
                left = std::min(left, v.x_16_16 >> 16);
                right = std::max(right, (v.x_16_16 >> 16) + 1);
                top = std::min(top, static_cast<std::int32_t>(v.y));
                bottom = std::max(bottom, static_cast<std::int32_t>(v.y) + 1);
            }
            left = std::clamp(left, 0, static_cast<int>(viewer.course.raster.width));
            right = std::clamp(right, left, static_cast<int>(viewer.course.raster.width));
            top = std::clamp(top, 0, static_cast<int>(viewer.course.raster.height) - 1);
            bottom = std::clamp(bottom, top, static_cast<int>(viewer.course.raster.height));
            const auto built = render::build_native_visibility_runs(
                viewer.course.visibility->grid(), {left, top, right, bottom},
                viewer.course.camera[0], viewer.course.camera[1]);
            if (const auto *runs = std::get_if<render::NativeVisibilityRuns>(&built)) {
                const auto color = drive.race_shadow_color();
                (void)render::apply_native_ground_shadow_rgb565(
                    composited_raster_pixels, static_cast<std::int32_t>(viewer.course.raster.width),
                    static_cast<std::int32_t>(viewer.course.raster.height), polygon, *runs, top,
                    projectile.layer == 0 ? 7U : 5U, color);
            }
        }
    }
}

void RaceCompositor::draw_lamps() {
    if (hud.lamps != 0U && art.lamp_sprite_bank) {
        // Starting lamps at the gantry light points (metadata
        // words 3..38): the type-1 sprites of DAT 357, projected
        // like the other sprites. Stages 1 and 2 light red
        // frames, stage 3 the green frame at the lower points.
        const auto draw_lamp = [&](const formats::AsphaltDuellCoursePoint &p, std::size_t colour) {
            const auto projected = render::project_original_race_world_point(
                {p.x, p.y, p.z}, drive.camera_matrix, drive.course_camera_offsets());
            if (!projected) return;
            const auto &frame = art.lamp_sprite_bank->frames[colour];
            const int left = (*projected)[0] - viewer.course.camera[0] + frame.x_offset;
            const int top = (*projected)[1] - viewer.course.camera[1] + frame.y_offset;
            for (int y = 0; y < frame.height; ++y) {
                const int py = top + y;
                if (py < 0 || py >= static_cast<int>(viewer.course.raster.height)) continue;
                for (int x = 0; x < frame.width; ++x) {
                    const int px = left + x;
                    if (px < 0 || px >= static_cast<int>(viewer.course.raster.width)) continue;
                    const auto pixel =
                        static_cast<std::size_t>(y) * frame.width + static_cast<std::size_t>(x);
                    const auto nibbles = std::to_integer<unsigned>(frame.alpha_nibbles[pixel / 2U]);
                    const unsigned alpha = (pixel & 1U) == 0U ? nibbles >> 4U : nibbles & 0xfU;
                    if (alpha == 0U) continue;
                    const auto index = std::to_integer<std::size_t>(frame.color_indices[pixel]);
                    if (index >= art.lamp_sprite_bank->palette.size()) continue;
                    const unsigned src = art.lamp_sprite_bank->palette[index];
                    auto &dst = composited_raster_pixels[static_cast<std::size_t>(py) *
                                                             viewer.course.raster.width +
                                                         static_cast<std::size_t>(px)];
                    if (alpha >= 8U) {
                        dst = static_cast<std::uint16_t>(src);
                        continue;
                    }
                    const unsigned inv = 8U - alpha;
                    const unsigned base = dst;
                    dst = static_cast<std::uint16_t>(
                        (((((src >> 11U) & 31U) * alpha + ((base >> 11U) & 31U) * inv) >> 3U)
                         << 11U) |
                        (((((src >> 5U) & 63U) * alpha + ((base >> 5U) & 63U) * inv) >> 3U) << 5U) |
                        (((src & 31U) * alpha + (base & 31U) * inv) >> 3U));
                }
            }
        };
        for (std::size_t g = 0; g < viewer.course.payload.gantry_light_count(); ++g) {
            const auto set = viewer.course.payload.gantry_light_set(g);
            if (!set) continue;
            if (hud.lamps & simulation::kLampRed) draw_lamp(set->red, 0U);
            if (hud.lamps & simulation::kLampYellow) draw_lamp(set->yellow, 0U);
            if (hud.lamps & simulation::kLampGreen) draw_lamp(set->green, 1U);
        }
    }
}

void RaceCompositor::draw_sparks() {
    // Collision billboard: original resource and frame cadence;
    // depth ordering and shared-RNG cooldown remain approximations.
    if (art.spark_sprite_bank) {
        for (const auto &spark : visuals.collision_sparks) {
            if (active_state.tick < spark.tick) continue;
            const auto age = active_state.tick - spark.tick;
            const auto frame_index = age < 5U ? 0U : 1U + (age - 5U) / 6U;
            if (frame_index >= art.spark_sprite_bank->frames.size()) continue;
            const auto projected = render::project_original_race_world_point(
                {spark.position[0], spark.position[1], spark.position[2]}, drive.camera_matrix,
                drive.course_camera_offsets());
            if (!projected) continue;
            const auto &frame = art.spark_sprite_bank->frames[frame_index];
            const int left = (*projected)[0] - viewer.course.camera[0] + frame.x_offset;
            const int top = (*projected)[1] - viewer.course.camera[1] + frame.y_offset;
            for (int y = 0; y < frame.height; ++y) {
                const int py = top + y;
                if (py < 0 || py >= static_cast<int>(viewer.course.raster.height)) continue;
                for (int x = 0; x < frame.width; ++x) {
                    const int px = left + x;
                    if (px < 0 || px >= static_cast<int>(viewer.course.raster.width)) continue;
                    const auto pixel = static_cast<std::size_t>(y) * frame.width + x;
                    const auto packed = std::to_integer<unsigned>(frame.alpha_nibbles[pixel / 2U]);
                    const unsigned alpha = (pixel & 1U) ? packed & 15U : packed >> 4U;
                    if (!alpha) continue;
                    const auto index = std::to_integer<std::size_t>(frame.color_indices[pixel]);
                    if (index >= art.spark_sprite_bank->palette.size()) continue;
                    const auto src = art.spark_sprite_bank->palette[index];
                    auto &dst = composited_raster_pixels[static_cast<std::size_t>(py) *
                                                             viewer.course.raster.width +
                                                         px];
                    if (alpha >= 8U) {
                        dst = src;
                        continue;
                    }
                    const unsigned inv = 8U - alpha;
                    dst = static_cast<std::uint16_t>(
                        ((((src >> 11U) & 31U) * alpha + ((dst >> 11U) & 31U) * inv) >> 3U) << 11U |
                        (((((src >> 5U) & 63U) * alpha + ((dst >> 5U) & 63U) * inv) >> 3U) << 5U) |
                        (((src & 31U) * alpha + (dst & 31U) * inv) >> 3U));
                }
            }
        }
    }
}

void RaceCompositor::draw_flag() {
    // Flag effect bank and anchor are recovered. Its frames appear
    // to be distance levels; use a stable frame pending LOD evidence.
    // Depth ordering remains a presentation approximation.
    if (art.flag_sprite_bank && !art.flag_sprite_bank->frames.empty() &&
        (visuals.ground_flag || visuals.flag_carried)) {
        const auto position =
            visuals.ground_flag
                ? std::array<double, 3U>{visuals.ground_flag->position.x,
                                         visuals.ground_flag->position.y,
                                         visuals.ground_flag->position.z}
                : std::array<double, 3U>{static_cast<float>(active_state.pos_x),
                                         static_cast<float>(active_state.pos_y),
                                         static_cast<float>(active_state.pos_z + 0.2)};
        const auto projected = render::project_original_race_world_point(
            position, drive.camera_matrix, drive.course_camera_offsets());
        if (projected) {
            const auto &sprite = art.flag_sprite_bank->frames.front();
            const int left = (*projected)[0] - viewer.course.camera[0] + sprite.x_offset;
            const int top = (*projected)[1] - viewer.course.camera[1] + sprite.y_offset;
            for (int y = 0; y < sprite.height; ++y) {
                const int py = top + y;
                if (py < 0 || py >= static_cast<int>(viewer.course.raster.height)) continue;
                for (int x = 0; x < sprite.width; ++x) {
                    const int px = left + x;
                    if (px < 0 || px >= static_cast<int>(viewer.course.raster.width)) continue;
                    const auto pixel = static_cast<std::size_t>(y) * sprite.width + x;
                    const auto packed = std::to_integer<unsigned>(sprite.alpha_nibbles[pixel / 2U]);
                    const unsigned alpha = (pixel & 1U) ? packed & 15U : packed >> 4U;
                    if (!alpha) continue;
                    const auto index = std::to_integer<std::size_t>(sprite.color_indices[pixel]);
                    if (index >= art.flag_sprite_bank->palette.size()) continue;
                    const auto src = art.flag_sprite_bank->palette[index];
                    auto &dst = composited_raster_pixels[static_cast<std::size_t>(py) *
                                                             viewer.course.raster.width +
                                                         px];
                    if (alpha >= 8U) {
                        dst = src;
                        continue;
                    }
                    const unsigned inv = 8U - alpha;
                    dst = static_cast<std::uint16_t>(
                        ((((src >> 11U) & 31U) * alpha + ((dst >> 11U) & 31U) * inv) >> 3U) << 11U |
                        (((((src >> 5U) & 63U) * alpha + ((dst >> 5U) & 63U) * inv) >> 3U) << 5U) |
                        (((src & 31U) * alpha + (dst & 31U) * inv) >> 3U));
                }
            }
        }
    }
}

} // namespace mcr::app::race
