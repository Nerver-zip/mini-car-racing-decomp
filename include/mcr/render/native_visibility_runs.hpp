#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

namespace mcr::render {

// Three-byte record consumed by FUN_0044c0c0 for cells marked -1:
// row in the 32-pixel tile, low five bits of start_and_code for local X,
// high three bits for the run code, low seven bits of end_and_final for end X,
// and its high bit to terminate the linked record list.
struct NativePackedVisibilitySpan {
    std::uint8_t row{};
    std::uint8_t start_and_code{};
    std::uint8_t end_and_final{};
};

// A signed tile code. Zero emits no covered span, -1 selects packed spans,
// and other values cover the whole 32-pixel tile column on all 32 rows.
struct NativeVisibilityCell {
    std::int8_t code{};
    std::vector<NativePackedVisibilitySpan> spans;
};

// Bounded input view of the already-decoded visibility table used by
// FUN_0044c0c0. Cells use the native linear index:
// row_index * row_stride + (tile_x - min_tile_x). row_index is tile_y minus
// origin_tile_y; row_index_limit preserves the separate native upper check.
struct NativeVisibilityGrid {
    std::int32_t min_tile_x{};
    std::int32_t max_tile_x{};
    std::int32_t origin_tile_y{};
    std::int32_t row_index_limit{};
    std::size_t row_stride{};
    std::span<const NativeVisibilityCell> cells;
};

// Projected bounds are inclusive, as supplied to the native run builder.
struct NativeVisibilityBounds {
    std::int32_t left{};
    std::int32_t top{};
    std::int32_t right{};
    std::int32_t bottom{};
};

struct NativeVisibilityRun {
    std::int16_t left_x{};
    std::int16_t right_x{};
    std::uint16_t code{};
};

struct NativeVisibilityRuns {
    // X coordinates are tile-aligned after applying offset_x.
    std::int16_t left_x{};
    std::int16_t right_x{};
    // Row indices start at bounds.top + offset_y. As in the native function,
    // the final row extends to the end of its 32-pixel tile band.
    std::vector<std::vector<NativeVisibilityRun>> rows;
};

enum class NativeVisibilityRunError {
    invalid_bounds,
    invalid_grid,
    coordinate_overflow,
    span_row_out_of_range,
    span_list_missing_terminator,
    row_capacity_exceeded,
};

using NativeVisibilityRunResult =
    std::variant<NativeVisibilityRuns, NativeVisibilityRunError>;

// Reproduces the grid-to-row-run expansion in FUN_0044c0c0 (canonical
// AsphaltDuell.exe SHA-256
// 75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af, RVA
// 0x44c0c0, Evidence ev_732413d094f75872129c3f6d320278d8673275db214242f6b5db9a58d5711c1d).
// Each output interval is left-inclusive/right-exclusive and carries the
// source 16-bit run code. Clear gaps are emitted with code zero. The default
// row limit is the 128 intervals supported by the main-view caller's 0x180
// 16-bit-word buffer. This helper does not build the visibility asset or
// reproduce the DirectDraw face consumer.
[[nodiscard]] NativeVisibilityRunResult build_native_visibility_runs(
    const NativeVisibilityGrid& grid, NativeVisibilityBounds bounds,
    std::int32_t offset_x, std::int32_t offset_y,
    std::size_t max_intervals_per_row = 128U);

} // namespace mcr::render
