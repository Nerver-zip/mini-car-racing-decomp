#pragma once

#include <array>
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
// recurrence matches FUN_0044fcb0. The single-argument call uses a local
// stream. The overload borrows the caller's current cosmetic stream.
class NativeSkidRasterPool {
public:
    void add_record(const NativeSkidRasterRecord& record);
    void add_record(const NativeSkidRasterRecord& record, std::uint32_t& shared_state) {
        rng_state_ = shared_state;
        add_record(record);
        shared_state = rng_state_;
    }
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

// 0x4395a2..ae: SBB EAX,EAX sign-fills the entire register before
// AND AL,0xfe and ADD EAX,6. A nonzero layer therefore gives 4.
[[nodiscard]] constexpr std::uint16_t native_skid_visibility_mode(std::int32_t layer) noexcept {
    return layer == 0 ? 6U : 4U;
}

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

// Per-wheel raster point of a running skid line (driver +0xb10). The original
// projects it only on the seed tick (FUN_00424f80, 0x40b62d); every later walk
// starts from it and writes the stepped endpoint back (0x43970b, 0x4397af).
// Coordinates are course-raster, independent of the camera.
struct NativeSkidWheelTrail {
    std::optional<NativeSkidRasterPoint> point;
    std::uint64_t tick{};
    std::uint8_t pattern_state{};

