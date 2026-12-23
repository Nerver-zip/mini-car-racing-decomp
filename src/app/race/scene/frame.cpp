#include "compositor.hpp"
#include "drive.hpp"
#include "projection.hpp"
#include "race/hd/picture.hpp"
#include "race/random.hpp"

#include "mcr/render/scene_state.hpp"
#include "mcr/render/time_trial_hud.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <utility>
#include <variant>

namespace mcr::app::race {

// Update the camera first. The raster pass and the projected meshes
// must see the same origin, including at the moment the player is destroyed.
void DriveScene::update_original_scene(const simulation::OriginalVehicleState &stepped_state,
                                       const simulation::SkidMarkPool &active_skid_marks,
                                       const simulation::OriginalSmokePool &active_smoke_pool) {
    render_smoke_pool = &active_smoke_pool;
    const auto &flame_bank = viewer.sprites.slot12_sprite_bank;
    simulation::emit_nitro_flames(fleet.effect_sources(stepped_state),
                                  flame_bank ? flame_bank->frame_count : 0,
                                  process_fun_cosmetic_rng().state(), visuals.nitro_flames);
    if (uses_player_views()) {
        skids.synchronize(active_skid_marks);
        skids.trails.begin_frame();
        return;
    }
    if (std::getenv("MCR_QA_FUN_SWARMER_MATCH") != nullptr ||
        std::getenv("MCR_QA_FUN_HOMING_MATCH") != nullptr ||
        std::getenv("MCR_QA_FUN_EMP_SAME_MODEL") != nullptr ||
        std::getenv("MCR_QA_FUN_STEEP_MISSILE") != nullptr)
        qa_smoke_snapshot = active_smoke_pool;
    // While the session reports the car destroyed, the original keeps
    // the camera and visual car at the destruction pose; a replay that
    // integrates past death must not move the presentation camera.
    const auto &active_state = hud.display_destroyed ? hud.frozen_state : stepped_state;
    ++scene_profile.scene_updates;
    if (picture) {
        picture->update(stepped_state, active_state);
        skids.synchronize(active_skid_marks);
        skids.trails.begin_frame();
        return;
    }
    skids.synchronize(active_skid_marks);
    skids.trails.begin_frame();
    update_classic_scene(stepped_state, active_state);
}

void DriveScene::update_classic_scene(const simulation::OriginalVehicleState &stepped_state,
                                      const simulation::OriginalVehicleState &active_state) {
    viewer.renderer.replace_race_tracers({});
    viewer.renderer.replace_race_weapon_quads({});
    viewer.renderer.replace_race_weapon_meshes({});
    viewer.renderer.replace_race_debris({});
    viewer.renderer.replace_race_effect_sprites({});
    auto next_camera = camera_origin_for_state(active_state);
    if (const auto subject = camera_subject_origins(active_state)) {
        next_camera = subject->first;
    }
    if (!next_camera) {
        throw std::runtime_error("vehicle state cannot be converted to a bounded raster camera");
    }
    bool camera_moved = (*next_camera != viewer.course.camera);
    if (camera_moved) {
        const auto raster_scroll_start = std::chrono::steady_clock::now();
        const auto previous_camera = viewer.course.camera;
        viewer.course.raster =
            scroll_course_raster(viewer.course.payload, viewer.course.raster, previous_camera,
                                 *next_camera, viewer.course.render_cache);
        scene_profile.raster_scroll_nanoseconds += elapsed_nanoseconds(raster_scroll_start);
        viewer.course.camera = *next_camera;
        viewer.scene.background_raster_camera = viewer.course.camera;
    }
    if (!visuals.collision_sparks.empty() || !skids.trails.pool.records().empty() ||
        hud.lamps != 0U || hud.active || hud.explosion_age >= 0 ||
        (viewer.options.sandbox_course && viewer.options.frontend_session)) {
        RaceCompositor(*this, stepped_state, active_state).compose();
    } else {
        if (camera_moved || skids.background_uploaded) {
            const auto background_upload_start = std::chrono::steady_clock::now();
            viewer.renderer.replace_background_rgb565(viewer.course.raster.width,
                                                      viewer.course.raster.height,
                                                      viewer.course.raster.pixels);
            scene_profile.background_upload_nanoseconds +=
                elapsed_nanoseconds(background_upload_start);
            ++scene_profile.raster_updates;
            skids.background_uploaded = false;
        }
    }

    project_vehicle(active_state);
    project_smoke(active_state, *render_smoke_pool);
    update_ghost_car();
    // Standalone non-HUD drive modes still composite the 3D hidden-vehicle indicator
    // directly inside scanline_pass.cpp after body rasterization.
    if (!hud.active && !(viewer.options.sandbox_course && viewer.options.frontend_session)) {
        viewer.frame.race_hud = {};
        if (viewer.course.raster.width == 640U && std::getenv("MCR_QA_CAPTURE_PRE_HUD") == nullptr) {
            auto *indicator_ptr = &hud.indicator;
            const auto rgb = viewer.vehicle.mesh.minimap_rgb;
            const render::NativeRaceViewport view{0, 0, 640, viewport_height, 0, viewport_height, 0, 1};
            viewer.frame.race_hud = [indicator_ptr, rgb, view](std::vector<std::uint16_t> &canvas,
                                                               std::size_t visible_spans) {
                indicator_ptr->composite(canvas, 640U, view, visible_spans,
                                         render::hud_rgb565(rgb[0], rgb[1], rgb[2]));
            };
        }
    }
}

void DriveScene::project_vehicle(const simulation::OriginalVehicleState &active_state) {
    // Original body placement (FUN_00423c50 -> FUN_00416e60/FUN_00413700):
    // the body path passes no height-above-ground state, and FUN_00413a60
    // applies the v118 sun displacement only in the shadow mode
    // (param_4 == 0; the body calls it with param_4 == 1). The airborne
    // body therefore keeps the pinned anchor exactly, and the earlier
    // * 119.0 upward anchor shift was an inference, not original
    // behavior (removed; see MCR-10-COURSE-4-AIRBORNE-RENDER.md).
    std::array<double, 2U> airborne_anchor = captured_vehicle_anchor;
    if (const auto subject = camera_subject_origins(active_state)) {
        // The camera follows the target, so the local car is offset by
        // the difference between its own camera origin and the target's.
        airborne_anchor[0] += static_cast<double>((*subject).second[0] - (*subject).first[0]);
        airborne_anchor[1] += static_cast<double>((*subject).second[1] - (*subject).first[1]);
    }
    const auto projection_start = std::chrono::steady_clock::now();
    // Original AsphaltDuell.exe FUN_0040bb80 (0x40bba3) -> 0x423fe5:
    // visual steer byte is quantized with kSlideYawMultiplier (1.3f) and pi,
    // then reconstructed with 2*pi/256, giving an amplification factor
    // of 2.0 / 1.3 (~1.538x) for visual front wheel steering during drift/turn.
    const double visual_wheel_spin =
        render::original_visual_wheel_angle(active_state.wheel_spin, 2.0);
    const double visual_wheel_steer =
        render::original_visual_wheel_angle(active_state.visual_steer_angle, 1.3F);
    // FUN_0040b9c0 (0x40b9d2..0x40bad9, 0x40bb5d..0x40bb82): body roll
    // adds visual drift lean (`lat_accel / -300`, clamped `[-0.3, 0.3]`,
    // zeroed while spinning), while shadow roll at 0x40bc33 omits it.
    const auto body_angles = render::original_race_body_angles(
        active_state.yaw, active_state.pitch, active_state.roll,
        simulation::original_vehicle_visual_drift_roll(active_state));
    const auto pose_result = render::project_native_race_vehicle_pose(
        viewer.vehicle.payload, *viewer.vehicle.mesh.native_wheels, captured_a1_main_matrix(),
        viewer.vehicle.prepared_race_body_source->z_alignment_reference, body_angles.heading,
        visual_wheel_steer, visual_wheel_spin, captured_a1_face_orientation_matrix(),
        captured_a1_light, body_angles.pitch, body_angles.roll, viewer.samples);
    const auto *pose = std::get_if<render::NativePickerProjection>(&pose_result);
    if (!pose) {
        throw std::runtime_error("inferred A1 vehicle pose could not be projected");
    }
    auto placed = *pose;
    const auto viewport_offsets = render::native_drive_projection_centering_offsets(
        placed, airborne_anchor[0], airborne_anchor[1]);
    if (!viewport_offsets) {
        throw std::runtime_error("inferred A1 vehicle bounds cannot be centered safely");
    }
    if (!apply_race_viewport(placed, static_cast<std::int32_t>(raster_width),
                             static_cast<std::int32_t>(viewport_height), (*viewport_offsets)[0],
                             (*viewport_offsets)[1])) {
        throw std::runtime_error("following-camera vehicle projection left the A1 viewport");
    }
    if (std::getenv("MCR10_DUMP_PROJECTION") != nullptr) {
        static bool dumped = false;
        if (!dumped) {
            dumped = true;
            std::cerr << std::setprecision(17) << "native_anchor " << captured_vehicle_anchor[0]
                      << ' ' << captured_vehicle_anchor[1] << '\n';
            std::cerr << "native_projection bounds=" << placed.bounds.x_origin << ','
                      << placed.bounds.y_origin << ',' << placed.bounds.width << ','
                      << placed.bounds.height << " vertices=" << placed.vertices.size() << '\n';
            const auto &pv = viewer.vehicle.prepared_race_body_source->prepared_vertices;
            std::cerr << "native_prepared translation=" << pv.translation.x << ','
                      << pv.translation.y << ',' << pv.translation.z << " z_ref="
                      << viewer.vehicle.prepared_race_body_source->z_alignment_reference << '\n';
            for (std::size_t i = 0; i < placed.vertices.size(); ++i) {
                std::cerr << "nv " << i << ' ' << placed.vertices[i].x_16_16 << ' '
                          << placed.vertices[i].y << ' ' << placed.vertices[i].z_16_16 << '\n';
            }
        }
    }
    viewer.renderer.replace_race_projection(placed, true);
    viewer.active_race_projection = std::move(placed);
    scene_profile.projection_nanoseconds += elapsed_nanoseconds(projection_start);

    const auto visibility_start = std::chrono::steady_clock::now();
    viewer.renderer.clear_race_visibility();
    hud.indicator.candidate.reset();
    if (viewer.course.visibility) {
        const auto &bounds = viewer.active_race_projection->bounds;
        // Bounds are in samples (FUN_00413700 divides them, 0x413771..0x413792).
        const int columns_width = bounds.width / viewer.samples.horizontal;
        const int rows_height = bounds.height / viewer.samples.vertical;
        auto visibility_result = render::build_native_visibility_runs(
            viewer.course.visibility->grid(),
            {bounds.x_origin, bounds.y_origin, bounds.x_origin + columns_width,
             bounds.y_origin + rows_height},
            viewer.course.camera[0], viewer.course.camera[1]);
        const auto *visibility = std::get_if<render::NativeVisibilityRuns>(&visibility_result);
        if (!visibility) {
            throw std::runtime_error("dynamic vehicle visibility could not be rebuilt");
        }
        // FUN_004137a0 layer selection: 0x6U for ground (layer 0),
        // 0x4U for elevated road/bridges (layer != 0).
        const std::uint16_t vehicle_vis_mask = (active_state.surface_material == 0) ? 0x6U : 0x4U;
        viewer.renderer.replace_race_visibility(*visibility, bounds.y_origin, vehicle_vis_mask);
        // FUN_0042433e..0x424370 projects the 3D indicator arrow from the
        // quantized race body angles and viewport model origin. Multi-view
        // Championship seats project their own indicators in update_versus_opponents.
        if (!uses_player_views() && active_state.car_active && hud.explosion_age < 0) {
            hud.indicator.project(camera_matrix,
                                  {body_angles.heading, body_angles.pitch, body_angles.roll},
                                  {static_cast<std::int32_t>(airborne_anchor[0]),
                                   static_cast<std::int32_t>(airborne_anchor[1])});
        }
    }
    scene_profile.visibility_nanoseconds += elapsed_nanoseconds(visibility_start);

    const auto shadow_start = std::chrono::steady_clock::now();
    const auto shadow_pose = render::original_race_shadow_pose(
        active_state.pitch, active_state.target_pitch, active_state.roll, active_state.target_roll,
        active_state.pos_z, active_state.forward_z,
        vehicle_parameters.model_contact_anchors
            ? vehicle_parameters.model_contact_anchors->center_offset
            : 0.0F,
        active_state.ground_z);
    const auto shadow = render::project_native_race_ground_shadow(
        viewer.vehicle.payload, *viewer.vehicle.mesh.native_wheels, captured_a1_main_matrix(),
        viewer.vehicle.prepared_race_body_source->z_alignment_reference, body_angles.heading,
        shadow_pose.pitch, shadow_pose.roll, shadow_pose.height_above_ground,
            (*viewport_offsets)[0], (*viewport_offsets)[1], static_cast<std::int32_t>(raster_width),
            static_cast<std::int32_t>(viewport_height));
    // FUN_00413a10 shadow layer selection: 0x7U for ground (layer 0),
    // 0x5U for elevated road/bridges (layer != 0).
    const std::uint16_t shadow_vis_mask = (active_state.surface_material == 0) ? 0x7U : 0x5U;
    if (!submit_projected_ground_shadow(
            viewer.renderer, viewer.course.visibility, viewer.course.camera, shadow,
            static_cast<std::int32_t>(raster_width), static_cast<std::int32_t>(viewport_height),
            shadow_vis_mask,
            // FUN_0044c953 loads metadata word 39 as the course color;
            // Fun and Versus honor the profile. Time Trial forces alpha.
            race_shadow_color())) {
        throw std::runtime_error("dynamic ground-shadow visibility could not be rebuilt");
    }
    scene_profile.shadow_nanoseconds += elapsed_nanoseconds(shadow_start);
    if (hud.explosion_age >= 0) {
        // Destroyed driver (+0x795 == 0): the car and its shadow are gone;
        // the explosion effect is composited into the raster instead.
        // Keep the projection installed (the renderer requires one) but move
        // every vertex far below the viewport so the car is not visible.
        auto hidden = *viewer.active_race_projection;
        for (auto &vertex : hidden.vertices) vertex.y += 100000;
        std::fill(hidden.native_face_visibility.begin(), hidden.native_face_visibility.end(),
                  std::uint8_t{0});
        viewer.renderer.replace_race_projection(hidden, true);
        viewer.renderer.clear_race_ground_shadow();
    }
}

void DriveScene::project_smoke(const simulation::OriginalVehicleState &active_state,
                               const simulation::OriginalSmokePool &active_smoke_pool) {
    // Wheel smoke uses the unsorted pass; projectile smoke joins the
    // depth-sorted type-2 scene list (0x42437c..0x4243c4).
    std::vector<render::NativeSmokeRibbonQuad> smoke_quads;
    std::vector<render::NativeSortedSmoke> sorted_smoke;
    const auto smoke_offsets = course_camera_offsets();
    const render::AffineQueueProjection smoke_queue_projection{
        {camera_matrix[0], camera_matrix[1], camera_matrix[2]},
        camera_matrix[3],
        {camera_matrix[4], camera_matrix[5], camera_matrix[6]},
        camera_matrix[7],
        smoke_offsets[0],
        smoke_offsets[1]};
    const auto body_coordinate = [camera_center = this->camera_center](double pos, double forward) {
        return static_cast<float>(static_cast<double>(static_cast<float>(pos)) -
                                  static_cast<double>(static_cast<float>(forward)) * camera_center);
    };
    const auto body_depth = render::project_affine_queue_point_bounded(
        smoke_queue_projection, {body_coordinate(active_state.pos_x, active_state.forward_x),
                                 body_coordinate(active_state.pos_y, active_state.forward_y),
                                 body_coordinate(active_state.pos_z, active_state.forward_z)});
    std::optional<std::int32_t> smoke_target_depth;
    if (qa_target_view && qa_target_view->car_active) {
        const auto &target = *qa_target_view;
        const auto depth = render::project_affine_queue_point_bounded(
            smoke_queue_projection, {body_coordinate(target.pos_x, target.forward_x),
                                     body_coordinate(target.pos_y, target.forward_y),
                                     body_coordinate(target.pos_z, target.forward_z)});
        if (depth) smoke_target_depth = depth.point.depth;
    }
    const auto smoke_positions = active_smoke_pool.scene_sort_positions();
    const std::optional<render::NativeVisibilityGrid> smoke_visibility_grid =
        viewer.course.visibility
            ? std::optional<render::NativeVisibilityGrid>(viewer.course.visibility->grid())
            : std::nullopt;
    // The drive loop passes its shared pool here. RaceDrivers reserves
    // four wheel emitters per roster entry, so opponent tire trails use
    // this same ribbon path; their body-relative scene order is open.
    // FUN_00424610 prepends type-2 nodes to the +0x1ac08 list
    // (0x42473f..0x424748), so the wheel trails draw 3, 2, 1, 0.
    for (std::size_t wheel = simulation::OriginalSmokePool::kEmitterCount; wheel-- > 0U;) {
        const auto trail = active_smoke_pool.wheel_trail_puffs(wheel);
        if (trail.size() < 2U) continue;
        std::vector<render::NativeSmokeTrailPuffInput> inputs;
        inputs.reserve(trail.size());
        for (const auto &puff : trail) {
            inputs.push_back(render::NativeSmokeTrailPuffInput{
                puff.x, puff.y, puff.z, puff.lifetime, puff.sequence, puff.kind, puff.layer,
                puff.dir_x, puff.dir_y});
        }
        auto wheel_quads = render::build_native_smoke_ribbon_quads(
            inputs, camera_matrix, smoke_offsets, viewer.course.camera[0], viewer.course.camera[1],
            static_cast<std::int32_t>(raster_width), static_cast<std::int32_t>(viewport_height),
            smoke_visibility_grid ? &*smoke_visibility_grid : nullptr);
        if (wheel >= active_smoke_pool.reserved_emitters() && smoke_positions[wheel]) {
            const auto &position = *smoke_positions[wheel];
            const auto depth = render::project_affine_queue_point_bounded(
                smoke_queue_projection, {position[0], position[1], position[2]});
            if (depth && body_depth) {
                // FUN_00423a20 adds 10000 to every projected type-2 key.
                const auto key = render::original_biased_scene_depth(depth.point.depth);
                sorted_smoke.push_back({std::move(wheel_quads), key,
                                        render::effect_vehicle_draw_phase(
                                            key, body_depth.point.depth, smoke_target_depth)});
                continue;
            }
        }
        smoke_quads.insert(smoke_quads.end(), std::make_move_iterator(wheel_quads.begin()),
                           std::make_move_iterator(wheel_quads.end()));
    }
    viewer.renderer.replace_race_sorted_smoke(std::move(sorted_smoke));
    if (smoke_quads.empty()) {
        viewer.renderer.clear_race_smoke_ribbons();
    } else {
        viewer.renderer.replace_race_smoke_ribbons(std::move(smoke_quads));
    }
}

} // namespace mcr::app::race
