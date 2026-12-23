#include "loop.hpp"

#include "mcr/simulation/original_physics.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace mcr::app::drive {

void DriveLoop::update_trial(const simulation::OriginalVehicleInput &input) {
    if (race.options.playback_replay) {
        // Keep the session-managed fields (health, active flag,
        // respawn timer) across ticks while following the
        // replayed kinematic state. Once the shadow session has
        // handled a destruction, the deterministic replay car is
        // integrating past death; the shadow car becomes the
        // presentation authority so it can respawn and fall from
        // the original respawn lift.
        if (!hud_shadow_initialized) {
            hud_shadow_state = race.state;
            hud_shadow_initialized = true;
        } else if (!hud_shadow_authoritative) {
            hud_shadow_state.pos_x = race.state.pos_x;
            hud_shadow_state.pos_y = race.state.pos_y;
            hud_shadow_state.pos_z = race.state.pos_z;
            // Keep the shadow session's impact velocity current:
            // its destroyed pass captures these fields to seed the
            // deterministic presentation particle burst.
            hud_shadow_state.vel_x = race.state.vel_x;
            hud_shadow_state.vel_y = race.state.vel_y;
            hud_shadow_state.vel_z = race.state.vel_z;
            hud_shadow_state.forward_x = race.state.forward_x;
            hud_shadow_state.forward_y = race.state.forward_y;
            hud_shadow_state.forward_z = race.state.forward_z;
            hud_shadow_state.yaw = race.state.yaw;
            hud_shadow_state.pitch = race.state.pitch;
            hud_shadow_state.roll = race.state.roll;
        }
        hud_shadow_state.tick = race.state.tick;
        hud_shadow_state.collision_spark_this_tick = false;
        hud_shadow_state.barrier_sound_this_tick = false;
        hud_shadow_state.hazard_sound_count = 0U;
        const bool driving =
            trial->pre_step(hud_shadow_state, input, false, &race.context.collision_world);
        // Step the destroyed or respawned car with the trace input; the
        // pools are intentionally null so the replay digest
        // validation remains untouched.
        if (hud_shadow_authoritative &&
            !simulation::step_time_trial_vehicle(driving, hud_shadow_state, input,
                                                 race.context.parameters,
                                                 race.context.collision_world, nullptr, nullptr)) {
            throw std::runtime_error("respawned HUD shadow physics rejected a fixed step");
        }
        trial->post_step(hud_shadow_state);
        hud_shadow_authoritative = trial->driver().destroyed_count > 0;
        if (std::getenv("MCR_DEBUG_SHADOW_STATE") != nullptr) {
            std::cout << "shadow tick=" << hud_shadow_state.tick
                      << " active=" << (hud_shadow_state.car_active ? 1 : 0)
                      << " pos=" << hud_shadow_state.pos_x << ',' << hud_shadow_state.pos_y << ','
                      << hud_shadow_state.pos_z << " vel=" << hud_shadow_state.vel_x << ','
                      << hud_shadow_state.vel_y << ',' << hud_shadow_state.vel_z
                      << " yaw=" << hud_shadow_state.yaw << " pitch=" << hud_shadow_state.pitch
                      << " roll=" << hud_shadow_state.roll << '\n';
        }
    } else {
        trial->post_step(race.state);
    }
    if (race.callbacks.on_session) race.callbacks.on_session(*trial);
}

} // namespace mcr::app::drive
