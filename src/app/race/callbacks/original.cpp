#include "original.hpp"

#include "race/hd/picture.hpp"
#include "race/random.hpp"

#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/fun_loadout.hpp"
#include "mcr/app/native_race_viewer.hpp"
#include "mcr/simulation/fun_flag_world.hpp"
#include "mcr/simulation/fun_mode_score.hpp"
#include "mcr/simulation/fun_objective_candidates.hpp"
#include "mcr/simulation/fun_vehicle_collision_pass.hpp"
#include "mcr/simulation/ghost_track.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/vehicle_collision_extents.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <utility>

namespace mcr::app::race {

int run_original(DriveScene &drive) { return OriginalDrive(drive).run(); }

OriginalVehicleDriveContext OriginalDrive::make_original_context() const {
    return app::OriginalVehicleDriveContext{
        .identity =
            {
                static_cast<std::uint32_t>(viewer.course.resource_id),
                static_cast<std::uint32_t>(viewer.vehicle.dat_resource),
                static_cast<std::uint32_t>(viewer.vehicle.model),
                static_cast<std::uint32_t>(viewer.vehicle.variant),
            },
        .initial_state = drive.make_course_initial_state(),
        .parameters = drive.vehicle_parameters,
        .collision_world = drive.collision_world,
    };
}

int OriginalDrive::run() {
    auto original_context = make_original_context();
    callbacks.on_versus_skid = [this](const simulation::SkidMarkSegment &segment,
                                      std::uint32_t &rng) { drive.emit_skid(segment, &rng); };
    callbacks.on_arena = [this](const simulation::FunDrivers &race) { on_arena(race); };
    callbacks.on_versus = [this](const simulation::RaceDrivers &race) { on_versus(race); };
    wire_fun();
    callbacks.on_reset = [this] { reset(); };
    callbacks.on_step = [this](const simulation::OriginalVehicleState &state,
                               simulation::SkidMarkPool &marks) { step(state, marks); };
    callbacks.on_guess = [this](const simulation::OriginalVehicleState &state) {
        update_sounds(state);
    };
    callbacks.on_session = [this](const simulation::TimeTrialSession &session) {
        update_session(session);
    };
    callbacks.review_occlusion = [this]() {
        return std::pair<bool, std::uint8_t>{drive.hud.indicator.hidden,
                                             drive.hud.indicator.opacity()};
    };
    wire_presentation();
    if (viewer.options.frontend_session) wire_dialogs();

    auto drive_options = make_options(original_context);
    const auto drive_exit =
        app::run_native_original_drive_loop(viewer.renderer.window(), std::move(original_context),
                                            std::move(callbacks), std::move(drive_options));
    if (viewer.options.frontend_session) {
        using Exit = app::NativeOriginalDriveLoopExit;
        return drive_exit == Exit::race_cancelled  ? app::native_race_frontend_cancelled
               : drive_exit == Exit::race_finished ? app::native_race_frontend_finished
                                                   : app::native_race_frontend_window_closed;
    }
    return 0;
}

NativeOriginalDriveLoopOptions
OriginalDrive::make_options(OriginalVehicleDriveContext &original_context) {
    app::NativeOriginalDriveLoopOptions drive_options;
    drive_options.runtime = viewer.options.runtime;
    drive_options.gamepads = viewer.options.gamepads;
    drive_options.frontend_session = viewer.options.frontend_session;
    if (viewer.frontend_record && viewer.frontend_record->network)
        drive_options.network_race = viewer.frontend_record;
    if (viewer.frontend_record) drive_options.stats = viewer.frontend_record->stats;
    if (viewer.frontend_record && viewer.frontend_record->circuit)
        drive_options.lap_clock = &lap_clock;
    if (viewer.options.runtime.effective[Feature::shortcut_warning]) drive_options.shortcuts = &shortcuts.emplace();
    drive_options.fun_rng = &process_fun_gameplay_rng();
    drive_options.fun_cosmetic_rng = &process_fun_cosmetic_rng();
    if (viewer.frontend_record) drive_options.fun_equipment = viewer.frontend_record->fun_equipment;
    if (viewer.options.sandbox_course && viewer.frontend_record != nullptr) {
        drive_options.fun_session = viewer.frontend_record->fun_session;
        if (drive_options.fun_session &&
            drive_options.fun_session->mode != simulation::FunMode::deathmatch) {
            std::optional<simulation::FunCaptureLine> line;
            for (std::size_t i = 0; i < viewer.course.payload.checkpoint_segment_count; ++i) {
                const auto segment = viewer.course.payload.checkpoint_segment(i);
                if (segment && segment->kind == 2U) {
                    line = simulation::FunCaptureLine{{segment->p0.x, segment->p0.y},
                                                      {segment->p1.x, segment->p1.y}};
                    break;
                }
            }
            drive.visuals.capture_line = line;
            drive_options.fun_capture_line = line;
            auto candidates = simulation::build_fun_objective_candidates(drive.collision_world);
            std::cout << "fun_flag_world=candidates=" << candidates.size()
                      << " capture_line=" << (line ? 1 : 0)
                      << " sprite=" << (viewer.sprites.slot12_sprite_bank ? 1 : 0)
                      << " seed=1 approximation=collector_order_and_rng" << std::endl;
            drive_options.fun_world.emplace(std::move(candidates), line, 1U);
            drive_options.fun_probe_half_extent =
                simulation::original_model_start_half_extent(viewer.vehicle.payload);
        }
    }
    if (viewer.frontend_record != nullptr) {
        drive_options.drive_scancodes = viewer.frontend_record->drive_scancodes;
        drive_options.fun_front_scancodes = viewer.frontend_record->fun_front_scancodes;
        drive_options.fun_rear_scancode = viewer.frontend_record->fun_rear_scancode;
        drive_options.fun_extra_scancode = viewer.frontend_record->fun_extra_scancode;
        if (viewer.frontend_record->fun_loadout) {
            drive_options.fun_front_weapon_ids =
                fun_front_weapon_ids(*viewer.frontend_record->fun_loadout);
            const auto back = viewer.frontend_record->fun_loadout->back;
            const auto extra = viewer.frontend_record->fun_loadout->extra;
            if ((extra.cell == 2U || extra.cell == 3U) && extra.level > 0U &&
                extra.level <= app::garage_maximum_level)
                drive_options.fun_extra_id = static_cast<std::int32_t>(extra.cell) - 2;
            if (back.cell <= 4U && back.level > 0U && back.level <= app::garage_maximum_level)
                drive_options.fun_rear_weapon_id = back.cell;
        }
        drive_options.fun_model_half_extent =
            simulation::original_model_start_half_extent(viewer.vehicle.payload);
    }
    drive_options.record_trace_path = viewer.options.original_record_trace_path;
    drive_options.collect_diagnostics =
        viewer.options.drive_diagnostics || viewer.options.drive_diagnostic_trace_path.has_value();
    drive_options.diagnostic_trace_path = viewer.options.drive_diagnostic_trace_path;
    drive_options.playback_replay = viewer.playback.original;
    drive_options.playback_live_clock = viewer.options.original_live_replay_path.has_value();
    drive_options.playback_render_every_tick = !viewer.options.drive_captures.empty();
    if (viewer.grid_session)
        populate_grid(drive_options);
    if (viewer.options.time_trial) {
        drive_options.time_trial = simulation::make_time_trial_config(
            viewer.course.payload,
            simulation::original_model_start_half_extent(viewer.vehicle.payload),
            static_cast<std::int32_t>(viewer.options.time_trial_laps),
            drive.vehicle_parameters.max_health);
        // Retained QA traces whose first record is already green do
        // not carry the countdown phase; start the HUD shadow session
        // at green so total_ticks/running time align with the trace.
        drive_options.time_trial->start_stage =
            static_cast<std::int32_t>(viewer.options.time_trial_start_stage);
        drive_options.time_trial->best_record_ticks = viewer.record_ticks;
        drive_options.time_trial->seams = viewer.options.seams;
    }
    if (viewer.review_session) {
        drive_options.review = viewer.review_session;
        ReviewTrackMeta meta;
        meta.course_resource = viewer.course.resource_id;
        meta.experimental = viewer.options.course_file.has_value();
        meta.track_index = viewer.options.experimental_track_index;
        meta.track_number = meta.experimental ? meta.track_index + 1U : 0U;
        meta.track_id = viewer.options.track_id;
        meta.track_name = viewer.options.track_name;
        meta.series_name = viewer.options.series_name;
        if (viewer.options.course_file) meta.course_file = *viewer.options.course_file;
        meta.laps = viewer.options.time_trial_laps;
        meta.car_model = viewer.vehicle.model;
        meta.car_variant = viewer.vehicle.variant;
        if (const auto attrs = simulation::original_vehicle_attributes(viewer.vehicle.model))
            meta.car_name = attrs->name_en;
        meta.seams = viewer.options.seams;
        meta.enhanced_graphics = viewer.options.runtime.graphics.any();
        meta.resolution_w = viewer.frame.width;
        meta.resolution_h = viewer.frame.height;
        meta.car_graphics = viewer.options.car_graphics;
        meta.realistic_car_shadow = viewer.options.realistic_car_shadow;
        meta.time_trial = viewer.options.time_trial;
        drive_options.review_track = std::move(meta);
    }
    if (viewer.options.review_inputs_path) {
        drive_options.review_playback_inputs =
            load_review_inputs_file(*viewer.options.review_inputs_path);
        drive_options.review_start_sim_tick = viewer.options.review_start_sim_tick;
    }
    if (viewer.options.review_stop_ticks) {
        drive_options.review_playback_stop_ticks = *viewer.options.review_stop_ticks;
    }
    // Garage Ram-Booster becomes the local vehicle's collision source flag.
    // Only the car-to-car routine reads it; the solo loop never calls it.
    if (drive_options.fun_session && viewer.frontend_record != nullptr &&
        viewer.frontend_record->fun_loadout)
        app::fun_apply_ram_booster(original_context.initial_state,
                                   *viewer.frontend_record->fun_loadout);
    // Car-to-car pass (MCR-13): on by default in a Fun sandbox session with equipment; the
    // owner's box extents come from the model payload and the mass slot (+0xaa8, nominal
    // speed) from the car's parameters, which include the purchased upgrade levels.
    // MCR_FUN_VEHICLE_COLLISIONS=0 turns it off, =1 forces it on (simulation::
    // fun_vehicle_collisions_requested). A solo car has no pair, so the pass writes nothing.
    const char *collisions_env = std::getenv("MCR_FUN_VEHICLE_COLLISIONS");
    const bool collisions_requested = simulation::fun_vehicle_collisions_requested(collisions_env);
    if (collisions_requested && drive_options.fun_session && drive_options.fun_equipment) {
        drive_options.fun_local_collision = simulation::original_vehicle_collision_inputs(
            viewer.vehicle.payload, drive.vehicle_parameters);
        drive_options.fun_vehicle_collisions = drive_options.fun_local_collision.has_value();
        std::cout << "fun_vehicle_collisions=" << (drive_options.fun_vehicle_collisions ? 1 : 0)
                  << std::endl;
    }
    return drive_options;
}

void OriginalDrive::reset() {
    if (drive.picture) drive.picture->clear();
    drive.visuals.laser_impact_visuals.clear();
    drive.visuals.emp_impact_visuals.clear();
    drive.visuals.versus_pickup_visuals.clear();
    drive.visuals.projectile_shots.clear();
    drive.visuals.rear_mines.clear();
    viewer.sound.reset();
    drive.hud.fun_banners = {};
    drive.hud.versus_banners = {};
    drive.hud.indicator.reset();
    drive.visuals.collision_sparks.clear();
    if (drive.ghost_track) drive.ghost_track->begin_race();
    drive.ghost_race_steps = 0U;
    viewer.renderer.clear_race_ghost();
}

void OriginalDrive::step(const simulation::OriginalVehicleState &state,
                         simulation::SkidMarkPool &marks) {
    drive.last_stepped_state = state;
    // FUN_004201b0 (0x420b1d..0x420b4a): advance indicator opacity at 120 Hz.
    // Per-driver Championship/LAN seats advance their own indicators in publish_fleet().
    if (!drive.uses_player_views())
        drive.hud.indicator.advance_alpha();
    // The race tick counts every step since the race load,
    // countdown included (`[+0x16d4]`).
    if (drive.ghost_track) {
        drive.ghost_track->record(drive.ghost_race_steps++,
                                  simulation::encode_ghost_record(state, drive.camera_center));
    }
    if (!viewer.grid_session)
        drive.visuals.update_collision_sparks(state);
    update_sounds(state);
    drive.ingest_skid_emissions(marks);
}

void OriginalDrive::update_sounds(const simulation::OriginalVehicleState &state) {
    viewer.sound.update_listener(state);
    std::array<RaceAudio::Vehicle, 7> remote{};
    std::size_t count{};
    if (viewer.sound.available()) {
        const auto &fleet = drive.fleet;
        for (std::size_t i = 1; i < fleet.states.size(); ++i) {
            const auto model = fleet.scenes[fleet.scene_for_driver[i]].model;
            remote[count++] = {&fleet.states[i], model, fleet.parameters[i].nominal_speed};
        }
    }
    viewer.sound.update_vehicles(
        {&state, viewer.vehicle.model, drive.vehicle_parameters.nominal_speed},
        std::span(remote).first(count));
}

} // namespace mcr::app::race
