#pragma once

// Deterministic multi-participant combat scenario runner.
//
// Portable: no SDL, OpenGL, filesystem or wall clock. Every contact is
// processed by the production code the drive loop uses: step_original_vehicle
// and step_inactive_original_barriers for motion, FunFrontProjectileWorld for
// one global front pool with independent owner triggers,
// FunRearMineWorld for rear objects (one shared pool; every active participant
// is tested for contact), FunCombatAttribution for damage source,
// FunVehicleLifecycle for destruction and respawn, and FunModeSession for
// credit. The runner only sequences those calls in the drive-loop order:
//
//   respawn -> vehicle physics -> [car-to-car collision, opt-in]
//   -> rear deployments -> front shots (+ attribution) -> rear object pass
//   -> cluster spawns -> destruction -> mode session tick -> telemetry
//
// No damage, kill or respawn is applied by the runner directly. Participants
// follow explicit per-tick scripts; the runner does not choose inputs, aim or
// navigate. Fixtures (courses, placements, scripts) belong to the caller;
// this header contains only the runtime and production defaults.
//
// Known limits: front expiry reasons are reported per shot (ground, edge,
// lifetime, other) through FunFrontProjectileWorld::expired(); selected terrain,
// rear contact and collision cues are emitted only when a sink is set
// (set_cue_sink); projectile indices are per-tick pool positions, not stable
// IDs; the car-to-car collision is not bit-exact (x87 approximation), and the Ram-Booster flag and collision body
// inputs are caller-provided because the native race does not yet supply them.

#include "mcr/simulation/fun_combat_attribution.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_low_health_latch.hpp"
#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/fun_participant_combat.hpp"
#include "mcr/simulation/fun_projectile_impact_effects.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_vehicle_lifecycle.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/vehicle_collision.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation {

// The projectile hit mask and the per-slot attribution arrays are 8 wide, and
// FunModeSession indexes its combat matrix by participant. Ids must therefore
// be exactly {0, ..., n-1} with n <= 8.
inline constexpr std::size_t combat_scenario_max_participants = 8U;

// One 120 Hz tick of scripted input. Front levels are sampled as held; pressed
// edges are derived the same way the drive loop derives them (held and not held
// on the previous tick). The rear level is sampled on the six-tick grid by
// FunRearActionSampler, as in the drive loop.
struct CombatScriptInput {
    OriginalVehicleInput vehicle{};
    std::array<bool, 3U> fire_held{};
    bool rear_held{};
    // Extra action key (Jumpjets or Nitro, the garage extra slot). Sampled like the
    // rear key; applied only to a participant with extra_id >= 0 (MCR-13 round 14).
    bool extra_held{};
    // Grid scripts carry raw requests. Prepared tests supply already
    // sampled levels at the original trigger boundary.
    bool raw_front_input{};
};

// The model-derived collision ellipse of one participant, as the race viewer
// sets it with apply_original_model_collision_ellipse: `bounding_radius` is the
// car record's +0x7e0, `aspect_scale` (+0x7e4) the longitudinal stretch and
// `wheel_radius` (+0x7e8) the wheel-spin radius. It drives both the owner-contact
// predicate (FUN_0040a680) and the barrier ellipse. The fixed 0.135/1.5 defaults
// of OriginalVehicleParameters are not used by the scenario.
struct CombatCollisionEllipse {
    float bounding_radius{};
    float aspect_scale{};
    float wheel_radius{};
    // The model's contact anchors (original_model_contact_anchors), set by
    // combat_collision_ellipse. The steering path reads the wheelbase
    // (field_7d0 - field_7cc, FUN_00408590 0x408b39) and the wheel anchors from
    // them. When absent (hand-built ellipses) the fixed axle-offset fallback
    // applies. The race viewer binds the same anchors, so omitting them here
    // (fallback wheelbase 0.4 against the model's 0.195) halved the yaw rate on
    // steered turns.
    std::optional<OriginalVehicleContactAnchors> contact_anchors{};
};

// Ellipse of `model` through the same routine the race viewer uses. Empty when
// the model has no recoverable ellipse (the routine rejects it).
[[nodiscard]] std::optional<CombatCollisionEllipse> combat_collision_ellipse(
    const formats::AsphaltDuellMeshPayloadView& model) noexcept;

