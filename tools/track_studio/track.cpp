#include "track.hpp"
#include "scene.hpp"
#include "tracer.hpp"

#include <map>
#include <set>
#include <stdexcept>
#include <tuple>

namespace studio {
namespace {

constexpr float step = .03F;

int clamp_cell(float v, float cell, int cells) {
    return std::clamp(static_cast<int>(std::floor(v / cell)) + cells / 2, 0, cells - 1);
}

} // namespace

// ---- paths -------------------------------------------------------------------

Path Path::smooth(std::vector<Knot> k, bool closed, float ease) {
    const int n = static_cast<int>(k.size());
    const auto at = [&](int i) -> const Knot & {
        return k[static_cast<std::size_t>(closed ? (i % n + n) % n : std::clamp(i, 0, n - 1))];
    };
    std::vector<Knot> dense;
    for (int i = 0; i < (closed ? n : n - 1); ++i) {
        const Knot &a = at(i), &b = at(i + 1);
        Knot before = at(i - 1), after = at(i + 2);
        if (!closed && i == 0) before = {2 * a.x - b.x, 2 * a.y - b.y, a.z, a.w, 0};
        if (!closed && i == n - 2) after = {2 * b.x - a.x, 2 * b.y - a.y, b.z, b.w, 0};
        // Centripetal steps keep the curve free of loops.
        const auto gap = [](const Knot &p, const Knot &q) {
            return std::max(1e-3F, std::pow(std::hypot(p.x - q.x, p.y - q.y), .5F));
        };
        const float t0 = 0, t1 = t0 + gap(before, a), t2 = t1 + gap(a, b), t3 = t2 + gap(b, after);
        const int steps =
            std::max(4, static_cast<int>(std::hypot(a.x - b.x, a.y - b.y) / (step * .5F)));
        for (int j = 0; j < steps; ++j) {
            const float f = static_cast<float>(j) / static_cast<float>(steps), t = mix(t1, t2, f);
            const auto curve = [&](float p0, float p1, float p2, float p3) {
                const float a1 = (t1 - t) / (t1 - t0) * p0 + (t - t0) / (t1 - t0) * p1;
                const float a2 = (t2 - t) / (t2 - t1) * p1 + (t - t1) / (t2 - t1) * p2;
                const float a3 = (t3 - t) / (t3 - t2) * p2 + (t - t2) / (t3 - t2) * p3;
                const float b1 = (t2 - t) / (t2 - t0) * a1 + (t - t0) / (t2 - t0) * a2;
                const float b2 = (t3 - t) / (t3 - t1) * a2 + (t - t1) / (t3 - t1) * a3;
                return (t2 - t) / (t2 - t1) * b1 + (t - t1) / (t2 - t1) * b2;
            };
            dense.push_back({curve(before.x, a.x, b.x, after.x), curve(before.y, a.y, b.y, after.y),
                             mix(a.z, b.z, f), mix(a.w, b.w, f * f * (3 - 2 * f)), 0});
        }
    }
    if (!closed) dense.push_back(k.back());
    Path path;
    path.finish(std::move(dense), closed, ease);
    return path;
}

Path Path::corners(std::vector<Knot> k, bool closed, float ease) {
    const int n = static_cast<int>(k.size());
    std::vector<Knot> dense;
    const auto line = [&](Knot a, Knot b) {
        const int steps =
            std::max(1, static_cast<int>(std::hypot(a.x - b.x, a.y - b.y) / (step * .5F)));
        for (int j = 0; j < steps; ++j) {
            const float f = static_cast<float>(j) / static_cast<float>(steps);
            dense.push_back(
                {mix(a.x, b.x, f), mix(a.y, b.y, f), mix(a.z, b.z, f), mix(a.w, b.w, f), 0});
        }
    };
    struct Corner {
        Knot in, out;
        P2 centre;
        float radius{}, from{}, sweep{};
    };
    std::vector<Corner> corners;
    for (int i = 0; i < n; ++i) {
        const Knot &b = k[static_cast<std::size_t>(i)];
        Corner c{b, b, {}, 0, 0, 0};
        if (closed || (i > 0 && i < n - 1)) {
            const Knot &a = k[static_cast<std::size_t>((i + n - 1) % n)],
                       &d = k[static_cast<std::size_t>((i + 1) % n)];
            const P2 u = unit(P2{b.x - a.x, b.y - a.y}), v = unit(P2{d.x - b.x, d.y - b.y});
            const float turn = std::atan2(cross(u, v), dot(u, v));
            const float la = std::hypot(b.x - a.x, b.y - a.y),
                        ld = std::hypot(d.x - b.x, d.y - b.y);
            const float tangent = std::tan(std::abs(turn) / 2);
            if (std::abs(turn) > 1e-3F && tangent < 50) {
                const float cut = std::min({b.r * tangent, la * .4999F, ld * .4999F});
                c.radius = cut / tangent;
                const P2 in = P2{b.x, b.y} - u * cut, out = P2{b.x, b.y} + v * cut;
                c.in = {in.x, in.y, mix(b.z, a.z, cut / la), mix(b.w, a.w, cut / la), 0};
                c.out = {out.x, out.y, mix(b.z, d.z, cut / ld), mix(b.w, d.w, cut / ld), 0};
                c.centre = in + left_of(u) * std::copysign(c.radius, turn);
                const P2 r = in - c.centre;
                c.from = std::atan2(r.y, r.x), c.sweep = turn;
            }
        }
        corners.push_back(c);
    }
    for (int i = 0; i < n; ++i) {
        const auto &c = corners[static_cast<std::size_t>(i)];
        if (c.radius > 0) {
            const int steps =
                std::max(3, static_cast<int>(std::abs(c.sweep) * c.radius / (step * .5F)));
            for (int j = 0; j < steps; ++j) {
                const float f = static_cast<float>(j) / static_cast<float>(steps);
                const P2 p = c.centre + polar(c.from + c.sweep * f, c.radius);
                dense.push_back({p.x, p.y, mix(c.in.z, c.out.z, f), mix(c.in.w, c.out.w, f), 0});
            }
        }
        if (i + 1 < n || closed) line(c.out, corners[static_cast<std::size_t>((i + 1) % n)].in);
    }
    if (!closed) dense.push_back(k.back());
    Path path;
    path.finish(std::move(dense), closed, ease);
    return path;
}

Path Path::points(std::vector<Knot> dense, bool closed, float ease) {
    Path path;
    path.finish(std::move(dense), closed, ease);
    return path;
}

void Path::finish(std::vector<Knot> dense, bool closed, float ease) {
    closed_ = closed;
    // Even steps along the ground.
    std::vector<float> s{0};
    const auto count = dense.size();
    for (std::size_t i = 1; i < count + (closed ? 1 : 0); ++i) {
        const auto &a = dense[i - 1], &b = dense[i % count];
        s.push_back(s.back() + std::hypot(a.x - b.x, a.y - b.y));
    }
    length_ = s.back();
    const int steps = std::max(8, static_cast<int>(length_ / step));
    const int many = closed ? steps : steps + 1;
    dots_.resize(static_cast<std::size_t>(many));
    std::size_t j = 0;
    for (int i = 0; i < many; ++i) {
        const float at = length_ * static_cast<float>(i) / static_cast<float>(steps);
        while (j + 2 < s.size() && s[j + 1] < at) ++j;
        const auto &a = dense[j % count], &b = dense[(j + 1) % count];
        const float f = clamp01((at - s[j]) / std::max(1e-9F, s[j + 1] - s[j]));
        dots_[static_cast<std::size_t>(i)] = {
            {mix(a.x, b.x, f), mix(a.y, b.y, f), mix(a.z, b.z, f)}, mix(a.w, b.w, f), at, {}};
    }
    // Rounds the crests and dips.
    const int reach = static_cast<int>(ease / (2 * step));
    for (int pass = 0; pass < 3 && reach > 0; ++pass) {
        std::vector<float> z(dots_.size());
        parallel(many, [&](int i) {
            float sum = 0;
            for (int d = -reach; d <= reach; ++d) {
                const int k =
                    closed ? ((i + d) % many + many) % many : std::clamp(i + d, 0, many - 1);
                sum += dots_[static_cast<std::size_t>(k)].p.z;
            }
            z[static_cast<std::size_t>(i)] = sum / static_cast<float>(2 * reach + 1);
        });
        for (std::size_t i = 0; i < dots_.size(); ++i) dots_[i].p.z = z[i];
    }
    for (int i = 0; i < many; ++i) {
        const auto pick = [&](int k) {
            return dots_[static_cast<std::size_t>(closed ? (k + many) % many
                                                         : std::clamp(k, 0, many - 1))]
                .p;
        };
        dots_[static_cast<std::size_t>(i)].way = unit(flat(pick(i + 1) - pick(i - 1)));
    }
    grid_.assign(static_cast<std::size_t>(cells_ * cells_), {});
    for (int i = 0; i < many; ++i) {
        const V p = dots_[static_cast<std::size_t>(i)].p;
        grid_[static_cast<std::size_t>(clamp_cell(p.y, cell_, cells_) * cells_ +
                                       clamp_cell(p.x, cell_, cells_))]
            .push_back(i);
    }
}

Path::Place Path::at(float s) const {
    const int many = static_cast<int>(dots_.size());
    const int steps = closed_ ? many : many - 1;
    if (closed_) s = s - std::floor(s / length_) * length_;
    s = std::clamp(s, 0.F, length_);
    const float f = s / length_ * static_cast<float>(steps);
    const int i = std::min(static_cast<int>(f), steps - 1);
    const float t = f - static_cast<float>(i);
    const auto dot_at = [&](int k) -> const Dot & {
        return dots_[static_cast<std::size_t>(closed_ ? (k % many + many) % many
                                                      : std::clamp(k, 0, many - 1))];
    };
    const Dot &a = dot_at(i), &b = dot_at(i + 1);
    Place place;
    place.p = mix(a.p, b.p, t), place.width = mix(a.w, b.w, t),
    place.way = unit(mix(a.way, b.way, t)), place.s = s;
    constexpr int span = 4;
    const Dot &before = dot_at(i - span), &after = dot_at(i + span);
    const float ds = 2 * span * length_ / static_cast<float>(steps);
    place.bend = std::atan2(cross(before.way, after.way), dot(before.way, after.way)) / ds;
    place.climb = (after.p.z - before.p.z) / ds;
    place.bank = mix(a.bank, b.bank, t);
    return place;
}

Path Path::graded(const Grade &grade) const {
    // Heights z and banks b at even places, so that the ground turns its slope
    // as little as possible: on one plane, along a bend k, z'' = k b and
    // b' = -k z'. The squares of both errors and of the distance to the drawing
    // are least where a linear system holds, which has few entries off its
    // diagonal if places from both ends of the way take turns.
    const int steps = std::max(8, static_cast<int>(length_ / .09F));
    const int n = closed_ ? steps : steps + 1;
    const double d = static_cast<double>(length_) / steps;
    const auto wrap = [&](int i) { return closed_ ? (i % n + n) % n : i; };
    std::vector<Place> at_;
    for (int i = 0; i < n; ++i) at_.push_back(at(static_cast<float>(i * d)));
    std::vector<double> hold(static_cast<std::size_t>(n), grade.hold),
        upright(static_cast<std::size_t>(n), grade.upright);
    for (int i = 0; i < n; ++i) {
        const auto &a = at_[static_cast<std::size_t>(i)];
        for (const auto &keep : grade.keep)
            if (studio::length(flat(a.p) - keep.p) < keep.reach)
                hold[static_cast<std::size_t>(i)] = upright[static_cast<std::size_t>(i)] = 1e5;
        for (int j = 0; j < n; ++j) {
            const auto &b = at_[static_cast<std::size_t>(j)];
            if (std::abs(a.p.z - b.p.z) > .15F &&
                studio::length(flat(a.p - b.p)) < (a.width + b.width) / 2 + .1F &&
                std::min(std::abs(i - j), closed_ ? n - std::abs(i - j) : n) * d > 1.8)
                hold[static_cast<std::size_t>(i)] =
                    std::max(hold[static_cast<std::size_t>(i)], 20.);
        }
    }
    constexpr int band = 13;
    const int many = 2 * n;
    std::vector<double> right;
    const auto row = [&](int i, int what) {
        const int folded = i < (n + 1) / 2 ? 2 * i : 2 * (n - 1 - i) + 1;
        return 2 * folded + what;
    };
    struct Term {
        int at;
        double by;
    };
    std::vector<double> goal_(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i)
        goal_[static_cast<std::size_t>(i)] = at_[static_cast<std::size_t>(i)].p.z;
    const auto solve = [&] {
        std::vector<std::array<double, band + 1>> m(static_cast<std::size_t>(many));
        right.assign(static_cast<std::size_t>(many), 0);
        const auto least = [&](std::initializer_list<Term> terms, double goal, double weight) {
            for (const auto &a : terms) {
                right[static_cast<std::size_t>(a.at)] += weight * a.by * goal;
                for (const auto &b : terms)
                    if (b.at <= a.at)
                        m[static_cast<std::size_t>(a.at)][static_cast<std::size_t>(a.at - b.at)] +=
                            weight * a.by * b.by;
            }
        };
        for (int i = 0; i < n; ++i) {
            const auto here = static_cast<std::size_t>(i);
            const double k = at_[here].bend;
            least({{row(i, 0), 1.}}, goal_[here], d * hold[here]);
            least({{row(i, 1), 1.}}, 0, d * upright[here]);
            if (closed_ || (i > 0 && i + 1 < n))
                least({{row(wrap(i - 1), 0), 1 / (d * d)},
                       {row(i, 0), -2 / (d * d)},
                       {row(wrap(i + 1), 0), 1 / (d * d)},
                       {row(i, 1), -k}},
                      0, d);
            if (closed_ || i + 1 < n) {
                const int next = wrap(i + 1);
                const double turn = (k + at_[static_cast<std::size_t>(next)].bend) / 2;
                least({{row(next, 1), 1 / d},
                       {row(i, 1), -1 / d},
                       {row(next, 0), turn / d},
                       {row(i, 0), -turn / d}},
                      0, d);
            }
        }
        for (int i = 0; i < many; ++i) { // Cholesky, within the band
            auto &mine = m[static_cast<std::size_t>(i)];
            for (int o = std::min(i, band); o >= 0; --o) {
                const auto &other = m[static_cast<std::size_t>(i - o)];
                double sum = mine[static_cast<std::size_t>(o)];
                for (int e = 1; e + o <= band && e <= i - o; ++e)
                    sum -=
                        mine[static_cast<std::size_t>(o + e)] * other[static_cast<std::size_t>(e)];
                mine[static_cast<std::size_t>(o)] =
                    o ? sum / other[0] : std::sqrt(std::max(1e-12, sum));
            }
        }
        for (int i = 0; i < many; ++i) {
            auto &v = right[static_cast<std::size_t>(i)];
            for (int o = 1; o <= std::min(i, band); ++o)
                v -= m[static_cast<std::size_t>(i)][static_cast<std::size_t>(o)] *
                     right[static_cast<std::size_t>(i - o)];
            v /= m[static_cast<std::size_t>(i)][0];
        }
        for (int i = many; i-- > 0;) {
            auto &v = right[static_cast<std::size_t>(i)];
            for (int o = 1; o <= band && i + o < many; ++o)
                v -= m[static_cast<std::size_t>(i + o)][static_cast<std::size_t>(o)] *
                     right[static_cast<std::size_t>(i + o)];
            v /= m[static_cast<std::size_t>(i)][0];
        }
    };
    solve();
    // Where the road would sink into the floor it lies flat on it instead.
    for (int pass = 0; pass < 12; ++pass) {
        bool sunk = false;
        for (int i = 0; i < n; ++i) {
            const auto here = static_cast<std::size_t>(i);
            const double lean = std::abs(right[static_cast<std::size_t>(row(i, 1))]) *
                                static_cast<double>(at_[here].width) / 2;
            if (hold[here] < 1e3 && right[static_cast<std::size_t>(row(i, 0))] - lean <
                                        static_cast<double>(grade.floor) - 1e-3)
                goal_[here] = static_cast<double>(grade.floor), sunk = true,
                hold[here] = upright[here] = 1e3;
        }
        if (!sunk) break;
        solve();
    }
    Path path = *this;
    for (auto &dot_ : path.dots_) {
        // A curve through four places keeps the slope free of corners.
        const double f = dot_.s / d;
        const int i = std::min(static_cast<int>(f), steps - 1);
        const auto t = static_cast<float>(f - i);
        const auto value = [&](int what) {
            const auto v = [&](int k) {
                return static_cast<float>(right[static_cast<std::size_t>(
                    row(closed_ ? wrap(k) : std::clamp(k, 0, n - 1), what))]);
            };
            const float a = v(i - 1), b = v(i), c = v(i + 1), e = v(i + 2);
            return b +
                   .5F * t * (c - a + t * (2 * a - 5 * b + 4 * c - e + t * (3 * (b - c) + e - a)));
        };
        dot_.p.z = value(0), dot_.bank = value(1);
    }
    return path;
}

Path Path::joined(const Path &other) const {
    Path path = *this;
    for (auto &dot_ : path.dots_) {
        const auto near = other.nearest(flat(dot_.p), 4.F, &dot_.p.z);
        if (near.distance > 1e8F) continue;
        const float apart = near.distance - (dot_.w + near.width) / 2;
        const float w = studio::smooth(.7F, .02F, apart);
        if (w <= 0) continue;
        const auto place = other.at(near.s);
        const P2 slope = place.way * place.climb + place.left() * place.bank;
        const float z = place.p.z + dot(slope, flat(dot_.p) - flat(place.p));
        dot_.p.z = mix(dot_.p.z, z, w),
        dot_.bank = mix(dot_.bank, dot(slope, left_of(dot_.way)), w);
    }
    return path;
}

Path::Near Path::nearest(P2 p, float reach, const float *z) const {
    Near best;
    float cost = reach * reach;
    int found = -1;
    const int cx = clamp_cell(p.x, cell_, cells_), cy = clamp_cell(p.y, cell_, cells_);
    const int rings = static_cast<int>(reach / cell_) + 1;
    for (int ring = 0; ring <= std::min(rings, cells_); ++ring) {
        if (found >= 0 && static_cast<float>(ring - 1) * cell_ > std::sqrt(cost)) break;
        for (int y = cy - ring; y <= cy + ring; ++y) {
            if (y < 0 || y >= cells_) continue;
            const bool rim = y == cy - ring || y == cy + ring;
            for (int x = cx - ring; x <= cx + ring; x += rim || ring == 0 ? 1 : 2 * ring) {
                if (x < 0 || x >= cells_) continue;
                for (const int i : grid_[static_cast<std::size_t>(y * cells_ + x)]) {
                    const auto &d = dots_[static_cast<std::size_t>(i)];
                    const P2 off = p - flat(d.p);
                    float c = dot(off, off);
                    if (z) c += (d.p.z - *z) * (d.p.z - *z) * 40.F;
                    if (c < cost) cost = c, found = i;
                }
            }
        }
    }
    if (found < 0) return best;
    const auto &d = dots_[static_cast<std::size_t>(found)];
    const P2 off = p - flat(d.p);
    const float ahead = dot(off, d.way);
    float s =
        d.s + (closed_ || (found > 0 && found + 1 < static_cast<int>(dots_.size())) ? ahead : 0.F);
    if (closed_) s = s - std::floor(s / length_) * length_;
    const auto place = at(s);
    best.s = s, best.side = dot(p - flat(place.p), place.left()),
    best.distance = studio::length(p - flat(place.p));
    best.z = place.p.z, best.width = place.width;
    return best;
}

float Along::at(float s, float length) const {
    float value = base_;
    for (const auto &span : spans_) {
        float from = span.from, to = span.to;
        // Around the start of a closed path.
        for (const float turn : {-length, 0.F, length}) {
            const float a = from + turn, b = to + turn;
            if (s < a - span.ease || s > b + span.ease) continue;
            const float w = span.ease > 0 ? std::min(studio::smooth(a - span.ease, a, s),
                                                     1.F - studio::smooth(b, b + span.ease, s))
                                          : 1.F;
            value = mix(value, span.value, w);
        }
    }
    return value;
}

// ---- roads ------------------------------------------------------------------

float Road::limit(float s) const {
    return path.closed() ? s - std::floor(s / path.length()) * path.length() : s;
}
bool Road::exists(float s) const {
    s = limit(s);
    return s >= from - 1e-4F && s <= to + 1e-4F && gap.at(s, path.length()) < .5F;
}
V Road::on(float s, float side, float up) const {
    const auto p = path.at(s);
    return p.beside(side, up + side * bank.at(p.s, path.length()));
}
V Road::edge(float s, int side) const { return on(s, side > 0 ? half(s, 1) : -half(s, -1)); }

void Track::boosters(const Road &on, float s, float side, int count, bool brake) {
    const auto place = on.path.at(s);
    for (int i = 0; i < count; ++i) {
        const float back = i == 0 ? 0.F : .2F * static_cast<float>((i + 1) / 2);
        const float over = i == 0 ? 0.F : (i % 2 ? .25F : -.25F) * static_cast<float>((i + 1) / 2);
        const float level = on.level.at(s, on.path.length());
        const V p = on.on(s - back, side + over);
        const float sign = brake ? 1.F : 1.F;
        records.push_back({brake ? Thing::brake : Thing::booster, p,
                           V{place.way.x * sign, place.way.y * sign, place.climb},
                           static_cast<int>(level)});
    }
}
void Track::thing(const Road &on, Thing kind, float s, float side) {
    const auto place = on.path.at(s);
    records.push_back({kind, on.on(s, side), lift(place.way, place.climb),
                       static_cast<int>(on.level.at(s, on.path.length()))});
}

// ---- drivable faces -----------------------------------------------------------

// Whether another surface continues at the same height.
bool Track::covers(int sheet, P2 p, float z, float tolerance) const {
    if (sheet < static_cast<int>(roads.size())) {
        const Road &road = roads[static_cast<std::size_t>(sheet)];
        if (road.no_deck) return false;
        const auto near = road.path.nearest(p, 4.F, &z);
        if (near.distance > 1e8F || !road.exists(near.s)) return false;
        if (near.side > road.half(near.s, 1) || near.side < -road.half(near.s, -1)) return false;
        if (std::abs(near.side) < near.distance - .02F) return false; // beyond an end
        return std::abs(road.on(near.s, near.side).z - z) < tolerance;
    }
    const Area &area = areas[static_cast<std::size_t>(sheet) - roads.size()];
    if (!inside(p, area.outline)) {
        bool near = false;
        for (std::size_t i = 0; area.reach > 0 && !near && i < area.outline.size(); ++i) {
            const P2 a = area.outline[i], way = area.outline[(i + 1) % area.outline.size()] - a;
            const float along = clamp01(dot(p - a, way) / std::max(1e-9F, dot(way, way)));
            near = length(p - (a + way * along)) < area.reach;
        }
        if (!near) return false;
    }
    for (const auto &hole : area.holes)
        if (inside(p, hole)) return false;
    return std::abs(area.z(p) - z) < tolerance;
}
bool Track::drivable(P2 p, float z, int but, float tolerance) const {
    const int count = static_cast<int>(roads.size() + areas.size());
    for (int i = 0; i < count; ++i)
        if (i != but && covers(i, p, z, tolerance)) return true;
    return false;
}

void Track::lay(const Road &road, Sheet &sheet, int number) const {
    if (road.no_deck) return;
    const float length = road.path.length();
    // How much the slope under a wheel changes per unit of the way, and how
    // much it differs between the sides beyond what a plane would.
    struct Shape {
        float turn{}, twist{};
    };
    const auto shape = [&](float s) {
        constexpr float reach = .08F;
        const auto a = road.path.at(s - reach), b = road.path.at(s + reach), c = road.path.at(s);
        const float bank_a = a.bank + road.bank.at(a.s, length),
                    bank_b = b.bank + road.bank.at(b.s, length);
        const P2 change =
            (b.way * b.climb + b.left() * bank_b) - (a.way * a.climb + a.left() * bank_a);
        return Shape{studio::length(change) / (2 * reach),
                     std::abs((bank_b - bank_a) / (2 * reach) + c.bend * c.climb)};
    };
    // Stations: close together in bends and where the slope changes, and
    // exactly where an edge meets another surface or anything changes.
    std::vector<float> stations;
    const auto add_run = [&](float from, float to) {
        stations.push_back(from);
        float s = from;
        while (s < to - 1e-4F) {
            const auto p = road.path.at(s);
            const float half = std::max(road.half(s, 1), road.half(s, -1));
            float ahead = .75F;
            const float bend =
                std::max(std::abs(p.bend), std::abs(road.path.at(std::min(to, s + .2F)).bend));
            if (bend > .02F)
                ahead = std::max(.09F,
                                 std::min(ahead, std::sqrt(8 * .006F / bend / (1 + half * bend))));
            // No corner between two faces that a wheel would notice.
            for (float look = 0; look < ahead && s + look < to; look += .05F)
                if (const float fine =
                        std::max(.05F, .004F / std::max(1e-6F, shape(s + look).turn));
                    fine < ahead)
                    ahead = std::max({.05F, fine, look});
            s = std::min(to, s + ahead);
            if (to - s < .04F) s = to;
            stations.push_back(s);
        }
    };
    // Parts without gaps.
    std::vector<std::pair<float, float>> runs;
    const float from = road.from, to = std::min(road.to, length);
    bool in = false;
    const int fine = static_cast<int>((to - from) / .01F);
    for (int i = 0; i <= fine; ++i) {
        const float s = from + (to - from) * static_cast<float>(i) / static_cast<float>(fine);
        const bool here = road.exists(s);
        if (here && !in) runs.push_back({s, to});
        if (!here && in) runs.back().second = s;
        in = here;
    }
    const bool whole =
        road.path.closed() && runs.size() == 1 && runs[0].second - runs[0].first > length - .02F;
    for (const auto &[a, b] : runs) {
        stations.clear();
        add_run(a, whole ? length : b);
        std::vector<float> cuts;
        for (const int side : {-1, 1}) {
            // Where this edge enters or leaves another surface.
            const auto joined = [&](float s) {
                const V p = road.edge(s, side);
                return drivable(flat(p), p.z, number);
            };
            bool before = joined(a);
            for (float s = a; s < b; s += .04F) {
                const float next = std::min(b, s + .04F);
                const bool now = joined(next);
                if (now != before) {
                    float low = s, high = next;
                    for (int i = 0; i < 12; ++i) {
                        const float middle = (low + high) / 2;
                        (joined(middle) == before ? low : high) = middle;
                    }
                    cuts.push_back((low + high) / 2);
                }
                before = now;
            }
        }
        for (const Along *value :
             {&road.layer, &road.open_left, &road.open_right, &road.rough, &road.surface})
            for (const auto &span : value->spans())
                for (const float turn : {-length, 0.F, length})
                    for (const float s : {span.from + turn, span.to + turn})
                        if (s > a + .02F && s < b - .02F) cuts.push_back(s);
        for (const float c : cuts) stations.push_back(c);
        std::sort(stations.begin(), stations.end());
        for (std::size_t i = 1; i < stations.size();) { // no slivers, but keep the cuts
            if (stations[i] - stations[i - 1] < .025F && stations.size() > 2) {
                const bool cut = std::find(cuts.begin(), cuts.end(), stations[i]) != cuts.end();
                const std::size_t drop = cut && i > 1 ? i - 1 : i;
                if (drop + 1 == stations.size())
                    stations.erase(stations.end() - 2);
                else
                    stations.erase(stations.begin() + static_cast<std::ptrdiff_t>(drop));
            } else {
                ++i;
            }
        }
        const auto first = sheet.v.size();
        // Strips along the road, more of them where it is twisted: then the two
        // halves of each face slope alike.
        int strips = 1;
        for (float s = a; s < b; s += .05F)
            strips = std::max(strips, static_cast<int>(std::ceil(road.path.at(s).width *
                                                                 shape(s).twist / .006F)));
        strips = std::min(strips, 6);
        const auto across = static_cast<std::size_t>(strips) + 3;
        const auto columns_at = [&](float s) {
            const float half = road.path.at(s).width / 2;
            std::vector<float> sides{-road.half(s, -1)};
            for (int i = 0; i <= strips; ++i)
                sides.push_back(
                    mix(-half, half, static_cast<float>(i) / static_cast<float>(strips)));
            sides.push_back(road.half(s, 1));
            return sides;
        };
        for (const float s : stations)
            for (const float side : columns_at(s)) sheet.v.push_back(road.on(s, side));
        const auto rows = stations.size() - 1;
        for (std::size_t i = 0; i < rows; ++i) {
            const float middle = (stations[i] + stations[i + 1]) / 2;
            const auto a4 = columns_at(stations[i]), b4 = columns_at(stations[i + 1]);
            const int level = static_cast<int>(road.layer.at(middle, length) + .5F);
            for (std::size_t c = 0; c + 1 < across; ++c) {
                const bool narrow_a = a4[c + 1] - a4[c] < 1e-3F,
                           narrow_b = b4[c + 1] - b4[c] < 1e-3F;
                if (narrow_a && narrow_b) continue;
                const bool beside = c == 0 || c + 2 == across;
                int flags = beside || road.rough.at(middle, length) > .5F ? 1 : 0;
                const int special = beside
                                        ? road.extra_surface
                                        : static_cast<int>(road.surface.at(middle, length) + .5F);
                if (special) flags = special << 2;
                const std::size_t next = whole && i + 1 == rows ? first : first + (i + 1) * across;
                const int v00 = static_cast<int>(first + i * across + c), v01 = v00 + 1;
                const int v10 = static_cast<int>(next + c), v11 = v10 + 1;
                // Seen from above clockwise: back right, back left, front left.
                const auto put = [&](int p, int q, int r) {
                    Face f;
                    f.v = {p, q, r}, f.level = level, f.flags = flags;
                    sheet.f.push_back(f);
                    sheet.open.push_back({false, false, false});
                };
                if (!narrow_a) put(v00, v01, v10);
                if (!narrow_b) put(v01, v11, v10);
            }
        }
        // The author may open the sides; the ends of a run are open.
        for (std::size_t i = sheet.f.size(); i-- > 0;) {
            auto &f = sheet.f[i];
            if (f.v[0] < static_cast<int>(first)) break;
            for (std::size_t e = 0; e < 3; ++e) {
                const auto p = static_cast<std::size_t>(f.v[e]) - first,
                           q = static_cast<std::size_t>(f.v[(e + 1) % 3]) - first;
                const auto row_p = p / across, row_q = q / across, col_p = p % across,
                           col_q = q % across;
                const float s =
                    (stations[row_p] +
                     (whole && row_q == 0 && row_p + 1 == rows ? length : stations[row_q])) /
                    2;
                if (row_p == row_q && !whole && (row_p == 0 || row_p == rows) && road.open_ends)
                    sheet.open[i][e] = true;
                if (row_p != row_q && col_p == col_q) {
                    const bool right = col_p <= 1, left = col_p + 2 >= across;
                    if ((right && road.open_right.at(s, length) > .5F) ||
                        (left && road.open_left.at(s, length) > .5F))
                        sheet.open[i][e] = true;
                }
            }
        }
    }
}

void Track::lay(const Area &area, Sheet &sheet, int number) const {
    const auto refine = [&](const std::vector<P2> &loop) {
        std::vector<P2> result;
        for (std::size_t i = 0; i < loop.size(); ++i) {
            const P2 a = loop[i], b = loop[(i + 1) % loop.size()];
            std::vector<float> cuts{0};
            const int pieces = std::max(1, static_cast<int>(std::ceil(length(b - a) / area.grain)));
            for (int j = 1; j < pieces; ++j)
                cuts.push_back(static_cast<float>(j) / static_cast<float>(pieces));
            const auto joined = [&](float t) {
                const P2 p = mix(a, b, t);
                return drivable(p, area.z(p), number);
            };
            const int fine = std::max(2, static_cast<int>(length(b - a) / .04F));
            bool before = joined(0);
            for (int j = 1; j <= fine; ++j) {
                const float next = static_cast<float>(j) / static_cast<float>(fine);
                const bool now = joined(next);
                if (now != before) {
                    float low = static_cast<float>(j - 1) / static_cast<float>(fine), high = next;
                    for (int k = 0; k < 12; ++k) {
                        const float middle = (low + high) / 2;
                        (joined(middle) == before ? low : high) = middle;
                    }
                    cuts.push_back((low + high) / 2);
                }
                before = now;
            }
            std::sort(cuts.begin(), cuts.end());
            float last = -1;
            for (const float t : cuts) {
                if ((t - last) * length(b - a) < .02F || (t > 0 && (1 - t) * length(b - a) < .02F))
                    continue;
                result.push_back(mix(a, b, t)), last = t;
            }
        }
        return result;
    };
    std::vector<P2> loop = refine(area.outline);
    const auto turn = [](const std::vector<P2> &p) {
        float sum = 0;
        for (std::size_t i = 0; i < p.size(); ++i) sum += cross(p[i], p[(i + 1) % p.size()]);
        return sum;
    };
    if (turn(loop) < 0) std::reverse(loop.begin(), loop.end());
    // Holes become part of the outline through a bridge to the nearest corner.
    std::vector<std::vector<P2>> holes;
    for (const auto &h : area.holes) {
        holes.push_back(refine(h));
        if (turn(holes.back()) > 0) std::reverse(holes.back().begin(), holes.back().end());
    }
    std::sort(holes.begin(), holes.end(), [](const auto &a, const auto &b) {
        const auto right = [](const auto &h) {
            float x = -1e9F;
            for (const P2 p : h) x = std::max(x, p.x);
            return x;
        };
        return right(a) > right(b);
    });
    const auto crosses = [](P2 a, P2 b, P2 c, P2 d) {
        const auto side = [](P2 p, P2 q, P2 r) { return cross(q - p, r - p); };
        return side(a, b, c) * side(a, b, d) < -1e-12F && side(c, d, a) * side(c, d, b) < -1e-12F;
    };
    // Whether the way from corner `i` to `p` begins inside the outline.
    const auto inward = [](const std::vector<P2> &p, std::size_t i, P2 to) {
        const P2 a = p[(i + p.size() - 1) % p.size()], b = p[i], c = p[(i + 1) % p.size()];
        const bool left_ = cross(b - a, to - b) > 1e-7F, right_ = cross(c - b, to - b) > 1e-7F;
        return cross(b - a, c - b) >= 0 ? left_ && right_ : left_ || right_;
    };
    for (std::size_t h = 0; h < holes.size(); ++h) {
        const auto &hole = holes[h];
        float best = 1e9F;
        std::size_t from = 0, to = 0;
        for (std::size_t i = 0; i < loop.size(); ++i)
            for (std::size_t j = 0; j < hole.size(); ++j) {
                const float d = length(loop[i] - hole[j]);
                if (d >= best) continue;
                bool clear = inward(loop, i, hole[j]) && inward(hole, j, loop[i]);
                const auto test = [&](const std::vector<P2> &other) {
                    for (std::size_t k = 0; clear && k < other.size(); ++k)
                        if (crosses(loop[i], hole[j], other[k], other[(k + 1) % other.size()]) ||
                            (length(other[k] - loop[i]) > 1e-5F &&
                             length(other[k] - hole[j]) > 1e-5F &&
                             to_segment(other[k], loop[i], hole[j]) < 1e-4F))
                            clear = false;
                };
                test(loop);
                for (std::size_t k = h; clear && k < holes.size(); ++k) test(holes[k]);
                if (clear) best = d, from = i, to = j;
            }
        if (best > 1e8F) throw std::runtime_error("no way to a hole in " + area.name);
        std::vector<P2> bridge;
        for (std::size_t j = 0; j <= hole.size(); ++j)
            bridge.push_back(hole[(to + j) % hole.size()]);
        bridge.push_back(loop[from]);
        loop.insert(loop.begin() + static_cast<std::ptrdiff_t>(from) + 1, bridge.begin(),
                    bridge.end());
    }
    for (const P2 p : loop) sheet.v.push_back(lift(p, area.z(p)));
    const auto pieces = triangulate(loop);
    float whole = turn(loop);
    for (std::size_t i = 0; i + 2 < pieces.size(); i += 3) {
        const P2 a = loop[static_cast<std::size_t>(pieces[i])],
                 b = loop[static_cast<std::size_t>(pieces[i + 1])],
                 c = loop[static_cast<std::size_t>(pieces[i + 2])];
        whole -= cross(b - a, c - a);
    }
    if (std::abs(whole) > .001F * turn(loop))
        throw std::runtime_error("the surface of " + area.name + " has a hole");
    for (std::size_t i = 0; i + 2 < pieces.size(); i += 3) {
        Face f;
        f.v = {pieces[i], pieces[i + 2], pieces[i + 1]}; // clockwise
        f.level = area.layer, f.flags = area.surface ? area.surface << 2 : area.rough ? 1 : 0;
        sheet.f.push_back(f);
        sheet.open.push_back({!area.walls, !area.walls, !area.walls});
    }
}

void Track::build() {
    for (auto &road : roads) road.layer = Along{};
    for (auto &area : areas) area.layer = 0;
    raise();
    arrange();
    raise();
    for (auto &r : records) // on the layer of the road below it
        for (const auto &floor : floors(flat(r.p)))
            if (std::abs(floor.z - r.p.z) < .06F) r.level = floor.level;
    lines.clear();
    draw_lines();
    check_returns();
}

// The game puts a destroyed car back on the last line it crossed, as far from
// its ends as it was then, but at least a tenth of the line from each.
bool Track::can_return(V left, V right) const {
    for (const float t : {.1F, .3F, .5F, .7F, .9F}) {
        const V p = mix(left, right, t), across = unit(right - left);
        const P2 ahead{-across.y, across.x};
        for (const float way : {-.1F, 0.F, .15F}) {
            const P2 q = flat(p) + ahead * way;
            bool floor_ = false;
            for (const auto &floor : floors(q)) floor_ |= std::abs(floor.z - p.z) < .1F;
            if (!floor_) return false;
            for (const auto &wall : walls)
                for (std::size_t i = 0; i + (wall.closed ? 0 : 1) < wall.points.size(); ++i) {
                    const V a = wall.points[i], b = wall.points[(i + 1) % wall.points.size()];
                    if (std::abs(a.z - p.z) < .3F && to_segment(q, flat(a), flat(b)) < .045F)
                        return false;
                }
        }
    }
    return true;
}

void Track::check_returns() const {
    for (const auto &line : lines) {
        if (can_return(line.a, line.b)) continue;
        const V p = (line.a + line.b) * .5F;
        const P2 q{(p.x + p.y) * std::sqrt(.5F), (p.y - p.x) * std::sqrt(.5F)};
        throw std::runtime_error("a car could not go on from the line at u " + std::to_string(q.x) +
                                 " v " + std::to_string(q.y));
    }
}

bool Track::flight(const Road &road, float s) const {
    const float length = road.path.length();
    const auto within = [&](float from, float to) {
        for (const float turn : {-length, 0.F, length})
            if (s >= from + turn && s <= to + turn) return true;
        return false;
    };
    for (const auto &span : road.gap.spans())
        if (within(span.from - .4F, span.to + 2.2F)) return true;
    if (&road == &route())
        for (const auto &span : airs)
            if (within(span.from, span.to)) return true;
    return false;
}

bool Track::flight(V p) const {
    for (const auto &road : roads) {
        const auto near = road.path.nearest(flat(p), 2.F, &p.z);
        if (near.distance < near.width / 2 + .4F && std::abs(near.z - p.z) < .4F &&
            flight(road, near.s))
            return true;
    }
    return false;
}

void Track::arrange() {
    stacks.clear();
    if (faces.empty()) return;
    Mesh mesh;
    for (const auto &f : faces) {
        std::array<std::uint32_t, 3> v;
        for (std::size_t i = 0; i < 3; ++i)
            v[i] = mesh.vertex(vertices[static_cast<std::size_t>(f.v[i])], {0, 0, 1}, {});
        mesh.face(v[0], v[1], v[2]);
    }
    const Tracer tracer(mesh);
    constexpr float grid_step = .05F;
    const std::size_t sheets = roads.size() + areas.size();
    struct Side {
        bool front{}, behind{};
    };
    std::vector<std::vector<Side>> found(sheets);
    for (std::size_t i = 0; i < sheets; ++i)
        found[i].resize(i < roads.size()
                            ? static_cast<std::size_t>(roads[i].path.length() / grid_step) + 1
                            : 1);
    const auto spot = [&](int sheet, V p) {
        if (sheet >= static_cast<int>(roads.size())) return std::size_t{0};
        const auto s = roads[static_cast<std::size_t>(sheet)].path.nearest(flat(p), 4.F, &p.z).s;
        return std::min(static_cast<std::size_t>(std::max(0.F, s) / grid_step),
                        found[static_cast<std::size_t>(sheet)].size() - 1);
    };
    // Places of one road that lie next to each other never hide each other.
    const auto apart = [&](int sheet, std::size_t a, int other, std::size_t b) {
        if (sheet != other) return true;
        if (sheet >= static_cast<int>(roads.size())) return false;
        const auto &road = roads[static_cast<std::size_t>(sheet)];
        float far = std::abs(static_cast<float>(a) - static_cast<float>(b)) * grid_step;
        if (road.path.closed()) far = std::min(far, road.path.length() - far);
        return far > 1.6F;
    };
    struct Sample {
        int sheet;
        std::size_t at;
        V p;
    };
    std::vector<Sample> samples;
    for (std::size_t i = 0; i < roads.size(); ++i) {
        const Road &road = roads[i];
        if (road.no_deck) continue;
        for (std::size_t k = 0; k < found[i].size(); ++k) {
            const float s = static_cast<float>(k) * grid_step;
            if (!road.exists(s)) continue;
            for (int c = 0; c <= 8; ++c)
                samples.push_back({static_cast<int>(i), k,
                                   road.on(s, mix(-road.half(s, -1) + .01F, road.half(s, 1) - .01F,
                                                  static_cast<float>(c) / 8))});
        }
    }
    for (std::size_t f = 0; f < faces.size(); ++f)
        if (sheets_[f] >= static_cast<int>(roads.size())) {
            const auto &v = faces[f].v;
            const V a = vertices[static_cast<std::size_t>(v[0])],
                    b = vertices[static_cast<std::size_t>(v[1])],
                    c = vertices[static_cast<std::size_t>(v[2])];
            for (int i = 1; i < 8; ++i)
                for (int j = 1; i + j < 8; ++j)
                    samples.push_back({sheets_[f], 0,
                                       a + (b - a) * (static_cast<float>(i) / 8) +
                                           (c - a) * (static_cast<float>(j) / 8)});
        }
    const V view = Camera::direction();
    // The parts of other surfaces that a line from `p` meets.
    const auto met = [&](const Sample &from, V p, V way,
                         const std::function<bool(int, std::size_t)> &put) {
        for (float t = .03F; t < 40;) {
            const auto hit = tracer.first({p, way}, t, 40);
            if (!hit.any()) return;
            const int sheet = sheets_[hit.triangle];
            const auto at = spot(sheet, p + way * hit.distance);
            if (apart(from.sheet, from.at, sheet, at) && !put(sheet, at)) return;
            t = hit.distance + .03F;
        }
    };
    const auto side = [&](int sheet, std::size_t at) -> Side & {
        return found[static_cast<std::size_t>(sheet)][at];
    };
    for (const auto &sample : samples) {
        met(sample, sample.p, view * -1.F, [&](int sheet, std::size_t at) {
            side(sheet, at).front = side(sample.sheet, sample.at).behind = true;
            return true;
        });
        // Above each other, also where the view passes between them.
        for (const auto &floor : floors(flat(sample.p))) {
            const int sheet = sheets_[static_cast<std::size_t>(floor.face)];
            const auto at = spot(sheet, lift(flat(sample.p), floor.z));
            if (std::abs(floor.z - sample.p.z) < .1F || !apart(sample.sheet, sample.at, sheet, at))
                continue;
            const bool above = floor.z > sample.p.z;
            (above ? side(sheet, at).front : side(sheet, at).behind) = true;
            (above ? side(sample.sheet, sample.at).behind : side(sample.sheet, sample.at).front) =
                true;
        }
    }
    // A car stands higher than the road and shows in front of a bridge farther
    // away: there the game must not take it for one below that bridge.
    const auto first = found;
    for (const auto &sample : samples) {
        if (side(sample.sheet, sample.at).front || side(sample.sheet, sample.at).behind) continue;
        for (const float up : {.05F, .1F, .15F})
            met(sample, sample.p + V{0, 0, up}, view, [&](int sheet, std::size_t at) {
                if (first[static_cast<std::size_t>(sheet)][at].front)
                    side(sample.sheet, sample.at).front = true;
                return false;
            });
    }
    for (std::size_t i = 0; i < areas.size(); ++i) {
        const auto &one = found[roads.size() + i][0];
        areas[i].layer = one.front;
        if (one.front && one.behind) stacks.push_back(lift(areas[i].outline[0]));
    }
    for (std::size_t i = 0; i < roads.size(); ++i) {
        auto &all = found[i];
        const int n = static_cast<int>(all.size());
        const bool closed = roads[i].path.closed();
        const auto wide = [&](bool Side::*which, int k, int reach) {
            for (int d = -reach; d <= reach; ++d) {
                const int j = closed ? ((k + d) % n + n) % n : std::clamp(k + d, 0, n - 1);
                if (all[static_cast<std::size_t>(j)].*which) return true;
            }
            return false;
        };
        // Cars reach over the edges of both roads. So the upper one keeps its layer
        // until even that no longer meets on the picture.
        constexpr int car = 14;
        std::vector<bool> high;
        bool told = false;
        for (int k = 0; k < n; ++k) {
            const auto &one = all[static_cast<std::size_t>(k)];
            const bool clash = one.front && one.behind;
            if (clash && !told)
                stacks.push_back(roads[i].path.at(static_cast<float>(k) * grid_step).p);
            told = clash;
            high.push_back(one.front || (!one.behind && wide(&Side::front, k, car)));
        }
        for (int k = 0; k < n;) {
            int end = k;
            while (end < n &&
                   high[static_cast<std::size_t>(end)] == high[static_cast<std::size_t>(k)])
                ++end;
            if (high[static_cast<std::size_t>(k)])
                roads[i].layer.set((static_cast<float>(k) - .5F) * grid_step,
                                   (static_cast<float>(end) - .5F) * grid_step, 1);
            k = end;
        }
    }
}

void Track::raise() {
    vertices.clear(), faces.clear(), walls.clear(), sheets_.clear();
    const int count = static_cast<int>(roads.size() + areas.size());
    struct Side {
        int face, edge;
    };
    for (int number = 0; number < count; ++number) {
        Sheet sheet;
        if (number < static_cast<int>(roads.size()))
            lay(roads[static_cast<std::size_t>(number)], sheet, number);
        else
            lay(areas[static_cast<std::size_t>(number) - roads.size()], sheet, number);
        // One vertex per place.
        std::map<std::tuple<int, int, int>, int> known;
        std::vector<int> index;
        for (const V p : sheet.v) {
            const auto key = std::tuple{static_cast<int>(std::lround(p.x * 2000)),
                                        static_cast<int>(std::lround(p.y * 2000)),
                                        static_cast<int>(std::lround(p.z * 500))};
            const auto [at, fresh] = known.try_emplace(key, static_cast<int>(vertices.size()));
            if (fresh) vertices.push_back(p);
            index.push_back(at->second);
        }
        const int base = static_cast<int>(faces.size());
        std::vector<std::array<bool, 3>> open;
        for (std::size_t i = 0; i < sheet.f.size(); ++i) {
            Face f = sheet.f[i];
            for (int &v : f.v) v = index[static_cast<std::size_t>(v)];
            if (f.v[0] == f.v[1] || f.v[1] == f.v[2] || f.v[2] == f.v[0]) continue;
            const V a = vertices[static_cast<std::size_t>(f.v[0])],
                    b = vertices[static_cast<std::size_t>(f.v[1])],
                    c = vertices[static_cast<std::size_t>(f.v[2])];
            if (cross(flat(b - a), flat(c - a)) > -1e-7F) continue; // empty or folded
            f.beside = {-1, -1, -1};
            faces.push_back(f), open.push_back(sheet.open[i]), sheets_.push_back(number);
        }
        std::map<std::pair<int, int>, Side> half;
        for (int i = base; i < static_cast<int>(faces.size()); ++i)
            for (int e = 0; e < 3; ++e) {
                const auto &v = faces[static_cast<std::size_t>(i)].v;
                half[{v[static_cast<std::size_t>(e)], v[static_cast<std::size_t>((e + 1) % 3)]}] = {
                    i, e};
            }
        std::map<int, std::pair<int, int>> next; // wall edges by their first vertex
        for (const auto &[edge, side] : half) {
            const auto across = half.find({edge.second, edge.first});
            auto &beside = faces[static_cast<std::size_t>(side.face)]
                               .beside[static_cast<std::size_t>(side.edge)];
            if (across != half.end()) {
                beside = across->second.face;
                continue;
            }
            const V middle = (vertices[static_cast<std::size_t>(edge.first)] +
                              vertices[static_cast<std::size_t>(edge.second)]) *
                             .5F;
            if (open[static_cast<std::size_t>(side.face - base)]
                    [static_cast<std::size_t>(side.edge)] ||
                drivable(flat(middle), middle.z, number)) {
                beside = side.face;
                continue;
            }
            next[edge.first] = {edge.second, faces[static_cast<std::size_t>(side.face)].level};
        }
        // Clockwise faces have the road on the right of their edges; walls keep
        // it on the left, so follow the edges backwards.
        std::set<int> ends;
        for (const auto &[a, b] : next) ends.insert(b.first);
        while (!next.empty()) {
            auto begin = next.begin();
            for (auto i = next.begin(); i != next.end(); ++i)
                if (!ends.contains(i->first)) {
                    begin = i;
                    break;
                }
            Wall wall;
            wall.level = begin->second.second;
            int at = begin->first;
            const int start_at = at;
            wall.points.push_back(vertices[static_cast<std::size_t>(at)]);
            for (auto i = begin; i != next.end(); i = next.find(at)) {
                if (i->second.second != wall.level) break;
                at = i->second.first;
                next.erase(i), ends.erase(at);
                if (at == start_at) {
                    wall.closed = true;
                    break;
                }
                wall.points.push_back(vertices[static_cast<std::size_t>(at)]);
            }
            std::reverse(wall.points.begin(), wall.points.end());
            if (wall.points.size() > 1) walls.push_back(std::move(wall));
        }
    }
    if (vertices.size() > 32000 || faces.size() > 32000) throw std::runtime_error("too many faces");
    cells_.assign(static_cast<std::size_t>(side_ * side_), {});
    for (std::size_t i = 0; i < faces.size(); ++i) {
        P2 low{1e9F, 1e9F}, high{-1e9F, -1e9F};
        for (const int v : faces[i].v) {
            const V p = vertices[static_cast<std::size_t>(v)];
            low = {std::min(low.x, p.x), std::min(low.y, p.y)},
            high = {std::max(high.x, p.x), std::max(high.y, p.y)};
        }
        for (int y = clamp_cell(low.y, cell_, side_); y <= clamp_cell(high.y, cell_, side_); ++y)
            for (int x = clamp_cell(low.x, cell_, side_); x <= clamp_cell(high.x, cell_, side_);
                 ++x)
                cells_[static_cast<std::size_t>(y * side_ + x)].push_back(static_cast<int>(i));
    }
}

std::vector<Track::Floor> Track::floors(P2 p) const {
    std::vector<Floor> result;
    for (const int i : cells_[static_cast<std::size_t>(clamp_cell(p.y, cell_, side_) * side_ +
                                                       clamp_cell(p.x, cell_, side_))]) {
        const auto &f = faces[static_cast<std::size_t>(i)];
        const V a = vertices[static_cast<std::size_t>(f.v[0])],
                b = vertices[static_cast<std::size_t>(f.v[1])],
                c = vertices[static_cast<std::size_t>(f.v[2])];
        const P2 ab = flat(b - a), ac = flat(c - a), ap = p - flat(a);
        const float area = cross(ab, ac), u = cross(ap, ac) / area, v = cross(ab, ap) / area;
        if (u < -1e-4F || v < -1e-4F || u + v > 1 + 1e-4F) continue;
        result.push_back({a.z + (b.z - a.z) * u + (c.z - a.z) * v, f.level, i});
    }
    return result;
}

// ---- the route ----------------------------------------------------------------

void Track::draw_lines() {
    const Road &way = route();
    const float length = lap();
    const bool loop = loops();
    const float end = loop ? start + length : finish >= 0 ? finish : way.to;
    const float whole = end - start;
    // A place may hold a line if nothing else can be driven above or below it
    // and a returning car finds the road under its wheels.
    const auto good = [&](const Road &road, float s) {
        if (&road == &way) s = onto(s);
        if (joined && &road == &way && (s < .4F || s > joint - .4F)) return false;
        for (const float ahead : {-.35F, 0.F, .25F}) {
            if (!road.exists(s + ahead)) return false;
            const float right = -road.half(s, -1), left = road.half(s, 1);
            for (int i = 0; i <= 8; ++i) {
                const V p =
                    road.on(s + ahead, mix(right, left, .02F + .96F * static_cast<float>(i) / 8));
                for (const auto &floor : floors(flat(p)))
                    if (std::abs(floor.z - p.z) > .06F) return false;
            }
        }
        return can_return(road.on(s, road.half(s, 1) + .02F), road.on(s, -road.half(s, -1) - .02F));
    };
    const auto line = [&](const Road &road, float s, int kind, int checkpoint, float left) {
        // Out to the walls, so that no car can pass beside it.
        if (&road == &way) s = onto(s);
        lines.push_back({road.on(s, road.half(s, 1) + .02F), road.on(s, -road.half(s, -1) - .02F),
                         kind, checkpoint, left});
    };
    std::vector<float> places(checkpoints);
    for (float &c : places)
        while (loop && c < start) c += length;
    std::sort(places.begin(), places.end());
    required = static_cast<int>(places.size());
    const auto passed = [&](float s) {
        int many = 0;
        for (const float c : places) many += c <= s;
        return many;
    };
    line(way, start, 2, 0, whole);
    if (!loop) line(way, end, 2, 0, 0);
    for (std::size_t i = 0; i < places.size(); ++i) {
        if (!good(way, places[i]))
            throw std::runtime_error("checkpoint " + std::to_string(i + 1) +
                                     " is not on free road, at " + std::to_string(places[i]));
        line(way, places[i], 1, static_cast<int>(i) + 1, end - places[i]);
    }
    const auto barred = [&](float s) {
        for (const auto &span : no_lines)
            for (const float turn : {0.F, length})
                if (s >= span.from + turn && s <= span.to + turn) return true;
        return false;
    };
    for (float s = start + line_step; s < end - line_step * .6F; s += line_step) {
        bool close = false;
        for (const float c : places) close |= std::abs(c - s) < line_step * .5F;
        if (close || barred(s) || !good(way, s)) continue;
        line(way, s, 0, passed(s), end - s);
    }
    for (const auto &branch : branches) {
        const Road &road = roads[branch.road];
        float leaves = branch.leaves, returns = branch.returns;
        while (loop && leaves < start) leaves += length;
        while (loop && returns < leaves) returns += length;
        // A checkpoint beside a gap moves on to the nearest firm road.
        const auto solid = [&](float s) {
            for (float off = 0; off < 3; off += .05F)
                for (const float place : {s + off, s - off})
                    if (place > road.from + .4F && place < road.to - .4F && good(road, place))
                        return place;
            return s;
        };
        std::vector<std::pair<float, int>> gates;
        for (std::size_t i = 0; i < places.size(); ++i)
            if (places[i] > leaves && places[i] < returns)
                gates.push_back(
                    {solid(mix(road.from, road.to, (places[i] - leaves) / (returns - leaves))),
                     static_cast<int>(i) + 1});
        const auto remaining = [&](float s) {
            return end - mix(leaves, returns, (s - road.from) / (road.to - road.from));
        };
        for (const auto &[s, number] : gates) line(road, s, 1, number, remaining(s));
        const bool far = road.to - road.from > 1.2F * (returns - leaves);
        const auto places_every = [&](float step) {
            std::vector<float> at;
            for (float on = road.from + step; on < road.to - step * .5F; on += step) {
                float s = on;
                if (far) // rather beside a bad place than not at all
                    for (const float off : {0.F, .2F, -.2F, .4F, -.4F})
                        if (good(road, on + off * step)) {
                            s = on + off * step;
                            break;
                        }
                bool close = false;
                for (const auto &gate : gates) close |= std::abs(gate.first - s) < step * .5F;
                for (const auto &span : branch.no_lines) close |= s >= span.from && s <= span.to;
                if (close || !good(road, s)) continue;
                // Not where the branch still shares the main road.
                const V p = road.on(s, 0);
                if (covers(static_cast<int>(main), flat(p), p.z, .07F)) continue;
                at.push_back(s);
            }
            return at;
        };
        // Opponents drive to the next line by the distance left, and the game drops a line that is
        // farther away than 1.05 times that distance and .1. On a way much longer than the main
        // road beside it all of them would be, so the lines there move closer until none is.
        const auto reached = [&](std::vector<float> at, float step) {
            for (const auto &gate : gates) at.push_back(gate.first);
            std::sort(at.begin(), at.end());
            const auto middle = [&](float s) {
                return (road.on(s, road.half(s, 1)) + road.on(s, -road.half(s, -1))) * .5F;
            };
            for (std::size_t i = 1; i < at.size(); ++i) {
                const float a = at[i - 1], b = at[i];
                if (b - a < 2.1F * step && studio::length(middle(b) - middle(a)) >
                                               (remaining(a) - remaining(b)) * 1.04F + .09F)
                    return false;
            }
            return true;
        };
        float step = line_step;
        auto at = places_every(step);
        if (far)
            while (step > .2F && !reached(at, step)) at = places_every(step *= .95F);
        for (const float s : at) line(road, s, 0, passed(end - remaining(s)), remaining(s));
    }
    // The player waits in the middle of the first row.
    constexpr std::array<float, 4> across{0.F, .22F, -.22F, .44F};
    for (std::size_t i = 0; i < 8; ++i) {
        const float back = onto(start - .42F - (i < 4 ? 0.F : .55F));
        const float side = std::clamp(across[i % 4], -way.path.at(back).width / 2 + .16F,
                                      way.path.at(back).width / 2 - .16F);
        grid[i] = way.on(back, side), grid_yaw[i] = way.path.at(back).yaw();
        for (const auto &floor : floors(flat(grid[i]))) // on the face, not a hair above it
            if (std::abs(floor.z - grid[i].z) < .02F) grid[i].z = floor.z;
    }
}

} // namespace studio
