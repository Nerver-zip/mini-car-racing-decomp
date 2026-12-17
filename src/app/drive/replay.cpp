#include "replay.hpp"

#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/original_vehicle_replay.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace mcr::app::drive {

namespace {

[[nodiscard]] bool same_input(simulation::OriginalVehicleInput a,
                              simulation::OriginalVehicleInput b) noexcept {
    return a.steering == b.steering && a.throttle == b.throttle && a.buttons == b.buttons;
}

void write_replay(const std::filesystem::path &path,
                  const simulation::OriginalVehicleReplay &replay) {
    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path());
    }
    const auto encoded = simulation::serialize_original_vehicle_replay(replay);
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) throw std::runtime_error("could not create original replay: " + path.string());
    file.write(encoded.data(), static_cast<std::streamsize>(encoded.size()));
    if (!file) throw std::runtime_error("could not write original replay: " + path.string());
}

[[nodiscard]] simulation::OriginalVehicleReplayCheckpoint
make_checkpoint(const simulation::OriginalVehicleState &state,
                const simulation::SkidMarkPool &skidmarks) noexcept {
    return {state.tick, simulation::original_vehicle_state_digest(state),
            simulation::original_vehicle_skidmark_digest(skidmarks)};
}

void write_telemetry(std::ostream &out, const simulation::OriginalVehicleState &state,
                     const simulation::SkidMarkPool &skidmarks,
                     simulation::OriginalVehicleInput input,
                     const simulation::TimeTrialSession *session) {
    out << state.tick << ',' << input.steering << ',' << input.throttle << ',' << state.pos_x << ','
        << state.pos_y << ',' << state.pos_z << ',' << state.vel_x << ',' << state.vel_y << ','
        << state.vel_z << ',' << state.yaw << ',' << state.pitch << ',' << state.roll << ','
        << (state.speed_negative ? -state.speed
                                 : state.speed) // original +0x730 is signed on the full-grip branch
        << ',' << static_cast<unsigned>(state.grip_state) << ','
        << static_cast<unsigned>(state.contact_state) << ',' << state.face_id << ','
        << state.surface_index << ',' << (state.barrier_collided_this_tick ? 1 : 0) << ','
        << skidmarks.segments().size() << ',' << state.current_health << ',' << state.max_health
        << ',' << state.current_layer << ',' << (state.car_active ? 1 : 0) << ','
        << state.respawn_timer << ',' << state.booster_timer << ','
        << static_cast<unsigned>(state.oil_spin_active) << ',' << state.push_ticks;
    if (session != nullptr) {
        const auto &d = session->driver();
        out << ',' << session->countdown_stage() << ',' << session->countdown_timer() << ','
            << d.laps_started << ',' << d.checkpoint_progress << ',' << d.lap_ticks << ','
            << d.total_ticks << ',' << d.destroyed_count << ',' << d.last_hud_event;
    }
    out << '\n';
    if (!out) throw std::runtime_error("failed writing original drive telemetry");
}

} // namespace

void Replay::begin(bool time_trial) {
    if (race.options.playback_replay) {
        const simulation::OriginalVehicleReplayEnvironment environment{
            race.context.identity, race.context.initial_state, race.context.parameters,
            &race.context.collision_world};
        expected_playback =
            simulation::run_original_vehicle_replay(*race.options.playback_replay, environment);
        if (!*expected_playback) {
            throw std::invalid_argument(
                "original replay validation failed (error=" +
                std::to_string(static_cast<unsigned>(expected_playback->error)) +
                ", tick=" + std::to_string(expected_playback->failure_tick) + ")");
        }
    }

    recording.identity = race.context.identity;
    recording.parameters = race.context.parameters;
    recording.initial_state_digest = simulation::original_vehicle_state_digest(race.state);
    recording.fixed_step_seconds = simulation::kOriginalTimestepSeconds;

    if (race.options.diagnostic_trace_path) {
        if (!race.options.diagnostic_trace_path->parent_path().empty()) {
            std::filesystem::create_directories(race.options.diagnostic_trace_path->parent_path());
        }
        telemetry.open(*race.options.diagnostic_trace_path, std::ios::out | std::ios::trunc | std::ios::binary);
        if (!telemetry) {
            throw std::runtime_error("could not create original telemetry: " +
                                     race.options.diagnostic_trace_path->string());
        }
        telemetry << "tick,input_steering,input_throttle,pos_x,pos_y,pos_z,"
                     "vel_x,vel_y,vel_z,yaw,pitch,roll,speed,grip,contact,"
                     "face_id,surface_index,barrier_collision,skid_segments,"
                     "health,max_health,layer,car_active,respawn_timer,"
                     "booster_timer,oil_spin_active,push_ticks";
        if (time_trial) {
            telemetry << ",countdown_stage,countdown_timer,laps_started,"
                         "checkpoint_progress,lap_ticks,total_ticks,"
                         "destroyed_count,hud_event";
        }
        telemetry << '\n';
    }
}

