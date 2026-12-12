#pragma once

// Per-participant front-weapon combat state (MCR-13). Portable: no SDL, no
// filesystem, no clock.
//
// CombatScenario holds one FunParticipantFrontCombat per participant. The native
// drive loop holds one for the local car and uses the same trigger edge rule on
// its scripted path. FunExtraFrontHost hosts additional participants (multiplayer
// or AI in the future). Nothing here runs by default: the drive loop creates a
// host only when NativeOriginalDriveLoopOptions lists extra participants, and an
// empty list leaves the session unchanged.
//
// Hosted participants follow explicit per-update scripts (fire and rear levels,
// and an optional drive input); they never choose inputs. A hosted car without a
// drive script stays at its fixed pose. They are two-way: their
// front shots and rear objects test the local car (and the other participants
// the caller passes in) through the production FunFrontProjectileWorld and
// FunRearMineWorld contact code, and the local car's shots and rear objects test
// them. Hosted cars have the same destruction, respawn and kill-credit path as
// the owner: FunVehicleLifecycle, FunCombatAttribution and FunModeSession.
// The caller sequences the calls in drive-loop order (see step()).

#include "mcr/simulation/fun_combat_attribution.hpp"
#include "mcr/simulation/fun_destruction_effects.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_low_health_latch.hpp"
#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_refill_world.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/fun_vehicle_collision_pass.hpp"
#include "mcr/simulation/fun_vehicle_lifecycle.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation {

// Pressed edges from held levels: a trigger is pressed on the update where its
// level rises. This is the rule CombatScenario and the drive loop's scripted
// path (MCR-13 QA route) both apply.
class FunFrontTriggerEdges {
public:
    // Human actions read the last poll at +0x89c, then RVA 0xaef0
    // tests rising edges against +0x8a0. Scripts can supply latched levels.
    [[nodiscard]] std::array<bool, 3U> sample(std::uint64_t tick,
                                             const std::array<bool, 3U>& requested) const noexcept {
        return tick % 6U == 0U ? requested : previous_;
    }

    [[nodiscard]] std::array<bool, 3U> advance(const std::array<bool, 3U>& held) noexcept {
        std::array<bool, 3U> pressed{};
        for (std::size_t i = 0; i < pressed.size(); ++i) pressed[i] = held[i] && !previous_[i];
        previous_ = held;
        return pressed;
    }
    void reset() noexcept { previous_.fill(false); }
    [[nodiscard]] const std::array<bool, 3U>& previous() const noexcept { return previous_; }

private:
    std::array<bool, 3U> previous_{};
};

// One participant's front world and trigger edge state. Ammunition is owned by
// the caller: rear use and the Fun equipment share the same FunRefillState.
class FunParticipantFrontCombat {
public:
    explicit FunParticipantFrontCombat(const CourseCollisionWorld& course) : world_(course) {}

    void reset(const std::array<std::int32_t, 3U>& weapon_ids, std::uint8_t owner = 0U) {
        world_.reset(weapon_ids, owner);
        trigger_.reset();
    }

    // One 120 Hz update for scripted levels: pressed edges from `held`, then the
    // world update. Same sequence as CombatScenario's front step.
    void update_scripted(OriginalVehicleState& car, const OriginalVehicleParameters& params,
                         float muzzle_half_extent, FunRefillState& equipment,
                         const std::array<bool, 3U>& held,
                         std::span<const FunFrontProjectileWorld::Target> targets = {}) {
        const auto pressed = trigger_.advance(held);
        world_.update(car, params, muzzle_half_extent, equipment, held, pressed, targets);
    }

    [[nodiscard]] FunFrontProjectileWorld& world() noexcept { return world_; }
    [[nodiscard]] const FunFrontProjectileWorld& world() const noexcept { return world_; }
    [[nodiscard]] FunFrontTriggerEdges& trigger() noexcept { return trigger_; }
    [[nodiscard]] const FunFrontTriggerEdges& trigger() const noexcept { return trigger_; }

private:
    FunFrontProjectileWorld world_;
    FunFrontTriggerEdges trigger_;
};