// Initial condition of one participant. Pose, velocity, health and contact
// state live in `initial`; protection charges and ammunition in `equipment`
// (the caller sets remaining values, e.g. via refill_fun_equipment).
struct CombatParticipantSpec {
    std::uint8_t id{};
    std::size_t model_index{};
    int engine_upgrade_level{2};
    int tire_upgrade_level{2};
    int armor_upgrade_level{0};
    OriginalVehicleState initial{};
    FunRefillState equipment{};
    // Required. Set by production_participant(id, model_index, model) or by the
    // caller from combat_collision_ellipse(). Construction throws when absent.
    std::optional<CombatCollisionEllipse> collision_ellipse{};
    // Weapon table IDs for the three front slots (-1 disables a slot) and the
    // rear equipment ID (-1 disables rear use). Unknown IDs are rejected.
    std::array<std::int32_t, 3U> front_weapon_ids{-1, -1, -1};
    std::int32_t rear_weapon_id{-1};
    // Extra action: 0 Jumpjets, 1 Nitro (fun_extra.hpp); -1 disables it. The charge is
    // equipment.extra_remaining (the garage level, no multiplier).
    std::int32_t extra_id{-1};
    // Model half extent used for the muzzle origin. Required (> 0) when any
    // front slot is enabled; there is no fixed default.
    float muzzle_half_extent{};
    // When false the participant stays destroyed after its first destruction.
    bool respawns{true};
    // MCR-13 Ram-Booster source flag (+0xb08). Copied into the vehicle state
    // (OriginalVehicleState::fun_ram_booster_source) at construction, and read
    // only by the collision routine. Fun loadouts supply it via
    // fun_apply_ram_booster; the native race has no other writer
    // (MCR-13-CAR-COLLISION-RAM-BOOSTER.md, open unknown 1).
    bool ram_booster{false};
    // Collision body inputs, required when CombatScenarioConfig::vehicle_collisions
    // is set. `collision_extents` are the signed box offsets stored at +0x800..+0x80c
    // in the order {lateral min, lateral max, longitudinal min, longitudinal max}
    // (VehicleCollisionBody::extents); each axis needs min < max. `collision_mass`
    // is the nominal mass +0xaa8 (name inferred). Neither is derived natively.
    std::array<float, 4U> collision_extents{};
    float collision_mass{};
    // One entry per tick from tick 0. Ticks past the end are neutral input.
    std::vector<CombatScriptInput> script{};
};

struct CombatScenarioConfig {
    std::vector<CombatParticipantSpec> participants{};
    // `participants` is overwritten with the participant count on construction.
    FunModeSessionConfig session{};
    // When false, per-tick records are still returned by step() but are not
    // retained for telemetry output.
    bool keep_telemetry{true};
    // Opt-in pairwise car-to-car collision (FUN_0040d9b0), default off so
    // existing scenarios are unchanged. Requires collision inputs on every
    // participant.
    bool vehicle_collisions{false};
    // Probe-only (QA replay): the car-to-car step runs only for ticks >= this value.
    // Lets a replay start every car at its prepared pose and enable the step at the
    // tick where the original resolves the contact. Default 0 runs the step every tick.
    std::uint64_t vehicle_collision_first_tick{0};
};

// Production defaults for one participant: the original-physics parameters for
// `model_index` at the default upgrade levels, full health from those
// parameters, the collision ellipse of `model` (the payload of that model index),
// and no weapons. Scripts, placement, equipment and the muzzle extent are
// supplied by the caller. Throws std::invalid_argument when the model has no
// recoverable ellipse.
[[nodiscard]] CombatParticipantSpec production_participant(
    std::uint8_t id, std::size_t model_index, const formats::AsphaltDuellMeshPayloadView& model);

enum class CombatEventKind : std::uint8_t {
    respawned,       // participant re-entered play (attribution cleared)
    destroyed,       // participant went inactive this tick
    rear_charge,     // rear use consumed a charge; `count` is 1 if a mine was placed
    rear_contact,    // owner contact with own rear objects; `count` hits, `blocked` = blocked contacts
    cluster_expired, // cluster mine expired; eight fragments queued for the owner's world
    // Appended in MCR-13: the same object pass against another participant.
    // `participant` is the touched vehicle, `source` the deployer.
    rear_contact_other,
    // One collision damage request (FUN_0040ef00 from FUN_0040d9b0): `participant`
    // is the victim, `source` the other car, `count` the amount, `blocked` 1 when
    // protection consumed the request.
    vehicle_collision,
    // The contact phase identifies the collector, definition and original slot.
    pickup,
};

