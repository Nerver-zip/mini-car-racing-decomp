#pragma once

// Car-to-car collision inputs derived from the original model data (MCR-13).
//
// The pairwise routine FUN_0040d9b0 reads two per-car fields that the Fun pass
// previously had to receive from the caller:
//
// * Box extents +0x800..+0x80c = {lateral min, lateral max, longitudinal min,
//   longitudinal max}. FUN_00408110 (called from FUN_0041fce0 at 0x41fd78 and
//   from FUN_004229f0 at 0x4228e2, both with scale 17.6f) stores them as
//   s*minX, s*maxX, s*minY - mid, s*maxY - mid, where s = 17.6f/25.6f*0.88f and
//   mid = float((minY+maxY)/2 * s). The bounds come from FUN_00417950 as
//   float(int * 1/2560) over the model's vertices (see src/simulation/physics/vehicle.cpp).
//   The longitudinal midpoint cancels, so only the span depends on the model.
//
// * +0xaa8 is NOT a mass. FUN_0040d440 writes it as the nominal speed (the
//   upgrade solver output times 1.05f, see MCR-13-UPGRADE-FORMULAS.md), and the
//   same field is the barrier's nominal speed in FUN_00409650. The pair routine
//   divides the impulse by (+0xaa8 / 2). OriginalVehicleParameters::nominal_speed
//   matches +0xaa8 bit for bit in all twelve purchased-upgrade runs, so it is the
//   value passed as FunCollisionInputs::mass (the name there is kept for the API).
//
// Ground truth: the eight captured car snapshots (fun_upgrade_car.bin, offsets
// 0x800..0x80c and 0xaa8) in analysis/raw/qa-harness/mcr13-upgrade-*. The asset-free
// test embeds them; the asset-gated test rebuilds the extents from datfile.dat and
// compares them bit for bit.
//
// Portable: no SDL, no filesystem. Nothing here runs unless a caller asks for it.

#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/simulation/fun_vehicle_collision_pass.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <optional>

namespace mcr::simulation {

// FUN_00408110 +0x800..+0x80c from the scaled model bounds, in the order
// {lateral min, lateral max, longitudinal min, longitudinal max}.
// `min_x`/`max_x` are the lateral bounds and `min_y`/`max_y` the longitudinal
// bounds, each already converted with float(int * 1/2560) as FUN_00417950 does.
// Returns nullopt when any input or output is not finite.
[[nodiscard]] std::optional<std::array<float, 4U>> original_collision_extents_from_bounds(
    float min_x, float max_x, float min_y, float max_y) noexcept;

// The same extents read from a DAT vehicle model payload (mode 1 only).
[[nodiscard]] std::optional<std::array<float, 4U>> original_vehicle_collision_extents(
    const formats::AsphaltDuellMeshPayloadView& model) noexcept;

// Pass inputs for one car: extents from the model payload and the nominal speed
// (+0xaa8) from the car's parameters (which include the purchased upgrade levels).
// Returns nullopt when the model gives no extents or the parameters have no
// positive nominal speed. The result is valid() for FunCollisionInputs.
[[nodiscard]] std::optional<FunCollisionInputs> original_vehicle_collision_inputs(
    const formats::AsphaltDuellMeshPayloadView& model,
    const OriginalVehicleParameters& params) noexcept;

} // namespace mcr::simulation
