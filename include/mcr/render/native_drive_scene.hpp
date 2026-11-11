#pragma once

#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/simulation/vehicle_simulation.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::render {

struct NativeDriveShadowPose {
    std::vector<NativeProjectedVertex> polygon;
    NativeVisibilityBounds bounds{};
};

// Converts the simulator's explicitly reconstructed plane into the DAT
// raster-camera domain. The scale and origin are caller supplied because the
// original world-to-raster relationship remains unknown.
[[nodiscard]] std::optional<std::array<std::int32_t, 2U>>
native_drive_course_raster_camera(
    const simulation::VehicleState& state,
    std::array<std::int32_t, 2U> initial_camera,
    double raster_pixels_per_vehicle_unit,
    double raster_heading_offset_radians,
    std::int32_t viewport_width,
    std::int32_t viewport_height) noexcept;

// Chooses mode-1 offsets that keep the projected vehicle bounds centered in
// the logical race viewport while retaining native clipping semantics.
[[nodiscard]] std::optional<std::array<std::int32_t, 2U>>
native_drive_projection_centering_offsets(
    const NativePickerProjection& projection,
    std::int32_t target_center_x,
    std::int32_t target_center_y) noexcept;

// Rotates the captured A1 shadow quad around the projected vehicle center as a
// diagnostic pose approximation. The unposed case preserves every captured
// vertex and ignores the pivot.
[[nodiscard]] std::optional<NativeDriveShadowPose>
pose_native_drive_shadow(
    std::span<const NativeProjectedVertex> captured_polygon,
    double heading_radians,
    double pivot_x,
    double pivot_y);

} // namespace mcr::render
