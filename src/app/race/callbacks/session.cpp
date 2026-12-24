#include "original.hpp"

#include "mcr/audio/sound_event.hpp"
#include "mcr/render/destruction_effect.hpp"
#include "mcr/render/time_trial_hud.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <optional>

namespace mcr::app::race {

void OriginalDrive::update_session(const simulation::TimeTrialSession &session) {
    for (const auto &event : session.sound_events()) {
        // Versus publishes destruction and finish at each car,
        // not through the local Time Trial sound schedule.
        if (viewer.grid_session && event.id != audio::SoundId::countdown &&
            event.id != audio::SoundId::green)
            continue;
        viewer.sound.play_sound(event.id, event.tick);
    }
    drive.hud.lamps = session.lamps();
    drive.hud.participant_labels = session.lamp_flag();
    drive.hud.active = true;
    drive.hud.explosion_age = session.driver().explosion_age;
    // The false-start message is independent of
    // last_hud_event: FUN_0040d380 overwrites that with 7 on
    // the destroyed pass, while the banner keeps blinking
    // until the post-green respawn (measured windows in
    // time_trial_hud.hpp).
    drive.hud.wrong_way_banner_visible =
        session.driver().wrong_way() &&
        render::false_start_banner_visible_for(session.countdown_timer() - 2);
    drive.hud.shortcut_banner_visible =
        shortcuts && shortcuts->visible(0) &&
        render::false_start_banner_visible_for(session.countdown_timer() - 2);
    drive.hud.false_start_banner_visible =
        session.driver().false_start && render::false_start_banner_visible_for(
                                            // Race tick as sampled: the drawn frame is two
                                            // behind the coordinator count. The exact edge
                                            // tick was not sampled.
                                            session.countdown_timer() - 2);
    update_explosion(session);
    update_debris(session);
    update_experimental_particles(session);
    if (session.driver().explosion_age < 0) {
        drive.hud.display_destroyed = false;
        drive.destruction.texture_effect_active = false;
    }
    // Original display: laps_started == -1 before the start
    // line shows `0`; after the crossing it shows `1`. The
    // renderer indexes the big-digit table with the raw value
    // (base + 0x22c), so the displayed lap is laps_started + 1.
    drive.hud.lap =
        std::clamp(session.driver().laps_started + 1, 0, std::max(0, session.config().laps));
    // The original current-time field is the driver's race
    // tick counter +0xae8 (zeroed while stage <= 2), converted
    // with ticks * 100 / 120.
    drive.hud.time_centis = static_cast<int>(session.driver().total_ticks) * 100 / 120;
    // The session advances the authoritative HUD car; in
    // replay mode this is a shadow copy that still applies the
    // false-start damage and respawn.
    drive.hud.health = session.driver().hud_health;
    drive.hud.max_health = session.driver().hud_max_health;
}

void OriginalDrive::update_explosion(const simulation::TimeTrialSession &session) {
    if (session.driver().explosion_age == 0 && !drive.hud.display_destroyed) {
        drive.hud.frozen_state = drive.last_stepped_state;
        drive.hud.frozen_state.pos_x = session.driver().destruction_x;
        drive.hud.frozen_state.pos_y = session.driver().destruction_y;
        drive.hud.frozen_state.pos_z = session.driver().destruction_z;
        drive.hud.frozen_state.speed = 0.0;
        drive.hud.frozen_state.speed_2d = 0.0F;
        drive.hud.frozen_state.signed_speed = 0.0F;
        drive.hud.frozen_state.vel_x = 0.0;
        drive.hud.frozen_state.vel_y = 0.0;
        drive.hud.frozen_state.vel_z = 0.0;
        drive.hud.display_destroyed = true;
    }
    if (!viewer.grid_session && session.driver().explosion_age == 0) {
        drive.destruction.fireball_sprite.x = session.driver().destruction_x;
        drive.destruction.fireball_sprite.y = session.driver().destruction_y;
        drive.destruction.fireball_sprite.z = session.driver().destruction_z;
        drive.destruction.fireball_sprite.layer = drive.hud.frozen_state.surface_material;
        drive.destruction.fireball_sprite.active = true;
    }
    if (session.driver().explosion_age < 0) {
        drive.destruction.fireball_sprite.active = false;
    }
}

void OriginalDrive::update_debris(const simulation::TimeTrialSession &session) {
    const bool canonical_a1_destruction = !viewer.grid_session &&
                                          viewer.course.resource_id == canonical_course_resource &&
                                          viewer.vehicle.model == canonical_vehicle_model;
    if (session.driver().explosion_age == 0 && canonical_a1_destruction &&
        !drive.destruction.active) {
        drive.destruction.rng = 0U;
        const auto spawned = render::spawn_canonical_destruction_burst(
            drive.destruction.particles, drive.destruction.rng,
            {static_cast<float>(session.driver().destruction_x),
             static_cast<float>(session.driver().destruction_y),
             static_cast<float>(session.driver().destruction_z),
             static_cast<float>(session.driver().destruction_planar_vx),
             static_cast<float>(session.driver().destruction_planar_vy),
             static_cast<float>(session.driver().destruction_vz), 0U});
        drive.destruction.ground_z = static_cast<float>(drive.last_stepped_state.ground_z);
        drive.destruction.integrated_age = 0;
        drive.destruction.active = true;
        std::cout << "destruction_burst=canonical-a1 "
                  << "active=" << spawned << " rng_state=0x" << std::hex << drive.destruction.rng
                  << std::dec << " seed=0\n";
    } else if (session.driver().explosion_age > 0 && drive.destruction.active) {
        while (drive.destruction.integrated_age < session.driver().explosion_age) {
            for (auto &particle : drive.destruction.particles) {
                render::advance_destruction_particle(particle, drive.destruction.ground_z);
            }
            ++drive.destruction.integrated_age;
        }
    }
    if (session.driver().explosion_age < 0 && drive.destruction.active) {
        drive.destruction.particles = {};
        drive.destruction.integrated_age = -1;
        drive.destruction.active = false;
    }
}

void OriginalDrive::update_experimental_particles(const simulation::TimeTrialSession &session) {
    if (session.driver().explosion_age == 0 &&
        (std::getenv("MCR_DESTRUCTION_TEXTURES") != nullptr ||
         std::getenv("MCR_DESTRUCTION_OBJECT_DUMP") != nullptr ||
         std::getenv("MCR_DESTRUCTION_MESHES") != nullptr) &&
        (drive.destruction.particle_textures != std::nullopt ||
         drive.destruction.object_dump_ready || viewer.destruction_assets.has_value())) {
        // Experimental textured burst: DAT 138 frames 7 (fire)
        // and 1 (smoke), using the recovered spawn cone and
        // the integrator from FUN_00410460/FUN_004103a0.
        constexpr double pi = 3.14159265358979323846;
        auto next = [&]() {
            drive.destruction.texture_rng = drive.destruction.texture_rng * 1664525U + 1013904223U;
            return drive.destruction.texture_rng >> 8U;
        };
        std::size_t particle_index = 0;
        for (auto &p : drive.destruction.texture_particles) {
            const double a1 = static_cast<double>(next() & 0x7fffU) / 32768.0 * pi;
            const double a2 =
                static_cast<double>(next() & 0x7fffU) / 32768.0 * (pi / 4.0) - pi / 2.0;
            const double radius = 0.55 + static_cast<double>(next() & 0x7fffU) / 32768.0 * 0.35;
            p.x = session.driver().destruction_x;
            p.y = session.driver().destruction_y;
            p.z = session.driver().destruction_z;
            p.vx = session.driver().destruction_planar_vx * 0.25 +
                   std::cos(a2) * std::cos(a1) * radius;
            p.vy = session.driver().destruction_planar_vy * 0.25 + std::sin(a2) * radius;
            p.vz = session.driver().destruction_vz * 0.25 + std::cos(a2) * std::sin(a1) * radius;
            p.angle = static_cast<double>(next() & 0x7ffU) / 2048.0 * 2.0 * pi;
            p.spin = (static_cast<double>(next() & 0x3ffU) / 1024.0 - 0.5) * 0.2;
            p.age = 0;
            const bool fire_only = std::getenv("MCR_DESTRUCTION_OBJECT_FIRE_ONLY") != nullptr;
            p.type =
                static_cast<int>(fire_only ? 5 + particle_index % 2U : 5 + particle_index % 9U);
            ++particle_index;
            p.active = true;
        }
        drive.destruction.texture_effect_active = true;
    } else if (session.driver().explosion_age > 0 && drive.destruction.texture_effect_active) {
        for (auto &p : drive.destruction.texture_particles) {
            if (!p.active) continue;
            p.vz -= 1.0 / 120.0;
            p.x += p.vx / 120.0;
            p.y += p.vy / 120.0;
            p.z += p.vz / 120.0;
            p.angle += p.spin;
            ++p.age;
            if (p.z <= -0.05) p.active = false;
        }
    }
}

} // namespace mcr::app::race
