#pragma once

#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <cmath>

namespace mcr::app {

// A human player's configured source. The original input remains the complete
// digital command, including current keyboard semantics. Enhanced analog
// steering replaces just steering when enabled. Analog pedals are two
// calibrated pressure values whose signed difference uses the original
// forward / brake-reverse command path. Device calibration and deadzones are
// applied before constructing this value.
struct PlayerVehicleInput {
    simulation::OriginalVehicleInput digital{};
    float analog_steering{}; // [-1,1], negative left and positive right
    float analog_throttle{}; // [0,1]
    float analog_brake{};    // [0,1]
    bool analog_steering_enabled{};
    bool analog_pedals_enabled{};
};

// Resolve Enhanced controls at the boundary before they enter the recovered
// vehicle path. Disabled analog features preserve the digital command
// bit-for-bit. Non-finite analog samples are neutral, and channels are bounded
// to their documented ranges.
[[nodiscard]] inline simulation::OriginalVehicleInput
resolve_player_vehicle_input(const PlayerVehicleInput &requested) noexcept {
    auto resolved = requested.digital;
    const auto finite_clamp = [](float value, float low, float high) noexcept {
        return std::isfinite(value) ? std::clamp(value, low, high) : 0.0F;
    };
    if (requested.analog_steering_enabled)
        resolved.steering = finite_clamp(requested.analog_steering, -1.0F, 1.0F);
    if (requested.analog_pedals_enabled) {
        const float throttle = finite_clamp(requested.analog_throttle, 0.0F, 1.0F);
        const float brake = finite_clamp(requested.analog_brake, 0.0F, 1.0F);
        // The historical digital poll computes up minus down, so equally
        // pressed opposing controls cancel. Applying the same signed balance
        // to pedal pressures preserves the original brake/reverse dynamics.
        resolved.throttle = throttle - brake;
    }
    return resolved;
}

} // namespace mcr::app
