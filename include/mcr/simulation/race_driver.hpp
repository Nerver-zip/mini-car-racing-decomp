#pragma once

#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/fun_vehicle_collision_pass.hpp"
#include "mcr/simulation/fun_participant_combat.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/cpu_driver.hpp"
#include "mcr/simulation/time_trial_session.hpp"
#include "mcr/simulation/versus_results.hpp"
#include "mcr/simulation/versus_roster.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation {

// Values read by the decision routine on the observed course-0 Versus path.
// No vehicle pointers, script storage or next-tick state escape through this API.
struct RaceObservation {
    std::int32_t tick; // -1 is the coordinator initialization call
    std::uint8_t driver;
    bool refresh;
    bool active;
    double forward_x;
    std::int32_t checkpoint;
};

struct RaceCommandSource {
    virtual ~RaceCommandSource() = default;
    virtual OriginalVehicleInput command(RaceObservation observation) = 0;
};

struct RaceDriverSetup {
    OriginalVehicleState car;
    OriginalVehicleParameters parameters;
    FunCollisionInputs collision;
    TimeTrialConfig route;
    bool computer_controlled{};
    FunRefillState inventory{};
    std::optional<OriginalCpuParameters> controller{};
    std::size_t model{}, paint{};
    std::int32_t rear_id{-1}, extra_id{-1};
    std::array<std::int32_t, 3> front_ids{-1, -1, -1};
};

// The payload is borrowed only for setup. The resulting grid owns its model
// geometry, collision body, route and controller parameters.
[[nodiscard]] RaceDriverSetup make_race_driver(
    const formats::AsphaltDuellCoursePayloadView& course,
    const formats::AsphaltDuellMeshPayloadView& mesh, std::size_t slot, std::size_t model,
    std::size_t paint, std::int32_t laps, OriginalVehicleParameters parameters);

// Single local player in slot zero. Each later slot is built in draw order.
[[nodiscard]] OriginalVersusCpuRoster make_versus_roster(
    std::size_t computers, std::uint32_t money, std::uint32_t seed);

[[nodiscard]] RaceDriverSetup make_versus_cpu(
    const formats::AsphaltDuellCoursePayloadView& course,
    const formats::AsphaltDuellMeshPayloadView& mesh, const OriginalVersusCpuParticipant& row,
    CpuDifficulty difficulty, std::int32_t laps);

// Per-car entries at +980, +9a4 and +9c8, indexed by event number.
struct VersusPickupEvent {
    std::uint32_t count{}, combo{};
    std::int32_t timer{-1};
    void collect() noexcept {
        ++count;
        if (timer <= 0) combo = 0;
        ++combo;
        timer = 180; // 3 * 120 / 2
    }
};

struct RaceRequest {
    OriginalVehicleInput input{};
    RaceCommandSource* source{}; // null uses the supplied input directly
    bool clear_contact{}; // recorded +0xa39 effect on a computer refresh
};

// Common coordinator for human, scripted and live opponents.
// Shares the vehicle update with the runtime and the route pass with Time Trial.
class RaceDrivers {
public:
    RaceDrivers(const CourseCollisionWorld& world, std::span<const RaceDriverSetup> grid,
                OpponentCourseNavigation navigation = {});
    RaceDrivers(const RaceDrivers&) = delete;
    RaceDrivers& operator=(const RaceDrivers&) = delete;

    // The setup RNG is the word after all profile and equipment selections.
    void initialize_objects(std::uint32_t& rng, PickupObserver observer = {});
    [[nodiscard]] const FunRefillWorld& pickups() const noexcept { return pickups_; }
    [[nodiscard]] const FunRefillWorld::Collected& collected() const noexcept { return collected_; }
    [[nodiscard]] const VersusPickupEvent& pickup_event(std::size_t i, bool repair) const {
        return actions_.at(i).events[repair];
    }
    [[nodiscard]] std::span<const CombatCueEvent> cues() const noexcept { return cues_.events(); }
    [[nodiscard]] FunVehicleCollisionReport step(std::span<const RaceRequest> requests,
        SkidMarkPool* marks = nullptr, OriginalSmokePool* smoke = nullptr);
    [[nodiscard]] const VersusResults& results() const noexcept { return results_; }
    [[nodiscard]] std::size_t size() const noexcept { return cars_.size(); }
    [[nodiscard]] std::size_t rank(std::size_t i) const { return results_.rank(i); }
    [[nodiscard]] std::size_t model(std::size_t i) const { return models_.at(i); }
    [[nodiscard]] std::size_t paint(std::size_t i) const { return paints_.at(i); }
    [[nodiscard]] const FunRefillState& inventory(std::size_t i) const { return inventory_.at(i); }
    [[nodiscard]] const FunFrontProjectileWorld& projectiles() const { return combat_.front().world(); }
    [[nodiscard]] const FunRearMineWorld& rear_world() const noexcept { return rear_; }
    [[nodiscard]] const FunRearMineWorld::Update& rear_update() const noexcept { return rear_update_; }
    [[nodiscard]] CpuObservation observe_cpu(std::size_t i) const;
    [[nodiscard]] const CpuDrivingState& decision(std::size_t i) const {
        return controllers_.at(i).value().state();
    }
    [[nodiscard]] std::int32_t tick() const noexcept { return tick_; }
    [[nodiscard]] const OriginalVehicleState& car(std::size_t i) const { return cars_.at(i); }
    [[nodiscard]] const OriginalVehicleParameters& parameters(std::size_t i) const { return parameters_.at(i); }
    [[nodiscard]] const TimeTrialSession& session(std::size_t i) const { return sessions_.at(i); }

private:
    void update_equipment(OriginalSmokePool* smoke);
    CourseCollisionWorld world_; // hazard ownership is local to the session
    VersusResults results_;
    std::vector<std::size_t> models_, paints_;
    std::vector<FunParticipantFrontCombat> combat_;
    struct Actions {
        std::int32_t rear_id{-1}, extra_id{-1};
        FunRearActionSampler rear{}, extra{};
        bool rear_ack{};
        std::array<VersusPickupEvent, 2> events{};
        std::array<std::int32_t, 3> front_ids{};
    };
    std::array<Actions, 8> actions_{};
    FunCosmeticRng cosmetics_;
    CombatCueLog cues_;
    FunRearMineWorld rear_;
    FunRefillWorld pickups_;
    FunRefillWorld::Collected collected_;
    FunCourseObjectRegistry course_objects_;
    bool objects_initialized_{};
    FunRearMineWorld::Update rear_update_;
    std::vector<RearContactTarget> rear_targets_;
    std::int32_t tick_{-1};
    FunCombatAttribution attribution_;
    std::vector<OriginalVehicleState> cars_;
    std::vector<OriginalVehicleParameters> parameters_;
    std::vector<TimeTrialSession> sessions_;
    std::vector<FunRefillState> inventory_;
    std::vector<std::array<CpuFrontSlot, 3>> front_;
    std::vector<FunVehicleUpdate> updates_;
    OpponentCourseNavigation navigation_;
    std::vector<std::optional<CpuDriver>> controllers_;
};

} // namespace mcr::simulation
