#pragma once

#include "mcr/lan/digest.hpp"
#include "mcr/simulation/fun_drivers.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <algorithm>
#include <cmath>

namespace mcr::lan {

// Every peer, the sender included, applies a window through this function.
// Division by the power-of-two scale is exact, so the floats are identical
// on every platform. The five action bits keep their RaceRequest order.
// No SDL key, device or profile ID goes on the wire.
[[nodiscard]] inline simulation::OriginalVehicleInput controls(const Command &command) noexcept {
    constexpr float scale = analog_scale;
    return {static_cast<float>(command.steering) / scale,
            static_cast<float>(command.throttle) / scale, command.actions & 31U};
}

// The sender's quantization: round half away from zero after scaling by
// a power of two (exact), clamp to the endpoints, and treat non-finite
// samples as neutral. Digital inputs (-1, 0, 1) map to exact endpoints.
[[nodiscard]] inline std::int16_t quantize_axis(float value) noexcept {
    if (!std::isfinite(value))
        return 0;
    const float scaled = std::round(std::clamp(value, -1.0F, 1.0F) * analog_scale);
    return static_cast<std::int16_t>(scaled);
}

[[nodiscard]] inline Command quantize(const simulation::OriginalVehicleInput &input) noexcept {
    return {static_cast<std::uint8_t>(input.buttons & action_bits), false,
            quantize_axis(input.steering), quantize_axis(input.throttle)};
}

// Each lane is logged separately for first-divergence diagnosis. The wire
// carries the digest only. Rendering, audio, wall time and view owner never
// enter the state comparison.
struct Checkpoint {
    Hash cars, route, controller, objects, events;
    [[nodiscard]] Digest digest() const noexcept;
    void vehicle(const simulation::OriginalVehicleState &car,
                 const simulation::FunRefillState &inventory);
    void contacts(const simulation::FunVehicleCollisionReport &report);
    void equipment(const simulation::FunRefillWorld &pickups,
                   const simulation::FunRefillWorld::Collected &collected,
                   const simulation::FunFrontProjectileWorld &shots,
                   const simulation::FunRearMineWorld &mines);
    void arena(const simulation::FunDrivers &drivers);
    void circuit(const simulation::RaceDrivers &drivers);
};

} // namespace mcr::lan
