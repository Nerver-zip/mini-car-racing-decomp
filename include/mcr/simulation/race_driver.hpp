#pragma once

#include "mcr/simulation/vehicle_fleet.hpp"
#include "mcr/simulation/versus_results.hpp"

namespace mcr::simulation {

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

// Common coordinator for human, scripted and live opponents.
// Shares the vehicle update with the runtime and the route pass with Time Trial.
class RaceDrivers : public VehicleFleet {
  public:
    // The frontend owns the cosmetic stream across launches. Isolated
    // races without an external stream start with the loader's zero word.
    RaceDrivers(const CourseCollisionWorld& world, std::span<const RaceDriverSetup> grid,
                OpponentCourseNavigation navigation = {}, FunCosmeticRng* cosmetics = nullptr);
    RaceDrivers(const RaceDrivers&) = delete;

    // Continue from another race over the same grid, course and models.
    void resume_from(const RaceDrivers& other);

    // The setup RNG is the word after all profile and equipment selections.
    void initialize_objects(std::uint32_t& rng, PickupObserver observer = {});
    [[nodiscard]] FunVehicleCollisionReport step(std::span<const RaceRequest> requests,
        SkidMarkPool* marks = nullptr, OriginalSmokePool* smoke = nullptr,
        const SkidEmitter& emit_skid = {});
    // All circuit selectors publish one row per driver in finishing order.
    [[nodiscard]] std::vector<VersusResultRow> circuit_results(VersusGridState& next) const;
    // Settle a finished or cancelled circuit race once, before returning to the menus.
    [[nodiscard]] std::vector<VersusResultRow> settle_versus(
        OriginalVersusCpuRoster& roster, VersusGridState& next) const;
    [[nodiscard]] const VersusResults& results() const noexcept { return results_; }
    [[nodiscard]] std::size_t rank(std::size_t i) const { return results_.rank(i); }
    [[nodiscard]] CpuObservation observe_cpu(std::size_t i) const;
    [[nodiscard]] bool has_controller(std::size_t i) const {
        return controllers_.at(i).has_value();
    }
    [[nodiscard]] const CpuDrivingState& decision(std::size_t i) const {
        return controllers_.at(i).value().state();
    }
    [[nodiscard]] const TimeTrialSession& session(std::size_t i) const { return sessions_.at(i); }

private:
    RaceDrivers& operator=(const RaceDrivers&) = default;
    void carry_grid(const VersusStanding& standing, VersusGridState& next) const;
    VersusResults results_;
    std::vector<TimeTrialSession> sessions_;
    CheckpointQuery checkpoint_query_;
    std::vector<std::array<CpuFrontSlot, 3>> front_;
    OpponentCourseNavigation navigation_;
    std::vector<std::optional<CpuDriver>> controllers_;
};

} // namespace mcr::simulation
