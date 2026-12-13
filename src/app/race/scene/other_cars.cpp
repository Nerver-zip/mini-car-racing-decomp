#include "drive.hpp"
#include "projection.hpp"

#include "mcr/render/scene_state.hpp"
#include "mcr/simulation/fun_destruction_effects.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <stdexcept>
#include <utility>
#include <variant>

namespace mcr::app::race {

// Returns {subject origin, local origin} while the subject view is active: the
// target is the camera subject and the local car's shifted projection stays on the
// view. Outside that range the ordinary local-car camera is used. A
// destroyed target keeps its last position as the subject (observed in the Original
// P1 frames 600 and 605 of mcr13-r5-laser-original-a: the view stays on the
// explosion, not on the local car).
std::optional<std::pair<RasterOrigin, RasterOrigin>>
DriveScene::camera_subject_origins(const simulation::OriginalVehicleState &local_state) const {
    if (!camera_subject_target || !qa_target_view) {
        return std::nullopt;
    }
    const auto local = camera_origin_for_state(local_state);
    const auto subject = camera_origin_for_state(*qa_target_view);
    if (!local || !subject) return std::nullopt;
    if (std::abs((*local)[0] - (*subject)[0]) > 320 ||
        std::abs((*local)[1] - (*subject)[1]) > viewport_height / 2) {
        return std::nullopt;
    }
    return std::pair{*subject, *local};
}

void DriveScene::update_ghost_car() {
    viewer.renderer.clear_race_ghost();
    qa_target_projection.reset();
    std::optional<simulation::GhostPose> sample;
    const bool qa_target = qa_target_view.has_value();
    if (qa_target && qa_target_view->car_active) {
        const auto &car = *qa_target_view;
        simulation::GhostPose pose{};
        pose.position = {static_cast<float>(car.pos_x - car.forward_x * camera_center),
                         static_cast<float>(car.pos_y - car.forward_y * camera_center),
                         static_cast<float>(car.pos_z - car.forward_z * camera_center)};
        pose.yaw = static_cast<float>(car.yaw - std::numbers::pi / 2.0);
        pose.pitch = static_cast<float>(car.pitch);
        // FUN_0040b9c0 adds lateral-acceleration lean to the body,
        // including controlled participants; the shadow omits it.
        pose.roll = static_cast<float>(
            car.roll + static_cast<double>(simulation::original_vehicle_visual_drift_roll(car)));
        pose.steer = car.visual_steer_angle;
        pose.spin = car.wheel_spin;
        pose.layer = static_cast<std::uint8_t>(car.surface_material) & 0x7fU;
        sample = pose;
    } else if (!qa_target && ghost_track) {
        sample = ghost_track->sample(ghost_race_steps == 0U ? 0U : ghost_race_steps - 1U);
    }
    if (!sample) return;
    const auto origin = render::project_original_race_camera_anchor(
        sample->position, camera_matrix, course_camera_offsets(), 640, viewport_height);
    if (!origin) return;
    const std::array<double, 2U> anchor{
        captured_vehicle_anchor[0] + (*origin)[0] - viewer.course.camera[0],
        captured_vehicle_anchor[1] + (*origin)[1] - viewer.course.camera[1]};
    // Far outside the view; also keeps the offsets representable.
    if (std::abs(anchor[0]) > 2000.0 || std::abs(anchor[1]) > 2000.0) return;
    const auto &ghost_vehicle =
        qa_target && viewer.qa_emp_target_vehicle ? *viewer.qa_emp_target_vehicle : viewer.vehicle;
    const auto pose_result = render::project_native_race_vehicle_pose(
        ghost_vehicle.payload, *ghost_vehicle.mesh.native_wheels, captured_a1_main_matrix(),
        ghost_vehicle.prepared_race_body_source->z_alignment_reference, sample->yaw,
        qa_target ? render::original_visual_wheel_angle(qa_target_view->visual_steer_angle, 1.3F)
                  : sample->steer,
        qa_target ? render::original_visual_wheel_angle(qa_target_view->wheel_spin, 2.0)
                  : sample->spin,
        captured_a1_face_orientation_matrix(), captured_a1_light,
        qa_target ? render::original_render_angle(sample->pitch) : sample->pitch,
        qa_target ? render::original_render_angle(sample->roll) : sample->roll, viewer.sample_rows);
    const auto *pose = std::get_if<render::NativePickerProjection>(&pose_result);
    if (!pose) return;
    render::NativeRaceGhost ghost;
    ghost.projection = *pose;
    const auto offsets =
        render::native_drive_projection_centering_offsets(ghost.projection, anchor[0], anchor[1]);
    if (!offsets || !apply_race_viewport(ghost.projection, static_cast<std::int32_t>(raster_width),
                                         static_cast<std::int32_t>(viewport_height), (*offsets)[0],
                                         (*offsets)[1])) {
        return;
    }
    if (viewer.course.visibility) {
        const auto &b = ghost.projection.bounds;
        auto runs = render::build_native_visibility_runs(
            viewer.course.visibility->grid(),
            {b.x_origin, b.y_origin, b.x_origin + b.width / 2, b.y_origin + b.height},
            viewer.course.camera[0], viewer.course.camera[1]);
        if (auto *decoded = std::get_if<render::NativeVisibilityRuns>(&runs)) {
            ghost.visibility = std::move(*decoded);
            ghost.visibility_top = b.y_origin;
            ghost.visibility_mask = sample->layer == 0U ? 0x6U : 0x4U;
        } else {
            return;
        }
    }
    if (qa_target && viewer.course.visibility) {
        const auto &car = *qa_target_view;
        const auto shadow_pose = render::original_race_shadow_pose(
            car.pitch, car.target_pitch, car.roll, car.target_roll, car.pos_z, car.forward_z,
            vehicle_parameters.model_contact_anchors
                ? vehicle_parameters.model_contact_anchors->center_offset
                : 0.0F,
            car.ground_z);
        const auto shadow = render::project_native_race_ground_shadow(
            ghost_vehicle.payload, *ghost_vehicle.mesh.native_wheels, captured_a1_main_matrix(),
            ghost_vehicle.prepared_race_body_source->z_alignment_reference,
            render::original_render_angle(sample->yaw), shadow_pose.pitch, shadow_pose.roll,
            shadow_pose.height_above_ground, (*offsets)[0], (*offsets)[1],
            static_cast<std::int32_t>(raster_width), static_cast<std::int32_t>(viewport_height));
        if (shadow) {
            const auto left = std::clamp(shadow->bounds[0], 0, static_cast<int>(raster_width));
            const auto top = std::clamp(shadow->bounds[1], 0, viewport_height - 1);
            const auto right = std::clamp(shadow->bounds[2], left, static_cast<int>(raster_width));
            const auto bottom = std::clamp(shadow->bounds[3], top, viewport_height);
            auto runs = render::build_native_visibility_runs(
                viewer.course.visibility->grid(), {left, top, right, bottom},
                viewer.course.camera[0], viewer.course.camera[1]);
            if (const auto *visibility = std::get_if<render::NativeVisibilityRuns>(&runs))
                ghost.shadow = render::NativeRaceGhostShadow{
                    {shadow->polygon.begin(), shadow->polygon.end()},
                    *visibility,
                    top,
                    static_cast<std::uint16_t>(car.surface_material == 0 ? 0x7U : 0x5U),
                    viewer.options.sandbox_course && !viewer.options.realistic_car_shadow
                        ? std::optional{render::original_flat_ground_shadow_rgb565(
                              viewer.course.payload.metadata_words[39U])}
                        : std::nullopt};
        }
    }
    // Draw order by screen height (inferred from the shared car list).
    ghost.over_player = anchor[1] > captured_vehicle_anchor[1];
    ghost.opaque = qa_target;
    if (qa_target && std::getenv("MCR_QA_FUN_CAPTURE_PROJECTION") != nullptr)
        qa_target_projection = ghost.projection;
    viewer.renderer.replace_race_ghost(std::move(ghost));
}

std::optional<std::uint16_t> DriveScene::race_shadow_color() const {
    if ((!viewer.versus_session && !viewer.options.sandbox_course) ||
        viewer.options.realistic_car_shadow)
        return std::nullopt;
    return render::original_flat_ground_shadow_rgb565(viewer.course.payload.metadata_words[39U]);
}

render::BoundedProjectionResult DriveScene::versus_body_depth(std::size_t i) const {
    const auto point = simulation::fun_render_anchor(fleet.states.at(i), fleet.parameters.at(i));
    const auto offsets = course_camera_offsets();
    return render::project_affine_queue_point_bounded(
        {{camera_matrix[0], camera_matrix[1], camera_matrix[2]},
         camera_matrix[3],
         {camera_matrix[4], camera_matrix[5], camera_matrix[6]},
         camera_matrix[7],
         offsets[0],
         offsets[1]},
        {float(point[0]), float(point[1]), float(point[2])});
}

void DriveScene::update_versus_opponents() {
    update_versus_opponents(viewer.versus_session ? viewport_subject_row : 0U);
}

void DriveScene::update_versus_opponents(std::size_t subject_row, bool include_subject) {
    if (!fleet.ready || fleet.states.size() < 2U) {
        viewer.renderer.replace_race_opponents({});
        return;
    }
    if (subject_row >= fleet.states.size())
        throw std::out_of_range("race viewport subject is outside the participant grid");
    std::vector<render::NativeRaceOpponent> opponents;
    opponents.reserve(fleet.states.size() - (include_subject ? 0U : 1U));
    const auto owner = include_subject ? render::BoundedProjectionResult{}
                                       : versus_body_depth(subject_row);
    for (std::size_t i = 0U; i < fleet.states.size(); ++i) {
        if (i == subject_row && !include_subject) continue;
        const auto &state = fleet.states[i];
        if (!state.car_active) continue;
        const auto scene_index = fleet.scene_for_driver.at(i);
        const auto &opponent_vehicle = fleet.scenes.at(scene_index);
        if (!opponent_vehicle.mesh.native_wheels || !opponent_vehicle.prepared_race_body_source) {
            continue;
        }
        const auto point = simulation::fun_render_anchor(state, fleet.parameters.at(i));
        const auto angles = render::original_race_body_angles(
            state.yaw, state.pitch, state.roll,
            simulation::original_vehicle_visual_drift_roll(state));
        const auto origin = render::project_original_race_camera_anchor(
            {float(point[0]), float(point[1]), float(point[2])}, camera_matrix,
            course_camera_offsets(), 640, viewport_height);
        if (!origin) continue;
        const std::array<double, 2U> anchor{
            captured_vehicle_anchor[0] + (*origin)[0] - viewer.course.camera[0],
            captured_vehicle_anchor[1] + (*origin)[1] - viewer.course.camera[1]};
        if (std::abs(anchor[0]) > 2000.0 || std::abs(anchor[1]) > 2000.0) continue;
        const auto pose_result = render::project_native_race_vehicle_pose(
            opponent_vehicle.payload, *opponent_vehicle.mesh.native_wheels,
            captured_a1_main_matrix(),
            opponent_vehicle.prepared_race_body_source->z_alignment_reference, angles.heading,
            render::original_visual_wheel_angle(state.visual_steer_angle, 1.3F),
            render::original_visual_wheel_angle(state.wheel_spin, 2.0),
            captured_a1_face_orientation_matrix(), captured_a1_light, angles.pitch, angles.roll,
            viewer.sample_rows);
        const auto *pose = std::get_if<render::NativePickerProjection>(&pose_result);
        if (!pose) continue;
        render::NativeRaceOpponent opponent;
        opponent.scene_index = scene_index;
        opponent.projection = *pose;
        const auto offsets = render::native_drive_projection_centering_offsets(
            opponent.projection, anchor[0], anchor[1]);
        if (!offsets || !apply_race_viewport(
                            opponent.projection, static_cast<std::int32_t>(raster_width),
                            static_cast<std::int32_t>(viewport_height), (*offsets)[0],
                            (*offsets)[1]))
            continue;
        if (viewer.course.visibility) {
            const auto &bounds = opponent.projection.bounds;
            auto runs = render::build_native_visibility_runs(
                viewer.course.visibility->grid(),
                {bounds.x_origin, bounds.y_origin, bounds.x_origin + bounds.width / 2,
                 bounds.y_origin + bounds.height},
                viewer.course.camera[0], viewer.course.camera[1]);
            auto *decoded = std::get_if<render::NativeVisibilityRuns>(&runs);
            if (!decoded) continue;
            opponent.visibility = std::move(*decoded);
            opponent.visibility_top = bounds.y_origin;
            opponent.visibility_mask = state.surface_material == 0 ? 0x6U : 0x4U;
        }
        if (viewer.course.visibility) {
            const auto &parameters = fleet.parameters.at(i);
            const auto shadow_pose = render::original_race_shadow_pose(
                state.pitch, state.target_pitch, state.roll, state.target_roll, state.pos_z,
                state.forward_z,
                parameters.model_contact_anchors ? parameters.model_contact_anchors->center_offset
                                                 : 0.0F,
                state.ground_z);
            const auto shadow = render::project_native_race_ground_shadow(
                opponent_vehicle.payload, *opponent_vehicle.mesh.native_wheels,
                captured_a1_main_matrix(),
                opponent_vehicle.prepared_race_body_source->z_alignment_reference, angles.heading,
                shadow_pose.pitch, shadow_pose.roll, shadow_pose.height_above_ground, (*offsets)[0],
                (*offsets)[1], static_cast<std::int32_t>(raster_width),
                static_cast<std::int32_t>(viewport_height));
            if (shadow) {
                const int left = std::clamp(shadow->bounds[0], 0, static_cast<int>(raster_width));
                const int top = std::clamp(shadow->bounds[1], 0, viewport_height - 1);
                const int right =
                    std::clamp(shadow->bounds[2], left, static_cast<int>(raster_width));
                const int bottom = std::clamp(shadow->bounds[3], top, viewport_height);
                auto runs = render::build_native_visibility_runs(
                    viewer.course.visibility->grid(), {left, top, right, bottom},
                    viewer.course.camera[0], viewer.course.camera[1]);
                if (const auto *visibility = std::get_if<render::NativeVisibilityRuns>(&runs)) {
                    opponent.shadow = render::NativeRaceGhostShadow{
                        {shadow->polygon.begin(), shadow->polygon.end()},
                        *visibility,
                        top,
                        static_cast<std::uint16_t>(state.surface_material == 0 ? 0x7U : 0x5U),
                        race_shadow_color()};
                }
            }
        }
        const auto depth = versus_body_depth(i);
        if (!depth) continue;
        opponent.scene_depth = depth.point.depth;
        if (include_subject) {
            // Championship renders every participant through the same stable
            // opponent-scene path. The required base scene is an invisible
            // placeholder, so sort all participant bodies together.
            opponent.over_player = false;
        } else {
            if (!owner) continue;
            opponent.over_player = opponent.scene_depth > owner.point.depth;
        }
        opponents.push_back(std::move(opponent));
    }
    viewer.renderer.replace_race_opponents(std::move(opponents));
}

} // namespace mcr::app::race