struct CombatEvent {
    CombatEventKind kind{};
    std::uint8_t participant{};
    std::int32_t weapon_id{-1};
    // destroyed: last unblocked attacker recorded by attribution, if any.
    // rear_contact_other / vehicle_collision: the deployer or other car.
    std::optional<std::uint8_t> source{};
    // destroyed: elimination was credited to `source` in the session.
    bool credited{};
    std::uint32_t count{};
    std::uint32_t blocked{};
};

struct CombatHitSample {
    std::uint64_t tick{};
    std::uint8_t attacker{};
    std::uint8_t victim{};
    std::int32_t weapon_id{-1};
    bool blocked{};
    bool crossed_death_threshold{};
    // Weapon-table damage, or -1 when the ID has no front-table row (cluster
    // fragments, ID 9). The applied change is victim_health_after relative to
    // the previous sample of the same victim.
    std::int32_t nominal_damage{-1};
    std::array<float, 2U> position{};
    std::array<double, 2U> victim_position{};
    std::int32_t victim_health_after{};
    std::uint8_t victim_protection_after{};
};

struct CombatProjectileSample {
    std::uint8_t owner{};
    std::int32_t weapon_id{-1};
    // Index within the owner's pool at this tick. Pool compaction reorders
    // records, so this is not a stable projectile identity.
    std::size_t pool_index{};
    std::array<float, 3U> position{};
    std::array<float, 3U> direction{};
    float speed{};
    float acceleration{};
    std::int16_t lifetime{};
    std::int8_t layer{};
    float ground_height{};
    std::uint8_t hit_mask{};
    bool homing{};
    bool follows_ground{};
};

struct CombatShooterSample {
    std::uint8_t participant{};
    // Bit i set when front slot i fired this tick (ammunition decreased).
    std::uint8_t fired_mask{};
    std::array<std::uint32_t, 3U> ammo_remaining{};
    std::size_t live_before{};
    std::size_t spawned{};
    std::size_t live_after{};
    // Removals by vehicle hit are exact: a hit by a weapon whose row sets
    // removes_after_vehicle_hit. Everything else removed is counted as
    // unclassified; the front world does not report expiry reasons.
    std::size_t expired_vehicle_hit{};
    std::size_t expired_unclassified{};
};

struct CombatParticipantSample {
    std::uint8_t id{};
    bool active{};
    std::int32_t health{};
    std::int32_t max_health{};
    std::uint8_t protection{};
    std::uint32_t emp_mask{};
    std::int32_t respawn_timer{};
    std::array<double, 3U> position{};
    std::array<double, 3U> velocity{};
    std::array<double, 2U> forward{};
    std::int32_t face_id{};
    std::uint8_t contact_state{};
};

// Everything observed during one update, in drive-loop order.
struct CombatTickRecord {
    std::uint64_t tick{};
    std::vector<CombatParticipantSample> participants;
    std::vector<CombatShooterSample> shooters;
    std::vector<CombatProjectileSample> projectiles;
    std::vector<CombatHitSample> hits;
    std::vector<CombatEvent> events;
};

class CombatCueLog;

class CombatScenario {
public:
    // The course must outlive the scenario. Throws std::invalid_argument on
    // invalid ids, unknown weapon IDs or a missing muzzle extent.
    CombatScenario(const CourseCollisionWorld& course, CombatScenarioConfig config);
    CombatScenario(const CombatScenario&) = delete;
    CombatScenario& operator=(const CombatScenario&) = delete;
    CombatScenario(CombatScenario&&) = delete;
    CombatScenario& operator=(CombatScenario&&) = delete;

    // Advances one 120 Hz update and returns its record. The reference is valid
    // until the next call to step() or run_until().
    const CombatTickRecord& step(FunVehicleObserver observer = nullptr, void* context = nullptr);
    // Steps until `stop` returns true or `max_ticks` updates have run. Returns
    // the number of updates executed.
    std::uint64_t run_until(const std::function<bool(const CombatScenario&)>& stop,
                            std::uint64_t max_ticks);