// Fixture for one hosted participant. `id` must be unique and nonzero (0 is the
// local car in the drive loop). `fire_script[k]` holds the three front levels for
// the k-th hosted update; past the end the triggers are released. `rear_script[k]`
// is the rear level for the same update (sampled on the six-tick grid, as the
// local rear use is). `rear_weapon_id` is -1 for no rear item, 0..4 otherwise.
struct FunExtraFrontSpec {
    std::uint8_t id{};
    std::array<std::int32_t, 3U> front_weapon_ids{-1, -1, -1};
    float muzzle_half_extent{};
    OriginalVehicleParameters params{};
    // Initial pose, Ram-Booster source flag (fun_apply_ram_booster for a purchased
    // loadout) and health of the hosted car.
    OriginalVehicleState car{};
    FunRefillState equipment{};
    std::vector<std::array<bool, 3U>> fire_script{};
    // Live fire (MCR-13 local second participant). When true the three front levels
    // come from FunExtraFrontHost::set_live_fire() before each step(), and fire_script
    // must be empty. Default false keeps the scripted path unchanged.
    bool live_fire{};
    std::int32_t rear_weapon_id{-1};
    std::vector<bool> rear_script{};
    // Scripted drive input per update (MCR-13). Empty keeps the car fixed-pose, as
    // before. Non-empty: the car runs the original vehicle physics with these inputs
    // (neutral after the end of the script), through FunExtraFrontHost::step_vehicle_motion
    // and step_vehicle_contact (the loop runs the car-to-car pass between them).
    std::vector<OriginalVehicleInput> drive_script{};
    // Collision body inputs for the car-to-car pass. Required when the drive loop
    // runs that pass; the pass rejects a member without them.
    std::optional<FunCollisionInputs> collision{};
};

// Checks hosted ids against the session layout used by the drive loop: the local
// car is participant 0, the QA stationary participants (if any) are 1..qa_count,
// and the hosted participants must fill qa_count + 1 .. participants - 1 exactly.
// Throws std::invalid_argument on any other layout.
void validate_extra_front_layout(std::span<const FunExtraFrontSpec> specs,
                                 std::size_t qa_count, std::size_t participants);

// Hosts the participants of extra specs. Each update steps the hosted triggers and
// worlds in spec order; a hosted shot's targets are the caller's external targets
// followed by the other hosted cars that are active.
class FunExtraFrontHost {
public:
    // Throws std::invalid_argument on duplicate or zero ids, unknown front or rear
    // weapon ids, or a shooter without a muzzle extent.
    FunExtraFrontHost(const CourseCollisionWorld& course, std::vector<FunExtraFrontSpec> specs);
    FunExtraFrontHost(const FunExtraFrontHost&) = delete;
    FunExtraFrontHost& operator=(const FunExtraFrontHost&) = delete;
    FunExtraFrontHost(FunExtraFrontHost&&) = delete;
    FunExtraFrontHost& operator=(FunExtraFrontHost&&) = delete;

    [[nodiscard]] std::size_t size() const noexcept { return hosted_.size(); }
    [[nodiscard]] bool empty() const noexcept { return hosted_.empty(); }
    [[nodiscard]] bool hosts(std::uint8_t id) const noexcept;
    [[nodiscard]] std::uint64_t updates() const noexcept { return updates_; }
    // When false, scripted fire and rear levels are read as released (the owner's
    // controls are locked after the session finishes). Shots in flight still move.
    void set_inputs_enabled(bool enabled) noexcept { inputs_enabled_ = enabled; }
    // Front levels for the next step() of a live-fire spec (index in spec order).
    // Throws std::invalid_argument when the index is not a live-fire spec. Released
    // while inputs are disabled, as scripted levels are.
    void set_live_fire(std::size_t index, const std::array<bool, 3U>& held);
    [[nodiscard]] bool is_live_fire(std::size_t index) const;

    // Respawn before physics, as FunVehicleLifecycle::pre_step does for the owner.
    // A respawned participant starts with a clean attribution record. Returns the
    // number of hosted participants respawned by this call.
    std::size_t pre_step(FunCombatAttribution& combat);

    // Vehicle physics for hosted cars that have a drive script, one update per call,
    // in two halves split around the car-to-car pass (the Original order, as in
    // CombatScenario): step_vehicle_motion() for every scripted car, then the pair
    // pass, then step_vehicle_contact() for the same cars (ground, barrier and object
    // pass, or the inactive barrier pass for a scripted car that is down). Cars without
    // a script are not stepped. Throws std::runtime_error when the physics rejects a step.
    void step_vehicle_motion();
    // Alternative to the two manual halves for the shared runtime update.
    void append_vehicle_updates(std::vector<FunVehicleUpdate>& out);
    void step_vehicle_contact();
    // Both halves with no pass in between (used when the car-to-car pass is off).
    void step_vehicles();

