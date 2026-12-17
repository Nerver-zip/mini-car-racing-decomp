#pragma once

#include "mcr/render/sample_grid.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/render/native_scanline.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace mcr::render {

struct NativeWheelAssembly;

struct NativePickerProjectedVertex {
    // FUN_00413a60 stores screen-relative X and transformed Z as 16.16.
    std::int32_t x_16_16{};
    std::int32_t z_16_16{};
    // The projected face walker consumes the row as a signed short.
    std::int16_t y{};
};

struct NativePickerProjectionBounds {
    // FUN_004156c0 stores origins in logical viewport coordinates. Mode 2
    // stores width/height in its 2x intermediate-buffer coordinates.
    std::int32_t x_origin{};
    std::int32_t y_origin{};
    std::int32_t width{};
    std::int32_t height{};
};

struct NativePickerProjectionAnchor {
    // Position relative to the projected bounds origin. X uses the same
    // 16.16 intermediate coordinate as projected vertices; Y uses logical
    // scanlines. Drive poses populate this with the projected axle midpoint.
    std::int32_t x_16_16{};
    std::int32_t y{};
    bool valid{};
};

struct NativePickerProjection {
    std::vector<NativePickerProjectedVertex> vertices;
    NativePickerProjectionBounds bounds;
    NativePickerProjectionAnchor reference_anchor{};
    // Optional per-face result of the pinned mode-1 normal-dot visibility
    // gate. It is populated for race vehicle projections as body faces first,
    // followed by the 52 generated wheel faces.
    std::vector<std::uint8_t> native_face_visibility;
    // Present only when a caller supplies original renderer lighting fields.
    std::vector<std::uint8_t> native_face_light_levels{};
    // Race sample grid (renderer +0x174). Vertex x, anchor x and bounds x are
    // in horizontal samples; vertex y, anchor y and bounds height in sample
    // rows. The vehicle picker keeps the default and its own mode-2 path.
    SampleGrid samples{};
};

// FUN_00413e40's signed 8.8 normal transform and fixed-point light dot.
[[nodiscard]] std::uint8_t native_face_light_level(
    std::array<std::int8_t, 3U> normal,
    const std::array<std::int32_t, 12U>& matrix,
    std::array<std::int32_t, 3U> light,
    bool reverse_facing = false) noexcept;

enum class NativePickerProjectionError {
    no_vertices,
    invalid_source_geometry,
    invalid_wheel_geometry,
    unsupported_wheel_pose,
};

using NativePickerProjectionResult =
    std::variant<NativePickerProjection, NativePickerProjectionError>;

struct NativeRaceBodyPreparedVertices {
    std::vector<formats::AsphaltDuellMeshVertex> vertices;
    // Translation applied to each source XYZ tuple by the mode-1 preparation.
    formats::AsphaltDuellMeshVertex translation{};
};

enum class NativeRaceBodyPreparationError {
    unsupported_payload_mode,
    no_vertices,
    invalid_vertex_table,
};

using NativeRaceBodyPreparationResult =
    std::variant<NativeRaceBodyPreparedVertices,
                 NativeRaceBodyPreparationError>;

// Converts one binary32 matrix coefficient using the game's +0.5 then
// truncate-toward-zero signed 8.8 conversion. Kept shared with the picker
// camera because FUN_004255d0 is the same conversion primitive.
[[nodiscard]] std::int32_t native_projection_coefficient_to_8_8(
    float coefficient) noexcept;

// Quantizes twelve row-major binary32 3x4 coefficients with the original
// signed 8.8 rule. Overflow follows FUN_00451f30's integer-indefinite low word.
[[nodiscard]] std::array<std::int32_t, 12U>
native_projection_matrix_coefficients_8_8(
    std::span<const float, 12U> row_major_coefficients) noexcept;

// Applies the mode-1 coordinate adjustment performed by FUN_004176d0 before
// projection. Header words 2 and 3 are the two binary32 values assigned to
// renderer +0x2b4/+0x2b8. The standard resource-manager path passes a nonzero
// third argument, enabling the extra signed one-third centering correction;
// the vehicle picker passes zero (0x417690 call from 0x401dc5).
// z_alignment_reference is the caller-supplied value stored at +0x2e0; the
// native routine subtracts (minimum source Z - this reference) from each Z.
// The payload is borrowed and the returned vertex table is an owned copy.
[[nodiscard]] NativeRaceBodyPreparationResult
prepare_native_race_body_source_vertices(
    const formats::AsphaltDuellMeshPayloadView& payload,
    std::int32_t z_alignment_reference,
    bool three_way_y_center_correction = true);