    // Probe-only (MCR-13 armor and second-round pilots): sets the remaining rounds of one
    // front slot of participant `id` before the next step(), as the shim's
    // FUN_PREPARE_FRONT_TICK write does at a race tick. Not a gameplay path.
    void probe_set_front_remaining(std::uint8_t id, std::size_t slot, std::uint32_t remaining);
    // Probe-only (MCR-13 follower pilots, FUN_PAIR_POSE_AT): sets the grounded pose and planar
    // velocity of participant `id` before the next step(), so the update of that tick integrates
    // from the posed state. `heading` is the yaw in radians (forward = (cos, sin), as the original
    // stores it); z is the ground height; vel_z is zeroed. Other state (health, equipment, smoothed
    // controls, contact flags) is left as it was. Not a gameplay path.
    void probe_set_car_pose(std::uint8_t id, double x, double y, double z, double heading,
                            double vx, double vy);
    // QA-only: mirror a position-only shim write without resetting velocity or ground state.
    void probe_set_car_position(std::uint8_t id, double x, double y, double z);

    // QA-only: prepare the simultaneous EMP sweep fixture for one participant.
    bool probe_prepare_emp_sweep(std::uint8_t id);
    bool probe_prepare_mixed_impact(std::uint8_t id);
    bool probe_set_missile_position(std::uint8_t id, float x, float y, float z);
    void probe_set_health(std::uint8_t id, std::int32_t health);
    void probe_set_deathmatch_point(std::uint8_t id);
    // Opt-in world setup for independent runs. The course and RNGs must outlive the scenario.
    void initialize_objects(CourseCollisionWorld& course, FunGameplayRng& gameplay, FunCosmeticRng& cosmetic,
                            PickupObserver observer = {}, FunCosmeticObserver cosmetics = {});
    [[nodiscard]] const FunObjectClock& object_clock() noexcept { return rear_.object_clock(); }
    void probe_set_pickups(std::vector<FunInitialPickup> pickups);
    void probe_set_protection(std::uint8_t id, std::uint8_t remaining);

    // Opt-in sound sink (MCR-13). When set, each step appends the terrain impact events of
    // that tick's expired front shots in projectile/sweep order to `log`. The caller owns
    // the log, clears it when it has consumed the events, and plays each event with
    // audio::terrain_impact_sound_for_expiry. A null sink (the default) records nothing.
    void set_cue_sink(CombatCueLog* log) noexcept { cue_sink_ = log; }
    // Optional shared cosmetic draws for rear frames, projectile sounds and
    // low-health effects. Both pointers are caller-owned; a null RNG leaves
    // the rear world on its local fallback stream.
    void set_cosmetic_trace(std::uint32_t* rng, CombatCueLog* projectile_log) noexcept {
        cosmetic_rng_ = rng;
        rear_.set_cosmetic_rng(rng, cosmetic_observer_);
        projectile_sound_sink_ = projectile_log;
    }

    [[nodiscard]] std::uint64_t tick() const noexcept { return tick_; }
    [[nodiscard]] std::size_t participant_count() const noexcept { return participants_.size(); }
    [[nodiscard]] const OriginalVehicleState& car(std::uint8_t id) const;
    [[nodiscard]] const CombatParticipantSpec& participant_spec(std::uint8_t id) const { return at(id).spec; }
    [[nodiscard]] const OriginalVehicleParameters& params(std::uint8_t id) const;
    [[nodiscard]] const FunRefillState& equipment(std::uint8_t id) const;
    [[nodiscard]] std::uint32_t sampled_buttons(std::uint8_t id) const;
    // Original +0xa14 low-health latch (set below 30 health, cleared by Armor Up
    // or reactivation). State only: no gameplay effect in the original.
    [[nodiscard]] bool low_health_latched(std::uint8_t id) const;
    [[nodiscard]] std::span<const FunFrontProjectileWorld::Shot> shots(std::uint8_t id) const;
    void record_projectile_motion(bool enabled) noexcept {
        participants_.front().front.world().record_motion(enabled);
    }
    [[nodiscard]] std::span<const FunFrontProjectileWorld::Predicate> projectile_predicates() const noexcept {
        return participants_.front().front.world().predicates();
    }
    [[nodiscard]] std::span<const FunFrontProjectileWorld::MotionStep> projectile_motion() const noexcept {
        return participants_.front().front.world().motion_steps();
    }
    // The manager sequence before any grouping for legacy per-owner consumers.
    [[nodiscard]] std::span<const FunFrontProjectileWorld::Shot> global_shots() const noexcept {
        return participants_.front().front.world().shots();
    }
    // Per-update projectile impact and sweep requests, before sound-key routing.
    [[nodiscard]] std::span<const FunProjectileCueRequest> projectile_cue_requests(std::uint8_t id) const;
    // Accepted-hit and terrain impact effects of all participants (one shared list, as in
    // the Original effect pool; see fun_projectile_impact_effects.hpp).
    [[nodiscard]] std::span<const FunProjectileImpactEffect> projectile_impact_effects() const noexcept;
    // Live rear objects deployed by `id` (the pool is shared by all participants).
    [[nodiscard]] std::vector<FunRearMineWorld::Mine> rear_objects(std::uint8_t id) const;
    // Every live rear object in the shared pool, any deployer.
    [[nodiscard]] const std::vector<FunRearMineWorld::Mine>& all_rear_objects() const noexcept {
        return rear_.mines();
    }
    [[nodiscard]] const std::vector<CombatHitSample>& hits_dealt(std::uint8_t id) const;
    [[nodiscard]] const std::vector<CombatHitSample>& hits_received(std::uint8_t id) const;
    [[nodiscard]] const FunModeSession& session() const noexcept { return session_; }
    [[nodiscard]] const FunCombatAttribution& attribution() const noexcept { return combat_; }
    [[nodiscard]] std::span<const CombatTickRecord> telemetry() const noexcept { return telemetry_; }

