#pragma once

#include "race/scene/drive.hpp"

#include "mcr/simulation/cpu_driver.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <optional>

namespace mcr::app::race {

// QA only: with MCR_QA_AUTOPILOT set, the computer driver takes the wheel in a
// Time Trial. The same build inputs give the same drive, so two renderers can
// be compared on any course. "crash" keeps ramming walls to show damage.
class Autopilot {
  public:
    [[nodiscard]] static bool wanted() noexcept;
    explicit Autopilot(const DriveScene &drive) : drive_(drive) {}
    void steer(simulation::OriginalVehicleInput &input,
               const simulation::OriginalVehicleState &state,
               const simulation::TimeTrialSession *trial);

  private:
    const DriveScene &drive_;
    std::optional<simulation::CpuDriver> driver_;
    simulation::OpponentCourseNavigation navigation_;
};

} // namespace mcr::app::race
