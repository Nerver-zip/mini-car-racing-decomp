#pragma once

// Deterministic multi-participant combat scenario runner.
//
// Portable: no SDL, OpenGL, filesystem, clock or RNG. Every contact is
// processed by the production code the drive loop uses: step_original_vehicle
// and step_inactive_original_barriers for motion, FunFrontProjectileWorld for
// front shots (one per participant, owned by its participant index),
// FunRearMineWorld for rear objects, FunCombatAttribution for damage source,
// FunVehicleLifecycle for destruction and respawn, and FunModeSession for
// credit. The runner only sequences those calls in the drive-loop order:
//
//   respawn -> vehicle physics -> rear objects -> front shots (+ attribution)
//   -> destruction -> cluster spawns -> mode session tick -> telemetry
//
// No damage, kill or respawn is applied by the runner directly. Participants
// follow explicit per-tick scripts; the runner does not choose inputs, aim or
// navigate. Fixtures (courses, placements, scripts) belong to the caller;
// this header contains only the runtime and production defaults.
//
// Known limits: rear objects are tested for the deploying owner only (the
// rear world has no other-vehicle contact); front expiry reasons other than
// vehicle hits are reported as unclassified; projectile indices are per-tick
// pool positions, not stable IDs; there is no vehicle-to-vehicle collision.

#include "mcr/simulation/fun_combat_attribution.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_vehicle_lifecycle.hpp"
#include "mcr/simulation/original_physics.hpp"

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
};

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
    // Weapon table IDs for the three front slots (-1 disables a slot) and the
    // rear equipment ID (-1 disables rear use). Unknown IDs are rejected.
    std::array<std::int32_t, 3U> front_weapon_ids{-1, -1, -1};
    std::int32_t rear_weapon_id{-1};
    // Model half extent used for the muzzle origin. Required (> 0) when any
    // front slot is enabled; there is no fixed default.
    float muzzle_half_extent{};
    // When false the participant stays destroyed after its first destruction.
    bool respawns{true};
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
};

// Production defaults for one participant: the original-physics parameters for
// `model_index` at the default upgrade levels, full health from those
// parameters, and no weapons. Scripts, placement, equipment and the muzzle
// extent are supplied by the caller.
[[nodiscard]] CombatParticipantSpec production_participant(std::uint8_t id,
                                                           std::size_t model_index);

enum class CombatEventKind : std::uint8_t {
    respawned,       // participant re-entered play (attribution cleared)
    destroyed,       // participant went inactive this tick
    rear_charge,     // rear use consumed a charge; `count` is 1 if a mine was placed
    rear_contact,    // owner contact with own rear objects; `count` hits, `blocked` = blocked contacts
    cluster_expired, // cluster mine expired; eight fragments queued for the owner's world
};

struct CombatEvent {
    CombatEventKind kind{};
    std::uint8_t participant{};
    std::int32_t weapon_id{-1};
    // destroyed: last unblocked attacker recorded by attribution, if any.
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
    const CombatTickRecord& step();
    // Steps until `stop` returns true or `max_ticks` updates have run. Returns
    // the number of updates executed.
    std::uint64_t run_until(const std::function<bool(const CombatScenario&)>& stop,
                            std::uint64_t max_ticks);

    [[nodiscard]] std::uint64_t tick() const noexcept { return tick_; }
    [[nodiscard]] std::size_t participant_count() const noexcept { return participants_.size(); }
    [[nodiscard]] const OriginalVehicleState& car(std::uint8_t id) const;
    [[nodiscard]] const OriginalVehicleParameters& params(std::uint8_t id) const;
    [[nodiscard]] const FunRefillState& equipment(std::uint8_t id) const;
    [[nodiscard]] std::span<const FunFrontProjectileWorld::Shot> shots(std::uint8_t id) const;
    [[nodiscard]] const std::vector<FunRearMineWorld::Mine>& rear_objects(std::uint8_t id) const;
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
        FunVehicleLifecycle lifecycle;
        FunFrontProjectileWorld world;
        FunRearMineWorld rear;
        FunRearActionSampler rear_sampler;
        std::array<bool, 3U> previous_fire_held{};
        std::vector<std::array<float, 3U>> pending_clusters;
        std::vector<CombatHitSample> hits_dealt;
        std::vector<CombatHitSample> hits_received;
    };

    static std::vector<Participant> build_participants(
        const CourseCollisionWorld& course, const std::vector<CombatParticipantSpec>& specs);
    [[nodiscard]] const Participant& at(std::uint8_t id) const;
    [[nodiscard]] Participant& at(std::uint8_t id);

    const CourseCollisionWorld& course_;
    std::vector<Participant> participants_;
    FunCombatAttribution combat_;
    FunModeSession session_;
    bool keep_telemetry_;
    std::uint64_t tick_{};
    CombatTickRecord last_;
    std::vector<CombatTickRecord> telemetry_;
};

// Serializes one record as a single JSON line.
void write_combat_record_jsonl(std::ostream& out, const CombatTickRecord& record);

} // namespace mcr::simulation