    // One JSON object per tick, one line each (schema "mcr.combat_scenario.v1").
    // Output depends only on the scenario inputs, so it can be diffed directly.
    void write_telemetry_jsonl(std::ostream& out) const;

private:
    struct Participant {
        Participant(const CombatParticipantSpec& spec, const CourseCollisionWorld& course);
        CombatParticipantSpec spec;
        OriginalVehicleParameters params;
        OriginalVehicleState car;
        FunRefillState equipment;
        FunLowHealthLatch low_health;
        FunVehicleLifecycle lifecycle;
        FunParticipantFrontCombat front;
        std::vector<FunFrontProjectileWorld::Shot> owned_shots;
        std::vector<FunProjectileCueRequest> owned_cues;
        FunRearActionSampler rear_sampler;
        FunRearActionSampler extra_sampler;
        std::vector<CombatHitSample> hits_dealt;
        std::vector<CombatHitSample> hits_received;
        // Render anchor published at the end of the last tick (see fun_render_anchor).
        std::optional<std::array<double, 3U>> render_anchor;
    };

    static std::vector<Participant> build_participants(
        const CourseCollisionWorld& course, const std::vector<CombatParticipantSpec>& specs,
        bool vehicle_collisions);
    [[nodiscard]] const Participant& at(std::uint8_t id) const;
    [[nodiscard]] Participant& at(std::uint8_t id);
    const CourseCollisionWorld& course_;
    std::vector<Participant> participants_;
    std::vector<FunVehicleUpdate> vehicle_updates_;
    FunRearMineWorld rear_;
    std::optional<FunRefillWorld> pickups_;
    std::optional<FunFlagWorld> objective_;
    void update_objective(bool stage);
    [[nodiscard]] std::vector<formats::AsphaltDuellCoursePoint> car_positions() const;
    FunCourseObjectRegistry course_objects_;
    CourseCollisionWorld* object_course_{};
    FunGameplayRng* gameplay_{};
    PickupObserver pickup_observer_{};
    FunCosmeticObserver cosmetic_observer_{};
    FunCombatAttribution combat_;
    FunProjectileImpactEffects impact_effects_;
    FunModeSession session_;
    bool keep_telemetry_;
    bool vehicle_collisions_;
    std::uint64_t vehicle_collision_first_tick_{};
    std::uint64_t tick_{};
    CombatCueLog* cue_sink_{nullptr};
    std::uint32_t* cosmetic_rng_{nullptr};
    // Used when no shared cosmetic state is set (the destruction burst still draws).
    std::uint32_t local_cosmetic_rng_{};
    CombatCueLog* projectile_sound_sink_{nullptr};
    CombatTickRecord last_;
    std::vector<CombatTickRecord> telemetry_;
};

// Serializes one record as a single JSON line.
void write_combat_record_jsonl(std::ostream& out, const CombatTickRecord& record);

} // namespace mcr::simulation
