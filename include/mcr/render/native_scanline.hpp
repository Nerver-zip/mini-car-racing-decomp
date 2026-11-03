#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace mcr::render {

// Screen-space inputs to the hash-pinned FUN_004142e0 edge walker. x is 16.16;
// y and UV are the signed 16-bit values consumed by the native face routine.
struct NativeProjectedVertex {
    std::int32_t x_16_16{};
    std::int16_t y{};
    std::int16_t u{};
    std::int16_t v{};
};

struct NativeScanlineSpan {
    std::int16_t y{};
    std::int16_t left_x{};
    std::int16_t right_x{}; // exclusive
    // Packed 16.16 U/V state and its signed-IDIV per-pixel increment. U is
    // stored in the high halfword and V in the low halfword, as in the x86
    // sampler's packed accumulator.
    std::uint32_t packed_uv{};
    std::uint32_t packed_uv_step{};
};

enum class NativeScanlineError {
    invalid_vertex_count,
    invalid_viewport,
    unsupported_intersection_count,
    idiv_overflow,
};

using NativeScanlineResult =
    std::variant<std::vector<NativeScanlineSpan>, NativeScanlineError>;

// Reproduces the edge and horizontal span arithmetic statically observed in
// FUN_004142e0 (canonical EXE SHA-256
// 75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af, RVA
// 0x142e0; pseudocode Evidence ev_4c6c23f3926bf5194490629c6b1ae87b5f4bd47e433c81a5142dad0564aa24d7,
// instruction Evidence ev_36db83f834eac8ecadabecc345778a2b87c7693116a694e82b55b66608bde9bb).
// Renderer-owned row masks and DirectDraw destination writes are separate
// consumers and are not represented by the returned spans.
[[nodiscard]] NativeScanlineResult rasterize_native_projected_polygon(
    std::span<const NativeProjectedVertex> vertices,
    std::int32_t viewport_width, std::int32_t viewport_height);

// Applies FUN_004142e0's packed UV-to-index expression to one interpolated
// scanline accumulator. `opaque_word` and sample_count come from its bound
// texture descriptor.
[[nodiscard]] std::optional<std::size_t> native_scanline_sample_index(
    std::uint32_t packed_uv, std::uint32_t opaque_word,
    std::size_t sample_count) noexcept;

} // namespace mcr::render
