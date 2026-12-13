#pragma once

#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/simulation/vehicle_simulation.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation { struct SkidMarkSegment; }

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

// Builds a per-model ground shadow source from the active vehicle's 3D mesh
// XY bounding box (FUN_00417830) and the mode-1 projection matrix.
[[nodiscard]] std::optional<NativeDriveShadowSource>
make_native_drive_shadow_source_from_bounds(
    double min_source_x,
    double min_source_y,
    double max_source_x,
    double max_source_y,
    std::array<double, 2U> axle_source,
    std::span<const float, 16U> row_major_main_matrix,
    std::array<double, 2U> vehicle_anchor) noexcept;

// Reconstructs the base view matrix built by FUN_004234f0: identity, axis-2
// rotation -pi/4, axis-0 rotation -1.2217305f, then 281.6f scale. Constructor
// inputs are statically observed; this does not model any later matrix update.
[[nodiscard]] std::array<float, 16U> original_race_camera_matrix() noexcept;

// Reproduces FUN_004215c0's float32 follow-anchor stores from its observed
// position/vector/scalar fields. The source vector's semantic identity is
// unresolved; callers must supply an independently established vector.
[[nodiscard]] std::optional<std::array<float, 3U>>
original_race_camera_anchor(
    std::array<double, 3U> position,
    std::array<double, 3U> source_vector,
    float camera_center) noexcept;

// Applies FUN_00424bf0/FUN_00424c30 projection, FUN_00451f30 truncation, and
// FUN_004215c0 viewport-center subtraction to a float32 anchor. Course offsets
// are the two float32 values loaded from course +0x3808/+0x380c.
[[nodiscard]] std::optional<std::array<std::int32_t, 2U>>
project_original_race_camera_anchor(
    std::array<float, 3U> anchor,
    std::span<const float, 16U> matrix,
    std::array<float, 2U> course_offsets,
    std::int32_t viewport_width,
    std::int32_t viewport_height) noexcept;

// Projects a double-precision world point into the course raster coordinate
// system before viewport centering. Used for world-attached raster marks; it
// reproduces the observed view projection only, not original mark geometry.
[[nodiscard]] std::optional<std::array<std::int32_t, 2U>>
project_original_race_world_point(
    std::array<double, 3U> point,
    std::span<const float, 16U> matrix,
    std::array<float, 2U> course_offsets) noexcept;

// Course-raster coordinates before viewport translation (FUN_00425010).
struct NativeSkidWalk {
    NativeSkidRasterPoint projected_start;
    NativeSkidRasterPoint start;
    NativeSkidRasterPoint projected_end;
    NativeSkidRasterPoint end;
};

// Shared by the viewer and the headless race comparison. Each nonempty
// four-pixel mask owns a lifetime draw and possibly an eviction draw.
struct NativeSkidTrails {
    NativeSkidRasterPool pool;
    std::array<std::array<NativeSkidWheelTrail, 4>, 8> wheels{};

    // FUN_004392d0 ages the whole list at composition, including records
    // emitted since the previous view. A second view sees a zero delta.
    void on_tick() noexcept { ++pending_ticks_; }
    void begin_frame() {
        pool.step_lifetimes(pending_ticks_);
        pending_ticks_ = 0;
    }
    void clear() {
        pool.clear();
        wheels.fill({});
        pending_ticks_ = 0;
    }
    [[nodiscard]] std::optional<NativeSkidWalk> emit(
        const simulation::SkidMarkSegment& segment, const NativeVisibilityMap* visibility,
        std::array<float, 2> offsets, std::uint32_t* cosmetic_rng = nullptr);

private:
    std::int32_t pending_ticks_{};
};

// Computes the view projection, integer truncation and viewport centering in
// one call. The viewport is the original internal raster viewport, normally
// 640x460; returned values are camera raster origins, not screen coordinates.
[[nodiscard]] std::optional<std::array<std::int32_t, 2U>>
native_original_race_camera_origin(
    std::array<double, 3U> position,
    std::array<double, 3U> source_vector,
    float camera_center,
    std::array<float, 2U> course_offsets,
    std::int32_t viewport_width,
    std::int32_t viewport_height) noexcept;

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
