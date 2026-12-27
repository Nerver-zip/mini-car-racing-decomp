#pragma once

#include "mcr/app/championship_input.hpp"
#include "mcr/app/enhancements.hpp"
#include "mcr/app/review_telemetry.hpp"

#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/fun_drivers.hpp"
#include "mcr/simulation/fun_emp_impact_effects.hpp"
#include "mcr/simulation/fun_flag_world.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_gameplay_rng.hpp"
#include "mcr/simulation/fun_laser_impact_effects.hpp"
#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/fun_participant_combat.hpp"
#include "mcr/simulation/fun_projectile_impact_effects.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/fun_refill_world.hpp"
#include "mcr/simulation/original_vehicle_replay.hpp"
#include "mcr/simulation/race_driver.hpp"
#include "mcr/simulation/time_trial_session.hpp"
#include <array>

#include <SDL3/SDL.h>

#include <filesystem>
#include <functional>
#include <optional>
#include <vector>

namespace mcr::platform {
class SdlGamepads;
}

namespace mcr::app {

class LapClock;
class RaceStats;
class ShortcutWarnings;

enum class NativeDrivePauseChoice {
    resume,
    restart,
    cancel_race,
    window_closed,
};

enum class NativeOriginalDriveLoopExit {
    window_closed,
    race_cancelled,
    race_finished,
};

enum class NativeDriveFinishChoice {
    race_again,
    leave,
    window_closed,
};

struct NativeDriveFinishResult {
    NativeDriveFinishChoice choice{NativeDriveFinishChoice::leave};
    // Course record that applies to the next attempt.
    std::optional<std::int32_t> best_record_ticks;
};

struct OriginalVehicleDriveContext {
    simulation::OriginalVehicleReplayIdentity identity{};
    simulation::OriginalVehicleState initial_state{};
    simulation::OriginalVehicleParameters parameters{};
    simulation::CourseCollisionWorld collision_world{};
};

struct NativeOriginalDriveLoopCallbacks {
    // Called once after each completed fixed step, including replay playback.
    // Renderer-side persistence uses this to consume skid emissions without
    // depending on display-frame cadence.
    std::function<void(const simulation::OriginalVehicleState&,
                       simulation::SkidMarkPool&)> on_step;
    // A LAN guest is about to draw a guess. Move what follows the picture,
    // such as the sound listener. Nothing the race reads may change here:
    // the skid marks draw from its random stream and age in on_step.
    std::function<void(const simulation::OriginalVehicleState&)> on_guess;
    std::function<void(const simulation::OriginalVehicleState&,
                       const simulation::SkidMarkPool&,
                       const simulation::OriginalSmokePool&)> update_scene;
    std::function<void(const simulation::OriginalVehicleState&,
                       const simulation::SkidMarkPool&)> render;
    // Trace runs pass false so callers can reject course/model changes before
    // mutating their renderer context. Interactive runs may return a new one.
    // Time Trial only: called with the session before the first frame and after
    // every completed step so renderers can mirror lamp/HUD state.
    std::function<void(const simulation::TimeTrialSession&)> on_session;
    // QA only: replaces the driver's input before a tick.
    std::function<void(simulation::OriginalVehicleInput&, const simulation::OriginalVehicleState&,
                       const simulation::TimeTrialSession*)> on_input;
    std::function<void(const simulation::FunModeSession&)> on_fun_session;
    std::function<void(const simulation::RaceDrivers&)> on_versus;
    std::function<void(const simulation::FunDrivers &)> on_arena;
    simulation::RaceDrivers::SkidEmitter on_versus_skid;
    std::function<void(const simulation::RaceDrivers&)> on_versus_finish;
    // The window was closed during the race. It has no result, but a driver
    // may already be through.
    std::function<void(const simulation::RaceDrivers&)> on_versus_closed;
    std::function<void(simulation::FunScoreEvent, std::uint64_t)> on_fun_score_event;
    std::function<void(const simulation::FunFlagWorld&)> on_fun_world;
    std::function<void(const simulation::FunRefillWorld&, const simulation::FunRefillState&,
                       const simulation::FunRefillWorld::Collected&,
                       std::span<const simulation::FunRefillPlacement>)> on_fun_refill;
    // Refresh render state after another object allocation evicts a pickup.
    std::function<void(const simulation::FunRefillWorld&)> on_fun_refill_objects;
    std::function<void(std::span<const simulation::FunFrontProjectileWorld::Shot>)> on_fun_projectiles;
    // QA-only first controlled target, for an optional native visual fixture.
    std::function<void(const simulation::OriginalVehicleState&)> on_fun_qa_target;
    // Hits made by the shots of hosted extra participants (index into
    // options.extra_front_participants). Called after each step that produced
    // hits; never called in a default session (no hosted participants).
    std::function<void(std::size_t, std::span<const simulation::FunFrontProjectileWorld::Hit>)>
        on_extra_front_hits;
    std::function<void(std::span<const simulation::FunFrontProjectileWorld::Hit>)> on_fun_projectile_hits;
    std::function<void(std::span<const simulation::FunLaserImpactVisual>)> on_fun_laser_impacts;
    std::function<void(std::span<const simulation::FunEmpImpactVisual>)> on_fun_emp_impacts;
    std::function<void(const simulation::FunRearMineWorld&, const simulation::FunRearMineWorld::Update&,
                       const simulation::OriginalVehicleState&)> on_fun_rear_mines;
    // Front-fire, ordered projectile impact/sweep, and destruction cues from the Fun drive path
    // (MCR-13). Null consumers record nothing; the drive loop only builds events when set.
    std::function<void(std::span<const simulation::CombatCueEvent>)> on_fun_combat_cues;
    std::function<void(const simulation::OriginalVehicleState&)> on_fun_jumpjet;
    std::function<void(const simulation::OriginalVehicleState&)> on_fun_empty_weapon;
    std::function<NativeDriveFinishChoice()> on_fun_finish;
    std::function<void()> on_reset;
    // QA only (MCR_QA_RACE_CAPTURE_TICKS, with a scripted input): called with
    // the scene of the requested race attempt and race tick up to date.
    std::function<void(const simulation::OriginalVehicleState&, std::uint64_t race,
                       std::uint64_t race_tick)> on_qa_capture;
    // Live review harness (strictly read-only): visual occlusion snapshot.
    std::function<std::pair<bool, std::uint8_t>()> review_occlusion;
    // Interactive Time Trial runs pause in place. The callback owns the
    // frontend pause controls and returns only after Resume, Restart or
    // Cancel race has been selected.
    std::function<NativeDrivePauseChoice()> on_pause;
    // Interactive Time Trial runs: called once the post-finish run-out has
    // elapsed, after the final frame was rendered. Owns the finish dialog.
    std::function<NativeDriveFinishResult(std::int32_t total_ticks)> on_finish;
    std::function<std::optional<OriginalVehicleDriveContext>(
        SDL_Keycode, bool context_changes_allowed)> on_key_down;
};

struct FrontendRaceRecord;

struct NativeOriginalDriveLoopOptions {
    RuntimeEnhancements runtime{};
    platform::SdlGamepads *gamepads{};
    FrontendRaceRecord *network_race{}; // borrowed for one network match
    RaceStats *stats{}; // borrowed; sees every confirmed tick once
    ShortcutWarnings *shortcuts{}; // the same, null while the feature is off
    LapClock *lap_clock{}; // the same, null except in the World Tour
    // Strictly opt-in live track review telemetry (null in normal gameplay).
    ReviewSession *review{};
    ReviewTrackMeta review_track{};
    std::vector<ReviewInputTransition> review_playback_inputs{};
    std::uint64_t review_playback_stop_ticks{};
    std::optional<std::uint64_t> review_start_sim_tick{};
    // The standalone viewer owns diagnostic shortcuts and a live title.
    // Menu races reserve the keyboard for driver bindings and pause.
    bool frontend_session{};
    std::optional<std::filesystem::path> record_trace_path;
    std::optional<std::filesystem::path> diagnostic_trace_path;
    bool collect_diagnostics{};
    std::optional<simulation::OriginalVehicleReplay> playback_replay;
    bool playback_live_clock{};
    // QA: render every replay tick so tick-targeted captures are exact instead
    // of landing on the next 30-tick render boundary.
    bool playback_render_every_tick{};
    // Opt-in Time Trial race lifecycle (countdown, false-start destruction,
    // checkpoint respawn). Cannot be combined with replay recording/playback:
    // the v1 replay validator does not model the session.
    std::optional<simulation::TimeTrialConfig> time_trial;
    std::vector<simulation::RaceDriverSetup> versus_grid;
    ChampionshipLocalInputMap championship_inputs{};
    std::array<ChampionshipDriverBindingSet, 8> championship_bindings{};
    simulation::OpponentCourseNavigation versus_navigation;
    std::uint32_t* versus_objects_rng{}; // borrowed for the life of this drive loop
    std::optional<simulation::FunModeSessionConfig> fun_session;
    std::optional<simulation::FunRefillState> fun_equipment;
    std::optional<simulation::FunFlagWorld> fun_world;
    // Extra participants the loop hosts (MCR-13): fixed-pose shooters, rear deployers
    // and targets that trade damage with the local car through the production
    // combat code. Requires a Fun session with equipment; their IDs follow the owner
    // and the QA participants (simulation::validate_extra_front_layout). Empty
    // (the default) keeps the session unchanged. See simulation::FunExtraFrontHost.
    std::vector<simulation::FunExtraFrontSpec> extra_front_participants{};
    // Opt-in car-to-car pass (MCR-13): after vehicle physics, every pair of the
    // owner, the QA fixtures and the hosted cars runs the production routine
    // (simulation::resolve_fun_vehicle_collisions). Requires a Fun session with
    // equipment, and collision inputs for the owner (fun_local_collision) and for
    // every hosted spec. Default false: the pass never runs and sessions are unchanged.
    // The owner's Ram-Booster flag is read from the initial state (fun_apply_ram_booster).
    bool fun_vehicle_collisions{};
    std::optional<simulation::FunCollisionInputs> fun_local_collision{};
    // Owned by the caller for the whole process. The drive loop seeds it only
    // on the first Fun launch and then continues the stream. Null uses a
    // loop-local state, which suits a single standalone run.
    simulation::FunGameplayRng* fun_rng{};
    // Separate original 0x470c4c stream, owned across races when supplied.
    simulation::FunCosmeticRng* fun_cosmetic_rng{};
    std::optional<simulation::FunCaptureLine> fun_capture_line;
    float fun_probe_half_extent{};
    // SDL scancodes for up, down, left and right. All zero keeps the
    // standalone arrows/WASD mapping.
    std::array<std::uint16_t, 4U> drive_scancodes{};
    std::array<std::uint16_t, 3U> fun_front_scancodes{};
    std::uint16_t fun_rear_scancode{};
    std::uint16_t fun_extra_scancode{};
    // Opt-in local keyboard participant (MCR-13). Names a live-fire hosted spec in
    // extra_front_participants with the same id, and its three front fire scancodes
    // (zero = unbound). Unset (the default) reads no second mapping and changes
    // nothing. Requires a Fun session with equipment. The hosted car is a fixed-pose
    // shooter and target: its drive and rear keys are not mapped.
    struct LocalFireParticipant {
        std::uint8_t participant_id{};
        std::array<std::uint16_t, 3U> fire_scancodes{};
    };
    std::optional<LocalFireParticipant> local_fire_participant{};
    std::int32_t fun_extra_id{-1};
    std::int32_t fun_rear_weapon_id{-1};
    std::array<std::int32_t, 3U> fun_front_weapon_ids{-1, -1, -1};
    float fun_model_half_extent{};
};

// Maps held drive controls to OriginalVehicleInput using Asphalt Duell's
// FUN_00447f50 / FUN_0040d2b0 sign convention (-1.0 left, +1.0 right).
[[nodiscard]] simulation::OriginalVehicleInput map_drive_keys_to_original_input(
    bool turn_left,
    bool turn_right,
    bool accelerate,
    bool brake_or_reverse) noexcept;

// Owns the single active OriginalVehicleState used for simulation, replay,
// checkpoints, telemetry and rendered tick capture.
[[nodiscard]] NativeOriginalDriveLoopExit run_native_original_drive_loop(
    SDL_Window* window,
    OriginalVehicleDriveContext context,
    NativeOriginalDriveLoopCallbacks callbacks,
    NativeOriginalDriveLoopOptions options = {});

} // namespace mcr::app
