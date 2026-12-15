#pragma once

#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/fun_destruction_effects.hpp"
#include "mcr/simulation/fun_vehicle_collision_pass.hpp"
#include "mcr/simulation/fun_participant_combat.hpp"
#include "mcr/simulation/fun_projectile_impact_effects.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/cpu_driver.hpp"
#include "mcr/simulation/time_trial_session.hpp"
#include "mcr/simulation/versus_results.hpp"
#include "mcr/simulation/versus_roster.hpp"

#include <cstdint>
#include <functional>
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
    CpuRouteMemory previous_route{};
    std::array<double, 3> previous_render_anchor{};
    std::size_t model{}, paint{};
    DestructionGroups debris_groups{true, true, true}; // model 0 in synthetic grids
    std::int32_t rear_id{-1}, extra_id{-1};
    std::array<std::int32_t, 3> front_ids{-1, -1, -1};
};

// The payload is borrowed only for setup. The resulting grid owns its model
// geometry, collision body, route and controller parameters.
[[nodiscard]] RaceDriverSetup make_race_driver(
    const formats::AsphaltDuellCoursePayloadView& course,
    const formats::AsphaltDuellMeshPayloadView& mesh, std::size_t participant, std::size_t model,
    std::size_t paint, std::int32_t laps, OriginalVehicleParameters parameters,
    const VersusGridState& starts = {});

// Single local player in slot zero. Each later slot is built in draw order.
[[nodiscard]] OriginalVersusCpuRoster make_versus_roster(
    std::size_t computers, std::uint32_t money, std::uint32_t seed);

[[nodiscard]] RaceDriverSetup make_versus_cpu(
    const formats::AsphaltDuellCoursePayloadView& course,
    const formats::AsphaltDuellMeshPayloadView& mesh, const OriginalVersusCpuParticipant& row,
    CpuDifficulty difficulty, std::int32_t laps, const VersusGridState& starts = {});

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
    bool network{};       // a human with a four-tick command bundle
    bool retire{};
};

// Common coordinator for human, scripted and live opponents.
// Shares the vehicle update with the runtime and the route pass with Time Trial.
class RaceDrivers {
public:
    // The frontend owns the cosmetic stream across launches. Isolated
    // races without an external stream start with the loader's zero word.
    RaceDrivers(const CourseCollisionWorld& world, std::span<const RaceDriverSetup> grid,
                OpponentCourseNavigation navigation = {}, FunCosmeticRng* cosmetics = nullptr);
    RaceDrivers(const RaceDrivers&) = delete;
    RaceDrivers& operator=(const RaceDrivers&) = delete;

