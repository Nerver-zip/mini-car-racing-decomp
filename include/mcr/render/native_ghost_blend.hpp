#pragma once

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

}  // namespace mcr::render
