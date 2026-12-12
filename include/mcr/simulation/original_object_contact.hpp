#pragma once
#include <cstdint>

namespace mcr::simulation {

struct OriginalVehicleParameters;
struct OriginalVehicleState;

// Geometry from FUN_0040cf60. Callers handling original object contacts must
// require an active car. The optional override preserves the historic hazard
// caller, which did not itself check car_active in step_original_vehicle.
// Nonzero mode writes the original CPU contact latch on the mutable overload;
// the const overload is a read-only geometry query. `owner` is sign-extended
// from the original object's owner byte.
[[nodiscard]] bool original_object_contact(
    const OriginalVehicleState& car, const OriginalVehicleParameters& params,
    float object_x, float object_y, float object_z, double object_radius,
    bool require_active = true, std::int32_t mode = 0,
    std::int32_t owner = -1) noexcept;
[[nodiscard]] bool original_object_contact(
    OriginalVehicleState& car, const OriginalVehicleParameters& params,
    float object_x, float object_y, float object_z, double object_radius,
    bool require_active = true, std::int32_t mode = 0,
    std::int32_t owner = -1) noexcept;

}  // namespace mcr::simulation