    // The setup RNG is the word after all profile and equipment selections.
    void initialize_objects(std::uint32_t& rng, PickupObserver observer = {});
    [[nodiscard]] const FunRefillWorld& pickups() const noexcept { return pickups_; }
    [[nodiscard]] const FunRefillWorld::Collected& collected() const noexcept { return collected_; }
    [[nodiscard]] const VersusPickupEvent& pickup_event(std::size_t i, bool repair) const {
        return actions_.at(i).events[repair];
    }
    [[nodiscard]] const VersusPickupEvent& attack_bonus(std::size_t i) const { return actions_.at(i).attack; }
    [[nodiscard]] std::span<const CombatCueEvent> cues() const noexcept { return cues_.events(); }
    // The course raster determines which skid samples use a random lifetime.
    // Run that consumer in driver order before the low-health particle draws.
    using SkidEmitter = std::function<void(const SkidMarkSegment&, std::uint32_t&)>;
    [[nodiscard]] std::uint32_t cosmetic_state() const noexcept { return cosmetics_.state_value(); }
    // One publication per rendered frame, independent of the 120 Hz clock.
    void publish_render_anchors() noexcept;
    [[nodiscard]] const auto& render_anchor(std::size_t i) const { return render_anchors_.at(i); }
    [[nodiscard]] std::int32_t last_lap_timer(std::size_t i) const { return actions_.at(i).last_lap; }
    [[nodiscard]] FunVehicleCollisionReport step(std::span<const RaceRequest> requests,
        SkidMarkPool* marks = nullptr, OriginalSmokePool* smoke = nullptr,
        const SkidEmitter& emit_skid = {});
    // All circuit selectors publish one row per driver in finishing order.
    [[nodiscard]] std::vector<VersusResultRow> circuit_results(VersusGridState& next) const;
    // Settle a finished or cancelled circuit race once, before returning to the menus.
    [[nodiscard]] std::vector<VersusResultRow> settle_versus(
        OriginalVersusCpuRoster& roster, VersusGridState& next) const;
    [[nodiscard]] const VersusResults& results() const noexcept { return results_; }
    [[nodiscard]] std::size_t size() const noexcept { return cars_.size(); }
    [[nodiscard]] std::size_t rank(std::size_t i) const { return results_.rank(i); }
    [[nodiscard]] std::size_t model(std::size_t i) const { return models_.at(i); }
    [[nodiscard]] std::size_t paint(std::size_t i) const { return paints_.at(i); }
    [[nodiscard]] auto front_ids(std::size_t i) const { return actions_.at(i).front_ids; }
    [[nodiscard]] auto rear_id(std::size_t i) const { return actions_.at(i).rear_id; }
    [[nodiscard]] auto extra_id(std::size_t i) const { return actions_.at(i).extra_id; }
    [[nodiscard]] const FunRefillState& inventory(std::size_t i) const { return inventory_.at(i); }
    [[nodiscard]] const FunFrontProjectileWorld& projectiles() const { return combat_.front().world(); }
    [[nodiscard]] std::span<const FunProjectileImpactEffect> impacts() const { return impacts_.effects(); }
    [[nodiscard]] std::span<const render::DestructionParticle> debris(std::size_t i) const {
        return debris_.at(i);
    }
    [[nodiscard]] const FunRearMineWorld& rear_world() const noexcept { return rear_; }
    [[nodiscard]] const FunRearMineWorld::Update& rear_update() const noexcept { return rear_update_; }
    [[nodiscard]] CpuObservation observe_cpu(std::size_t i) const;
    [[nodiscard]] bool has_controller(std::size_t i) const {
        return controllers_.at(i).has_value();
    }
    [[nodiscard]] const CpuDrivingState& decision(std::size_t i) const {
        return controllers_.at(i).value().state();
    }
    [[nodiscard]] std::int32_t tick() const noexcept { return tick_; }
    [[nodiscard]] const OriginalVehicleState& car(std::size_t i) const { return cars_.at(i); }
    [[nodiscard]] const OriginalVehicleParameters& parameters(std::size_t i) const { return parameters_.at(i); }
    [[nodiscard]] const TimeTrialSession& session(std::size_t i) const { return sessions_.at(i); }

private:
    void carry_grid(const VersusStanding& standing, VersusGridState& next) const;
    void update_equipment(OriginalSmokePool* smoke);
    CourseCollisionWorld world_; // hazard ownership is local to the session
    VersusResults results_;
    std::vector<std::size_t> models_, paints_;
    std::vector<FunParticipantFrontCombat> combat_;
    struct Actions {
        std::int32_t rear_id{-1}, extra_id{-1};
        bool rear_ack{};
        bool lap_refill_sound{};
        std::array<VersusPickupEvent, 2> events{};
        VersusPickupEvent attack{};
        std::int32_t last_lap{-1}; // car+0x9e0
        std::array<std::int32_t, 3> front_ids{};
    };
    std::array<Actions, 8> actions_{};
    FunCosmeticRng local_cosmetics_;
    FunCosmeticRng& cosmetics_;
    FunProjectileImpactEffects impacts_;
    std::vector<std::vector<render::DestructionParticle>> debris_;
    std::array<std::array<double, 3>, 8> render_anchors_{};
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
    CheckpointQuery checkpoint_query_;
    std::vector<FunRefillState> inventory_;
    std::vector<std::array<CpuFrontSlot, 3>> front_;
    std::vector<FunVehicleUpdate> updates_;
    OpponentCourseNavigation navigation_;
    std::vector<std::optional<CpuDriver>> controllers_;
};

} // namespace mcr::simulation
