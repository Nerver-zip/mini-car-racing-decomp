#include "drive.hpp"
#include "projection.hpp"
#include "race/hd/picture.hpp"

#include "mcr/app/course_viewer_navigation.hpp"
#include "mcr/app/championship_viewports.hpp"
#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/fun_loadout.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <variant>

namespace mcr::app::race {

DriveScene::DriveScene(Viewer &viewer)
    : viewer(viewer),
      collision_world(simulation::CourseCollisionWorld::from_course_payload(viewer.course.payload)),
      vehicle_parameters(make_vehicle_parameters()),
      camera_center(simulation::original_model_start_camera_center(viewer.vehicle.payload)),
      camera_matrix(render::original_race_camera_matrix()) {
    viewer.frame.race_projection_preview = true;
    viewer.frame.backface_culling = viewer.projected_culling_mode != 0;
    viewer.frame.reverse_scanline_winding = viewer.projected_culling_mode == 2;
    (void)simulation::apply_original_model_collision_ellipse(vehicle_parameters,
                                                             viewer.vehicle.payload);
    if (!std::isfinite(camera_center)) {
        throw std::runtime_error("selected vehicle has no finite original camera-center scalar");
    }
    legacy_state = make_course_initial_state();
    const auto initial_camera_from_start = camera_origin_for_state(legacy_state);
    if (!initial_camera_from_start) {
        throw std::runtime_error(
            "selected course/model produced an invalid original camera origin");
    }
    const auto initial_view_offsets = course_camera_offsets();
    std::cout << std::setprecision(9) << "drive_camera=origin=" << (*initial_camera_from_start)[0]
              << ',' << (*initial_camera_from_start)[1]
              << " course_offsets=" << initial_view_offsets[0] << ',' << initial_view_offsets[1]
              << " model_camera_center=" << camera_center
              << " vector_source=OriginalVehicleState.forward-inferred"
              << " framing_parity=unverified\n";
    if (viewer.frontend_record && viewer.frontend_record->fun_loadout) {
        hud.fun_weapon_ids = fun_front_weapon_ids(*viewer.frontend_record->fun_loadout);
        const auto back = viewer.frontend_record->fun_loadout->back;
        if (back.level > 0U && back.level <= app::garage_maximum_level && back.cell <= 4U)
            hud.fun_rear_id = back.cell;
        const auto extra = viewer.frontend_record->fun_loadout->extra;
        if (extra.level > 0U && extra.level <= app::garage_maximum_level &&
            (extra.cell == 2U || extra.cell == 3U))
            hud.fun_extra_id = static_cast<std::int32_t>(extra.cell) - 2;
    }
    if (const char *path = std::getenv("MCR_QA_SKID_LOG"); path && *path) {
        skids.log.open(path);
        if (skids.log) skids.log << "tick,driver,wheel,x0,y0,start_x,start_y,x1,y1,end_x,end_y\n";
    }
    if (viewer.options.frontend_session && viewer.options.time_trial) {
        ghost_track.emplace();
        ghost_track->begin_race();
    }
    if (const char *forced = std::getenv("MCR_DEBUG_FORCE_LAMPS")) {
        hud.lamps = static_cast<std::uint8_t>(std::atoi(forced)); // QA aid only
    }
    prepare_drive_context();
    drive_captures = viewer.options.drive_captures;
    std::stable_sort(drive_captures.begin(), drive_captures.end(),
                     [](const auto &left, const auto &right) { return left.tick < right.tick; });
    picture = RacePicture::create(*this);
}

DriveScene::~DriveScene() {
    // Viewer owns the frame and outlives the HUD resources borrowed by it.
    viewer.frame.race_hud = {};
}

bool DriveScene::uses_player_views() const noexcept {
    if (!viewer.frontend_record || !viewer.frontend_record->has_driver_scenes())
        return false;
    const auto views = app::championship_viewports(viewer.frontend_record->local_inputs);
    return views && (views->count > 1U || views->players[0].race_row != 0U);
}

simulation::OriginalVehicleParameters DriveScene::make_vehicle_parameters() const {
    const auto course_theme = viewer.course.payload.course_theme();
    return viewer.frontend_record && (viewer.frontend_record->fun_session || viewer.grid_session) &&
                   viewer.frontend_record->fun_loadout
               ? fun_vehicle_parameters(viewer.vehicle.model, *viewer.frontend_record->fun_loadout,
                                        course_theme)
               : simulation::OriginalVehicleParameters::from_model_index(viewer.vehicle.model, 2, 2,
                                                                         0, course_theme);
}

simulation::OriginalVehicleState DriveScene::make_course_initial_state() const {
    // The first Fun player appears to use descriptor 0; intermediate
    // callbacks and the runtime pose still require verification.
    constexpr auto race_mode = simulation::OriginalRaceMode::time_trial;
    const auto start_slot_index = viewer.options.sandbox_course || viewer.grid_session
                                      ? std::optional<std::size_t>{0U}
                                      : simulation::original_player_start_slot(race_mode);
    const auto slot =
        start_slot_index ? viewer.course.payload.start_slot(*start_slot_index) : std::nullopt;
    auto state = slot ? std::optional{simulation::make_original_vehicle_start_state(
                            *slot, viewer.vehicle.payload)}
                      : std::nullopt;
    if (!start_slot_index || !state) {
        throw std::runtime_error("selected course has no player start slot");
    }
    state->max_health = vehicle_parameters.max_health;
    state->current_health = vehicle_parameters.max_health;
    if (!std::isfinite(state->pos_x) || !std::isfinite(state->pos_y) ||
        !std::isfinite(state->pos_z) || !std::isfinite(state->yaw)) {
        throw std::runtime_error("selected course/model produced an invalid original start pose");
    }
    std::cout << std::setprecision(9) << "drive_start=course_resource=" << viewer.course.resource_id
              << " model_resource=" << viewer.vehicle.dat_resource << " slot=" << *start_slot_index
              << (viewer.options.sandbox_course ? " slot_selection=fun-slot-0-inferred"
                                                : " slot_selection=selector3-literal-descriptor")
              << " position=" << state->pos_x << ',' << state->pos_y << ',' << state->pos_z
              << " yaw=" << state->yaw << " model_half_extent="
              << simulation::original_model_start_half_extent(viewer.vehicle.payload)
              << " ground_z_source=slot-z-assumption"
              << " contact=on-ground-assumption\n";
    return *state;
}

std::array<float, 2U> DriveScene::course_camera_offsets() const {
    return std::array<float, 2U>{
        std::bit_cast<float>(viewer.course.payload.metadata_words[0]),
        std::bit_cast<float>(viewer.course.payload.metadata_words[1]),
    };
}

std::optional<RasterOrigin>
DriveScene::camera_origin_for_state(const simulation::OriginalVehicleState &state) const {
    const auto anchor = render::original_race_camera_anchor(
        {state.pos_x, state.pos_y, state.pos_z},
        {state.forward_x, state.forward_y, state.forward_z}, camera_center);
    if (!anchor) return std::nullopt;
    return render::project_original_race_camera_anchor(
        *anchor, camera_matrix, course_camera_offsets(), 640, viewport_height);
}

void DriveScene::prepare_drive_context() {
    if (!viewer.vehicle.mesh.native_wheels || !viewer.vehicle.prepared_race_body_source) {
        throw std::runtime_error("native driving requires mode-1 body and wheel data");
    }
    vehicle_parameters = make_vehicle_parameters();
    if (!simulation::apply_original_model_collision_ellipse(vehicle_parameters,
                                                            viewer.vehicle.payload)) {
        throw std::runtime_error("selected vehicle has no recoverable collision ellipse");
    }
    vehicle_parameters.model_contact_anchors =
        simulation::original_model_contact_anchors(viewer.vehicle.payload);
    if (!vehicle_parameters.model_contact_anchors) {
        throw std::runtime_error("selected vehicle has no recoverable original contact anchors");
    }
    const auto zero_pose_result = render::project_native_race_vehicle_pose(
        viewer.vehicle.payload, *viewer.vehicle.mesh.native_wheels, captured_a1_main_matrix(),
        viewer.vehicle.prepared_race_body_source->z_alignment_reference, 0.0, 0.0, 0.0,
        captured_a1_face_orientation_matrix(), captured_a1_light);
    const auto *zero_pose = std::get_if<render::NativePickerProjection>(&zero_pose_result);
    if (zero_pose == nullptr || !zero_pose->reference_anchor.valid) {
        throw std::runtime_error("vehicle zero pose did not expose its projected axle anchor");
    }
    // Preserve the captured zero pose: move the reference target by the
    // DAT axle marker's offset from the old AABB center, then keep that
    // physical point fixed as the vehicle turns.
    // Original B1 captures (all 8 captured course/model pairs) show the
    // body node projects exactly (320,230) from the camera origin, i.e.
    // the projected model origin is pinned at the viewport centre for
    // every model. Deriving the target from each model's AABB centre
    // (the previous approach) is only right for the A1 reference car.
    captured_vehicle_anchor = {320.0, 230.0};
    const auto initial_vehicle_offsets = render::native_drive_projection_centering_offsets(
        *zero_pose, captured_vehicle_anchor[0], captured_vehicle_anchor[1]);
    if (!initial_vehicle_offsets) {
        throw std::runtime_error("vehicle bounds cannot be centered safely");
    }
    if (viewer.vehicle.model == canonical_vehicle_model &&
        *initial_vehicle_offsets != std::array<std::int32_t, 2>{captured_a1_viewport_offset_x,
                                                                captured_a1_viewport_offset_y}) {
        throw std::runtime_error("DAT axle anchor no longer preserves the captured A1 zero pose");
    }
}

bool DriveScene::handle_context_key(SDL_Keycode key, bool context_change_allowed) {
    if (!context_change_allowed &&
        ((key >= SDLK_0 && key <= SDLK_7) || key == SDLK_LEFTBRACKET || key == SDLK_PAGEUP ||
         key == SDLK_RIGHTBRACKET || key == SDLK_PAGEDOWN || key == SDLK_COMMA ||
         key == SDLK_PERIOD)) {
        std::cout << "drive_context_change=rejected while trace is active\n";
        return false;
    }
    bool reload_vehicle = false;
    bool reload_course = false;
    std::size_t next_course = viewer.course.resource_id;
    if (key >= SDLK_0 && key <= SDLK_7) {
        reload_vehicle = viewer.scene.select_vehicle_model(static_cast<std::size_t>(key - SDLK_0));
    } else if (key == SDLK_LEFTBRACKET || key == SDLK_PAGEUP) {
        viewer.scene.vehicle.cycle_variant(-1);
        reload_vehicle = true;
    } else if (key == SDLK_RIGHTBRACKET || key == SDLK_PAGEDOWN) {
        viewer.scene.vehicle.cycle_variant(1);
        reload_vehicle = true;
    } else if (key == SDLK_COMMA) {
        next_course = (viewer.course.resource_id + app::confirmed_liga_stage_count - 1U) %
                      app::confirmed_liga_stage_count;
        reload_course = true;
    } else if (key == SDLK_PERIOD) {
        next_course = (viewer.course.resource_id + 1U) % app::confirmed_liga_stage_count;
        reload_course = true;
    } else {
        return false;
    }
    if (reload_vehicle) {
        viewer.replace_vehicle();
        vehicle_parameters = make_vehicle_parameters();
        (void)simulation::apply_original_model_collision_ellipse(vehicle_parameters,
                                                                 viewer.vehicle.payload);
        camera_center = simulation::original_model_start_camera_center(viewer.vehicle.payload);
        if (!std::isfinite(camera_center)) {
            throw std::runtime_error(
                "selected vehicle has no finite original camera-center scalar");
        }
        legacy_state = make_course_initial_state();
        const auto next_camera = camera_origin_for_state(legacy_state);
        if (!next_camera) {
            throw std::runtime_error("selected vehicle produced an invalid original start camera");
        }
    }
    if (reload_course) {
        viewer.replace_course(next_course);
        collision_world =
            simulation::CourseCollisionWorld::from_course_payload(viewer.course.payload);
        legacy_state = make_course_initial_state();
        const auto next_camera = camera_origin_for_state(legacy_state);
        if (!next_camera) {
            throw std::runtime_error("selected course produced an invalid original start camera");
        }
        skid_marks.clear();
        drift_smoke.clear();
    }
    if (reload_vehicle || reload_course) {
        prepare_drive_context();
        report_state(viewer.course, viewer.vehicle, viewer.renderer.graphics_description(),
                     viewer.frame.race_projection_preview,
                     viewer.active_race_projection ? &*viewer.active_race_projection : nullptr,
                     viewer.projected_culling_mode);
        return true;
    }
    return false;
}

void WorldVisuals::update_collision_sparks(const simulation::OriginalVehicleState &state) {
    std::erase_if(collision_sparks, [&](const auto &spark) {
        return state.tick < spark.tick || state.tick - spark.tick >= 59U;
    });
    if (state.collision_spark_this_tick) {
        if (collision_sparks.size() >= 140U) collision_sparks.erase(collision_sparks.begin());
        collision_sparks.push_back({state.collision_spark_position, state.tick});
    }
}

void SkidState::synchronize(const simulation::SkidMarkPool &active_skid_marks) {
    if (cache_pool != &active_skid_marks ||
        cache_generation != active_skid_marks.render_generation()) {
        trails.clear();
        cache_pool = &active_skid_marks;
        cache_generation = active_skid_marks.render_generation();
    }
}

void DriveScene::emit_skid(const simulation::SkidMarkSegment &seg, std::uint32_t *rng) {
    if (picture) picture->add_skid(seg);
    const auto walk =
        skids.trails.emit(seg, viewer.course.visibility ? &*viewer.course.visibility : nullptr,
                          course_camera_offsets(), rng);
    if (walk && skids.log.is_open()) {
        skids.log << seg.created_tick << ',' << unsigned(seg.participant_index) << ','
                  << unsigned(seg.wheel_index) << ',' << walk->projected_start.x << ','
                  << walk->projected_start.y << ',' << walk->start.x << ',' << walk->start.y << ','
                  << walk->projected_end.x << ',' << walk->projected_end.y << ',' << walk->end.x
                  << ',' << walk->end.y << '\n';
    }
}

void DriveScene::ingest_skid_emissions(simulation::SkidMarkPool &active_skid_marks) {
    skids.synchronize(active_skid_marks);
    auto emitted_segments = active_skid_marks.take_emitted_segments();
    std::sort(emitted_segments.begin(), emitted_segments.end(),
              [](const auto &left, const auto &right) {
                  if (left.created_tick != right.created_tick) {
                      return left.created_tick < right.created_tick;
                  }
                  return left.render_sequence < right.render_sequence;
              });
    for (const auto &seg : emitted_segments) emit_skid(seg, nullptr);
    skids.trails.age_each_tick = viewer.frontend_record && viewer.frontend_record->network;
    skids.trails.on_tick();
}

} // namespace mcr::app::race
