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
                            {906, 380, .048F, 1.36F},
                            {1615, 412, .061F, 1.22F},
                            {325, 1045, .054F, 1.25F},
                            {910, 1040, .037F, 1.42F}};
float height(int number, float s, float y);
void fit_surface(Track &track, int number);
void scenery(Work &w, int number);

inline constexpr int columns = 4;
inline constexpr int rows = 3;
inline constexpr int places = columns * rows;

// Every car in a row shares an arc distance and a tangent. Leave 0.08
// outside the 0.26-wide reserved bodies where possible, and keep at
// least 0.022 between neighbours on the narrower bridge circuit.
struct Position {
    float s, side;
};
inline Position grid(const Track &t, int i) {
    constexpr float gaps = columns - 1;
    const float pitch = std::max(.282F, (t.route().path.at(t.start).width - .42F) / gaps);
    return {t.onto(t.start - .42F - .62F * static_cast<float>(i / columns)),
            pitch * (.5F * gaps - static_cast<float>(i % columns))};
}

// The slot marks the nose but contact is tested at the centre. On an uphill
// grid use the lowest centre height over the eight model offsets (.0892
// through .14995). Otherwise a stationary car bounces at the red light.
inline V seated(const Track &t, Position position) {
    const auto &road = t.route();
    V nose = road.on(position.s, position.side);
    const auto way = road.path.at(position.s).way;
    for (int mm = 89; mm <= 150; ++mm) {
        const auto floors = t.floors(flat(nose) - way * (.001F * static_cast<float>(mm)));
        if (floors.empty())
            throw std::runtime_error("grid position has no surface");
        for (auto floor : floors)
            nose.z = std::min(nose.z, floor.z);
    }
    return nose;
}

// The file holds two rows. Time Trial reads only slot 1. The third
// row stays in the authoring data and has the same markings and checks.
inline void place_grid(Track &t) {
    for (std::size_t slot = 0; slot < t.grid.size(); ++slot) {
        const int i = static_cast<int>(slot);
        const auto pos = grid(t, i < 2 ? 1 - i : i);
        t.grid[slot] = seated(t, pos);
        t.grid_yaw[slot] = t.route().path.at(pos.s).yaw();
    }
}
} // namespace studio::classic
