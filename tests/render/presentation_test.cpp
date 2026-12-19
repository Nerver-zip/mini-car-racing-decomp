#include "mcr/render/presentation.hpp"

#include <cmath>
#include <iostream>

namespace {
using namespace mcr::render;
int failures = 0;
void check(bool ok, const char *what) {
    if (ok)
        return;
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
}
constexpr Extent frame{640, 480};

constexpr bool near(float a, float b) { return a - b < 0.01F && b - a < 0.01F; }
} // namespace

int main() {
    constexpr auto fit = ScalePolicy::fit;
    constexpr auto whole = ScalePolicy::integer;
    static_assert(place_picture(frame, {1920, 1080}, fit) == Viewport{240, 0, 1440, 1080});
    static_assert(place_picture(frame, {1920, 1080}, whole) == Viewport{320, 60, 1280, 960});
    static_assert(place_picture(frame, {640, 480}, whole) == Viewport{0, 0, 640, 480});
    static_assert(place_picture(frame, {780, 500}, fit) == Viewport{56, 0, 667, 500});
    // Portrait, 4:3 and fractional sizes.
    static_assert(place_picture(frame, {1080, 1920}, fit) == Viewport{0, 555, 1080, 810});
    static_assert(place_picture(frame, {1080, 1920}, whole) == Viewport{220, 720, 640, 480});
    static_assert(place_picture(frame, {2880, 2160}, fit) == Viewport{0, 0, 2880, 2160});
    static_assert(place_picture(frame, {2880, 2160}, whole) == Viewport{160, 120, 2560, 1920});
    // Below 1x an integer picture shrinks instead of being cropped.
    static_assert(place_picture(frame, {400, 400}, whole) == Viewport{0, 50, 400, 300});
    static_assert(place_picture(frame, {639, 480}, whole) == place_picture(frame, {639, 480}, fit));
    // Minimized and degenerate windows.
    static_assert(place_picture(frame, {0, 0}, fit).empty());
    static_assert(place_picture(frame, {-4, 480}, whole).empty());
    static_assert(place_picture({0, 480}, {640, 480}, fit).empty());
    static_assert(!place_picture(frame, {1, 1}, fit).empty());
    static_assert(!to_logical({}, frame, 1, 1).inside);

    // The picture never leaves the output, keeps its shape and stays centred.
    for (int w = 1; w < 4200; w += 37)
        for (int h = 1; h < 2400; h += 41)
            for (const auto policy : {fit, whole}) {
                const auto v = place_picture(frame, {w, h}, policy);
                check(v.x >= 0 && v.y >= 0 && v.x + v.width <= w && v.y + v.height <= h,
                      "picture inside the output");
                check(std::abs(v.width * 3 - v.height * 4) <= 4, "4:3 kept within one pixel");
                check(std::abs(w - v.width - 2 * v.x) <= 1 && std::abs(h - v.height - 2 * v.y) <= 1,
                      "centred");
                if (policy == whole && w >= 640 && h >= 480)
                    check(v.width % 640 == 0 && v.height % 480 == 0, "whole multiple");
            }

    // Corners map to the corner pixels; bars are outside.
    const auto view = place_picture(frame, {1920, 1080}, whole);
    auto p = to_logical(view, frame, 320, 60);
    check(p.inside && near(p.x, 0) && near(p.y, 0), "top left corner");
    p = to_logical(view, frame, 1599.5F, 1019.5F);
    check(p.inside && p.x < 640 && p.x > 639 && p.y < 480 && p.y > 479, "bottom right corner");
    check(!to_logical(view, frame, 319.9F, 500).inside, "left bar");
    check(!to_logical(view, frame, 1600, 500).inside, "right bar");
    check(!to_logical(view, frame, 900, 59).inside && !to_logical(view, frame, 900, 1020).inside,
          "top and bottom bars");
    check(to_logical(view, frame, 300, 500).x < 0, "a drag into the bar keeps its direction");

    // A larger internal target moves neither the picture nor the pointer.
    const auto plain = present_picture(frame, {}, {1920, 1080}, fit);
    const auto dense = present_picture(frame, {2560, 1920}, {1920, 1080}, fit);
    check(plain.internal == frame && dense.internal == Extent{2560, 1920}, "internal extent");
    check(plain.output == dense.output && plain.logical == dense.logical,
          "output and logical geometry do not depend on the internal extent");
    const auto a = to_logical(plain.output, plain.logical, 960, 540);
    const auto b = to_logical(dense.output, dense.logical, 960, 540);
    check(near(a.x, b.x) && near(a.y, b.y) && near(a.x, 320) && near(a.y, 240), "pointer mapping");
    return failures ? 1 : 0;
}
