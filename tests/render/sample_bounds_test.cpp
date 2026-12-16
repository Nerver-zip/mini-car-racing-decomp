#include "mcr/render/material_diagnostic.hpp"
#include "mcr/render/sample_bounds.hpp"
#include <algorithm>
#include <iostream>
#include <random>
#include <vector>

namespace {
using namespace mcr::render;

bool compare(SampleGrid grid) {
    const auto rows = static_cast<std::size_t>(grid.vertical);
    const auto columns = static_cast<std::size_t>(grid.horizontal);
    // Reference implementation resolves the entire frame on each pass.
    // Change the rectangle and leave stale colors under the next cleared mask.
    constexpr std::size_t width = 19, height = 13;
    const auto samples = width * height * columns * rows;
    std::vector<std::uint16_t> image(width * height);
    std::mt19937 rng(0x1847U);
    for (auto &pixel : image)
        pixel = static_cast<std::uint16_t>(rng());
    auto expected = image;
    std::vector<std::uint16_t> colors(samples, 0xa1dd);
    std::vector<std::uint8_t> mask(samples);
    for (std::size_t n = 0; n < samples + 24; ++n) {
        SampleBounds bounds;
        const auto opaque = (n % 3) != 0;
        std::vector<std::uint16_t> ref(samples);
        const std::size_t writes = n < samples ? 1U : (n - samples) * 10U;
        for (std::size_t j = 0; j < writes; ++j) {
            const auto at = n < samples ? n : rng() % samples;
            bounds.cover(at % (width * columns), at / (width * columns));
            mask[at] = 1;
            ref[at] = colors[at] = j % 11 == 10 ? 0 : static_cast<std::uint16_t>(rng());
        }
        const auto covered = mask;
        bounds.composite(image, width, grid, colors, mask, opaque);
        bounds.clear(mask, width * columns);
        if (std::find(mask.begin(), mask.end(), 1) != mask.end())
            return false;
        if (columns == 1) {
            // Level 0 writes every covered sample, black included, and has
            // no translucent resolve (0x41389d..0x4138c2).
            for (std::size_t i = 0; i < expected.size(); ++i)
                if (covered[i])
                    expected[i] = ref[i];
        } else if (opaque) {
            const auto format = observed_wine_rgb565_pixel_format();
            if (rows == 2) {
                if (!resolve_native_2x_rgb16(ref, width * 2, height * 2, expected, width, 0, 0,
                                             format))
                    return false;
            } else {
                std::vector<std::uint32_t> pairs(width * height);
                for (std::size_t i = 0; i < pairs.size(); ++i)
                    pairs[i] = unsigned(ref[2 * i]) | (unsigned(ref[2 * i + 1]) << 16);
                if (!resolve_native_2x1_rgb16(pairs, width, height, expected, width, 0, 0, format))
                    return false;
            }
        } else {
            for (std::size_t i = 0; i < expected.size(); ++i) {
                const auto k = 2 * (i % width + (i / width) * rows * width);
                auto &d = expected[i];
                d = rows == 1
                        ? native_ghost_rgb565(ref[k], ref[k + 1], d)
                        : native_ghost_2x2_rgb565(
                              {ref[k], ref[k + 1], ref[k + width * 2], ref[k + width * 2 + 1]}, d);
            }
        }
        if (image != expected) {
            std::cerr << "resolve differs at pass " << n << " rows " << rows << '\n';
            return false;
        }
    }
    return true;
}
} // namespace
int main() {
    return compare(kGoodSamples) && compare(kExcellentSamples) && compare(kNormalSamples) ? 0 : 1;
}
