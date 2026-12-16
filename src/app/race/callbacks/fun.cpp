#include "original.hpp"

#include "mcr/audio/sound_event.hpp"
#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/fun_emp_impact_effects.hpp"
#include "mcr/simulation/fun_flag_world.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_laser_impact_effects.hpp"
#include "mcr/simulation/fun_mode_limit.hpp"
#include "mcr/simulation/fun_mode_score.hpp"
#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_refill_placement.hpp"
#include "mcr/simulation/fun_refill_world.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>

namespace mcr::app::race {

void OriginalDrive::wire_fun() {
    callbacks.on_fun_score_event = [this](simulation::FunScoreEvent event, std::uint64_t tick) {
        viewer.sound.play_sound(event == simulation::FunScoreEvent::capture
                                    ? audio::SoundId::flag_capture
                                    : audio::SoundId::keep_periodic,
                                tick);
    };
    callbacks.on_fun_session = [this](const simulation::FunModeSession &fun) {
        drive.hud.fun_score = fun.score(0);
        drive.hud.fun_banners.attack_bonus_ticks = fun.attack_bonus(0).ticks;
        drive.hud.fun_banners.attack_bonus_combo = fun.attack_bonus(0).combo;
        drive.fun_audio_tick = fun.ticks();
        drive.hud.fun_remaining_centis =
            fun.limit_kind() == simulation::FunLimitKind::minutes
                ? std::optional<int>{std::max(0, fun.remaining_ticks()) * 100 / 120}
                : std::nullopt;
        if (viewer.frontend_record != nullptr)
            viewer.frontend_record->fun_standings = fun.standings();
        const char *name = fun.mode() == simulation::FunMode::deathmatch     ? "DEATHMATCH"
                           : fun.mode() == simulation::FunMode::capture_flag ? "CAPTURE THE FLAG"
                                                                             : "KEEP THE FLAG";
        drive.hud.fun_text = std::string(name) + "  SCORE " + std::to_string(fun.score(0));
        if (fun.limit_kind() == simulation::FunLimitKind::minutes) {
            const int seconds = std::max(0, fun.remaining_ticks()) / 120;
            drive.hud.fun_text += "  TIME " + std::to_string(seconds / 60) + ":" +
                                  (seconds % 60 < 10 ? "0" : "") + std::to_string(seconds % 60);
        } else {
            drive.hud.fun_text += " / " + std::to_string(fun.score_limit());
        }
        drive.visuals.flag_carried = fun.carrier().has_value();
        drive.visuals.capture_mode = fun.mode() == simulation::FunMode::capture_flag;
        if (fun.mode() != simulation::FunMode::deathmatch)
            drive.hud.fun_text += drive.visuals.flag_placement_failed ? "  FLAG UNAVAILABLE"
                                  : drive.visuals.flag_carried && drive.visuals.capture_mode
                                      ? "  RETURN TO START"
                                  : drive.visuals.flag_carried ? "  FLAG CARRIED"
                                                               : "  FIND THE FLAG";
        else if (!viewer.grid_session)
            drive.hud.fun_text += "  COMBAT UNAVAILABLE";
    };
    callbacks.on_fun_world = [this](const simulation::FunFlagWorld &world) {
        drive.visuals.ground_flag = world.ground_flag();
        drive.visuals.flag_placement_failed = world.placement_failed();
    };
    callbacks.on_fun_refill = [this](const simulation::FunRefillWorld &world,
                                     const simulation::FunRefillState &equipment,
                                     const simulation::FunRefillWorld::Collected &collected,
                                     std::span<const simulation::FunRefillPlacement> spawned) {
        if (!viewer.grid_session || viewer.options.sandbox_course)
            drive.visuals.refill_items = world.objects();
        for (std::size_t i = 0; i < drive.hud.fun_ammo.size(); ++i)
            drive.hud.fun_ammo[i] = equipment.front[i].remaining;
        drive.hud.fun_rear_ammo = equipment.rear_remaining;
        drive.hud.fun_extra_ammo = equipment.extra_remaining;
        if (drive.hud.fun_banners.armor_up_ticks > 0)
            --drive.hud.fun_banners.armor_up_ticks;
        if (drive.hud.fun_banners.ammo_up_ticks > 0)
            --drive.hud.fun_banners.ammo_up_ticks;
        simulation::CombatCueLog pickup_cues;
        // Contacts are emitted in shared object-dispatch order by on_fun_rear_mines.
        simulation::emit_refill_cues(&pickup_cues, {}, spawned, drive.fun_audio_tick);
        viewer.sound.play_cues(pickup_cues.events());
        for (std::size_t i = 0; i < collected.contacts.size(); ++i) {
            if (i < collected.participants.size() && collected.participants[i] != 0U)
                continue;
            if (collected.contacts[i].definition == 9U)
                drive.hud.fun_banners.armor_up_ticks = 180;
            if (collected.contacts[i].definition == 10U)
                drive.hud.fun_banners.ammo_up_ticks = 180;
        }
    };
    callbacks.on_fun_refill_objects = [this](const simulation::FunRefillWorld &world) {
        drive.visuals.refill_items = world.objects();
    };
    callbacks.on_fun_laser_impacts =
        [this](std::span<const simulation::FunLaserImpactVisual> effects) {
            drive.visuals.laser_impact_visuals.assign(effects.begin(), effects.end());
        };
    callbacks.on_fun_emp_impacts = [this](std::span<const simulation::FunEmpImpactVisual> effects) {
        drive.visuals.emp_impact_visuals.assign(effects.begin(), effects.end());
    };
    callbacks.on_fun_qa_target = [this](const simulation::OriginalVehicleState &target) {
        drive.qa_target_view = target;
    };
    callbacks.on_fun_projectiles =
        [this](std::span<const simulation::FunFrontProjectileWorld::Shot> shots) {
            drive.visuals.projectile_shots.clear();
            for (const auto &shot : shots) drive.visuals.projectile_shots.push_back(shot);
        };
    callbacks.on_fun_combat_cues = [this](std::span<const simulation::CombatCueEvent> events) {
        viewer.sound.play_cues(events);
    };
    callbacks.on_fun_jumpjet = [this](const simulation::OriginalVehicleState &state) {
        viewer.sound.play_sound(
            audio::SoundId::jumpjet, state.tick ? state.tick - 1U : 0U, std::nullopt,
            std::array{static_cast<float>(state.pos_x), static_cast<float>(state.pos_y)});
    };
    callbacks.on_fun_empty_weapon = [this](const simulation::OriginalVehicleState &state) {
        viewer.sound.play_sound(
            audio::SoundId::empty_weapon, drive.fun_audio_tick, std::nullopt,
            std::array{static_cast<float>(state.pos_x), static_cast<float>(state.pos_y)});
    };
    callbacks.on_fun_rear_mines = [this](const simulation::FunRearMineWorld &world,
                                         const simulation::FunRearMineWorld::Update &update,
                                         const simulation::OriginalVehicleState &car) {
        drive.visuals.rear_mines = world.mines();
        // The race tick of this pass, the base the staged flag cue uses (state.tick - 1).
        // on_fun_session sets it only at reset, so it was stale for every later cue.
        drive.fun_audio_tick = car.tick ? car.tick - 1U : 0U;
        if (viewer.grid_session)
            return; // RaceDrivers emits every placement in driver order.
        const std::optional<std::int32_t> placed_definition =
            update.mine_created && !world.mines().empty()
                ? std::optional<std::int32_t>(world.mines().back().definition)
                : std::nullopt;
        simulation::CombatCueLog rear_cues;
        simulation::emit_rear_cues(
            &rear_cues, update, placed_definition,
            std::array{static_cast<float>(car.pos_x), static_cast<float>(car.pos_y)},
            drive.fun_audio_tick);
        viewer.sound.play_cues(rear_cues.events());
    };
}

} // namespace mcr::app::race
