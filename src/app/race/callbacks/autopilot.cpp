#include "autopilot.hpp"

#include <array>
#include <cstdlib>
#include <string_view>

namespace mcr::app::race {

bool Autopilot::wanted() noexcept { return std::getenv("MCR_QA_AUTOPILOT") != nullptr; }

void Autopilot::steer(simulation::OriginalVehicleInput &input,
                      const simulation::OriginalVehicleState &state,
                      const simulation::TimeTrialSession *trial) {
    if (!trial) return;
    const auto buttons = input.buttons; // of a recorded input, to fire at a chosen moment
    input = {};
    input.buttons = buttons;
    // A start before green is a false start in Time Trial; wait on the line.
    if (!trial->green()) return;
    if (std::string_view(std::getenv("MCR_QA_AUTOPILOT")) == "crash") {
        input.throttle = state.tick > 900U && state.tick % 600U < 200U ? -1.0F : 1.0F;
        return;
    }
    const auto &vehicle = drive_.vehicle_parameters;
    if (!driver_) {
        const auto profile =
            simulation::original_cpu_parameters(0U, simulation::CpuDifficulty::hard);
        if (!profile) return;
        navigation_ = simulation::build_opponent_course_navigation(
            drive_.viewer.course.payload, drive_.collision_world);
        driver_.emplace(*profile, vehicle);
    }
    const auto &progress = trial->driver();
    auto seen = simulation::cpu_observation(state, vehicle, progress.last_segment,
                                            progress.checkpoint_progress, true);
    seen.tactics.course_field_3f68 = trial->config().route_length;
    seen.tactics.course_route_count_3f50 = static_cast<std::int32_t>(navigation_.links.size());
    seen.tactics.course_route_records_3e98 = navigation_.route_records;
    seen.tactics.vehicle_field_acc = progress.route_remaining;
    const std::array self{simulation::cpu_vehicle(state, vehicle)};
    input = driver_->decide(state.tick % 4U == 0U, seen, self, 0U, navigation_);
    input.buttons |= buttons;
}

} // namespace mcr::app::race