    // Appends a collision member for every hosted car (spec order). A car without
    // collision inputs gets empty inputs, which resolve_fun_vehicle_collisions rejects.
    void append_collision_members(std::vector<FunCollisionMember>& out);

    // Appends a mutable target for every active hosted car (ascending spec order),
    // so the caller's projectile world can hit them.
    void append_targets(std::vector<FunFrontProjectileWorld::Target>& out);

    // Rear deployments of the hosted participants, in spec order, placed into the
    // caller's shared object pool. The caller then runs one contact pass over
    // append_rear_targets(). Charges and creations are OR-ed into `update`.
    void deploy_rear(FunRearMineWorld& rear, FunRearMineWorld::Update& update);
    // One rear-contact target per hosted car (all cars, as the owner's pass does).
    void append_rear_targets(std::vector<RearContactTarget>& out);
    void append_refill_targets(std::vector<FunRefillWorld::Target>& out);

    // Queues cluster fragments for a hosted deployer. They spawn after that
    // participant's own front update in the next step(). Returns false when the
    // deployer is not hosted (the caller then spawns for the local car).
    [[nodiscard]] bool queue_cluster(std::uint8_t deployer, const std::array<float, 3U>& position);
    // After the object pass, add fragments immediately so they first move on
    // the next projectile update, as in FUN_004201b0.
    [[nodiscard]] bool spawn_cluster_after_update(std::uint8_t deployer,
                                                  const std::array<float, 3U>& position);

    // The runtime supplies the local manager. Append in participant order,
    // retaining each driver's independent edge detector and muzzle history.
    void launch_into(FunFrontProjectileWorld& manager, OriginalSmokePool* smoke);

    // Isolated fixture API. One 120 Hz front update for every hosted shooter. `external_targets` are the
    // caller's other participants (the local car and fixtures); they are tested
    // before the hosted cars. Queued cluster fragments spawn after each update.
    void step(std::span<const FunFrontProjectileWorld::Target> external_targets = {});

    // Destruction after the hits of this update were observed, as the owner's
    // lifecycle post_step and destroyed pass. Returns the number destroyed. With
    // `cosmetic_rng` and `impact_effects` each destroyed hosted car runs the burst and
    // explosion (run_fun_destroyed_pass); `coordinator_tick` is the coordinator tick index.
    std::size_t post_step(FunModeSession& session, FunCombatAttribution& combat,
                          std::uint32_t* cosmetic_rng = nullptr,
                          std::uint64_t coordinator_tick = 0U,
                          FunProjectileImpactEffects* impact_effects = nullptr);

    [[nodiscard]] const FunExtraFrontSpec& spec(std::size_t index) const;
    [[nodiscard]] const OriginalVehicleState& car(std::size_t index) const;
    [[nodiscard]] const FunRefillState& equipment(std::size_t index) const;
    [[nodiscard]] const FunParticipantFrontCombat& front(std::size_t index) const;
    [[nodiscard]] std::span<const FunFrontProjectileWorld::Hit> hits(std::size_t index) const;
    [[nodiscard]] std::span<const FunProjectileExpiryEvent> expired(std::size_t index) const;

private:
    struct Hosted {
        Hosted(const CourseCollisionWorld& course, FunExtraFrontSpec source);
        FunExtraFrontSpec spec;
        OriginalVehicleState car;
        FunRefillState equipment;
        FunVehicleLifecycle lifecycle;
        FunLowHealthLatch low_health;
        FunParticipantFrontCombat front;
        FunRearActionSampler rear_sampler;
        std::vector<std::array<float, 3U>> pending_clusters;
        // Render anchor stored at the end of the previous post_step (run_fun_destroyed_pass).
        std::optional<std::array<double, 3U>> render_anchor{};
        std::array<bool, 3U> live_held{};
        // What step_vehicle_motion() did this update, for step_vehicle_contact().
        enum class VehiclePhase : std::uint8_t { none, stepped, inactive };
        VehiclePhase vehicle_phase{VehiclePhase::none};
    };

    [[nodiscard]] std::array<bool, 3U> fire_input(const Hosted& shooter) const;
    const CourseCollisionWorld& course_;
    std::vector<Hosted> hosted_;
    std::uint64_t updates_{};
    std::uint64_t vehicle_updates_{};
    bool inputs_enabled_{true};
};

} // namespace mcr::simulation
