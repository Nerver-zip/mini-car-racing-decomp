#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <optional>
#include <variant>
#include <vector>
#include "mcr/render/native_scanline.hpp"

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
// Owned course-grid data decoded from the original resource. Bounds are
// converted from the payload's exclusive maxima to the run builder's limits.
struct NativeVisibilityMap {
    std::int32_t min_x{}, max_x{}, origin_y{}, row_limit{};
    std::size_t stride{};
    std::vector<NativeVisibilityCell> cells;
    [[nodiscard]] NativeVisibilityGrid grid() const noexcept {
        return {min_x, max_x, origin_y, row_limit, stride, cells};
    }
};

[[nodiscard]] std::optional<NativeVisibilityMap> decode_native_visibility_map(
    std::span<const std::byte> payload);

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

struct NativeSkidRasterPoint {
    std::int32_t x{};
    std::int32_t y{};
};

struct NativeSkidRasterRecord {
    std::int32_t x{};
    std::int32_t y{};
    // Bits 0-3 address (x,y), (x+1,y), (x,y+1), (x+1,y+1).
    std::uint8_t mask{};
};

inline constexpr std::size_t kOriginalSkidRasterRecordCapacity = 5000U;
inline constexpr std::int16_t kOriginalSkidLifetimeBase = 3600;
inline constexpr std::int16_t kOriginalSkidLifetimeSpread = 600;
inline constexpr std::int16_t kOriginalSkidFadeTicks = 1200;

struct NativeSkidPersistentRecord {
    std::int32_t x{};
    std::int32_t y{};
    std::uint8_t mask{};
    std::int16_t lifetime{};
};

// Owns the original raster-record shape and lifetime policy. The random
// recurrence matches FUN_0044fcb0, but this pool is not synchronized with the
// original executable's other consumers of that shared stream.
class NativeSkidRasterPool {
public:
    void add_record(const NativeSkidRasterRecord& record);
    void step_lifetimes(std::int32_t elapsed_ticks = 1);
    void clear() noexcept;

    [[nodiscard]] const std::vector<NativeSkidPersistentRecord>& records() const noexcept {
        return records_;
    }
    [[nodiscard]] std::uint32_t rng_state() const noexcept { return rng_state_; }
    [[nodiscard]] std::uint64_t generation() const noexcept { return generation_; }

private:
    [[nodiscard]] std::uint16_t next_random15() noexcept;
    std::vector<NativeSkidPersistentRecord> records_;
    // DAT_00470c4c is zero-initialized. Other original callers are not modeled.
    std::uint32_t rng_state_{};
    std::uint64_t generation_{};
};

struct NativeSkidRasterLine {
    std::vector<NativeSkidRasterRecord> records;
    NativeSkidRasterPoint endpoint{};
    std::uint8_t pattern_state{};
};

enum class NativeSkidRasterError {
    step_limit_exceeded,
};

using NativeSkidRasterResult =
    std::variant<NativeSkidRasterLine, NativeSkidRasterError>;

// Port of the pinned Asphalt Duell FUN_00439590 line walk (RVA 0x39590):
// dominant-axis stepping, signed 16.16 minor-axis increments, +0x8000 start
// rounding, strict signed-coordinate clipping, per-sample byte toggling, and
// the four visibility checks in FUN_00439850 (RVA 0x39850). Coordinates are
// in the same course-raster space as NativeVisibilityRuns. The finite step
// cap bounds malformed/off-screen native input; normal signed-16-bit raster
// spans are unaffected.
[[nodiscard]] NativeSkidRasterResult rasterize_native_skid_line(
    NativeSkidRasterPoint start, NativeSkidRasterPoint end,
    std::uint8_t initial_pattern_state,
    const NativeVisibilityRuns& visibility_runs, std::int32_t visibility_top,
    std::uint16_t visibility_mode);

// Port of FUN_004392d0's bounded RGB565 raster composition: full marks use
// 0x2104 and the final 1,200 ticks blend each covered pixel toward that color.
[[nodiscard]] bool composite_native_skid_records_rgb565(
    std::span<std::uint16_t> pixels, std::int32_t width, std::int32_t height,
    std::int32_t camera_x, std::int32_t camera_y,
    std::span<const NativeSkidPersistentRecord> records) noexcept;

// Mode-1 scanlines operate at twice the horizontal target resolution. The
// original consumer includes the transformed right endpoint when selecting a run.
[[nodiscard]] std::optional<std::uint16_t> native_visibility_mode1_code(
    const NativeVisibilityRuns& runs, std::int32_t top, std::int32_t x2,
    std::int32_t y) noexcept;

// Apply the RGB565 half-intensity branch of FUN_00417050 to a projected
// polygon and its row runs. This is a bounded software surface operation.
[[nodiscard]] bool apply_native_ground_shadow_rgb565(
    std::span<std::uint16_t> pixels, std::int32_t width, std::int32_t height,
    std::span<const NativeProjectedVertex> polygon,
    const NativeVisibilityRuns& runs, std::int32_t top, std::uint16_t mask);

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
// 16-bit-word buffer. The mode-1 helpers below model the bounded consumers;
// this does not establish behavior for unobserved modes or cameras.
[[nodiscard]] NativeVisibilityRunResult build_native_visibility_runs(
    const NativeVisibilityGrid& grid, NativeVisibilityBounds bounds,
    std::int32_t offset_x, std::int32_t offset_y,
    std::size_t max_intervals_per_row = 128U);

// One projected drift-smoke puff in course-raster space (FUN_0043a7d0 quad
// reduced to its screen footprint): the center, the grown radius in pixels and
// the age-faded alpha. The original quad's endpoints are the center offset by
// the unit planar velocity times the age-grown size
// ((24 - lifetime) / 24 * 0.03 for kind 1); the alpha is
// lifetime * 255 / 24.
struct NativeDriftSmokeRecord {
    std::int32_t x{};
    std::int32_t y{};
    std::int32_t radius{};
    std::uint8_t alpha{};
};

// Blends each record as a soft disk toward light gray. This models the
// FUN_0043a7d0/FUN_0043a090 age-grown, age-faded kind-1 puff visually; the
// original's gouraud table blend (0x46484c ramp with 0xFFFFFF/0xB0C0FF kind-1
// colors) is not bit-matched and the effect is kept subtle.
[[nodiscard]] bool composite_native_drift_smoke_rgb565(
    std::span<std::uint16_t> pixels, std::int32_t width, std::int32_t height,
    std::int32_t camera_x, std::int32_t camera_y,
    std::span<const NativeDriftSmokeRecord> records) noexcept;

} // namespace mcr::render
