// Courses drawn the way the original draws them: corners on the eight directions of the
// picture's diagonal grid, joined by arcs, and level decks joined by short ramps. Everything
// else (walls, boosters, traps) is placed by corner number, so that it moves along when a
// corner does. 3.5 is the middle of the road from corner 3 to corner 4.
#pragma once

#include "catalogue.hpp"

#include <initializer_list>
#include <span>
#include <utility>
#include <vector>

namespace studio::elements {

struct Turn {
    float u, v, radius;
    float width{1.05F};
};
// A corner on the grid: `a` runs to the lower right of the picture, `b` to the upper right.
constexpr Turn turn(float a, float b, float radius, float width = 1.15F) {
    return {(a + b) * .70710678F, (b - a) * .70710678F, radius, width};
}

// How a ramp bends at its foot and at its top. A car at speed v leaves a crest that is sharper than
// 3 / v^2, and falls 1.5 t^2. Cars drive 2.2 to 4 units a second, and 5.5 behind boosters.
// - `even`: nobody leaves the road.    - `soft`: the same, longer, where it shares a bend.
// - `crisp`: short and steep, for climbs. Only boosted cars lift at its top.
// - `drop`: every car flies off its upper end and lands on the slope.
// - `roll`: half of a roller, up or down. Fast cars hop from crest to crest.
// - `leap`: a drop for boosted cars, with a long flat landing.
enum class Bend { even, soft, crisp, drop, roll, leap };
inline constexpr float next = -1; // directly behind the ramp before it
struct Ramp {
    float at, to; // the corner place of its middle, and the height behind it
    Bend bend{Bend::even};
};
// A table top: up, over a level `top`, and down again. The road behind it lies `below` the road
// before.
struct Hump {
    float at, high{.45F}, top{.3F};
    float up{.30F}, down{.30F}; // slopes
    float below{0.F};
};

class Course {
  public:
    explicit Course(std::vector<Turn> turns, bool closed = true);
    // Gives a closed plan its heights: level at `first`, then up and down the ramps in order.
    // The last one has to lead back to the first height.
    Course &decks(float first, std::vector<Ramp> ramps, std::vector<Hump> humps = {});
    // Distance from the first corner. Only differences and places on the path count.
    [[nodiscard]] float at(float corner) const;
    [[nodiscard]] const Path &path() const { return path_; }
    // Where the steep ramps are, and where cars may leave the road because of them.
    [[nodiscard]] const std::vector<Span> &steep() const { return steep_; }
    [[nodiscard]] const std::vector<Span> &airs() const { return airs_; }

  private:
    std::vector<float> corners_; // place of every corner
    Path path_;
    std::vector<Span> steep_, airs_;
    bool closed_;
};

// What every circuit of the collection shares: a closed road with a route minimap.
Road &circuit(Work &w, const char *name, const Course &course, float start);
// The road stands on a bridge where it passes `at`, `half` to either side.
void bridge(Road &road, const Course &course, float at, float half = 1.25F);
// A way that leaves the main road and returns to it. Its first and its last corner lie on the
// main road.
Road &fork(Work &w, const char *name, const Course &course);
// A broad crescent of rough ground outside a bend, `wide` in its middle: where the original lets
// a car run wide over snow or embers.
void verge(Road &road, const Course &course, float corner, float wide, float reach = 2.4F);
// Places checkpoints by corner, in driving order from the start.
void checkpoints(Track &t, const Course &course, std::initializer_list<float> corners);

// Takes the floor noise out of flat ground and seats the cars on the grid.
void seat(Work &w);

} // namespace studio::elements
