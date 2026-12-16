#pragma once

#include "runtime.hpp"

#include "mcr/simulation/fun_combat_attribution.hpp"
#include "mcr/simulation/fun_course_objects.hpp"
#include "mcr/simulation/fun_destruction_effects.hpp"
#include "mcr/simulation/fun_extra.hpp"
#include "mcr/simulation/fun_qa_stationary_participants.hpp"
#include "mcr/simulation/fun_vehicle_lifecycle.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::app::drive {

// The local human is participant 0 in every Fun structure: projectile owner,
// rear deployer, attribution source, lifecycle and refill. Fixtures use 1..7.
inline constexpr std::uint8_t kLocalParticipant = 0U;

// Own the Fun worlds together. The flag borrows the shared object clock
// until the lease detaches it, including on exceptions during setup.
class FunRace {
  public:
    explicit FunRace(Runtime &race);
    FunRace(const FunRace &) = delete;
    FunRace &operator=(const FunRace &) = delete;

    [[nodiscard]] bool has_front() const { return front.has_value(); }
    [[nodiscard]] bool has_rear() const { return rear_mines.has_value(); }
    [[nodiscard]] bool has_local_fire() const { return local_fire_index.has_value(); }

    void reset_controls();
    void restart();
    void prepare_fixtures();
    void apply_fixtures();
    void log_pose() const;
    bool before_step();
    void step(const simulation::OriginalVehicleInput &input, bool run_physics);
    void publish_effects(const simulation::VehicleFleet *versus);

    std::optional<simulation::FunModeSession> session;
    std::optional<simulation::FunRefillState> equipment;
    std::optional<simulation::FunQaStationaryParticipants> qa_participants;
    bool log_telemetry{};

  private:
    Runtime &race;
    const std::size_t qa_stationary_count;
    const std::uint32_t qa_rounds;
    const std::uint64_t qa_objective_teleport_tick;
    bool qa_prepared_nitro{};
    bool qa_fun_objective{};
    bool qa_fun_fatal_flag{};

    std::optional<simulation::FunVehicleLifecycle> lifecycle;
    std::optional<simulation::FunCombatAttribution> combat;
    simulation::FunObjectClock object_clock;
    // Static course objects share the pool with pickups, rear items and the flag.
    simulation::FunCourseObjectRegistry course_objects;
    struct FlagObjectClockLease {
        simulation::FunFlagWorld *world{};
        ~FlagObjectClockLease() {
            if (world) world->use_shared_object_clock(nullptr);
        }
    } flag_object_clock_lease;
    std::optional<simulation::FunRefillWorld> refill;
    // Process-level stream from the caller (or loop-local for standalone runs).
    // Only the first Fun launch seeds it; setup, restarts and mode switches
    // continue the same state, as the original's coordinator does.
    simulation::FunGameplayRng local_fun_rng;
    simulation::FunGameplayRng &gameplay_rng;
    // Render anchor of the local car at the end of the previous tick (run_fun_destroyed_pass).
    std::optional<std::array<double, 3U>> local_render_anchor;
    std::optional<simulation::FunParticipantFrontCombat> front;
    // Extra participants hosted for future multiplayer or AI (MCR-13). Created only
    // when the caller lists specs; their worlds target hosted cars, not the local car.
    std::optional<simulation::FunExtraFrontHost> extra_front;
    std::vector<simulation::FunVehicleUpdate> vehicle_updates;
    // Opt-in local keyboard participant (MCR-13): the hosted spec with the same id must
    // be live-fire. Nothing is read from the keyboard unless the caller sets it.
    std::optional<std::size_t> local_fire_index;
    std::optional<simulation::FunRearMineWorld> rear_mines;
    simulation::FunRearActionSampler rear_sampler;
    simulation::FunRearActionSampler extra_sampler;
    // Flag world vehicles are indexed by participant ID: owner first, then the
    // QA stationary participants in ID order (owner is participant 0).
    std::array<simulation::FunFlagVehicle,
               1U + simulation::FunQaStationaryParticipants::maximum_count>
        flag_buffer{};

    void prepare_hosted_players();
    void prepare_stationary_players();
    std::vector<formats::AsphaltDuellCoursePoint> refill_car_positions() const;
    void reset_fun_refill();
    std::span<const simulation::FunFlagVehicle> flag_vehicles();

    void step_vehicles(const simulation::OriginalVehicleInput &input, bool run_physics);
    void apply_extra();
    void step_rear(simulation::FunRearMineWorld::Update &rear_update);
    void step_front();
    simulation::FunRefillWorld::Collected
    resolve_pickups(simulation::FunRearMineWorld::Update &rear_update);
    void update_lifecycle();
    void finish_tick(const simulation::FunRefillWorld::Collected &collected_pickups);
};

} // namespace mcr::app::drive
