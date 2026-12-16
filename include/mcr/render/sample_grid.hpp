#pragma once

#include <cstddef>
#include <cstdint>

namespace mcr::render {

// Samples per output pixel of the race mesh renderer. FUN_00413450 stores the
// Options "Car Graphics" level at renderer +0x174 (0x41349e) and derives the
// grid from it: the x scale is doubled unless the level is 0 (0x4134df..e7),
// the y scale only at level 2 (0x4134eb..f6). FUN_00413700 divides the
// returned bounds by the same factors (0x413705..0x413792).
//
//   level 0 "Normal"     1x1, written directly into the frame
//   level 1 "Good"       2x1, resolved by FUN_00414d00
//   level 2 "Excellent"  2x2, resolved by FUN_00414d00 (0x414e3b)
struct SampleGrid {
    std::int32_t horizontal{2};
    std::int32_t vertical{1};

    [[nodiscard]] static constexpr SampleGrid for_level(std::uint32_t level) noexcept {
        if (level == 0U) return {1, 1};
        if (level == 2U) return {2, 2};
        return {2, 1};
    }
    // Renderer +0x174, which FUN_00413700 also passes to FUN_00413a60 as the
    // origin-alignment mode (odd x origins only at levels 1 and 2, odd y
    // origins only at level 2; 0x413d12..0x413d4a).
    [[nodiscard]] constexpr std::int32_t level() const noexcept {
        return horizontal == 1 ? 0 : (vertical == 2 ? 2 : 1);
    }
    // Levels 1 and 2 draw into the cleared sample buffer and resolve it;
    // level 0 calls neither resolve (0x41389d..0x4138c2).
    [[nodiscard]] constexpr bool resolved() const noexcept { return horizontal != 1; }
    [[nodiscard]] constexpr std::int32_t samples() const noexcept {
        return horizontal * vertical;
    }
    // Factor for row `row` of a projection matrix that already carries the
    // level-1 grid (x doubled, y single), as the captured race matrices do.
    // Powers of two keep float coefficients exact before 8.8 quantization.
    [[nodiscard]] constexpr float row_scale_from_good(std::size_t row) const noexcept {
        if (row == 0U) return horizontal == 1 ? 0.5F : 1.0F;
        if (row == 1U) return static_cast<float>(vertical);
        return 1.0F;
    }
    friend constexpr bool operator==(SampleGrid, SampleGrid) noexcept = default;
};

inline constexpr SampleGrid kNormalSamples = SampleGrid::for_level(0U);
inline constexpr SampleGrid kGoodSamples = SampleGrid::for_level(1U);
inline constexpr SampleGrid kExcellentSamples = SampleGrid::for_level(2U);

} // namespace mcr::render
