#pragma once

#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"
#include <cmath>

namespace mcr::simulation {

// FUN_0040aef0, 0x40b229..0x40b3b8: Nitro uses an action edge, a
// remaining charge and an expired boost timer.
[[nodiscard]] inline bool activate_fun_nitro(OriginalVehicleState& vehicle,
                                             FunRefillState& equipment,
                                             int extra_id, bool pressed) noexcept {
    if (!pressed || !vehicle.car_active || vehicle.emp.mask != 0U ||
        extra_id != 1 || equipment.extra_remaining == 0U || vehicle.booster_timer > 0)
        return false;
    --equipment.extra_remaining;
    vehicle.booster_accel = 4.0F;
    vehicle.booster_timer = 168;
    return true;
}

// FUN_0040aef0 0x40b244..0x40b2a1 calls FUN_0040d190(0.88f) only
// for a grounded car. FUN_0040d190 rounds its dot product, sine and product
// to float before adding the argument and storing the double result.
[[nodiscard]] inline bool activate_fun_jumpjet(OriginalVehicleState& vehicle,
                                               FunRefillState& equipment,
                                               int extra_id, bool pressed) noexcept {
    if (!pressed || !vehicle.car_active || vehicle.emp.mask != 0U || extra_id != 0 ||
        equipment.extra_remaining == 0U || vehicle.airborne_flag != 0U)
        return false;
    --equipment.extra_remaining;
    const float dot = static_cast<float>(vehicle.forward_x * vehicle.vel_x +
                                         vehicle.forward_y * vehicle.vel_y);
    const float sine = static_cast<float>(std::sin(vehicle.pitch));
    const float product = dot * sine;
    vehicle.vel_z = static_cast<double>(product) + static_cast<double>(0.88F);
    return true;
}

} // namespace mcr::simulation
