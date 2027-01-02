#include "terrain.hpp"

#include <algorithm>
#include <cmath>

namespace studio::elements {
namespace {

// Distance from a shore that wanders a little. Negative on the lake.
float far_from(const Basin &basin, P2 q, std::uint32_t seed) {
    float best = 1e9F;
    const auto &line = basin.line;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const V a = line[i], b = line[std::min(i + 1, line.size() - 1)];
        const P2 ab = flat(b - a);
        const float f = clamp01(dot(q - flat(a), ab) / std::max(1e-6F, dot(ab, ab)));
        best = std::min(best, length(q - flat(mix(a, b, f))) - mix(a.z, b.z, f));
    }
    if (best > 2.5F)
        return best;
    return best + .9F * (fbm(q.x * .75F, q.y * .75F, 3, seed + 31) - .5F) +
           .16F * (fbm(q.x * 3.1F, q.y * 3.1F, 3, seed + 32) - .5F);
}

} // namespace

Field::Field(const std::function<float(P2)> &f)
    : values_(std::make_shared<std::vector<float>>(static_cast<std::size_t>(side_) * side_)) {
    parallel(side_, [&](int y) {
        for (int x = 0; x < side_; ++x)
            (*values_)[static_cast<std::size_t>(y) * side_ + static_cast<std::size_t>(x)] =
                f({(static_cast<float>(x) / (side_ - 1) * 2 - 1) * extent_,
                   (static_cast<float>(y) / (side_ - 1) * 2 - 1) * extent_});
    });
}

float Field::operator()(P2 p) const {
    const auto place_of = [](float v) {
        return std::clamp((v / extent_ + 1) * .5F * (side_ - 1), 0.F, side_ - 1.01F);
    };
    const float x = place_of(p.x), y = place_of(p.y);
    const auto i = static_cast<std::size_t>(y) * side_ + static_cast<std::size_t>(x);
    const auto &t = *values_;
    return mix(mix(t[i], t[i + 1], fract(x)), mix(t[i + side_], t[i + side_ + 1], fract(x)),
               fract(y));
}

Ground::Ground(Work &w, Terrain terrain) : terrain_(std::move(terrain)) {
    const auto &k = terrain_;
    const auto &t = w.track;
    // Open land follows the roads near it, but not the bridges.
    std::vector<V> tops;
    for (const auto &road : t.roads)
        for (float a = 0; a < road.path.length(); a += .4F)
            if (road.level.at(a, road.path.length()) < .5F)
                tops.push_back(road.path.at(a).p);
    const Field broad([&](P2 p) {
        float sum = 0, all = 0;
        for (const V &top : tops) {
            const P2 off = p - flat(top);
            const float near = 1 / (dot(off, off) + .8F), weight = near * near;
            sum += weight * top.z, all += weight;
        }
        return sum / std::max(all, 1e-9F) - k.sunk;
    });
    for (const auto &basin : k.basins) {
        float low = 1e9F;
        for (const V &q : basin.line)
            low = std::min(low, broad(uv(q.x, q.y)));
        levels_.push_back(low - basin.deep);
    }
    const auto nearest = [&](P2 q) {
        std::pair<float, float> best{1e9F, 0.F}; // distance and level
        for (std::size_t i = 0; i < k.basins.size(); ++i)
            if (const float far = far_from(k.basins[i], q, k.seed); far < best.first)
                best = {far, levels_[i]};
        return best;
    };
    shore_ = Field([&](P2 p) { return nearest(to_uv(p)).first; });
    level_ = Field([&](P2 p) { return nearest(to_uv(p)).second; });
    if (k.rock)
        rock_ = Field([&](P2 p) {
            const P2 q = to_uv(p);
            return clamp01(k.rock(q)) * smooth(.25F, .9F, shore_(p));
        });
    const auto base = [k = terrain_, broad, shore = shore_, level = level_, rock = rock_](P2 p) {
        const P2 q = to_uv(p);
        const float roll = fbm(p.x * .55F, p.y * .55F, 4, k.seed) - .5F,
                    fine = fbm(p.x * 2.4F, p.y * 2.4F, 4, k.seed + 1) - .5F;
        float z = broad(p) + (k.height ? k.height(q) : 0.F) + k.hills * roll + .10F * fine;
        if (k.rock)
            if (const float bare = rock(p); bare > 0) {
                const float ridge =
                    1 - std::abs(2 * fbm(p.x * 1.3F, p.y * 1.3F, 4, k.seed + 2) - 1);
                z += bare * (.06F + .62F * smooth(.40F, .95F, ridge) + .26F * fine);
            }
        // Every lake lies in a bowl with a raised rim.
        const float far = shore(p);
        if (far > 1.5F)
            return z;
        const float low = level(p), rim = std::max(z, low + .24F) + .08F * smooth(1.5F, .6F, far);
        return mix(low - .25F, mix(rim, z, smooth(.7F, 1.5F, far)),
                   smooth(-.12F, .62F, far + .16F * fine));
    };
    land_ = std::make_shared<Land>(t, base, .14F, .58F);
    for (const auto &piece : t.roads)
        for (const auto &span : piece.level.spans())
            land_->skip(piece.name, span.from, span.to);
    gap_ = Field([&](P2 p) { return land_->gap(p, 3.F); });
}

