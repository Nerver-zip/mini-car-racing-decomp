#pragma once

#include <array>
#include <cstdint>
#include <initializer_list>

namespace mcr::render {

// FUN_00415020: the anti-aliasing resolve of the Time Trial ghost. `first` and
// `second` are the two horizontal samples of a pixel; zero means uncovered.
// Each channel is the average of the samples, then the average with the
// destination, both rounded down.
[[nodiscard]] constexpr std::uint16_t native_ghost_rgb565(
    std::uint16_t first, std::uint16_t second, std::uint16_t destination) noexcept {
    if (first == 0U && second == 0U) return destination;
    const unsigned a = first != 0U ? first : destination;
    const unsigned b = second != 0U ? second : destination;
    unsigned result = 0U;
    for (const unsigned mask : {0xf800U, 0x07e0U, 0x001fU}) {
        const unsigned samples = (((a & mask) + (b & mask)) >> 1U) & mask;
        result |= ((samples + (destination & mask)) >> 1U) & mask;
    }
    return static_cast<std::uint16_t>(result);
}

// The 2x2 path of the same routine (0x4151a5), used with "Excellent": the four
// samples (zero replaced by the destination) are averaged, then averaged with
// the destination.
[[nodiscard]] constexpr std::uint16_t native_ghost_2x2_rgb565(
    std::array<std::uint16_t, 4U> samples, std::uint16_t destination) noexcept {
    if ((samples[0] | samples[1] | samples[2] | samples[3]) == 0U)
        return destination;
    unsigned result = 0U;
    for (const unsigned mask : {0xf800U, 0x07e0U, 0x001fU}) {
        unsigned sum = 0U;
        for (const auto sample : samples)
            sum += (sample != 0U ? sample : destination) & mask;
        const unsigned average = (sum >> 2U) & mask;
        result |= ((average + (destination & mask)) >> 1U) & mask;
    }
    return static_cast<std::uint16_t>(result);
}

}  // namespace mcr::render
