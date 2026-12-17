#include "compositor.hpp"
#include "projection.hpp"

#include "mcr/formats/asphalt_duell_bm15_sprite_bank.hpp"
#include "mcr/render/destruction_effect.hpp"
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/fun_tracer_line.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/scene_state.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <utility>
#include <variant>

namespace mcr::app::race {

void RaceCompositor::draw_projectiles() {
    // Laser and Disruptor use the recovered subtype-4 quad when local
    // pinned tables are available. Screen placement and
    // native visibility remain subject to frame comparison.
    const auto composite_weapon_sprite =
        [&](const formats::Bm15SpriteBank &bank, std::size_t frame_index,
            const simulation::FunFrontProjectileWorld::Shot &shot) {
            const auto &sprite = bank.frames[frame_index];
            const auto projected = render::project_original_race_world_point(
                {shot.motion.position.x, shot.motion.position.y, shot.motion.position.z},
                drive.camera_matrix, drive.course_camera_offsets());
            if (!projected) return false;
            const int left = (*projected)[0] - viewer.course.camera[0] + sprite.x_offset;
            const int top = (*projected)[1] - viewer.course.camera[1] + sprite.y_offset;
            std::optional<render::NativeVisibilityRuns> cover;
            if (viewer.course.visibility) {
                const auto built = render::build_native_visibility_runs(
                    viewer.course.visibility->grid(),
                    {left, top, left + sprite.width, top + sprite.height}, viewer.course.camera[0],
                    viewer.course.camera[1]);
                if (const auto *runs = std::get_if<render::NativeVisibilityRuns>(&built))
                    cover = *runs;
            }
            return render::composite_original_weapon_sprite(
                composited_raster_pixels, static_cast<std::int32_t>(viewer.course.raster.width),
                static_cast<std::int32_t>(viewer.course.raster.height), sprite, bank.palette, left,
                top, static_cast<std::uint8_t>(shot.layer), cover ? &*cover : nullptr);
        };
    const auto offsets = drive.course_camera_offsets();
    const render::AffineQueueProjection queue_projection{
        {drive.camera_matrix[0], drive.camera_matrix[1], drive.camera_matrix[2]},
        drive.camera_matrix[3],
        {drive.camera_matrix[4], drive.camera_matrix[5], drive.camera_matrix[6]},
        drive.camera_matrix[7],
        offsets[0],
        offsets[1]};
    // FUN_0040bada stores float32(pos) - float32(forward) * center.
    const auto body_coordinate = [camera_center = drive.camera_center](double pos, double forward) {
        return static_cast<float>(static_cast<double>(static_cast<float>(pos)) -
                                  static_cast<double>(static_cast<float>(forward)) * camera_center);
    };
    const auto body_depth = render::project_affine_queue_point_bounded(
        queue_projection, {body_coordinate(active_state.pos_x, active_state.forward_x),
                           body_coordinate(active_state.pos_y, active_state.forward_y),
                           body_coordinate(active_state.pos_z, active_state.forward_z)});
    std::vector<const simulation::FunFrontProjectileWorld::Shot *> ordered_shots;
    for (const auto &shot : visuals.projectile_shots) ordered_shots.push_back(&shot);
    const auto shot_depth = [&](const auto &shot) {
        const auto &p = shot.motion.position;
        return render::project_affine_queue_point_bounded(queue_projection, {p.x, p.y, p.z});
    };
    if (std::all_of(ordered_shots.begin(), ordered_shots.end(),
                    [&](const auto *shot) { return bool(shot_depth(*shot)); })) {
        // Equal-depth nodes are taken from the right merge run first.
        std::reverse(ordered_shots.begin(), ordered_shots.end());
        std::stable_sort(ordered_shots.begin(), ordered_shots.end(),
                         [&](const auto *a, const auto *b) {
                             return shot_depth(*a).point.depth < shot_depth(*b).point.depth;
                         });
    }
    // Split views put all cars in the same depth queue. Solo views keep
    // the owner's separate raster pass between the two depth partitions.
    const auto after_owner = [&](const auto &depth) {
        return !viewer.frame.race_viewport && body_depth && depth &&
               depth.point.depth > body_depth.point.depth;
    };
    std::vector<render::NativeRaceTracer> deferred_tracers;
    std::vector<render::NativeRaceWeaponQuad> deferred_quads;
    std::vector<render::NativeRaceWeaponMesh> deferred_meshes;
    visuals.projectile_draws.meshes = visuals.projectile_draws.markers = 0U;
    for (const auto *shot_ptr : ordered_shots) {
        const auto &rendered_shot = *shot_ptr;
        const auto &shot = rendered_shot.motion;
        const auto &mesh = rendered_shot.weapon_id == 5   ? art.swarmer_mesh
                           : rendered_shot.weapon_id == 3 ? art.missile_mesh
                           : rendered_shot.weapon_id == 1 ? art.homing_mesh
                                                          : art.emp_missile_mesh;
        if ((rendered_shot.weapon_id == 5 || rendered_shot.weapon_id == 3 ||
             rendered_shot.weapon_id == 1 || rendered_shot.weapon_id == 6) &&
            mesh) {
            const auto angles =
                render::original_weapon_mesh_angles(shot.direction, rendered_shot.follows_ground,
                                                    rendered_shot.visual_ground_correction);
            const auto origin = render::project_original_race_world_point(
                {shot.position.x, shot.position.y, shot.position.z}, drive.camera_matrix,
                drive.course_camera_offsets());
            if (angles && origin) {
                const auto base_view = captured_a1_main_matrix();
                const auto basis = render::original_weapon_mesh_view_basis(
                    base_view, rendered_shot.weapon_id == 5 ? 0.9F : 1.4F);
                const auto composed = render::destruction_mesh_instance_matrix(basis, 1.0, *angles);
                const auto orientation_basis = captured_a1_face_orientation_matrix();
                const auto orientation_composed =
                    render::destruction_mesh_instance_matrix(orientation_basis, 1.0, *angles);
                std::array<std::int32_t, 12U> transform{}, orientation{};
                for (std::size_t j = 0; j < 12U; ++j) {
                    transform[j] = render::native_projection_coefficient_to_8_8(
                        static_cast<float>(composed[j]) * viewer.samples.row_scale_from_good(j / 4U));
                    orientation[j] = render::native_projection_coefficient_to_8_8(
                        static_cast<float>(orientation_composed[j]));
                }
                const std::array<std::int32_t, 2U> screen{{(*origin)[0] - viewer.course.camera[0],
                                                           (*origin)[1] - viewer.course.camera[1]}};
                const auto projection =
                    render::project_original_weapon_mesh_mode1(mesh->vertices, transform,
                                                               viewer.samples);
                std::optional<render::NativeVisibilityRuns> cover;
                std::int32_t cover_top = 0;
                bool can_draw = static_cast<bool>(projection);
                if (projection && viewer.course.visibility) {
                    const auto columns = viewer.samples.horizontal;
                    const auto rows = viewer.samples.vertical;
                    const auto left = screen[0] + projection->bounds_origin[0] / columns;
                    cover_top = screen[1] + projection->bounds_origin[1] / rows;
                    std::int32_t right = left, bottom = cover_top;
                    for (const auto &vertex : projection->vertices) {
                        right = std::max(right, left + (vertex[0] >> 16) / columns + 2);
                        bottom = std::max(bottom, cover_top + (vertex[1] >> 16) / rows + 1);
                    }
                    const auto built = render::build_native_visibility_runs(
                        viewer.course.visibility->grid(), {left, cover_top, right, bottom},
                        viewer.course.camera[0], viewer.course.camera[1]);
                    if (const auto *runs = std::get_if<render::NativeVisibilityRuns>(&built))
                        cover = *runs;
                    else
                        can_draw = false;
                }
                if (can_draw) {
                    const auto depth = shot_depth(rendered_shot);
                    deferred_meshes.push_back(
                        {mesh->vertices, mesh->faces, transform, orientation, captured_a1_light,
                         screen, std::move(cover), cover_top,
                         static_cast<std::uint16_t>(rendered_shot.layer == 0 ? 6U : 4U),
                         after_owner(depth),
                         depth ? depth.point.depth : 0, viewer.samples});
                    continue;
                }
            }
        }
        if (rendered_shot.weapon_id == 2 && art.plasma_sprite_bank) {
            if (composite_weapon_sprite(*art.plasma_sprite_bank, 0U, rendered_shot)) continue;
        }
        if (rendered_shot.weapon_id == 7 && art.quantum_sprite_bank) {
            const auto frame = render::original_quantum_sprite_frame(rendered_shot.lifetime);
            if (frame) {
                if (composite_weapon_sprite(*art.quantum_sprite_bank, *frame, rendered_shot))
                    continue;
            }
        }
        // Subtype-1 descriptor with one frame: frame = (lifetime / 4) % 1 = 0.
        if (rendered_shot.weapon_id == 9 && art.fragment_sprite_bank) {
            if (composite_weapon_sprite(*art.fragment_sprite_bank, 0U, rendered_shot)) continue;
        }
        const auto quad_palette = render::original_weapon_quad_palette(rendered_shot.weapon_id);
        if (quad_palette) {
            if (viewer.weapon_lookup) {
                const auto projected = render::project_original_race_world_point(
                    {shot.position.x, shot.position.y, shot.position.z}, drive.camera_matrix,
                    drive.course_camera_offsets());
                if (projected) {
                    const std::array<std::int32_t, 2U> origin{
                        {(*projected)[0] - viewer.course.camera[0],
                         (*projected)[1] - viewer.course.camera[1]}};
                    const auto quad = render::prepare_original_laser_quad(
                        shot.direction, drive.camera_matrix, origin);
                    if (quad) {
                        auto left = (*quad)[0].x_16_16 >> 16, right = left;
                        auto top = static_cast<int>((*quad)[0].y), bottom = top;
                        for (const auto &vertex : *quad) {
                            left = std::min(left, vertex.x_16_16 >> 16);
                            right = std::max(right, vertex.x_16_16 >> 16);
                            top = std::min(top, static_cast<int>(vertex.y));
                            bottom = std::max(bottom, static_cast<int>(vertex.y));
                        }
                        const int width = static_cast<int>(viewer.course.raster.width);
                        const int height = static_cast<int>(viewer.course.raster.height);
                        std::vector<std::uint8_t> hidden;
                        if (viewer.course.visibility && left < right && top < bottom) {
                            const auto built = render::build_native_visibility_runs(
                                viewer.course.visibility->grid(),
                                {left, top, right + 2, bottom + 1}, viewer.course.camera[0],
                                viewer.course.camera[1]);
                            if (const auto *runs =
                                    std::get_if<render::NativeVisibilityRuns>(&built)) {
                                hidden.resize(static_cast<std::size_t>(width) * height);
                                const std::uint16_t mask = rendered_shot.layer == 0 ? 6U : 4U;
                                for (int y = std::max(0, top); y < std::min(height, bottom); ++y)
                                    for (int x = std::max(0, left); x < std::min(width, right + 1);
                                         ++x)
                                        hidden[static_cast<std::size_t>(y) * width + x] =
                                            !render::native_weapon_pixel_visible(*runs, top, x, y,
                                                                                 mask);
                            }
                        }
                        const auto depth = shot_depth(rendered_shot);
                        if (viewer.frame.race_viewport || after_owner(depth)) {
                            deferred_quads.push_back({width, height, *quad, *viewer.weapon_lookup,
                                                      viewer.weapon_palettes[*quad_palette],
                                                      std::move(hidden),
                                                      depth ? depth.point.depth : 0});
                            continue;
                        }
                        if (render::rasterize_original_weapon_visual_unoccluded(
                                composited_raster_pixels, width, height, *quad,
                                *viewer.weapon_lookup, viewer.weapon_palettes[*quad_palette],
                                hidden))
                            continue;
                    }
                }
            }
            if (rendered_shot.weapon_id == 4) {
                render::draw_approximate_laser(
                    composited_raster_pixels, static_cast<std::int32_t>(viewer.course.raster.width),
                    static_cast<std::int32_t>(viewer.course.raster.height), shot.position,
                    shot.direction, drive.camera_matrix, drive.course_camera_offsets(),
                    viewer.course.camera);
                continue;
            }
        }
        // Machine gun (weapon 0): the original subtype-3 line draw
        // (FUN_00437750 -> FUN_004377a0/FUN_004379a0). The tail is the float32
        // V = P - 0.025 D S of producer 0x41203c; both ends use the Original's
        // projection operand order (FUN_00423910 / FUN_00423a20), relative to
        // the course camera origin, as the marker is.
        if (rendered_shot.weapon_id == 0) {
            const std::array<float, 3U> head_point{shot.position.x, shot.position.y,
                                                   shot.position.z};
            const auto tail_point = render::original_tracer_tail_point(
                head_point, {shot.direction.x, shot.direction.y, shot.direction.z}, shot.speed);
            const auto head = render::original_tracer_screen_point(head_point, drive.camera_matrix,
                                                                   drive.course_camera_offsets());
            const auto tail = render::original_tracer_screen_point(tail_point, drive.camera_matrix,
                                                                   drive.course_camera_offsets());
            if (head && tail) {
                // Endpoint order is the captured one: P1 is the head (object
                // +0x44/+0x48), P2 the tail (+0x3c/+0x40). Swapping them changes
                // 46 pixels per captured call (LASER evidence, pass V5).
                render::OriginalTracerLine line{};
                line.p1_x = (*head)[0] - viewer.course.camera[0];
                line.p1_y = (*head)[1] - viewer.course.camera[1];
                line.p2_x = (*tail)[0] - viewer.course.camera[0];
                line.p2_y = (*tail)[1] - viewer.course.camera[1];
                line.layer = static_cast<std::uint8_t>(rendered_shot.layer);
                // RGB565 channel masks of the Original's 565 tracer format.
                line.mask_r = 0xF800U;
                line.mask_g = 0x07E0U;
                line.mask_b = 0x001FU;
                line =
                    render::make_original_tracer_format(line, 0x00FFF080U, 5U, 11U, 6U, 5U, 5U, 0U);
                // 0x4243ce handles subtype 3 inside the sorted scene loop.
                const auto depth = shot_depth(rendered_shot);
                deferred_tracers.push_back(
                    {line, after_owner(depth), depth ? depth.point.depth : 0});
                continue;
            }
        }
        const auto projected = render::project_original_race_world_point(
            {shot.position.x, shot.position.y, shot.position.z}, drive.camera_matrix,
            drive.course_camera_offsets());
        if (!projected) continue;
        const int px = (*projected)[0] - viewer.course.camera[0];
        const int py = (*projected)[1] - viewer.course.camera[1];
        ++visuals.projectile_draws.markers;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const int x = px + dx, y = py + dy;
                if (x >= 0 && y >= 0 && x < static_cast<int>(viewer.course.raster.width) &&
                    y < static_cast<int>(viewer.course.raster.height))
                    composited_raster_pixels[static_cast<std::size_t>(y) *
                                                 viewer.course.raster.width +
                                             x] = 0xffffU;
            }
        }
    }
    viewer.renderer.replace_race_tracers(std::move(deferred_tracers));
    viewer.renderer.replace_race_weapon_quads(std::move(deferred_quads));
    visuals.projectile_draws.meshes = deferred_meshes.size();
    viewer.renderer.replace_race_weapon_meshes(std::move(deferred_meshes));
    // Rear objects use the decoded DAT 357 BM15 banks when available
    // (0=mine, 1=oil, 2=glue, 3=EMP mine, 4=cluster mine), falling
    // back to a 3x3 marker only when DAT 357 is unavailable.
    // The original draws them as type-1 scene sprites through the
    // blitter whose layer mask applies the course visibility runs
    // (layer byte 0 gives mask 6, MCR-13 pass V6). Every captured
    // ground item carries layer 0 (pool +0x15), so the native path
    // uses the same runs as the Plasma and Quantumtorpedo sprites.
    const auto composite_rear_sprite = [&](const formats::Bm15SpriteBank &bank,
                                           std::size_t frame_index, float wx, float wy, float wz) {
        if (bank.frames.empty()) return;
        const auto &sprite = bank.frames[frame_index % bank.frames.size()];
        const auto projected = render::project_original_race_world_point(
            {wx, wy, wz}, drive.camera_matrix, drive.course_camera_offsets());
        if (!projected) return;
        const int left = (*projected)[0] - viewer.course.camera[0] + sprite.x_offset;
        const int top = (*projected)[1] - viewer.course.camera[1] + sprite.y_offset;
        std::optional<render::NativeVisibilityRuns> cover;
        if (viewer.course.visibility) {
            const auto built = render::build_native_visibility_runs(
                viewer.course.visibility->grid(),
                {left, top, left + sprite.width, top + sprite.height}, viewer.course.camera[0],
                viewer.course.camera[1]);
            if (const auto *runs = std::get_if<render::NativeVisibilityRuns>(&built)) cover = *runs;
        }
        (void)render::composite_original_weapon_sprite(
            composited_raster_pixels, static_cast<std::int32_t>(viewer.course.raster.width),
            static_cast<std::int32_t>(viewer.course.raster.height), sprite, bank.palette, left, top,
            0U, cover ? &*cover : nullptr);
    };
    for (std::size_t mine_idx = 0U; mine_idx < visuals.rear_mines.size(); ++mine_idx) {
        const auto &mine = visuals.rear_mines[mine_idx];
        if (mine.definition >= 0 &&
            static_cast<std::size_t>(mine.definition) < art.rear_object_sprite_banks.size() &&
            art.rear_object_sprite_banks[static_cast<std::size_t>(mine.definition)]) {
            const auto &bank =
                *art.rear_object_sprite_banks[static_cast<std::size_t>(mine.definition)];
            const std::size_t frame = mine.animation_frame;
            composite_rear_sprite(bank, frame, mine.x, mine.y, mine.z);
            continue;
        }
        const auto projected = render::project_original_race_world_point(
            {mine.x, mine.y, mine.z}, drive.camera_matrix, drive.course_camera_offsets());
        if (!projected) continue;
        const int px = (*projected)[0] - viewer.course.camera[0];
        const int py = (*projected)[1] - viewer.course.camera[1];
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const int x = px + dx, y = py + dy;
                if (x >= 0 && y >= 0 && x < static_cast<int>(viewer.course.raster.width) &&
                    y < static_cast<int>(viewer.course.raster.height))
                    composited_raster_pixels[static_cast<std::size_t>(y) *
                                                 viewer.course.raster.width +
                                             x] = mine.definition == 0   ? 0xf800U
                                                  : mine.definition == 1 ? 0x4208U
                                                  : mine.definition == 2 ? 0x07e0U
                                                                         : 0xf81fU;
            }
    }
}

} // namespace mcr::app::race
