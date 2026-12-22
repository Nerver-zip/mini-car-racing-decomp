#include "original.hpp"

#include "mcr/render/native_drive_scene.hpp"
#include "mcr/simulation/fun_low_health_particle_position.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <string>

namespace mcr::app::race {

void OriginalDrive::wire_presentation() {
    callbacks.update_scene = [this](const simulation::OriginalVehicleState &state,
                                    const simulation::SkidMarkPool &marks,
                                    const simulation::OriginalSmokePool &smoke_pool) {
        drive.update_original_scene(state, marks, smoke_pool);
    };
    callbacks.render = [this](const simulation::OriginalVehicleState &state,
                              const simulation::SkidMarkPool &) {
        rendered_tick = state.tick;
        // In an original capture with a large RENDER_STRIDE, only
        // requested capture ticks call FUN_004215c0; its per-player
        // view flag therefore stays latched between those draws.
        // Match that cadence for focused differential captures so
        // the recovered FUN_004201b0 alpha transition is compared
        // at the same render points. Ordinary viewer runs render
        // every frame and do not use this QA-only gate.
        if (std::getenv("MCR_QA_RENDER_ONLY_CAPTURE_TICKS") != nullptr &&
            !drive.drive_captures.empty() &&
            std::none_of(
                drive.drive_captures.begin(), drive.drive_captures.end(),
                [&](const DriveCaptureRequest &capture) { return capture.tick == state.tick; })) {
            return;
        }
        drive.render_frame(state.tick);
    };
    if (const char *directory = std::getenv("MCR_QA_RACE_CAPTURE_DIR")) {
        callbacks.on_qa_capture = [this, directory = std::filesystem::path(directory)](
                                      const simulation::OriginalVehicleState &state,
                                      std::uint64_t race, std::uint64_t tick) {
            capture(directory, state, race, tick);
        };
    }
    if (drive.hd) {
        callbacks.steps_per_frame = [this] { return drive.hd->steps_per_frame(); };
        callbacks.on_input = [this](simulation::OriginalVehicleInput &input,
                                    const simulation::OriginalVehicleState &state,
                                    const simulation::TimeTrialSession *trial) {
            drive.hd->drive_input(input, state, trial);
        };
    }
    callbacks.on_key_down =
        [this](SDL_Keycode key,
               bool context_change_allowed) -> std::optional<app::OriginalVehicleDriveContext> {
        if (drive.hd && drive.hd->key(key)) return std::nullopt;
        if (!drive.handle_context_key(key, context_change_allowed)) {
            return std::nullopt;
        }
        return make_original_context();
    };
}

void OriginalDrive::capture(const std::filesystem::path &directory,
                            const simulation::OriginalVehicleState &state, std::uint64_t race,
                            std::uint64_t race_tick) {
    drive.render_frame(state.tick, false);
    int width{};
    int height{};
    const auto rgba = viewer.renderer.read_picture_rgba(width, height);
    write_ppm(directory /
                  ("race" + std::to_string(race) + "_" + std::to_string(race_tick) + ".ppm"),
              width, height, rgba);
    if (std::getenv("MCR_QA_FUN_QUANTUM_OCCLUSION") != nullptr ||
        std::getenv("MCR_QA_FUN_LASER_OCCLUSION") != nullptr ||
        std::getenv("MCR_QA_FUN_CAPTURE_STATE") != nullptr ||
        std::getenv("MCR_QA_FUN_SWARMER_MATCH") != nullptr) {
        std::ofstream trace(
            directory / ("race" + std::to_string(race) + "_" + std::to_string(race_tick) + ".txt"));
        trace << std::setprecision(17) << "tick=" << race_tick
              << " camera=" << viewer.course.camera[0] << ',' << viewer.course.camera[1]
              << " vehicle=" << state.pos_x << ',' << state.pos_y << ',' << state.pos_z
              << " yaw=" << state.yaw << " shots=" << drive.visuals.projectile_shots.size() << '\n';
        // The state file layout is parsed strictly; draw kinds go to the log.
        std::cerr << "qa_projectile_draws race=" << race << " tick=" << race_tick
                  << " meshes=" << drive.visuals.projectile_draws.meshes
                  << " shadows=" << drive.visuals.projectile_draws.shadows
                  << " markers=" << drive.visuals.projectile_draws.markers << '\n';
        for (const auto &shot : drive.visuals.projectile_shots) {
            const auto p = render::project_original_race_world_point(
                {shot.motion.position.x, shot.motion.position.y, shot.motion.position.z},
                drive.camera_matrix, drive.course_camera_offsets());
            trace << "weapon=" << shot.weapon_id << " lifetime=" << shot.lifetime
                  << " layer=" << static_cast<int>(shot.layer)
                  << " position=" << shot.motion.position.x << ',' << shot.motion.position.y << ','
                  << shot.motion.position.z << " direction=" << shot.motion.direction.x << ','
                  << shot.motion.direction.y << ',' << shot.motion.direction.z;
            if (p)
                trace << " screen=" << (*p)[0] - viewer.course.camera[0] << ','
                      << (*p)[1] - viewer.course.camera[1];
            trace << '\n';
        }
        if ((std::getenv("MCR_QA_FUN_SWARMER_MATCH") != nullptr ||
             std::getenv("MCR_QA_FUN_HOMING_MATCH") != nullptr ||
             std::getenv("MCR_QA_FUN_EMP_SAME_MODEL") != nullptr ||
             std::getenv("MCR_QA_FUN_STEEP_MISSILE") != nullptr) &&
            drive.qa_smoke_snapshot) {
            std::ofstream smoke_trace(directory / ("race" + std::to_string(race) + "_" +
                                                   std::to_string(race_tick) + "-smoke.txt"));
            smoke_trace << std::setprecision(17)
                        << "gate=" << drive.qa_smoke_snapshot->cursor_gate() << '\n';
            for (std::size_t emitter = 4U; emitter < 10U; ++emitter) {
                const auto trail = drive.qa_smoke_snapshot->wheel_trail_puffs(emitter);
                for (const auto &puff : trail)
                    smoke_trace << "emitter=" << emitter << " seq=" << puff.sequence
                                << " life=" << puff.lifetime << " kind=" << unsigned(puff.kind)
                                << " layer=" << unsigned(puff.layer) << " position=" << puff.x
                                << ',' << puff.y << ',' << puff.z << " direction=" << puff.dir_x
                                << ',' << puff.dir_y << '\n';
            }
        }
        if (std::getenv("MCR_QA_FUN_CAPTURE_STATE") != nullptr) {
            for (const auto &effect : drive.visuals.emp_depth_trace)
                trace << "emp_draw=" << effect[0] << " depth=" << effect[1]
                      << " vehicle_phase=" << effect[2] << '\n';
            for (const auto &effect : drive.visuals.emp_impact_visuals)
                trace << "emp_effect=" << unsigned(effect.effect_id)
                      << " frame=" << unsigned(effect.frame) << " layer=" << unsigned(effect.layer)
                      << " position=" << effect.position[0] << ',' << effect.position[1] << ','
                      << effect.position[2] << '\n';
            for (const auto &effect : drive.visuals.laser_impact_visuals)
                trace << "laser_impact_frame=" << unsigned(effect.frame)
                      << " layer=" << unsigned(effect.layer) << " position=" << effect.position[0]
                      << ',' << effect.position[1] << ',' << effect.position[2] << '\n';
        }
        if (std::getenv("MCR_QA_FUN_CAPTURE_STATE") != nullptr && drive.qa_target_view) {
            const auto &target = *drive.qa_target_view;
            trace << "target=" << target.pos_x << ',' << target.pos_y << ',' << target.pos_z
                  << " forward=" << target.forward_x << ',' << target.forward_y
                  << " health=" << target.current_health << " active=" << target.car_active
                  << " respawn=" << target.respawn_timer << '\n';
            if (drive.qa_target_projection &&
                std::getenv("MCR_QA_FUN_CAPTURE_PROJECTION") != nullptr) {
                const auto &projection = *drive.qa_target_projection;
                trace << "target_projection=" << projection.bounds.x_origin << ','
                      << projection.bounds.y_origin << ',' << projection.bounds.width << ','
                      << projection.bounds.height << " rows=" << projection.samples.vertical
                      << '\n';
                for (std::size_t i = 0; i < projection.vertices.size(); ++i) {
                    const auto &vertex = projection.vertices[i];
                    trace << "target_vertex=" << i << ',' << vertex.x_16_16 << ',' << vertex.y
                          << ',' << vertex.z_16_16 << '\n';
                }
            }
            trace << "target_orientation=" << target.yaw << ',' << target.pitch << ','
                  << target.roll
                  << " drift_roll=" << simulation::original_vehicle_visual_drift_roll(target)
                  << " steer=" << target.visual_steer_angle << " spin=" << target.wheel_spin
                  << '\n';
            {
                trace << "plume_history_size=" << unsigned(target.low_health_emitter_history_size)
                      << " cursor=" << target.low_health.particle_cursor() << '\n';
                for (std::size_t slot = 0; slot < target.low_health.particles().size(); ++slot) {
                    const auto &item = target.low_health.particles()[slot];
                    if (!item.active || !item.velocity_known) continue;
                    const auto position = simulation::original_low_health_particle_position(
                        item.age, 120, 13, {}, item.velocity, target.low_health_emitter_history);
                    if (!position) continue;
                    const auto point = render::project_original_race_world_point(
                        {position->position[0], position->position[1], position->position[2]},
                        drive.camera_matrix, drive.course_camera_offsets());
                    trace << "plume=" << slot << " age=" << item.age
                          << " frame=" << unsigned(position->frame)
                          << " layer=" << unsigned(item.layer) << " velocity=" << item.velocity[0]
                          << ',' << item.velocity[1] << ',' << item.velocity[2]
                          << " position=" << position->position[0] << ',' << position->position[1]
                          << ',' << position->position[2];
                    if (point)
                        trace << " screen=" << (*point)[0] - viewer.course.camera[0] << ','
                              << (*point)[1] - viewer.course.camera[1];
                    trace << '\n';
                }
            }
        }
    }
}

} // namespace mcr::app::race
