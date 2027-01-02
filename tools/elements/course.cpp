#include "course.hpp"

#include "../classic/circuits.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>

namespace studio::elements {

Course::Course(std::vector<Turn> turns, bool closed) : closed_(closed) {
    std::vector<Knot> knots;
    for (const auto &t : turns)
        knots.push_back(at_uv(t.u, t.v, 0, t.width, t.radius));
    path_ = Path::corners(std::move(knots), closed, .56F);
    // The corners in driving order. Each lies a little beside the road, and the road may
    // pass the same place twice, so look only near the distance that the plan gives.
    const std::size_t n = turns.size();
    std::vector<float> plan(n);
    const auto corner = [&](std::size_t i) { return P2{turns[i].u, turns[i].v}; };
    const auto sweep = [&](std::size_t i) {
        if (!closed && (i == 0 || i + 1 == n))
            return 0.F;
        const P2 a = unit(corner(i) - corner((i + n - 1) % n)),
                 b = unit(corner((i + 1) % n) - corner(i));
        return std::abs(std::atan2(cross(a, b), dot(a, b)));
    };
    const auto half = [&](std::size_t i) { return turns[i].radius * sweep(i) / 2; };
    const auto cut = [&](std::size_t i) { return turns[i].radius * std::tan(sweep(i) / 2); };
    for (std::size_t i = 1; i < n; ++i)
        plan[i] = plan[i - 1] + half(i - 1) + half(i) + length(corner(i) - corner(i - 1)) -
                  cut(i - 1) - cut(i);
    float whole = plan[n - 1];
    if (closed)
        whole += half(n - 1) + half(0) + length(corner(0) - corner(n - 1)) - cut(n - 1) - cut(0);
    const float scale = path_.length() / whole;
    for (std::size_t i = 0; i < n; ++i) {
        const P2 target = uv(turns[i].u, turns[i].v);
        float best = 1e9F, place = 0;
        // A closed path starts somewhere on its first corner.
        const float first = closed ? path_.where(uv(turns[0].u, turns[0].v)) : 0.F;
        const float guess = first + plan[i] * scale;
        for (float d = -2.5F; d <= 2.5F; d += .02F) {
            const float far = length(flat(path_.at(guess + d).p) - target);
            if (far < best)
                best = far, place = guess + d;
        }
        corners_.push_back(place);
    }
}

float Course::at(float corner) const {
    const auto n = static_cast<float>(corners_.size());
    const float turns = closed_ ? std::floor(corner / n) : 0.F;
    const float inside = corner - turns * n;
    const auto i = std::min(static_cast<std::size_t>(inside), corners_.size() - 1);
    const float from = corners_[i];
    const float to = i + 1 < corners_.size() ? corners_[i + 1]
                     : closed_               ? corners_[0] + path_.length()
                                             : path_.length();
    return mix(from, to, inside - static_cast<float>(i)) + turns * path_.length();
}

namespace {
// The side view of a ramp: a bend at its foot, a straight part and a bend at its top.
struct Piece {
    float rise, steep, foot, top; // lengths of the two bends
    float whole;
    struct Shape {
        float foot, top, steep; // how sharp the bends are, and the steepest slope
    };
    static constexpr std::array<Shape, 6> shapes{{{.34F, .092F, .32F},
                                                  {.09F, .055F, .32F},
                                                  {.50F, .16F, .32F},
                                                  {.24F, .80F, .32F},
                                                  {.30F, .60F, .22F},
                                                  {.20F, 1.0F, .17F}}};
    Piece(float by, Bend bend) : Piece(by, shapes[static_cast<std::size_t>(bend)]) {}
    Piece(float by, const Shape &shape) : rise(by) {
        const auto [low, high, limit] = shape;
        const float up = std::abs(by);
        steep = std::min(limit, std::sqrt(2 * up / (1 / low + 1 / high)));
        foot = steep / low, top = steep / high;
        whole = foot + top + (up - steep * (foot + top) / 2) / steep;
    }
    // The height gained after a distance, for both directions.
    [[nodiscard]] float at(float d) const {
        // A drop is the same ramp from its other end.
        const float up = std::abs(rise), x = std::clamp(rise > 0 ? d : whole - d, 0.F, whole);
        float y = up - steep * (whole - x) * (whole - x) / (2 * top);
        if (x < foot)
            y = steep * x * x / (2 * foot);
        else if (x < whole - top)
            y = steep * (x - foot / 2);
        return rise > 0 ? y : y - up;
    }
};
} // namespace

Course &Course::decks(float first, std::vector<Ramp> ramps, std::vector<Hump> humps) {
    const float around = path_.length(), origin = at(0);
    struct Laid {
        float s;
        Piece piece;
        bool sharp; // stays as drawn
    };
    std::vector<Laid> laid;
    float level = first;
    const auto end = [&] { return laid.empty() ? -1e9F : laid.back().s + laid.back().piece.whole; };
    const auto lay = [&](float s, const Piece &piece, bool sharp) {
        if (s < end() - .02F)
            throw std::runtime_error("ramps overlap before " + std::to_string(s));
        laid.push_back({s, piece, sharp}), level += piece.rise;
    };
    std::size_t hump = 0;
    const auto humps_before = [&](float s) {
        for (; hump < humps.size() && at(humps[hump].at) - origin < s; ++hump) {
            const auto &h = humps[hump];
            const float middle = at(h.at) - origin;
            const Piece up(h.high, {.40F, .90F, h.up}),
                down(-h.high - h.below, {.24F, .90F, h.down});
            lay(middle - h.top / 2 - up.whole, up, true), lay(middle + h.top / 2, down, true);
        }
    };
    for (const auto &ramp : ramps) {
        if (ramp.at >= 0)
            humps_before(at(ramp.at) - origin);
        const Piece piece(ramp.to - level, ramp.bend);
        lay(ramp.at < 0 ? end() : at(ramp.at) - origin - piece.whole / 2, piece,
            ramp.bend != Bend::even && ramp.bend != Bend::soft);
    }
    humps_before(around);
    if (std::abs(level - first) > 1e-4F)
        throw std::runtime_error("the ramps do not lead back to the first height");
    const auto height = [&](float s) {
        float d = s - origin;
        d -= around * std::floor(d / around);
        float z = first;
        for (const auto &one : laid)
            z += one.piece.at(d - one.s);
        return z;
    };
    Grade grade{.hold = 3.F, .upright = .14F, .keep = {}};
    for (const auto &[s, piece, sharp] : laid) {
        if (!sharp)
            continue;
        const float middle = origin + s + piece.whole / 2;
        grade.keep.push_back({flat(path_.at(middle).p), piece.whole / 2 + .25F});
        steep_.push_back({origin + s, origin + s + piece.whole, 1, 0});
        // In the air from the upper end of a climb, or from the start of a drop.
        const float lip = origin + s + (piece.rise > 0 ? piece.whole - piece.top : 0);
        airs_.push_back({lip - .2F, lip + 4.4F, 1, 0});
    }
    const int count = static_cast<int>(std::ceil(around / .05F));
    std::vector<Knot> dense;
    for (int i = 0; i < count; ++i) {
        const float s = around * static_cast<float>(i) / static_cast<float>(count);
        const auto q = path_.at(s);
        dense.push_back({q.p.x, q.p.y, height(s), q.width, 0});
    }
    // The corners keep their shares of the length through the small changes below.
    const float one = corners_[0];
    path_ = Path::points(std::move(dense), closed_).graded(grade);
    const auto move = [&](float &s) { s = one + (s - one) * path_.length() / around; };
    for (float &s : corners_)
        move(s);
    for (auto *spans : {&steep_, &airs_})
        for (auto &span : *spans)
            move(span.from), move(span.to);
    return *this;
}

Road &circuit(Work &w, const char *name, const Course &course, float start) {
    auto &t = w.track;
    t.route_minimap = true;
    w.margin_x = 410, w.margin_y = 275;
    auto &road = t.road(name, course.path());
    t.start = course.at(start);
    // No car returns on a steep ramp, and `drive` expects flights behind it.
    for (const auto &span : course.steep())
        t.no_lines.push_back({span.from - .3F, span.to + .3F, 1, 0});
    t.airs.insert(t.airs.end(), course.airs().begin(), course.airs().end());
    return road;
}

void bridge(Road &road, const Course &course, float at, float half) {
    road.level.set(course.at(at) - half, course.at(at) + half, 1);
}

Road &fork(Work &w, const char *name, const Course &course) {
    auto &t = w.track;
    const auto &route = t.route().path;
    const auto meets = [&](float s) { return route.where(flat(course.path().at(s).p)); };
    const float from = meets(0), to = meets(course.path().length());
    // Its heights lead evenly from the one end to the other, and follow the main road near it.
    const float length = course.path().length(), low = route.at(from).p.z, high = route.at(to).p.z;
    std::vector<Knot> dense;
    const int count = static_cast<int>(std::ceil(length / .05F));
    for (int i = 0; i <= count; ++i) {
        const float s = length * static_cast<float>(i) / static_cast<float>(count);
        const auto q = course.path().at(s);
        dense.push_back({q.p.x, q.p.y, mix(low, high, smooth(.15F, .85F, s / length)), q.width, 0});
    }
    auto &side = t.road(name, Path::points(std::move(dense), false).joined(route));
    t.branches.push_back({t.roads.size() - 1, from, to, {}});
    return side;
}

void verge(Road &road, const Course &course, float corner, float wide, float reach) {
    const float middle = course.at(corner), ease = .62F * reach;
    float bend = 0;
    for (float d = -.6F; d < .65F; d += .1F)
        bend += road.path.at(middle + d).bend;
    (bend > 0 ? road.extra_right : road.extra_left)
        .set(middle - reach + ease, middle + reach - ease, wide, ease);
}

void checkpoints(Track &t, const Course &course, std::initializer_list<float> corners) {
    for (const float corner : corners)
        t.checkpoints.push_back(course.at(corner));
}

void seat(Work &w) {
    auto &t = w.track;
    const auto flat_floor = [](V &p) {
        if (std::abs(p.z) < .0006F)
            p.z = 0.F;
    };
    for (auto &p : t.vertices)
        flat_floor(p);
    for (auto &wall : t.walls)
        for (auto &p : wall.points)
            flat_floor(p);
    classic::place_grid(t);
    // Twelve painted places, as in the earlier batches, all level and square to the start line. The
    // file holds the first eight of them.
    const auto &route = t.route();
    const auto pole = route.path.at(classic::grid(t, 0).s);
    for (int i = 0; i < classic::places; ++i) {
        const auto [s, side] = classic::grid(t, i);
        const auto at = route.path.at(s);
        const V nose = classic::seated(t, {s, side});
        if (std::abs(nose.z - t.grid[1].z) > .03F || dot(at.way, pole.way) < .9998F)
            throw std::runtime_error("the grid is not on a level straight");
        for (const float x : {-.385F, .085F})
            for (const float y : {-.13F, .13F}) {
                const P2 corner = flat(nose) + at.way * x + at.left() * y;
                if (t.floors(corner).empty() ||
                    route.path.nearest(corner, 4, &nose.z).distance > at.width / 2 - .03F)
                    throw std::runtime_error("the grid is wider than the road");
            }
    }
}

} // namespace studio::elements
