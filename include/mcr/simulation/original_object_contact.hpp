#pragma once

namespace mcr::simulation {

struct OriginalVehicleParameters;
struct OriginalVehicleState;

// Geometry from FUN_0040cf60. Callers handling original object contacts must
// require an active car. The optional override preserves the historic hazard
// caller, which did not itself check car_active in step_original_vehicle.
[[nodiscard]] bool original_object_contact(
    const OriginalVehicleState& car, const OriginalVehicleParameters& params,
    float object_x, float object_y, float object_z, double object_radius,
    bool require_active = true) noexcept;

}  // namespace mcr::simulation
