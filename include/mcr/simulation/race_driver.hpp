#pragma once

#include "mcr/simulation/fun_vehicle_collision_pass.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <cstdint>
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
};

struct RaceRequest {
    OriginalVehicleInput input{};
    RaceCommandSource* source{}; // null uses the supplied input directly
};

// Driving-only race. No tactical actions, purchases or AI are implemented.
// Shares the vehicle update with the runtime and the route pass with Time Trial.
class RaceDrivers {
public:
    RaceDrivers(const CourseCollisionWorld& world, std::span<const RaceDriverSetup> grid);
    RaceDrivers(const RaceDrivers&) = delete;
    RaceDrivers& operator=(const RaceDrivers&) = delete;

    [[nodiscard]] FunVehicleCollisionReport step(std::span<const RaceRequest> requests);
    [[nodiscard]] std::int32_t tick() const noexcept { return tick_; }
    [[nodiscard]] const OriginalVehicleState& car(std::size_t i) const { return cars_.at(i); }
    [[nodiscard]] const OriginalVehicleParameters& parameters(std::size_t i) const { return parameters_.at(i); }
    [[nodiscard]] const TimeTrialSession& session(std::size_t i) const { return sessions_.at(i); }

private:
    const CourseCollisionWorld& world_;
    std::int32_t tick_{-1};
    FunCombatAttribution attribution_;
    std::vector<OriginalVehicleState> cars_;
    std::vector<OriginalVehicleParameters> parameters_;
    std::vector<TimeTrialSession> sessions_;
    std::vector<FunRefillState> inventory_;
    std::vector<FunVehicleUpdate> updates_;
};

} // namespace mcr::simulation
