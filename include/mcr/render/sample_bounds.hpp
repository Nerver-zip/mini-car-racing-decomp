#pragma once

#include "mcr/render/native_ghost_blend.hpp"

#include <algorithm>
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

    template <class Visit> void each_pixel(std::size_t width, std::size_t rows, Visit visit) const {
        if (empty())
            return;
        for (auto y = top / rows; y <= bottom / rows; ++y) {
            for (auto x = left / 2; x <= right / 2; ++x) {
                const auto first = (y * rows * width + x) * 2;
                visit(y * width + x, first, rows == 2 ? first + 2 * width : first);
            }
        }
    }
    // Zero samples leave the destination untouched. Duplicating the horizontal
    // pair on a 2x1 surface gives the same integer channel average as resolving
    // those two samples once. The Time Trial ghost has its own half-opacity pass.
    void composite(std::span<std::uint16_t> pixels, std::size_t surface_width,
                   std::size_t race_rows, std::span<const std::uint16_t> supersample_pixels,
                   std::span<const std::uint8_t> covered, bool opaque) const {
        const auto sample = [&](std::size_t i) {
            return covered[i] ? supersample_pixels[i] : std::uint16_t{};
        };
        each_pixel(surface_width, race_rows, [&](auto index, auto top, auto bottom) {
            auto &destination = pixels[index];
            const std::array values{sample(top), sample(top + 1), sample(bottom),
                                    sample(bottom + 1)};
            if (opaque)
                destination = native_opaque_car_2x2_rgb565(values, destination);
            else if (race_rows == 2)
                destination = native_ghost_2x2_rgb565(values, destination);
            else
                destination = native_ghost_rgb565(values[0], values[1], destination);
        });
    }
};

} // namespace mcr::render
