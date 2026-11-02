#pragma once

#include "mcr/formats/asphalt_duell_mesh_payload.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

namespace mcr::render {

struct NativePickerProjectedVertex {
    // FUN_00413a60 stores screen-relative X and transformed Z as 16.16.
    std::int32_t x_16_16{};
    std::int32_t z_16_16{};
    // The projected face walker consumes the row as a signed short.
    std::int16_t y{};
};

struct NativePickerProjectionBounds {
    std::int32_t x_origin{};
    std::int32_t y_origin{};
    std::int32_t width{};
    std::int32_t height{};
};

struct NativePickerProjection {
    std::vector<NativePickerProjectedVertex> vertices;
    NativePickerProjectionBounds bounds;
};

enum class NativePickerProjectionError {
    no_vertices,
};

using NativePickerProjectionResult =
    std::variant<NativePickerProjection, NativePickerProjectionError>;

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

} // namespace mcr::render
