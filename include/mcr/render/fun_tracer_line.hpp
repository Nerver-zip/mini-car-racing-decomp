#pragma once

// Machine-gun (weapon 0) tracer: the original subtype-3 line draw.
//
// Decoded from the pinned executable (SHA-256 75df2508...): the line entry
// FUN_00437660 stores the endpoints in the line object, FUN_004377a0 walks the
// segment with a 16.16 DDA, and FUN_004379a0 blends one pixel per sample with a
// triangular weight. The layer mask, colour words and channel masks come from the
// object (FUN_00437930 and the 555/565 format fields). Evidence and the run-level
// comparison live in analysis/evidence/MCR-13-LASER-PRESENTATION.md.

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>

namespace mcr::render {

// Line object fields, named after the original offsets.
struct OriginalTracerLine {
    std::int32_t base_x{};  // object +0x74 (a1)
    std::int32_t base_y{};  // object +0x78 (a2)
    std::int32_t p1_x{};    // a3; object +0x44 = a3 - a1
    std::int32_t p1_y{};    // a4; object +0x48 = a4 - a2
    std::int32_t p2_x{};    // a5; object +0x3c = a5 - a1
    std::int32_t p2_y{};    // a6; object +0x40 = a6 - a2
    std::uint8_t layer{};   // a7; object +0x64 mask is 6 for layer 0, otherwise 4
    std::uint16_t mask_r{}; // object +0x1c
    std::uint16_t mask_g{}; // object +0x1e
    std::uint16_t mask_b{}; // object +0x20
    std::uint16_t colour_r{};  // object +0x7c, already shifted into the channel
    std::uint16_t colour_g{};  // object +0x80
    std::uint16_t colour_b{};  // object +0x84
};

// Tail point of a machine-gun shot, V = P - 0.025 D S, as the producer FUN_0041203c stores it.
// Per component the x87 sequence is (D * S) * 0.025f, then P - that, then fstps (round to
// float32). The x87 control word is 53-bit (MCR-13 pass V4), so each step is an IEEE double.
[[nodiscard]] std::array<float, 3U> original_tracer_tail_point(
    std::array<float, 3U> position, std::array<float, 3U> direction, float speed) noexcept;

// Screen point of a 3D point for the tracer, with the operand order of FUN_00423910 (head) and
// FUN_00423a20 (tail): X = ((z*m2 + y*m1) + x*m0 - bias0 + m3) + 0.5, Y = (bias1 - (z*m6 + y*m5 +
// x*m4 + m7)) + 0.5, each truncated towards zero and clamped to [-32767, 32767] (the int16 range).
// `matrix` is the view matrix at scene +0x1ac10 and `offsets` the bias pair at +0x1ac90/+0x1ac94.
[[nodiscard]] std::optional<std::array<std::int32_t, 2U>> original_tracer_screen_point(
    std::array<float, 3U> point, std::span<const float, 16U> matrix,
    std::array<float, 2U> offsets) noexcept;

// Colour words as FUN_00437930 computes them: an 8-bit channel is shifted right by
// (8 - bits) and left by the channel shift. The 0x00RRGGBB colour is pushed by
// FUN_00437610 as 0x00FFF080.
[[nodiscard]] OriginalTracerLine make_original_tracer_format(
    OriginalTracerLine line, std::uint32_t rgb, std::uint8_t r_bits, std::uint8_t r_shift,
    std::uint8_t g_bits, std::uint8_t g_shift, std::uint8_t b_bits, std::uint8_t b_shift) noexcept;

// FUN_004379a0 for one sample: the destination channel is blended towards the colour
// with weight w = triangle(T) / 2, using (dst & mask)*(255-w) + colour*w, then >> 8
// and masked again per channel.
[[nodiscard]] std::uint16_t blend_original_tracer_pixel(
    std::uint16_t destination, const OriginalTracerLine& line, std::uint32_t tracer_t) noexcept;

// Draw the segment into a row-major 16-bit raster. `pitch` is the row stride in pixels,
// `base_index` is the pixel index of the object origin, and `visible(x, y)` returns
// false for samples hidden by the course visibility runs (flags AND object mask).
// Samples are skipped outside [0, width) x [0, height) in the original's bounds order.
void draw_original_tracer_line(
    std::span<std::uint16_t> pixels, std::int32_t pitch, std::int32_t width, std::int32_t height,
    std::int32_t base_index, const OriginalTracerLine& line,
    const std::function<bool(std::int32_t, std::int32_t)>& visible = {});

}  // namespace mcr::render
