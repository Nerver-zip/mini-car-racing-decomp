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

// Stable screen-space capture plus an inferred source-plane projection. The
// basis is row-major [dx/dX, dx/dY, dy/dX, dy/dY] in logical raster pixels
// per vehicle source-plane unit; vehicle_anchor is the captured pose's
// projected ground anchor in logical raster pixels.
struct NativeDriveShadowSource {
    std::array<NativeProjectedVertex, 4U> polygon{};
    std::array<double, 4U> screen_from_vehicle_xy{};
    std::array<double, 2U> vehicle_anchor{};
    std::array<double, 2U> ground_anchor{};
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

// Chooses mode-1 offsets that place a projection's reference anchor at the
// requested logical screen position. Projections without reference metadata
// retain bounds-centering behavior for existing preview callers.
[[nodiscard]] std::optional<std::array<std::int32_t, 2U>>
native_drive_projection_centering_offsets(
    const NativePickerProjection& projection,
    double target_anchor_x,
    double target_anchor_y) noexcept;

// Builds a stable shadow source from the exact stationary A1 screen quad and
// the captured mode-1 matrix. The plane basis is inferred from that matrix;
// it is a geometrically consistent approximation, not a recovered live
// shadow projection.
[[nodiscard]] std::optional<NativeDriveShadowSource>
make_native_drive_shadow_source(
    std::span<const NativeProjectedVertex, 4U> captured_polygon,
    std::span<const float, 16U> row_major_main_matrix,
    std::array<double, 2U> vehicle_anchor,
    std::array<double, 2U> bounds_center_from_axle) noexcept;

// Reprojects the immutable captured polygon by A*R(heading)*A^-1 around the
// estimated ground-plane axle, translated with the projected vehicle anchor.
// A zero heading at the captured
// anchor preserves every source vertex exactly.
[[nodiscard]] std::optional<NativeDriveShadowPose>
pose_native_drive_shadow(
    const NativeDriveShadowSource& source,
    double heading_radians,
    std::array<double, 2U> current_vehicle_anchor);

} // namespace mcr::render
