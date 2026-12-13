#include "race/scene/drive.hpp"

#include <iostream>
#include <utility>

namespace mcr::app::race {

namespace {

int run_legacy(DriveScene &drive) {
    auto &viewer = drive.viewer;
    simulation::VehicleState current_legacy_drive_state =
        viewer.playback.legacy ? viewer.playback.legacy->initial_state
                               : simulation::canonical_vehicle_state();
    app::NativeLegacyDriveLoopCallbacks legacy_callbacks;
    legacy_callbacks.on_step = [&](const simulation::VehicleInput &in, std::uint64_t /*tick*/) {
        const simulation::OriginalVehicleInput orig_in{
            static_cast<float>(-in.steering),
            static_cast<float>(in.throttle - in.brake_or_reverse),
            0U,
        };
        simulation::step_original_vehicle(drive.legacy_state, orig_in, drive.vehicle_parameters,
                                          drive.collision_world, &drive.skid_marks,
                                          &drive.drift_smoke, true);
        drive.visuals.update_collision_sparks(drive.legacy_state);
        drive.skid_marks.step_lifetimes(1);
        drive.ingest_skid_emissions(drive.skid_marks);
    };
    legacy_callbacks.on_reset = [&] {
        drive.legacy_state = drive.make_course_initial_state();
        drive.skid_marks.clear();
        drive.drift_smoke.clear();
        drive.visuals.collision_sparks.clear();
        drive.hud.arrow_previous_view_flag = false;
        drive.hud.arrow_alpha = -1;
        drive.hud.arrow_cached_pose = {};
    };
    legacy_callbacks.update_scene = [&](const simulation::VehicleState &state) {
        current_legacy_drive_state = state;
        drive.update_original_scene(drive.legacy_state, drive.skid_marks, drive.drift_smoke);
    };
    legacy_callbacks.on_key_down = [&](SDL_Keycode key) {
        const bool trace_active = viewer.options.legacy_record_trace_path || viewer.playback.legacy;
        return drive.handle_context_key(key, !trace_active);
    };
    legacy_callbacks.render = [&] { drive.render_frame(current_legacy_drive_state.tick); };
    app::NativeLegacyDriveLoopOptions drive_options;
    drive_options.record_trace_path = viewer.options.legacy_record_trace_path;
    drive_options.collect_diagnostics =
        viewer.options.drive_diagnostics || viewer.options.drive_diagnostic_trace_path.has_value();
    drive_options.diagnostic_trace_path = viewer.options.drive_diagnostic_trace_path;
    drive_options.playback_replay = viewer.playback.legacy;
    drive_options.playback_live_clock = viewer.options.legacy_live_replay_path.has_value();
    return app::run_native_legacy_drive_loop(viewer.renderer.window(), std::move(legacy_callbacks),
                                             std::move(drive_options));
}

} // namespace

int run_drive(Viewer &viewer) {
    DriveScene drive(viewer);
    std::cout << "drive_scene=DAT RGB565 raster with reconstructed original"
                 " race-camera projection and per-course offsets\n"
              << "drive_pose=body yaw, steering, wheel spin, and shadow rotation"
                 " are reconstructed approximations; reset restores captured pose\n";
    const int result = viewer.options.drive_mode ? run_original(drive) : run_legacy(drive);
    drive.report_captures_and_timings();
    return result;
}

} // namespace mcr::app::race
