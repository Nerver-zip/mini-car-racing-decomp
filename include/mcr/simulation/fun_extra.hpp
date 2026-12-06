#pragma once

#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

namespace mcr::simulation {

// FUN_0040aef0, 0x40b229..0x40b3b8: Nitro uses an action edge, a
// remaining charge and an expired boost timer. Jumpjets are not implemented.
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

} // namespace mcr::simulation
