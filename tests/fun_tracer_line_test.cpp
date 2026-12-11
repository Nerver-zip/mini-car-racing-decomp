// Machine-gun tracer (original subtype-3 line draw, MCR-13 weapon 0): asset-free checks of
// the DDA sample positions, the triangular T schedule, the RGB565 blend and the bounds
// behaviour decoded from FUN_004377a0 and FUN_004379a0 (pinned executable SHA-256
// 75df2508...). Original-capture replay tests are added separately once the QA dump exists.
#include "mcr/render/fun_tracer_line.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {

using mcr::render::OriginalTracerLine;

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

// RGB565 format with the colour 0x00FFF080 as FUN_00437610 pushes it.
OriginalTracerLine rgb565_line() {
    OriginalTracerLine line{};
    line.mask_r = 0xF800U;
    line.mask_g = 0x07E0U;
    line.mask_b = 0x001FU;
    return mcr::render::make_original_tracer_format(line, 0x00FFF080U, 5, 11, 6, 5, 5, 0);
}

// Pixel index of (x, y) in a raster with the given pitch.
std::size_t at(int pitch, int x, int y) { return static_cast<std::size_t>(y * pitch + x); }

}  // namespace

int main() {
    // Colour words: R 255 -> 0xF800, G 240 -> 0x780, B 128 -> 0x10.
    {
        const auto line = rgb565_line();
        check(line.colour_r == 0xF800U, "red colour word is (R >> 3) << 11");
        check(line.colour_g == 0x0780U, "green colour word is (G >> 2) << 5");
        check(line.colour_b == 0x0010U, "blue colour word is B >> 3");
    }

    // Blend at T = 256 (triangle 256, weight 128) from a black destination:
    // R: (0xF800 * 128) >> 8 = 0x7C00 & 0xF800 = 0x7800
    // G: (0x0780 * 128) >> 8 = 0x03C0 & 0x07E0 = 0x03C0
    // B: (0x0010 * 128) >> 8 = 0x0008 & 0x001F = 0x0008
    {
        const auto line = rgb565_line();
        check(mcr::render::blend_original_tracer_pixel(0x0000U, line, 256U) == 0x7BC8U,
              "blend from black at T = 256 is 0x7BC8");
    }

    // Horizontal segment (0,2)-(4,2): x-major, N = 4, increment 500 / 5 = 100, so
    // T = 105, 205, 305, 405, 505 at x = 0..4 on row 2.
    {
        const int pitch = 8, width = 8, height = 8;
        std::vector<std::uint16_t> raster(static_cast<std::size_t>(pitch) * height, 0xFFFFU);
        OriginalTracerLine line = rgb565_line();
        line.p1_x = 0; line.p1_y = 2;
        line.p2_x = 4; line.p2_y = 2;
        mcr::render::draw_original_tracer_line(raster, pitch, width, height, 0, line);
        const std::uint32_t expected_t[] = {105U, 205U, 305U, 405U, 505U};
        for (int x = 0; x < 5; ++x) {
            const auto want = mcr::render::blend_original_tracer_pixel(0xFFFFU, line, expected_t[x]);
            check(raster[at(pitch, x, 2)] == want, "horizontal sample uses the T schedule");
        }
        check(raster[at(pitch, 5, 2)] == 0xFFFFU, "no sample past the P2 end");
        check(raster[at(pitch, 0, 1)] == 0xFFFFU, "no sample off the row");
    }

    // Reversed horizontal segment (4,2)-(0,2): the same five samples, walked backwards.
    {
        const int pitch = 8, width = 8, height = 8;
        std::vector<std::uint16_t> forward(static_cast<std::size_t>(pitch) * height, 0xFFFFU);
        std::vector<std::uint16_t> backward(forward);
        OriginalTracerLine line = rgb565_line();
        line.p1_x = 0; line.p1_y = 2; line.p2_x = 4; line.p2_y = 2;
        mcr::render::draw_original_tracer_line(forward, pitch, width, height, 0, line);
        OriginalTracerLine reversed = line;
        reversed.p1_x = 4; reversed.p2_x = 0;
        mcr::render::draw_original_tracer_line(backward, pitch, width, height, 0, reversed);
        // Reversal swaps the sample order: the first sample (T = 105) is now at x = 4.
        check(backward[at(pitch, 4, 2)] == forward[at(pitch, 0, 2)], "reversed segment starts at P1");
        check(backward[at(pitch, 0, 2)] == forward[at(pitch, 4, 2)], "reversed segment ends at P2");
    }

    // Vertical segment (1,0)-(1,3): y-major, M = 3, increment 500 / 4 = 125, so
    // T = 130, 255, 380, 505 at y = 0..3 on column 1.
    {
        const int pitch = 8, width = 8, height = 8;
        std::vector<std::uint16_t> raster(static_cast<std::size_t>(pitch) * height, 0xFFFFU);
        OriginalTracerLine line = rgb565_line();
        line.p1_x = 1; line.p1_y = 0;
        line.p2_x = 1; line.p2_y = 3;
        mcr::render::draw_original_tracer_line(raster, pitch, width, height, 0, line);
        const std::uint32_t expected_t[] = {130U, 255U, 380U, 505U};
        for (int y = 0; y < 4; ++y) {
            const auto want = mcr::render::blend_original_tracer_pixel(0xFFFFU, line, expected_t[y]);
            check(raster[at(pitch, 1, y)] == want, "vertical sample uses the T schedule");
        }
        check(raster[at(pitch, 1, 4)] == 0xFFFFU, "no vertical sample past P2");
    }

    // Y-major accepts x == width (the original's guard is `jg`): with width 4 and pitch 8 the
    // sample at x = 4 lands in the padding column; x = 5 is dropped.
    {
        const int pitch = 8, width = 4, height = 4;
        std::vector<std::uint16_t> raster(static_cast<std::size_t>(pitch) * height, 0xFFFFU);
        OriginalTracerLine line = rgb565_line();
        line.p1_x = 4; line.p1_y = 0; line.p2_x = 4; line.p2_y = 2;
        mcr::render::draw_original_tracer_line(raster, pitch, width, height, 0, line);
        check(raster[at(pitch, 4, 0)] != 0xFFFFU, "y-major draws at x == width");
        OriginalTracerLine outside = line;
        outside.p1_x = 5; outside.p2_x = 5;
        std::vector<std::uint16_t> none(raster.size(), 0xFFFFU);
        mcr::render::draw_original_tracer_line(none, pitch, width, height, 0, outside);
        check(none == std::vector<std::uint16_t>(raster.size(), 0xFFFFU), "y-major drops x > width");
    }

    // Visibility predicate: hidden samples are not written.
    {
        const int pitch = 8, width = 8, height = 8;
        std::vector<std::uint16_t> raster(static_cast<std::size_t>(pitch) * height, 0xFFFFU);
        OriginalTracerLine line = rgb565_line();
        line.p1_x = 0; line.p1_y = 2; line.p2_x = 4; line.p2_y = 2;
        mcr::render::draw_original_tracer_line(raster, pitch, width, height, 0, line,
            [](std::int32_t x, std::int32_t) { return x != 2; });
        check(raster[at(pitch, 2, 2)] == 0xFFFFU, "hidden sample is not written");
        check(raster[at(pitch, 1, 2)] != 0xFFFFU, "visible neighbour is written");
    }

    // Producer FUN_0041203c: V = float32(P - (D * S) * 0.025f), one double step per x87 op.
    {
        const std::array<float, 3U> p{1.0F, -2.5F, 0.25F};
        const std::array<float, 3U> d{0.6F, 0.8F, -0.1F};
        const float speed = 37.0F;
        const auto v = mcr::render::original_tracer_tail_point(p, d, speed);
        for (std::size_t i = 0; i < 3; ++i) {
            const double lag = (static_cast<double>(d[i]) * static_cast<double>(speed)) *
                               static_cast<double>(0.025F);
            check(v[i] == static_cast<float>(static_cast<double>(p[i]) - lag),
                  "tail component is the float32 store of P - (D S) 0.025f");
        }
    }

    // Projection FUN_00423910 / FUN_00423a20: truncation of x + 0.5 and the int16 clamp.
    {
        std::array<float, 16U> matrix{};
        matrix[0] = 1.0F;  // X = x + 0.5 (bias0 = 0); Y = bias1 + 0.5
        const std::array<float, 2U> offsets{0.0F, 20.0F};
        const auto a = mcr::render::original_tracer_screen_point({3.25F, 0.0F, 0.0F}, matrix, offsets);
        check(a && (*a)[0] == 3 && (*a)[1] == 20, "x + 0.5 truncates; Y uses bias1 minus the sum");
        const auto b = mcr::render::original_tracer_screen_point({-3.75F, 0.0F, 0.0F}, matrix, offsets);
        check(b && (*b)[0] == -3, "negative values truncate towards zero after + 0.5");
        const auto c = mcr::render::original_tracer_screen_point({40000.0F, 0.0F, 0.0F}, matrix, offsets);
        check(c && (*c)[0] == 32767, "X is clamped to the int16 maximum");
    }

    if (failures == 0) std::cout << "PASS: fun tracer line (DDA, T schedule, blend, bounds, visibility)\n";
    return failures == 0 ? 0 : 1;
}
