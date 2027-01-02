// What stands beside the roads of the local circuits, by day and by night.
#pragma once

#include "props.hpp"

#include <cmath>
#include <vector>

namespace studio::classic {

// A lamp's own surface.
int lit(Work &w, int color, float strength);
// The start line, the places of the cars, and the lamps of the countdown on an arch. A
// road that runs along the view would show an arch edge on and gets a mast instead.
void grid_marks(Work &w, int rail, int pale, int dark, int post, bool thin_arch = false);
// Whether a whole rectangle stays clear of every road and hides none behind it.
bool footprint_clear(const Land &land, const Frame &f, float hx, float hy, float top_z,
                     float margin);
// A pulsing lamp. What always burns is baked into the ground and only the rest is
// live, so together they light it once, and a race without the dynamic lighting
// still has the lamp.
void beacon(Scene &s, V at, V color, float strength, float reach, float hz, float depth,
            const char *tag, int layer = -1);
// The visible lines of the walls, whole across bridges and forks.
std::vector<Line3> wall_lines(const Track &track);
// Where a place lies on the pavement of a road: distance, side and width, or far outside.
V pavement(const Road &road, V point);
inline float inside_edge(V surface) { return surface.z * .5F - std::abs(surface.y); }
// Keeps the land below the shoulders of every road and open under its bridges.
void bed_roads(Mesh &m, const Track &t);

} // namespace studio::classic