    [[nodiscard]] NativeSkidRasterPoint start(
        std::uint64_t current_tick,
        NativeSkidRasterPoint projected) const noexcept {
        return point && current_tick == tick + 1U ? *point : projected;
    }
    void store(std::uint64_t current_tick,
               NativeSkidRasterPoint endpoint) noexcept {
        point = endpoint;
        tick = current_tick;
    }
};

// Port of FUN_004392d0's bounded RGB565 raster composition: full marks use
// 0x2104 and the final 1,200 ticks blend each covered pixel toward that color.
[[nodiscard]] bool composite_native_skid_records_rgb565(
    std::span<std::uint16_t> pixels, std::int32_t width, std::int32_t height,
    std::int32_t camera_x, std::int32_t camera_y,
    std::span<const NativeSkidPersistentRecord> records) noexcept;

// Per-pixel gate of the type-1 sprite blitter FUN_00401120: a run covers
// [left_x, right_x) and is skipped when its code meets the layer mask
// (0x6 on the ground, 0x4 above it).
[[nodiscard]] std::optional<std::uint16_t> native_sprite_visibility_code(
    const NativeVisibilityRuns& runs, std::int32_t top, std::int32_t x,
    std::int32_t y) noexcept;
[[nodiscard]] bool native_sprite_pixel_visible(
    const NativeVisibilityRuns& runs, std::int32_t top, std::int32_t x,
    std::int32_t y, std::uint16_t mask) noexcept;

// FUN_00438020 tests the first span whose right endpoint is >= X. Unlike
// sprite blits, the selected endpoint is inclusive (0x438433..0x43849d).
[[nodiscard]] bool native_weapon_pixel_visible(
    const NativeVisibilityRuns& runs, std::int32_t top, std::int32_t x,
    std::int32_t y, std::uint16_t mask) noexcept;

// Mode-1 scanlines operate at twice the horizontal target resolution. The
// original consumer includes the transformed right endpoint when selecting a run.
[[nodiscard]] std::optional<std::uint16_t> native_visibility_mode1_code(
    const NativeVisibilityRuns& runs, std::int32_t top, std::int32_t x2,
    std::int32_t y) noexcept;
// Same lookup for `columns` horizontal samples per pixel. FUN_004137a0 doubles
// the span endpoints for levels 1 and 2 (0x413815..0x413831) and leaves them
// in screen pixels at level 0; the face rasterizers take the first run whose
// endpoint is >= x (0x41473a..0x41474f, 0x414be3..0x414bf8).
[[nodiscard]] std::optional<std::uint16_t> native_visibility_sample_code(
    const NativeVisibilityRuns& runs, std::int32_t top, std::int32_t x,
    std::int32_t y, std::int32_t columns) noexcept;

// Apply the RGB565 half-intensity branch of FUN_00417050 to a projected
// polygon and its row runs. This is a bounded software surface operation.
// A supplied solid color selects the original non-realistic shadow mode.
[[nodiscard]] std::uint16_t original_flat_ground_shadow_rgb565(std::uint32_t rgb) noexcept;
[[nodiscard]] bool apply_native_ground_shadow_rgb565(
    std::span<std::uint16_t> pixels, std::int32_t width, std::int32_t height,
    std::span<const NativeProjectedVertex> polygon,
    const NativeVisibilityRuns& runs, std::int32_t top, std::uint16_t mask,
    std::optional<std::uint16_t> flat_color = std::nullopt);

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

inline constexpr std::size_t kNativeSmokeNoiseWidth = 32U;
inline constexpr std::size_t kNativeSmokeNoiseRows = 256U;
inline constexpr std::size_t kNativeSmokeKindCount = 6U;

// Input puff tuple matching FUN_00413320's per-wheel trail reader for
// FUN_0043a7d0's quad-ribbon builder (kinds 0..5, default 1 = drift smoke).
struct NativeSmokeTrailPuffInput {
    double x{};
    double y{};
    double z{};
    std::int16_t lifetime{};
    std::uint16_t sequence{};
    std::uint8_t kind{1U};
    std::uint8_t layer{};
    float dir_x{};
    float dir_y{};
};

struct NativeSmokeRibbonVertex {
    std::int32_t x_16_16{};
    std::int16_t y{};
    std::int16_t v_across{};
    std::int16_t u_along{};
};

// One quad segment generated by FUN_0043a7d0 + FUN_00439d10 + FUN_00439f40,
// ready for FUN_0043a090 RGB565 compositing.
struct NativeSmokeRibbonQuad {
    std::array<NativeSmokeRibbonVertex, 4U> vertices{};
    std::int32_t alpha0{};
    std::int32_t alpha1{};
    std::int32_t u0{};
    std::int32_t u1{};
    std::uint8_t kind{1U};
    std::uint8_t layer{};
    NativeVisibilityBounds bounds{};
    std::optional<NativeVisibilityRuns> visibility_runs;
    std::int32_t visibility_top{};
};

// FUN_004399a0 (0x439ac5..0x439b16): builds the 256x32 radial/alpha LUT
// indexed by [alpha_row * 32 + col].
[[nodiscard]] std::array<std::uint8_t, kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth>
build_native_smoke_alpha_lut() noexcept;

// FUN_0043aa10 / FUN_00439b20: pre-shifted RGB565 {R, G, B} masks for
// puff kinds 0..5, lit or 1/3-shadowed (`vis_code & 1`).
[[nodiscard]] std::array<std::uint16_t, 3U>
native_smoke_kind_rgb565_components(std::uint8_t kind, bool shadowed) noexcept;

// FUN_00439b20 (0x439b71..0x439ba0): half-width world scale per kind 0..5.
[[nodiscard]] float native_smoke_kind_scale(std::uint8_t kind) noexcept;

// FUN_0043a7d0 + FUN_00439d10 + FUN_00439eb0: builds projected ribbon quads
// from a wheel's newest-to-oldest puff trail (requires at least 2 puffs).
[[nodiscard]] std::vector<NativeSmokeRibbonQuad> build_native_smoke_ribbon_quads(
    std::span<const NativeSmokeTrailPuffInput> trail_puffs,
    std::span<const float, 16U> camera_matrix,
    std::array<float, 2U> course_offsets,
    std::int32_t camera_x,
    std::int32_t camera_y,
    std::int32_t surface_width,
    std::int32_t surface_height,
    const NativeVisibilityGrid* visibility_grid = nullptr);

// FUN_0043a090 (0x43a090..0x43a744): rasterizes smoke/dust ribbon quads onto
// the resolved RGB565 frame using the 256x32 noise table (VA 0x46484c),
// visibility occlusion/shadow runs, and RGB565 channel blending.
[[nodiscard]] bool composite_native_smoke_ribbons_rgb565(
    std::span<std::uint16_t> pixels,
    std::int32_t width,
    std::int32_t height,
    std::span<const NativeSmokeRibbonQuad> quads,
    std::span<const std::uint8_t, kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth>
        noise_table) noexcept;

} // namespace mcr::render