void Ground::fill(Work &w, int material, const std::function<void(V)> &each) const {
    auto &m = w.mesh();
    constexpr float cell = .12F;
    for (std::size_t lake = 0; lake < terrain_.basins.size(); ++lake) {
        const auto &basin = terrain_.basins[lake];
        const float level = levels_[lake];
        P2 low{1e9F, 1e9F}, high{-1e9F, -1e9F};
        for (const V &q : basin.line)
            for (const float u : {-1.F, 1.F})
                for (const float v : {-1.F, 1.F}) {
                    const P2 p = uv(q.x + u * (q.z + .8F), q.y + v * (q.z + .8F));
                    low = {std::min(low.x, p.x), std::min(low.y, p.y)};
                    high = {std::max(high.x, p.x), std::max(high.y, p.y)};
                }
        // The ground hides what lies under it, so the edge needs no care.
        const auto wet = [&](P2 p) {
            return far_from(basin, to_uv(p), terrain_.seed) < .22F && shore_(p) < .24F;
        };
        m.use(material);
        m.sheet(
            low, high, static_cast<int>((high.x - low.x) / cell) + 1,
            static_cast<int>((high.y - low.y) / cell) + 1, [&](float, float) { return level; },
            [&](float x, float y) { return wet({x, y}); });
        if (!each)
            continue;
        constexpr float step = 1.1F;
        for (float x = low.x + step / 2; x < high.x; x += step)
            for (float y = low.y + step / 2; y < high.y; y += step)
                if (far_from(basin, to_uv({x, y}), terrain_.seed) < -.05F)
                    each({x, y, level});
        // A narrow stream may lie between the places of the grid.
        for (std::size_t i = 0; i + 1 < basin.line.size(); ++i) {
            const V a = basin.line[i], b = basin.line[i + 1];
            if (std::max(a.z, b.z) > .75F)
                continue;
            const float run = length(flat(b - a));
            for (float d = step / 2; d < run; d += step) {
                const V q = mix(a, b, d / run);
                each(lift(uv(q.x, q.y), level));
            }
        }
    }
}

void Ground::snow(Work &w, float light) const {
    auto &s = w.scene;
    auto &m = w.mesh();
    const int ground = s.add(
        snowfield({.light = light,
                   .rock = [rock = rock_, has = static_cast<bool>(terrain_.rock)](
                               P2 p) { return has ? rock(p) : 0.F; },
                   .smooth =
                       [gap = gap_, shore = shore_](P2 p) {
                           return std::max(smooth(1.0F, .25F, gap(p)), smooth(1.3F, .5F, shore(p)));
                       },
                   .waves = terrain_.waves,
                   .patches = terrain_.patches,
                   .seed = terrain_.seed}));
    land_->lay(m, ground, {-25, -25}, {25, 25}, .065F);
    bed_roads(m, w.track);
    if (!terrain_.basins.empty())
        fill(w, s.add(frozen()), {});
}

void Ground::scorch(Work &w, const Scorch &look, float shine) const {
    auto &s = w.scene;
    auto &m = w.mesh();
    const auto black = scorched(look);
    const int ground =
        s.add([black, shore = shore_, level = level_, seed = look.seed](const Hit &h, Look &l) {
            black(h, l);
            // The foot of a bank glows where it meets the melt.
            const P2 p = flat(h.p);
            const float near = std::max(shore(p), .55F * (h.p.z - level(p)));
            if (near < .22F)
                l.glow += ember * (.55F * smooth(.22F, .0F, near) *
                                   smooth(.35F, .75F, fbm(h.p * 11.F, 3, seed + 40)));
        });
    land_->lay(m, ground, {-25, -25}, {25, 25}, .065F);
    bed_roads(m, w.track);
    if (!terrain_.basins.empty())
        fill(w, s.add(lava(.74F, look.seed + 60)), [&](V p) { glow_from(w, p, shine, 2.2F); });
}

} // namespace studio::elements
