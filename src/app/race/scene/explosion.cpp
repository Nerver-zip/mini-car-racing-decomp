#include "compositor.hpp"
#include "projection.hpp"

#include "mcr/render/destruction_effect.hpp"
#include "mcr/render/explosion_overlay.hpp"
#include "mcr/render/native_drive_scene.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <utility>
#include <variant>

namespace mcr::app::race {

void RaceCompositor::load_object_textures() {
    if ((hud.active || hud.explosion_age >= 0) && !destruction.object_dump_tried) {
        destruction.object_dump_tried = true;
        if (const char *object_dir = std::getenv("MCR_DESTRUCTION_OBJECT_DUMP")) {
            static constexpr int dims[14][2] = {{318, 198}, {46, 33}, {46, 33}, {46, 33}, {46, 33},
                                                {47, 42},   {47, 48}, {53, 52}, {7, 6},   {39, 42},
                                                {18, 16},   {2, 4},   {4, 7},   {2, 4}};
            bool ok = true;
            for (int i = 5; i < 14 && ok; ++i) {
                std::ifstream in(std::filesystem::path(object_dir) /
                                     ("scene_frame_000040_" + std::to_string(i) + "_0.bin"),
                                 std::ios::binary);
                if (!in) {
                    ok = false;
                    break;
                }
                auto &tex = destruction.object_textures[static_cast<std::size_t>(i)];
                tex.width = dims[i][0];
                tex.height = dims[i][1];
                tex.pixels.resize(static_cast<std::size_t>(tex.width) * tex.height);
                in.read(reinterpret_cast<char *>(tex.pixels.data()),
                        static_cast<std::streamsize>(tex.pixels.size()));
                if (!in) ok = false;
            }
            if (ok) {
                std::ifstream in(std::filesystem::path(object_dir) / "scene_atlas_000040.bin",
                                 std::ios::binary);
                destruction.object_atlas.resize(32768U);
                in.read(reinterpret_cast<char *>(destruction.object_atlas.data()),
                        static_cast<std::streamsize>(destruction.object_atlas.size() * 2U));
                if (!in) ok = false;
            }
            destruction.object_dump_ready = ok;
            if (!ok) {
                destruction.object_textures = {};
                destruction.object_atlas.clear();
            }
        }
    }
}

void RaceCompositor::queue_versus_debris() {
    if (viewer.versus_session && viewer.destruction_assets && !fleet.states.empty()) {
        std::vector<render::NativeRaceDebris> pieces;
        const bool championship = viewer.frontend_record &&
                                  viewer.frontend_record->championship.has_value();
        const auto owner = drive.versus_body_depth(drive.viewport_subject_row);
        const auto visibility = viewer.course.visibility
                                    ? std::optional{viewer.course.visibility->grid()}
                                    : std::nullopt;
        for (std::size_t i = 0; i < fleet.debris.size(); ++i) {
            if (fleet.debris[i].empty()) continue;
            const auto scene_index = fleet.scene_for_driver[i];
            const auto &loaded = championship
                                     ? fleet.scenes.at(scene_index)
                                     : i == 0 ? viewer.vehicle : fleet.scenes.at(scene_index);
            const auto &geometry = championship
                                       ? fleet.fragments.at(scene_index)
                                       : i == 0 ? viewer.destruction_geometry
                                                : fleet.fragments.at(scene_index);
            (void)draw_destruction_debris(
                composited_raster_pixels, viewer.course.raster.width, viewer.course.raster.height,
                *geometry, loaded.material, viewer.destruction_assets->static_material,
                viewer.destruction_assets->sphere_material, visibility ? &*visibility : nullptr,
                0xffffffffU, fleet.debris[i], captured_a1_main_matrix(),
                captured_a1_face_orientation_matrix(), captured_a1_light, drive.camera_matrix,
                drive.course_camera_offsets(), viewer.course.camera,
                static_cast<std::size_t>(viewer.sample_rows), owner ? &pieces : nullptr,
                owner ? owner.point.depth : 0);
        }
        viewer.renderer.replace_race_debris(std::move(pieces));
    }
}

void RaceCompositor::draw_explosion() {
    draw_debris();
    // Textured particle path (QA experiment, DAT 138 frames
    // 7/1) or the fitted 2D overlay. The camera and car pose
    // are frozen at the destruction state above.
    const auto offsets = drive.course_camera_offsets();
    const bool use_meshes = std::getenv("MCR_DESTRUCTION_MESHES") != nullptr &&
                            viewer.destruction_assets.has_value() &&
                            destruction.texture_effect_active;
    const bool use_object = std::getenv("MCR_DESTRUCTION_OBJECT_DUMP") != nullptr &&
                            destruction.object_dump_ready && destruction.texture_effect_active &&
                            !use_meshes;
    const bool use_textures = std::getenv("MCR_DESTRUCTION_TEXTURES") != nullptr &&
                              destruction.particle_textures.has_value() &&
                              destruction.texture_effect_active && !use_object && !use_meshes;
    if (use_meshes) {
        draw_mesh_experiment(offsets);
    } else if (use_object) {
        draw_object_experiment(offsets);
    } else if (use_textures) {
        draw_texture_experiment(offsets);
    } else {
        const auto here = render::project_original_race_world_point(
            {static_cast<float>(active_state.pos_x), static_cast<float>(active_state.pos_y),
             static_cast<float>(active_state.pos_z)},
            drive.camera_matrix, offsets);
        const auto ahead = render::project_original_race_world_point(
            {static_cast<float>(active_state.pos_x + active_state.forward_x),
             static_cast<float>(active_state.pos_y + active_state.forward_y),
             static_cast<float>(active_state.pos_z)},
            drive.camera_matrix, offsets);
        if (!art.fire_sprite_bank && here && ahead) {
            const double cx = static_cast<double>((*here)[0]) - viewer.course.camera[0];
            const double cy = static_cast<double>((*here)[1]) - viewer.course.camera[1] - 8.0;
            const double yaw_screen = std::atan2(static_cast<double>((*ahead)[1] - (*here)[1]),
                                                 static_cast<double>((*ahead)[0] - (*here)[0]));
            render::draw_explosion(composited_raster_pixels, viewer.course.raster.width,
                                   viewer.course.raster.height, cx, cy, yaw_screen,
                                   hud.explosion_age);
        }
    }
    draw_fireball(offsets);
}

void RaceCompositor::draw_debris() {
    const bool experimental_debris_path = std::getenv("MCR_DESTRUCTION_TEXTURES") != nullptr ||
                                          std::getenv("MCR_DESTRUCTION_OBJECT_DUMP") != nullptr ||
                                          std::getenv("MCR_DESTRUCTION_MESHES") != nullptr;
    if (!experimental_debris_path && destruction.active && viewer.destruction_geometry &&
        viewer.destruction_assets.has_value() &&
        viewer.course.resource_id == canonical_course_resource &&
        viewer.vehicle.model == canonical_vehicle_model) {
        const auto destruction_main_matrix = captured_a1_main_matrix();
        const auto destruction_face_orientation = captured_a1_face_orientation_matrix();
        const auto destruction_visibility_grid =
            viewer.course.visibility
                ? std::optional<render::NativeVisibilityGrid>{viewer.course.visibility->grid()}
                : std::nullopt;
        std::uint16_t destruction_object_mask = 0x3f80U;
        if (const char *object_mask = std::getenv("MCR_DESTRUCTION_OBJECT_MASK")) {
            char *parsed_end = nullptr;
            const auto parsed = std::strtoul(object_mask, &parsed_end, 0);
            if (parsed_end != object_mask && *parsed_end == '\0' && parsed <= 0xffffU) {
                destruction_object_mask = static_cast<std::uint16_t>(parsed);
            }
        }
        const auto triangle_pixels = draw_destruction_debris(
            composited_raster_pixels, viewer.course.raster.width, viewer.course.raster.height,
            *viewer.destruction_geometry, viewer.vehicle.material,
            viewer.destruction_assets->static_material, viewer.destruction_assets->sphere_material,
            destruction_visibility_grid ? &*destruction_visibility_grid : nullptr,
            destruction_object_mask, destruction.particles, destruction_main_matrix,
            destruction_face_orientation, captured_a1_light, drive.camera_matrix,
            drive.course_camera_offsets(), viewer.course.camera,
            static_cast<std::size_t>(viewer.sample_rows));
        static bool logged_canonical_debris = false;
        if (!logged_canonical_debris) {
            logged_canonical_debris = true;
            std::size_t active_objects = 0U;
            for (const auto &particle : destruction.particles) {
                if (particle.active) ++active_objects;
            }
            std::cout << "destruction_debris=canonical-a1 "
                      << "active_objects=" << active_objects << " raster_pixels=" << triangle_pixels
                      << " object10=runtime-generated-sphere\n";
        }
    }
}

void RaceCompositor::draw_fireball(std::array<float, 2U> offsets) {
    // Type-1 fireball sprite: the original record selects a
    // frame from the 25-frame BM15 bank in DAT resource 357.
    // Frame 4 (74x81) and frame 7 (96x96) were captured at
    // explosion ages 16 and 27; the frame advances with age.
    const auto fireball_frame_index =
        art.fire_sprite_bank ? render::destruction_fireball_frame_index(
                                   hud.explosion_age, art.fire_sprite_bank->frames.size())
                             : std::nullopt;
    if (art.fire_sprite_bank && destruction.fireball_sprite.active && fireball_frame_index) {
        const auto &frame = art.fire_sprite_bank->frames[*fireball_frame_index];
        const float fireball_projection_lift =
            destruction.active ? 0.0F : static_cast<float>(hud.explosion_age) * 0.00015F;
        const auto projected = render::project_original_race_world_point(
            {static_cast<float>(destruction.fireball_sprite.x),
             static_cast<float>(destruction.fireball_sprite.y),
             static_cast<float>(destruction.fireball_sprite.z + fireball_projection_lift)},
            drive.camera_matrix, offsets);
        if (projected) {
            const int projected_x = static_cast<int>((*projected)[0]) - viewer.course.camera[0];
            const int projected_y = static_cast<int>((*projected)[1]) - viewer.course.camera[1];
            const auto sprite_anchor =
                destruction.active
                    ? render::canonical_a1_fireball_screen_anchor(projected_x, projected_y)
                    : std::array<int, 2U>{projected_x, projected_y};
            const int left = sprite_anchor[0] + frame.x_offset;
            const int top = sprite_anchor[1] + frame.y_offset;
            const int width = frame.width;
            const int height = frame.height;
            if (std::getenv("MCR_DEBUG_FIREBALL_DUMP") != nullptr) {
                std::cout << "fireball age=" << hud.explosion_age
                          << " frame=" << *fireball_frame_index << " projected=" << projected_x
                          << ',' << projected_y << " anchor=" << sprite_anchor[0] << ','
                          << sprite_anchor[1] << " top_left=" << left << ',' << top
                          << " size=" << width << 'x' << height << '\n';
            }
            const int raster_w = static_cast<int>(viewer.course.raster.width);
            const int raster_h = static_cast<int>(viewer.course.raster.height);
            // FUN_00423c50 builds the course runs under the
            // sprite before FUN_00401120 draws it, so scenery
            // hides it (0x423f4c..0x423f66).
            std::optional<render::NativeVisibilityRuns> cover;
            if (viewer.course.visibility) {
                const auto built = render::build_native_visibility_runs(
                    viewer.course.visibility->grid(), {left, top, left + width, top + height},
                    viewer.course.camera[0], viewer.course.camera[1]);
                if (const auto *runs = std::get_if<render::NativeVisibilityRuns>(&built)) {
                    cover = *runs;
                }
            }
            const std::uint16_t cover_mask = render::destruction_visibility_mask(
                static_cast<std::uint8_t>(destruction.fireball_sprite.layer));
            for (int y = 0; y < height; ++y) {
                const int py = top + y;
                if (py < 0 || py >= raster_h) continue;
                for (int x = 0; x < width; ++x) {
                    const int px = left + x;
                    if (px < 0 || px >= raster_w) continue;
                    const auto alpha_byte = std::to_integer<unsigned>(
                        frame.alpha_nibbles[static_cast<std::size_t>(y) *
                                                (static_cast<std::size_t>(width) / 2U) +
                                            static_cast<std::size_t>(x) / 2U]);
                    const unsigned alpha = (x & 1) == 0 ? (alpha_byte >> 4U) : (alpha_byte & 0xfU);
                    if (alpha == 0U) continue;
                    if (cover &&
                        !render::native_sprite_pixel_visible(*cover, top, px, py, cover_mask)) {
                        continue;
                    }
                    const auto palette_index = std::to_integer<std::size_t>(
                        frame.color_indices[static_cast<std::size_t>(y) *
                                                static_cast<std::size_t>(width) +
                                            static_cast<std::size_t>(x)]);
                    if (palette_index >= art.fire_sprite_bank->palette.size()) {
                        continue;
                    }
                    const auto src = art.fire_sprite_bank->palette[palette_index];
                    auto &dst = composited_raster_pixels[static_cast<std::size_t>(py) *
                                                             viewer.course.raster.width +
                                                         static_cast<std::size_t>(px)];
                    if (alpha >= 8U) {
                        dst = src;
                        continue;
                    }
                    const unsigned sr = (src >> 11) & 31U;
                    const unsigned sg = (src >> 5) & 63U;
                    const unsigned sb = src & 31U;
                    const unsigned dr = (dst >> 11) & 31U;
                    const unsigned dg = (dst >> 5) & 63U;
                    const unsigned db = dst & 31U;
                    const unsigned inv = 8U - alpha;
                    dst = static_cast<std::uint16_t>((((sr * alpha + dr * inv) >> 3U) << 11U) |
                                                     (((sg * alpha + dg * inv) >> 3U) << 5U) |
                                                     ((sb * alpha + db * inv) >> 3U));
                }
            }
        }
    }
}

} // namespace mcr::app::race
