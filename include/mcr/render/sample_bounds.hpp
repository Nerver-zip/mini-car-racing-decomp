#pragma once

#include "mcr/render/native_ghost_blend.hpp"
#include "mcr/render/sample_grid.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace mcr::render {

// Inclusive bounds of samples actually written by one car or fragment.
// Clearing just this rectangle allows the next object to reuse the buffer.
// Expand to full destination pixels when resolving a partially covered pair.
struct SampleBounds {
    std::size_t left{std::numeric_limits<std::size_t>::max()}, right{};
    std::size_t top{std::numeric_limits<std::size_t>::max()}, bottom{};

    void cover(std::size_t x, std::size_t y) noexcept {
        left = std::min(left, x);
        right = std::max(right, x);
        top = std::min(top, y);
        bottom = std::max(bottom, y);
    }
    [[nodiscard]] bool empty() const noexcept { return top > bottom; }

    void clear(std::span<std::uint8_t> mask, std::size_t pitch) const {
        for (auto y = top; y <= bottom; ++y)
            std::fill_n(mask.data() + y * pitch + left, right - left + 1, 0);
    }

    // Visits each destination pixel touched by the bounds with the indices of
    // its samples in a buffer `width * grid.horizontal` samples wide: left
    // top, right top, left bottom, right bottom. Missing samples repeat the
    // available ones, so a 2x1 pixel is {a, b, a, b} and a 1x1 pixel {a, a, a, a}.
    template <class Visit>
    void each_pixel(std::size_t width, SampleGrid grid, Visit visit) const {
        if (empty())
            return;
        // Compile-time grids keep the per-pixel index arithmetic free of
        // divisions; the three Options levels are the only grids.
        switch (grid.level()) {
        case 0:
            each_pixel_in<1, 1>(width, visit);
            break;
        case 2:
            each_pixel_in<2, 2>(width, visit);
            break;
        default:
            each_pixel_in<2, 1>(width, visit);
            break;
        }
    }
    // Zero samples leave the destination untouched. Duplicating the horizontal
    // pair on a 2x1 surface gives the same integer channel average as resolving
    // those two samples once. The Time Trial ghost has its own half-opacity pass.
    // Level 0 has no resolve: each covered sample is the pixel (0x41389d).
    void composite(std::span<std::uint16_t> pixels, std::size_t surface_width, SampleGrid grid,
                   std::span<const std::uint16_t> supersample_pixels,
                   std::span<const std::uint8_t> covered, bool opaque) const {
        const auto sample = [&](std::size_t i) {
            return covered[i] ? supersample_pixels[i] : std::uint16_t{};
        };
        each_pixel(surface_width, grid, [&](auto index, const auto &at) {
            auto &destination = pixels[index];
            if (!grid.resolved()) {
                if (covered[at[0]])
                    destination = supersample_pixels[at[0]];
                return;
            }
            const std::array values{sample(at[0]), sample(at[1]), sample(at[2]), sample(at[3])};
            if (opaque)
                destination = native_opaque_car_2x2_rgb565(values, destination);
            else if (grid.vertical == 2)
                destination = native_ghost_2x2_rgb565(values, destination);
            else
                destination = native_ghost_rgb565(values[0], values[1], destination);
        });
    }
  private:
    template <std::size_t Columns, std::size_t Rows, class Visit>
    void each_pixel_in(std::size_t width, Visit &visit) const {
        const auto pitch = width * Columns;
        const auto below = Rows == 2U ? pitch : std::size_t{};
        const auto first_x = left / Columns, last_x = right / Columns;
        const auto first_y = top / Rows, last_y = bottom / Rows;
        for (auto y = first_y; y <= last_y; ++y) {
            const auto row = y * Rows * pitch;
            for (auto x = first_x; x <= last_x; ++x) {
                const auto first = row + x * Columns;
                const auto second = first + Columns - 1U;
                visit(y * width + x,
                      std::array<std::size_t, 4>{first, second, first + below, second + below});
            }
        }
    }

  public:
    // Whether any sample of a pixel is covered.
    [[nodiscard]] static bool any(std::span<const std::uint8_t> covered,
                                  const std::array<std::size_t, 4> &at) noexcept {
        return covered[at[0]] || covered[at[1]] || covered[at[2]] || covered[at[3]];
    }
};

} // namespace mcr::render
