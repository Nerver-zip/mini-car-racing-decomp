#pragma once
#include "catalogue.hpp"
#include <algorithm>
#include <stdexcept>

namespace studio::classic {
struct Map {
    float x, y, scale, width;
    P2 point(float u, float v) const { return uv((u - x) * scale, (y - v) * scale); }
};
inline constexpr Map maps[]{{270, 390, .043F, 1.30F},
                            {906, 380, .034F, 1.52F},
                            {1615, 412, .061F, 1.22F},
                            {325, 1045, .054F, 1.25F},
                            {910, 1040, .037F, 1.42F}};
float height(int number, float s, float y);
void fit_surface(Track &track, int number);
void scenery(Work &w, int number);
// Time Trial uses slot 1 of the studio grid (+.22 on the first row).
struct Position {
    float s, side;
};
inline Position grid(const Track &t, int i) {
    return {
        t.onto(t.start - .42F - .62F * static_cast<float>(i / 2) - .1F * static_cast<float>(i % 2)),
        i % 2 ? -.22F : .22F};
}
// The slot marks the nose but contact is tested at the centre. On an uphill
// grid use the lowest centre height over the eight model offsets (.0892
// through .14995). Otherwise a stationary car bounces at the red light.
inline void seat_pole(Track &t) {
    auto &nose = t.grid[1];
    const auto way = polar(t.grid_yaw[1], 1);
    for (int mm = 89; mm <= 150; ++mm) {
        const auto floors = t.floors(flat(nose) - way * (.001F * static_cast<float>(mm)));
        if (floors.empty())
            throw std::runtime_error("pole has no surface");
        for (auto floor : floors)
            nose.z = std::min(nose.z, floor.z);
    }
}
} // namespace studio::classic