// Reproduces the mode-2 body/wheel-group-zero portion of FUN_00413a60 for
// source XYZ copied directly by FUN_00417ae0. Coefficients are the row-major
// 3x4 signed 8.8 values produced by FUN_00416470/FUN_004255d0. Products and
// sums wrap as x86 32-bit operations. The returned vertices have the native
// rounded-origin and even-bound adjustments, before FUN_004156c0 applies a
// viewport offset or clipping.
[[nodiscard]] NativePickerProjectionResult project_native_picker_geometry(
    std::span<const formats::AsphaltDuellMeshVertex> source_vertices,
    const std::array<std::int32_t, 12>& row_major_8_8,
    std::int32_t projection_mode = 2);

// Group-zero body projection used by the active-race type-0 mesh path. This
// shares FUN_00413a60's evidenced 8.8 multiply/accumulate and normalization
// with the picker implementation, but uses projection mode 1's odd-X-origin
// rule and does not apply picker mode-2 Y parity. x and width are in the
// horizontal 2x intermediate coordinate system; y and height are logical
// scanlines. The caller supplies raw integer source XYZ and a recovered
// group-zero 8.8 matrix.
[[nodiscard]] NativePickerProjectionResult project_native_race_body_group0(
    std::span<const formats::AsphaltDuellMeshVertex> source_vertices,
    const std::array<std::int32_t, 12>& row_major_8_8);

// The vehicle picker's draw (FUN_00413700 from VA 0x402330) uses the race
// mesh pipeline in projection mode 2: FUN_00413a60 transforms each wheel group
// through its own FUN_00416470 matrix, FUN_00413e40 gates and lights faces and
// FUN_00414140 orders them by depth. The loader flag is zero (0x401dba), so
// FUN_004176d0 omits the one-third Y correction. Inputs are the unposed wheel
// assembly, the row-major picker transform (renderer +0x204) and orientation
// (+0x244), and the per-row Z reference (+0x2e0). The result still needs the
// mode-2 viewport adjustment.
[[nodiscard]] NativePickerProjectionResult project_native_picker_vehicle(
    const formats::AsphaltDuellMeshPayloadView& payload,
    const NativeWheelAssembly& zero_angle_wheels,
    std::span<const float, 16U> row_major_transform,
    std::span<const float, 16U> row_major_orientation,
    std::int32_t z_alignment_reference);

// Projects the complete mode-1 body plus 64 generated wheels for the captured
// zero-steering/zero-spin race pose. The body comes from the DAT payload;
// wheel source coordinates come from the shared native wheel assembly and are
// converted back to the original group-local profile before projection.
// Output order is the body prefix followed by wheel groups 1, 2, 3, and 4,
// sixteen vertices each. Group transforms use FUN_00416470's observed
// reflection/translation and compose with the supplied 4x4 main transform
// before signed 8.8 quantization. The optional face-orientation matrix is
// the observed renderer +0x244 rotation used by FUN_00413e40; when omitted,
// the main projection matrix is used as a diagnostic fallback.
// z_alignment_reference corresponds to the loader's +0x2e0 value.
[[nodiscard]] NativePickerProjectionResult
project_native_race_vehicle_zero_angle(
    const formats::AsphaltDuellMeshPayloadView& payload,
    const NativeWheelAssembly& zero_angle_wheels,
    std::span<const float, 16U> row_major_main_matrix,
    std::int32_t z_alignment_reference,
    std::span<const float> native_face_orientation_matrix = {},
    double steering_radians = 0.0,
    double wheel_spin_radians = 0.0,
    const NativeWheelAssembly* face_normal_wheels = nullptr,
    std::optional<std::array<std::int32_t, 3U>> light = std::nullopt,
    // false: reference_anchor is the projected axle midpoint (zero-pose
    // metadata); true: the projected prepared-space model origin, which the
    // original pins at a fixed screen point (see the pose path).
    bool reference_anchor_is_model_origin = false,
    SampleGrid samples = {});

// Diagnostic pose path for the interactive A1 viewer. It composes an inferred
// local Z-yaw about the prepared-space model origin (verified against original B1 captures), poses the generated wheel
// assembly with the existing traced wheel transform, then reuses the evidenced
// mode-1 8.8 projection. The zero-pose case retains the captured MCR-08 matrix;
// nonzero body yaw is a reconstruction approximation, not an original camera
// or vehicle transform claim. The optional face-orientation matrix supplies
// the independently captured +0x244 matrix for the original normal gate.
[[nodiscard]] NativePickerProjectionResult project_native_race_vehicle_pose(
    const formats::AsphaltDuellMeshPayloadView& payload,
    const NativeWheelAssembly& zero_angle_wheels,
    std::span<const float, 16U> row_major_main_matrix,
    std::int32_t z_alignment_reference,
    double heading_radians,
    double steering_radians,
    double wheel_spin_radians,
    std::span<const float> native_face_orientation_matrix = {},
    std::optional<std::array<std::int32_t, 3U>> light = std::nullopt,
    double pitch_radians = 0.0,
    double roll_radians = 0.0,
    // Scales the screen axes to the sample grid (0x4134cf..0x4134f6).
    SampleGrid samples = {});

