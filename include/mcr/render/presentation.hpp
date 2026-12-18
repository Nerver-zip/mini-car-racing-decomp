#pragma once

// How a finished picture reaches the window. Three sizes stay separate:
//   logical  coordinates used by menus, HUD and input (640x480 today)
//   internal pixels the picture is rendered at (equal to logical today)
//   output   pixels of the window or screen it is finally scaled into
// The SDL menu path and the OpenGL race path share this arithmetic, so a
// screen occupies the same pixels on both sides of a menu/race handoff and
// the pointer maps back to the same logical point. No SDL or GL here.

#include <algorithm>
#include <cstdint>

namespace mcr::render {

struct Extent {
    int width{};
    int height{};
    [[nodiscard]] constexpr bool empty() const noexcept { return width <= 0 || height <= 0; }
    bool operator==(const Extent &) const = default;
};

// Whole-number scaling falls back to fit when the output is smaller than
// the logical picture, so the picture is never cropped.
enum class ScalePolicy : std::uint8_t { fit, integer };
enum class Sampling : std::uint8_t { nearest, linear };

struct OutputPolicy {
    ScalePolicy scale{ScalePolicy::fit};
    Sampling sampling{Sampling::nearest};
    bool operator==(const OutputPolicy &) const = default;
};

// Output pixels from the top left. Empty for a minimized window.
struct Viewport {
    int x{};
    int y{};
    int width{};
    int height{};
    [[nodiscard]] constexpr bool empty() const noexcept { return width <= 0 || height <= 0; }
    bool operator==(const Viewport &) const = default;
};

struct LogicalPoint {
    float x{};
    float y{};
    // False in the bars around the picture. The coordinates then lie outside
    // the logical extent, which still lets a held slider follow the pointer.
    bool inside{};
};

[[nodiscard]] constexpr Viewport place_picture(Extent logical, Extent output,
                                               ScalePolicy policy) noexcept {
    if (logical.empty() || output.empty())
        return {};
    const std::int64_t lw = logical.width, lh = logical.height;
    const std::int64_t ow = output.width, oh = output.height;
    std::int64_t width{}, height{};
    const auto whole = std::min(ow / lw, oh / lh);
    if (policy == ScalePolicy::integer && whole >= 1) {
        width = whole * lw;
        height = whole * lh;
    } else if (ow * lh <= oh * lw) {
        width = ow;
        height = std::max<std::int64_t>(1, (2 * ow * lh + lw) / (2 * lw));
    } else {
        height = oh;
        width = std::max<std::int64_t>(1, (2 * oh * lw + lh) / (2 * lh));
    }
    return {static_cast<int>((ow - width) / 2), static_cast<int>((oh - height) / 2),
            static_cast<int>(width), static_cast<int>(height)};
}

// x and y are output pixels; window coordinates need the pixel density first.
[[nodiscard]] constexpr LogicalPoint to_logical(const Viewport &view, Extent logical, float x,
                                                float y) noexcept {
    if (view.empty() || logical.empty())
        return {-1.0F, -1.0F, false};
    const float lx = (x - static_cast<float>(view.x)) * static_cast<float>(logical.width) /
                     static_cast<float>(view.width);
    const float ly = (y - static_cast<float>(view.y)) * static_cast<float>(logical.height) /
                     static_cast<float>(view.height);
    return {lx, ly,
            x >= static_cast<float>(view.x) && y >= static_cast<float>(view.y) &&
                x < static_cast<float>(view.x + view.width) &&
                y < static_cast<float>(view.y + view.height)};
}

// One frame's sizes. `internal` may differ from `logical` without moving the
// picture, the HUD or the pointer (tests/render/presentation_test.cpp).
struct Presentation {
    Extent logical{};
    Extent internal{};
    Viewport output{};
};

[[nodiscard]] constexpr Presentation present_picture(Extent logical, Extent internal, Extent output,
                                                     ScalePolicy policy) noexcept {
    return {logical, internal.empty() ? logical : internal, place_picture(logical, output, policy)};
}

} // namespace mcr::render
