#include "mcr/render/fun_tracer_line.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace mcr::render {

std::array<float, 3U> original_tracer_tail_point(
    std::array<float, 3U> position, std::array<float, 3U> direction, float speed) noexcept {
    // FUN_0041203c: fld D_i; fmul S; fmul [0x45c5f8] (0.025f); fsubr P_i; fstps V_i.
    std::array<float, 3U> tail{};
    for (std::size_t i = 0; i < tail.size(); ++i) {
        const double lag = (static_cast<double>(direction[i]) * static_cast<double>(speed)) *
                           static_cast<double>(0.025F);
        tail[i] = static_cast<float>(static_cast<double>(position[i]) - lag);
    }
    return tail;
}

std::optional<std::array<std::int32_t, 2U>> original_tracer_screen_point(
    std::array<float, 3U> point, std::span<const float, 16U> matrix,
    std::array<float, 2U> offsets) noexcept {
    // Every operand is a float widened exactly, and each step is one IEEE double operation.
    const auto x = static_cast<double>(point[0]);
    const auto y = static_cast<double>(point[1]);
    const auto z = static_cast<double>(point[2]);
    const auto m = [&](std::size_t i) { return static_cast<double>(matrix[i]); };

    double projected_x = z * m(2);
    projected_x = projected_x + y * m(1);
    projected_x = projected_x + x * m(0);
    projected_x = projected_x - static_cast<double>(offsets[0]);
    projected_x = projected_x + m(3);
    projected_x = projected_x + 0.5;

    double sum_y = z * m(6);
    sum_y = sum_y + y * m(5);
    sum_y = sum_y + x * m(4);
    sum_y = sum_y + m(7);
    double projected_y = static_cast<double>(offsets[1]) - sum_y;
    projected_y = projected_y + 0.5;

    // fistp with RC = chop (0x451f30), then the int16 clamp at 0x423b5a..0x423b8b.
    if (!std::isfinite(projected_x) || !std::isfinite(projected_y)) return std::nullopt;
    constexpr double kLow = -32767.0;
    constexpr double kHigh = 32767.0;
    const auto clamp = [&](double value) {
        return static_cast<std::int32_t>(std::clamp(std::trunc(value), kLow, kHigh));
    };
    return std::array<std::int32_t, 2U>{clamp(projected_x), clamp(projected_y)};
}

OriginalTracerLine make_original_tracer_format(
    OriginalTracerLine line, std::uint32_t rgb, std::uint8_t r_bits, std::uint8_t r_shift,
    std::uint8_t g_bits, std::uint8_t g_shift, std::uint8_t b_bits, std::uint8_t b_shift) noexcept {
    // FUN_00437930: ecx receives the 0x00RRGGBB colour; each channel is shifted right
    // by (8 - bits) and left by its shift, then stored at object +0x7c, +0x80, +0x84.
    const auto red = static_cast<std::uint32_t>((rgb >> 16U) & 0xffU);
    const auto green = static_cast<std::uint32_t>((rgb >> 8U) & 0xffU);
    const auto blue = static_cast<std::uint32_t>(rgb & 0xffU);
    line.colour_r = static_cast<std::uint16_t>((red >> (8U - r_bits)) << r_shift);
    line.colour_g = static_cast<std::uint16_t>((green >> (8U - g_bits)) << g_shift);
    line.colour_b = static_cast<std::uint16_t>((blue >> (8U - b_bits)) << b_shift);
    return line;
}

std::uint16_t blend_original_tracer_pixel(
    std::uint16_t destination, const OriginalTracerLine& line, std::uint32_t tracer_t) noexcept {
    // FUN_004379a0: tri(T) = T for T <= 255, otherwise 512 - T; w = tri / 2 (sar 1).
    const auto t = static_cast<std::int32_t>(tracer_t);
    const std::int32_t triangle = t <= 255 ? t : 0x200 - t;
    const std::int32_t weight = triangle / 2;
    const std::int32_t inverse = 255 - weight;
    const auto channel = [&](std::uint16_t mask, std::uint16_t colour) -> std::int32_t {
        const std::int32_t sum = (static_cast<std::int32_t>(destination & mask) * inverse) +
                                 (static_cast<std::int32_t>(colour) * weight);
        return (sum >> 8) & static_cast<std::int32_t>(mask);
    };
    return static_cast<std::uint16_t>(channel(line.mask_r, line.colour_r) |
                                      channel(line.mask_g, line.colour_g) |
                                      channel(line.mask_b, line.colour_b));
}

void draw_original_tracer_line(
    std::span<std::uint16_t> pixels, std::int32_t pitch, std::int32_t width, std::int32_t height,
    std::int32_t base_index, const OriginalTracerLine& line,
    const std::function<bool(std::int32_t, std::int32_t)>& visible) {
    // FUN_00437750 / FUN_004377a0: the segment runs from P1 to P2, both relative to
    // the base point a1/a2 (object +0x44/+0x48 and +0x3c/+0x40).
    const std::int32_t dx1 = line.p1_x - line.base_x;
    const std::int32_t dy1 = line.p1_y - line.base_y;
    const std::int32_t dx2 = line.p2_x - line.base_x;
    const std::int32_t dy2 = line.p2_y - line.base_y;
    const std::int32_t dxd = dx2 - dx1;
    const std::int32_t dyd = dy2 - dy1;

    const auto plot = [&](std::int32_t tracer_t, std::int32_t x, std::int32_t y) {
        if (visible && !visible(x, y)) return;
        const auto index = static_cast<std::int64_t>(base_index) + static_cast<std::int64_t>(pitch) * y + x;
        if (index < 0 || static_cast<std::size_t>(index) >= pixels.size()) return;
        const auto at = static_cast<std::size_t>(index);
        pixels[at] = blend_original_tracer_pixel(pixels[at], line, static_cast<std::uint32_t>(tracer_t));
    };

    if (std::abs(dxd) > std::abs(dyd)) {
        // x-major: N + 1 samples; y is a 16.16 walk rounded by +0.5 (0x8000).
        const std::int32_t steps = std::abs(dxd);
        const std::int32_t slope = (dyd * 65536) / steps;
        std::int32_t y_fixed = dy1 * 65536 + 0x8000;
        std::int32_t x = dx1;
        const std::int32_t step = dxd >= 0 ? 1 : -1;
        const std::int32_t increment = 500 / (steps + 1);
        std::int32_t tracer_t = 5;
        for (std::int32_t i = 0; i < steps + 1; ++i) {
            tracer_t += increment;
            const std::int32_t y = y_fixed >> 16;
            if (x >= 0 && x < width && y >= 0 && y < height) plot(tracer_t, x, y);
            x += step;
            y_fixed += slope;
        }
        return;
    }

    // y-major: the walk is along y; x is the 16.16 value. The original accepts x == width
    // in this branch (its guard is `jg`), so the same bound is kept here.
    std::int32_t steps = std::abs(dyd);
    if (steps == 0) steps = 1;
    const std::int32_t slope = (dxd * 65536) / steps;
    std::int32_t x_fixed = dx1 * 65536 + 0x8000;
    std::int32_t y = dy1;
    const std::int32_t step = dyd >= 0 ? 1 : -1;
    const std::int32_t increment = 500 / (steps + 1);
    std::int32_t tracer_t = 5;
    for (std::int32_t i = 0; i < steps + 1; ++i) {
        tracer_t += increment;
        const std::int32_t x = x_fixed >> 16;
        if (x >= 0 && x <= width && y >= 0 && y < height) plot(tracer_t, x, y);
        x_fixed += slope;
        y += step;
    }
}

}  // namespace mcr::render