// Rescales the first two rows of a row-major matrix captured on the level-1
// grid to `samples` (see SampleGrid::row_scale_from_good).
void scale_race_sample_rows(std::span<float, 16U> row_major,
                            SampleGrid samples) noexcept;

// Applies the evidenced mode-2 FUN_004156c0 placement and viewport clipping.
// Offsets and viewport dimensions are in logical pixels; projected vertices
// and bounds are adjusted in the 2x intermediate-buffer coordinate system.
// Returns false when the clipped rectangle is empty, matching the native
// renderer's zero return. The projection is still updated on that path.
[[nodiscard]] bool apply_native_picker_viewport_mode2(
    NativePickerProjection& projection,
    std::int32_t viewport_width,
    std::int32_t viewport_height,
    std::int32_t offset_x,
    std::int32_t offset_y) noexcept;

// Applies the level-0 ("Normal") FUN_004156c0 placement (0x4156c6..0x41576f).
// The bounds origin moves by the offsets; vertices stay relative to it and
// nothing is clipped, because the face rasterizers clip each span to the
// viewport (renderer +0x290 rows, +0x294 columns). Returns false, leaving the
// projection placed, when the bounds lie wholly outside the viewport:
// y + h < 0, x + w < 0, x >= width or y >= height.
[[nodiscard]] bool apply_native_main_viewport_mode0(
    NativePickerProjection& projection,
    std::int32_t viewport_width,
    std::int32_t viewport_height,
    std::int32_t offset_x,
    std::int32_t offset_y) noexcept;

// Applies mode-1 FUN_004156c0 placement and viewport clipping. The horizontal
// offset is doubled before positioning because the intermediate target is
// twice the logical viewport width; vertical placement uses one row per pixel.
[[nodiscard]] bool apply_native_main_viewport_mode1(
    NativePickerProjection& projection,
    std::int32_t viewport_width,
    std::int32_t viewport_height,
    std::int32_t offset_x,
    std::int32_t offset_y) noexcept;

// Angle as the original render record holds it: FUN_0040b9c0 truncates to a
// 16-bit turn (0x40bb19..0x40bc5c) and the scene pass multiplies the word by
// 2*pi/65536 (0x45cfac).
[[nodiscard]] float original_render_angle(double radians) noexcept;

struct NativeRaceBodyAngles {
    float heading;
    float pitch;
    float roll;
};

// FUN_0040b9c0 publishes the same type-0 pose for every active driver.
// Keep yaw and roll in double through the heading offset and drift lean.
[[nodiscard]] NativeRaceBodyAngles original_race_body_angles(
    double yaw, double pitch, double roll, float drift_lean) noexcept;

// FUN_0040b9c0 publishes a wrapping byte and the scene reconstructs radians.
// half_turn is 1.3f for steering or 2.0 for wheel spin.
[[nodiscard]] double original_visual_wheel_angle(double value, double half_turn) noexcept;

struct NativeRaceShadowPose {
    float pitch{};
    float roll{};
    float height_above_ground{};
};

// Shadow inputs of FUN_0040b9c0: pitch and roll are the mean of the car's and
// the ground's (+0x7c0/+0x7c4, 0x40bc06..0x40bc5c); the height is taken at the
// render position, stepped back along the forward vector (0x40bbcf..0x40bbff).
[[nodiscard]] NativeRaceShadowPose original_race_shadow_pose(
    double pitch, float ground_pitch, double roll, float ground_roll,
    double position_z, double forward_z, float center_offset,
    double ground_z) noexcept;

struct NativeRaceGroundShadow {
    std::array<NativeProjectedVertex, 4U> polygon{};
    // Screen-space {left, top, right, bottom} written by FUN_004138d0.
    std::array<std::int32_t, 4U> bounds{};
};

// Reconstructs the mode-1 ground-shadow quad pipeline from pinned
// AsphaltDuell.exe:
// - FUN_00413450 with sun angles (0.0f, +pi/4): +0x10c = 2560, +0x110 = 0,
//   +0x114 = 2560 (0x0a00);
// - FUN_004176d0 + FUN_00417830: scans XY bounds over all prepared body and
//   ring-local wheel vertices and stores z_corner from adjusted +0x2bc;
// - FUN_004138d0 + FUN_00413a60(mode=0): applies v118 height offset, projects
//   with 0.5f-scaled X row, adds screen (screen_x, screen_y), and culls
//   against viewport_width x viewport_height.
[[nodiscard]] std::optional<NativeRaceGroundShadow>
project_native_race_ground_shadow(
    const formats::AsphaltDuellMeshPayloadView& payload,
    const NativeWheelAssembly& zero_angle_wheels,
    std::span<const float, 16U> row_major_main_matrix,
    std::int32_t z_alignment_reference,
    double heading_radians,
    double pitch_radians,
    double roll_radians,
    float height_above_ground,
    std::int32_t screen_x,
    std::int32_t screen_y,
    std::int32_t viewport_width,
    std::int32_t viewport_height);

} // namespace mcr::render