void Replay::apply_input(simulation::OriginalVehicleInput &input) {
    if (race.options.playback_replay) {
        const auto &transitions = race.options.playback_replay->input_transitions;
        while (transition_index < transitions.size() &&
               transitions[transition_index].tick == race.state.tick) {
            replay_input = transitions[transition_index].input;
            ++transition_index;
        }
        input = replay_input;
        if (race.options.playback_replay->finish_lock_tick &&
            race.state.tick >= *race.options.playback_replay->finish_lock_tick) {
            race.state.finish_lock = true;
        }
    } else if (race.options.record_trace_path && !same_input(input, applied_input)) {
        recording.input_transitions.push_back({race.state.tick, input});
        applied_input = input;
    }
}

void Replay::reset_at_current_tick() {
    if (!race.options.playback_replay) return;
    const auto &resets = race.options.playback_replay->reset_events;
    while (reset_index < resets.size() && resets[reset_index].tick == race.state.tick) {
        const auto session_tick = race.state.tick;
        race.state = race.context.initial_state;
        race.state.tick = session_tick;
        race.skidmarks.clear();
        race.smoke_pool.clear();
        replay_input = {};
        applied_input = {};
        if (race.callbacks.on_reset) race.callbacks.on_reset();
        ++reset_index;
        race.scene_changed = true;
    }
}

void Replay::check_playback_checkpoint() {
    if (!race.options.playback_replay) return;
    const auto &checkpoints = race.options.playback_replay->checkpoints;
    if (checkpoint_index < checkpoints.size() &&
        checkpoints[checkpoint_index].tick == race.state.tick) {
        const auto actual = make_checkpoint(race.state, race.skidmarks);
        if (actual.state_digest != checkpoints[checkpoint_index].state_digest ||
            actual.skidmark_digest != checkpoints[checkpoint_index].skidmark_digest) {
            throw std::runtime_error("original replay checkpoint mismatch at tick " +
                                     std::to_string(race.state.tick));
        }
        ++checkpoint_index;
    }
}

void Replay::restart(std::uint64_t session_tick) {
    if (race.options.record_trace_path &&
        (recording.reset_events.empty() || recording.reset_events.back().tick != session_tick)) {
        recording.reset_events.push_back({session_tick});
    }
    if (!recording.checkpoints.empty() && recording.checkpoints.back().tick == session_tick) {
        recording.checkpoints.back() = make_checkpoint(race.state, race.skidmarks);
    }
}

void Replay::record_step(const simulation::OriginalVehicleInput &input,
                         const simulation::TimeTrialSession *trial) {
    ++processed_steps;
    if (telemetry.is_open()) write_telemetry(telemetry, race.state, race.skidmarks, input, trial);
    if (race.options.record_trace_path && race.state.tick % 120U == 0U) {
        recording.checkpoints.push_back(make_checkpoint(race.state, race.skidmarks));
    }
}

void Replay::finish() {
    if (race.options.playback_replay) {
        const auto &expected = *expected_playback;
        if (processed_steps == race.options.playback_replay->step_count &&
            (simulation::original_vehicle_state_digest(race.state) !=
                 simulation::original_vehicle_state_digest(expected.final_state) ||
             simulation::original_vehicle_skidmark_digest(race.skidmarks) !=
                 simulation::original_vehicle_skidmark_digest(expected.final_skidmarks))) {
            throw std::runtime_error(
                "original replay final state disagrees with deterministic replay");
        }
        std::cout << "original_replay_playback=steps=" << processed_steps
                  << " expected=" << race.options.playback_replay->step_count << " status="
                  << (processed_steps == race.options.playback_replay->step_count ? "verified"
                                                                                  : "interrupted")
                  << '\n';
    }
    if (race.options.record_trace_path) {
        recording.step_count = race.state.tick - race.context.initial_state.tick;
        if (recording.checkpoints.empty() || recording.checkpoints.back().tick != race.state.tick) {
            recording.checkpoints.push_back(make_checkpoint(race.state, race.skidmarks));
        }
        write_replay(*race.options.record_trace_path, recording);
        std::cout << "original_replay_recorded=" << race.options.record_trace_path->string()
                  << " steps=" << recording.step_count
                  << " inputs=" << recording.input_transitions.size()
                  << " resets=" << recording.reset_events.size()
                  << " checkpoints=" << recording.checkpoints.size() << '\n';
    }
    if (telemetry.is_open()) {
        telemetry.flush();
        if (!telemetry) throw std::runtime_error("failed flushing original telemetry");
        std::cout << "original_drive_telemetry=" << race.options.diagnostic_trace_path->string()
                  << '\n';
    }
}

} // namespace mcr::app::drive
