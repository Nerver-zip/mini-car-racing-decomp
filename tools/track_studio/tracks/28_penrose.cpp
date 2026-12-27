#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// A palace after Escher: its roof walk runs through its own gate and later over
// it. The way under the arch and the way across it are one closed walk, in the
// world as on the picture; only the golden triangle in the court is impossible.
constexpr float climb = .95F, walk = 1.2F;

// Where the walk passes over itself, and where it passes below.
struct Gate {
    float over, under;
};
Gate gate(const Path &path) {
    Gate found{0, 0};
    float high = -1e9F, low = 1e9F;
    for (float a = 0; a < path.length(); a += .01F) {
        const auto at = path.at(a);
        if (length(flat(at.p)) > .02F) continue;
        if (at.p.z > high) high = at.p.z, found.over = a;
        if (at.p.z < low) low = at.p.z, found.under = a;
    }
    return found;
}

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 4, t.extent = 15;
    // Walks along the axes. The gate is at 0, 0.
    std::vector<Knot> knots;
    for (const auto &[x, y] : {std::pair{-8.F, 0.F},
                               {7.6F, 0.F},
                               {7.6F, 3.F},
                               {10.3F, 3.F},
                               {10.3F, 8.F},
                               {6.5F, 8.F},
                               {6.5F, 5.6F},
                               {3.2F, 5.6F},
                               {3.2F, 8.3F},
                               {0.F, 8.3F},
                               {0.F, -8.3F},
                               {-4.2F, -8.3F},
                               {-4.2F, -10.6F},
                               {-8.F, -10.6F}})
        knots.push_back({x, y, 0, walk, 1.05F});
    const Path level = Path::corners(knots, true);
    const float whole = level.length(), step = .06F;
    // Level through the gate; one long even slope up to it and one down again.
    const auto cross = [&](P2 way) {
        for (float a = 0; a < whole; a += .01F)
            if (const auto at = level.at(a);
                length(flat(at.p)) < .02F && dot(polar(at.yaw()), way) > .9F)
                return a;
        throw std::runtime_error("the walk misses its gate");
    };
    const float low = cross({1, 0}), high = cross({0, -1});
    const auto ahead = [&](float from, float to) {
        return to >= from ? to - from : to - from + whole;
    };
    constexpr float flat_ = 1.5F;
    std::vector<Knot> dense;
    for (float a = 0; a < whole - step / 2; a += step) {
        const auto at = level.at(a);
        const float up = ahead(low, a), rise = ahead(low, high);
        const float z =
            up < rise ? smooth(flat_, rise - flat_, up) : smooth(whole - flat_, rise + flat_, up);
        dense.push_back({at.p.x, at.p.y, climb * z, walk, 0});
    }
    auto &road = t.road("walk", Path::points(dense, true).graded());
    const auto [over, under] = gate(road.path);
    road.level.set(over - 1.4F, over + 1.4F, 1);
    t.no_lines = {{over - 1.3F, over + 1.3F, 0, 0}, {under - 1.3F, under + 1.3F, 0, 0}};
    const auto find = [&](float x, float y) { return road.path.where({x, y}); };
    t.start = find(-8.F, -6.4F);
    t.checkpoints = {find(-4.F, 0),    find(5.2F, 0), find(10.3F, 5.6F),
                     find(4.9F, 5.6F), find(0, 4.F),  find(0, -5.F)};
    t.boosters(road, find(-5.5F, 0), 0, 3), t.boosters(road, find(0, 5.4F), 0, 3);
    t.fall = [](P2) { return -1.5F; };
}

// The air between the towers, by place on the picture.
V mist(float u, float up) {
    const V low = rgb(0x6f6aa8), middle = rgb(0xe3a6a8), high = rgb(0x7f86c6);
    const V sky =
        up < 1.F ? mix(low, middle, smooth(-11, 1, up)) : mix(middle, high, smooth(1, 14, up));
    const float puff = fbm(u * .23F, up * .33F, 5, 12),
                lit = fbm(u * .23F + .05F, up * .33F - .06F, 5, 12);
    return mix(sky, mix(rgb(0xc48fb4), rgb(0xf5d3bd), clamp01(.5F + (puff - lit) * 7)),
               .75F * smooth(.46F, .7F, puff));
}
V mist(V p) {
    const P2 q = to_uv(flat(p));
    return mist(q.x, q.y + p.z * Camera::up / (Camera::down * std::sqrt(2.F)));
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    const float end = path.length();
    const auto [over, under] = gate(path);
    sun(s, 36, 40, {2.75F, 2.15F, 1.6F}, rgb(0x8f86cc), rgb(0xeebfae), .025F);
    s.saturation = 1.12F, s.bloom = .22F, s.bloom_from = 1.F;
    w.shadow_color = 0x40304A;
    s.backdrop = [](P2 pixel, const Camera &camera) {
        const P2 q = to_uv(flat(camera.on_ground(pixel)));
        return mist(q.x, q.y);
    };
    // How deep a place lies below the walk decides how much air is before it.
    s.air = [&path](V p, V color) {
        const auto near = path.nearest(flat(p), 2.4F, nullptr);
        const float deep = near.distance > 1e8F ? 0.F : near.z - p.z;
        return mix(color, mist(p), smooth(.75F, 2.75F, deep));
    };

    const int floor_ = s.add([&path](const Hit &h, Look &l) {
        const float side = std::abs(h.t.y), turn = std::abs(path.at(h.t.x).bend);
        const float fine = fbm(h.p.x * 14, h.p.y * 14, 3, 3),
                    worn = fbm(h.p.x * 1.1F, h.p.y * 1.1F, 3, 5);
        if (side > walk / 2 - .1F) {
            l.color = rgb(0xcdb48f) * (.8F + .3F * fine);
            if (side < walk / 2 - .085F || to_line(h.t.x, .3F) < .006F) l.color = l.color * .55F;
        } else if (turn < .1F) { // bricks along the walk
            const float row = std::floor(h.t.y / .1F),
                        at = h.t.x / .24F + .5F * std::fmod(std::abs(row), 2.F);
            l.color = mix(rgb(0xb5604c), rgb(0xc97a5c),
                          hash(static_cast<int>(std::floor(at)), static_cast<int>(row) + 40)) *
                      (.82F + .3F * fine);
            if (fract(at) < .05F || fract(h.t.y / .1F) < .1F) l.color = l.color * .78F;
        } else { // corners: stars, quiet enough for the arrows on them
            const float k = .28F, x = fract(h.t.x / k) - .5F, y = fract(h.t.y / k + .5F) - .5F;
            const float star =
                std::min(std::max(std::abs(x), std::abs(y)), (std::abs(x) + std::abs(y)) * .72F);
            l.color = (star < .24F   ? rgb(0xa2564a)
                       : star < .28F ? rgb(0xc98a68)
                                     : rgb(0xb5604c)) *
                      (.82F + .3F * fine);
            if (star < .09F) l.color = rgb(0xc07a58);
        }
        l.color = l.color * (.85F + .3F * worn);
        l.shine = .15F;
    });
    pave(m, road, floor_);

    // Walls in courses that stay level while the walk climbs along them.
    const auto courses = [](const Hit &h, Look &l, V light) {
        const float row = std::floor(h.p.z / .125F), in = fract(h.p.z / .125F),
                    joint = fract(h.t.x / .34F + .5F * std::fmod(std::abs(row), 2.F));
        l.color = light *
                  (.86F + .2F * hash(static_cast<int>(row + 64) % 24,
                                     static_cast<int>(std::floor(
                                         h.t.x / .34F + .5F * std::fmod(std::abs(row), 2.F))),
                                     7)) *
                  (.88F + .2F * fbm(h.t.x * 6, h.p.z * 6, 3, 9));
        if (in < .07F || joint < .025F) l.color = l.color * .72F;
    };
    // Bays with arches on straight parts, in two rows.
    constexpr float bay = .92F;
    std::vector<float> bays;
    for (float a = .55F; a < end - .5F; a += .02F) {
        bool straight = bays.empty() || a - bays.back() >= bay;
        for (float d = -.5F; d <= .5F; d += .1F) straight &= std::abs(path.at(a + d).bend) < .02F;
        straight &= std::abs(a - over) > 1.4F && std::abs(a - under) > 1.4F;
        if (straight) bays.push_back(a);
    }
    struct Arch {
        float half, foot, spring;
    };
    static constexpr std::array<Arch, 2> rows{Arch{.29F, 1.32F, .62F},
                                              Arch{.2F, 2.3F, 1.78F}}; // depths below the walk
    // The gate: a flat arch in both walls of the walk above.
    constexpr float gate_half = .84F, gate_top = .15F, gate_rise = .3F, gate_foot = 1.F;
    const auto vault = [](float x) { // depth of the arch below the walk
        return gate_top +
               gate_rise * (1 - std::sqrt(std::max(0.F, 1 - x * x / (gate_half * gate_half))));
    };
    const auto through = [over, vault](V t_) {
        const float x = std::abs(t_.x - over);
        return x < gate_half && t_.y > vault(x) && t_.y < gate_foot;
    };
    const auto opening = [bays, through](V t_) {
        if (through(t_)) return true;
        const auto next = std::lower_bound(bays.begin(), bays.end(), t_.x - bay / 2);
        if (next == bays.end()) return false;
        const float x = std::abs(t_.x - *next);
        for (const auto &a : rows)
            if (x < a.half && t_.y < a.foot &&
                (t_.y > a.spring || std::hypot(x, a.spring - t_.y) < a.half))
                return true;
        return false;
    };
    const int wall = s.add([courses](const Hit &h, Look &l) { courses(h, l, rgb(0xe2b18f)); });
    s.material(wall).hole = [opening](V, V t_) { return opening(t_); };
    const int inside_ = s.add([bays](const Hit &h, Look &l) { // the rooms behind
        const auto next = std::lower_bound(bays.begin(), bays.end(), h.t.x - bay / 2);
        const int number = static_cast<int>(next - bays.begin());
        const float warm = hash(number, h.t.y > 1.5F ? 2 : 1, 5);
        l.color = rgb(0x6d4f77);
        const float glow = warm < .55F ? 1.F : .12F;
        l.glow = mix(rgb(0xffb35a), rgb(0xff8a5a), hash(number, 9)) *
                 (glow * (.35F + .9F * smooth(.0F, 1.F, fract(h.t.y))));
    });
    s.material(inside_).hole = [through](V, V t_) { return through(t_); };
    const int trim = s.add(plain(rgb(0xd8ba94), .1F, 12)),
              dark = s.add(plain(rgb(0xa77a78), .1F, 8));
    const int gold = s.add(metal(rgb(0xe0aa48), .3F, .2F)),
              teal = s.add(tiles(rgb(0x2f8791), .07F, .06F));
    const auto curtain = [&](int material, float side, float from, float to) {
        m.use(material);
        std::uint32_t before[2]{};
        const int many = static_cast<int>(end / .06F);
        for (int i = 0; i <= many; ++i) {
            const float a = end * static_cast<float>(i) / static_cast<float>(many);
            const auto at = path.at(a);
            const V n = lift(at.left() * (side > 0 ? 1.F : -1.F), 0);
            const auto x = m.vertex(at.beside(side, -from), n, {a, from, 0}),
                       y = m.vertex(at.beside(side, -to), n, {a, to, 0});
            if (i)
                side > 0 ? m.quad(x, before[0], before[1], y) : m.quad(before[0], x, y, before[1]);
            before[0] = x, before[1] = y;
        }
    };
    constexpr float face = walk / 2 + .12F;
    for (const float side : {-1.F, 1.F}) {
        curtain(wall, side * face, .1F, 2.9F), curtain(inside_, side * (face - .16F), .1F, 2.9F);
        // Cornices and the balustrade.
        const auto line = [&](float out, float up) { return beside(road, 0, end, side * out, up); };
        sweep(m.use(trim), line(face, 0),
              {{.06F, -.1F}, {.06F, .012F}, {-.13F, .012F}, {-.13F, -.1F}}, false);
        sweep(m.use(trim), line(face, -1.52F), {{.03F, 0}, {.03F, .05F}, {-.03F, .05F}, {-.03F, 0}},
              false);
        sweep(m.use(trim), line(walk / 2 + .07F, .1F),
              {{.035F, 0}, {.035F, .03F}, {-.035F, .03F}, {-.035F, 0}, {.035F, 0}}, false);
        every(line(walk / 2 + .07F, .01F), end / std::round(end / .105F),
              [&](const Frame &f, int i) {
                  if (i % 9 == 0) {
                      m.use(trim).block(f.moved({0, 0, -.01F}), {.075F, .08F, .16F}, .01F);
                      m.use(gold).ball(f.moved({0, 0, .175F}), .03F, 10);
                  } else {
                      m.use(trim).lathe(f, {{.016F, 0}, {.022F, .03F}, {.01F, .06F}, {.016F, .09F}},
                                        7);
                  }
              });
        for (std::size_t i = 0; i < bays.size(); ++i) {
            const auto at = path.at(bays[i]);
            const Frame f = Frame{at.beside(side * face)}.turned(at.yaw());
            const float out = side;
            for (const auto &a : rows) { // the thickness of the arch, and a moulding round it
                std::vector<P2> shape{{-a.half, -a.foot}};
                for (int k = 0; k <= 12; ++k) {
                    const float q = pi - pi * static_cast<float>(k) / 12;
                    shape.push_back({std::cos(q) * a.half, -a.spring + std::sin(q) * a.half});
                }
                shape.push_back({a.half, -a.foot});
                std::vector<V> ring;
                for (std::size_t k = 0; k < shape.size(); ++k) {
                    ring.push_back(f.at({shape[k].x, out * .01F, shape[k].y}));
                    if (!k) continue;
                    const V p = f.at({shape[k - 1].x, 0, shape[k - 1].y}),
                            q = f.at({shape[k].x, 0, shape[k].y}), in = f.dir({0, -out * .16F, 0});
                    m.use(dark);
                    out > 0 ? m.flat({p, q, q + in, p + in}) : m.flat({q, p, p + in, q + in});
                }
                m.use(trim).tube(ring, .017F, 5);
                m.use(trim).box(f, {-a.half - .05F, -.05F, -a.foot - .03F},
                                {a.half + .05F, .05F, -a.foot});
            }
            if (hash(static_cast<int>(i), side > 0 ? 1 : 0, 31) < .3F) { // banners
                const int cloth = s.add(
                    [one = r.chance(.5F) ? rgb(0x2c7f8a) : rgb(0xc0453f)](const Hit &h, Look &l) {
                        l.color = std::abs(h.t.x) < .02F || std::abs(std::abs(h.t.x) - .07F) < .008F
                                      ? rgb(0xe7c06a)
                                      : one;
                    });
                const V x = f.dir({1, 0, 0});
                const V p = f.at({bay / 2, out * .03F, -.08F});
                const std::array<V, 5> c{p - x * .09F, p - x * .09F - V{0, 0, .52F},
                                         p - V{0, 0, .62F}, p + x * .09F - V{0, 0, .52F},
                                         p + x * .09F};
                const std::array<V, 5> tx{V{-.09F, 0, 0}, V{-.09F, .5F, 0}, V{0, .6F, 0},
                                          V{.09F, .5F, 0}, V{.09F, 0, 0}};
                m.use(cloth), m.flat(c, tx);
            }
        }
    }

    { // the vault of the gate, with a moulding round its mouths
        const Pave slab{.from = over - gate_half,
                        .to = over + gate_half,
                        .lift = -.012F,
                        .beyond = .1F,
                        .thick = .1F};
        pave(m, road, dark, slab);
        for (const float side : {-1.F, 1.F}) {
            std::vector<V> ring{path.at(over - gate_half).beside(side * (face + .01F), -gate_foot)};
            for (int k = -12; k <= 12; ++k) {
                const float x = gate_half * std::sin(static_cast<float>(k) * pi / 24);
                ring.push_back(path.at(over + x).beside(side * (face + .01F), -vault(x)));
            }
            ring.push_back(path.at(over + gate_half).beside(side * (face + .01F), -gate_foot));
            m.use(gold).tube(ring, .024F, 6);
        }
    }

    // Round towers at the corners, as high as the view allows.
    Land air(t, [](P2) { return -3.F; }, 0, .01F);
    air.open_view(false);
    const auto sight = [&](P2 p) { return air.room(p) + air.at(p); };
    const int shaft = s.add([courses](const Hit &h, Look &l) { courses(h, l, rgb(0xe9c3a3)); });
    const int pane = s.add(glowing(rgb(0xffb35a), 1.3F, rgb(0x4a2f3a)));
    const int needle = s.add(leaves(rgb(0x2f6b52), rgb(0x4f8f5f), .1F)),
              pot = s.add(plain(rgb(0xc26a4a), .1F));
    for (float a = .4F; a < end - .4F; a += .05F) {
        const auto at = path.at(a);
        const float bend = at.bend;
        // The middle of each bend.
        if (std::abs(bend) < .5F ||
            (std::abs(path.at(a - .6F).bend) > .5F) != (std::abs(path.at(a + .7F).bend) > .5F))
            continue;
        const float side = bend > 0 ? -1.F : 1.F;
        const V foot = at.beside(side * (face + .24F));
        const float room = sight(flat(foot)) - at.p.z;
        const float high = std::min(.75F, room - .52F);
        if (high > .12F) {
            m.use(shaft).lathe(place(foot - V{0, 0, 2.9F}), {{.3F, 0}, {.3F, 2.85F + high}}, 30);
            m.use(trim).lathe(place(foot + V{0, 0, high - .1F}),
                              {{.3F, 0}, {.35F, .05F}, {.35F, .09F}, {.3F, .09F}}, 30);
            m.use(teal).lathe(
                place(foot + V{0, 0, high}),
                {{.34F, 0}, {.36F, .08F}, {.33F, .2F}, {.22F, .32F}, {.08F, .4F}, {0, .46F}}, 30);
            m.use(gold).rod(foot + V{0, 0, high + .44F}, foot + V{0, 0, high + .6F}, .012F),
                m.ball(place(foot + V{0, 0, high + .52F}), .03F, 10);
            for (int k = 0; k < 7; ++k) {
                const P2 d = polar(static_cast<float>(k) * 2 * pi / 7 + .2F, .296F);
                for (const float z : {high - .33F, high - .95F})
                    m.use(pane).block(place(foot + lift(d, z), std::atan2(d.y, d.x)),
                                      {.02F, .07F, .15F}, .008F);
            }
        } else {
            m.use(shaft).lathe(place(foot - V{0, 0, 2.9F}),
                               {{.26F, 0}, {.26F, 2.8F}, {.32F, 2.86F}, {.32F, 2.9F}, {0, 2.9F}},
                               30);
            const float tree = std::min(.62F, room - .1F);
            if (tree > .22F)
                m.use(pot).lathe(place(foot), {{.07F, 0}, {.1F, .1F}, {0, .1F}}, 16), m.use(needle),
                    foliage(m, foot + V{0, 0, .08F + tree / 2}, {.085F, .085F, tree / 2}, 420,
                            .045F, r);
            else
                m.use(gold).ball(place(foot + V{0, 0, .03F}), .07F, 14);
        }
        a += 1.F;
    }

    // In the court: a triangle that cannot be. Only faces towards the viewer
    // exist, so its open end does not show.
    {
        const float k = 3.1F, d = .22F;
        const V dir = Camera::direction() * k, start = lift(uv(-6.3F, -1.6F), 1.25F);
        const std::array<V, 4> p{start, start + V{dir.x, 0, 0}, start + V{dir.x, 0, dir.z},
                                 start + dir};
        const auto bar = [&](V low, V high, bool cap) {
            m.use(gold);
            if (cap)
                m.flat({{high.x, low.y, low.z},
                        {high.x, high.y, low.z},
                        {high.x, high.y, high.z},
                        {high.x, low.y, high.z}});
            m.flat({{low.x, low.y, low.z},
                    {high.x, low.y, low.z},
                    {high.x, low.y, high.z},
                    {low.x, low.y, high.z}});
            m.flat({{low.x, low.y, high.z},
                    {high.x, low.y, high.z},
                    {high.x, high.y, high.z},
                    {low.x, high.y, high.z}});
        };
        const V half{d / 2, d / 2, d / 2};
        bar(p[1] - half, p[0] + V{-d / 2, d / 2, d / 2}, false);
        bar(p[2] - half, p[1] + half - V{0, 0, d}, true);
        bar(p[2] + V{-d / 2, d / 2, -d / 2}, p[3] + half, true);
        const V foot = p[2] - V{0, 0, d / 2};
        m.use(shaft).lathe(
            place(foot - V{0, 0, 2.6F}),
            {{.22F, 0}, {.16F, .3F}, {.14F, 2.4F}, {.24F, 2.52F}, {.24F, 2.6F}, {0, 2.6F}}, 24);
    }
    // In the other court a tower with a dome, as high as the walk behind allows.
    {
        const P2 c = uv(4.4F, -1.F);
        const float high = std::min(1.5F, sight(c) - 1.F);
        const Frame f = place(lift(c, high));
        m.use(shaft).lathe(place(lift(c, -2.9F)), {{.62F, 0}, {.62F, 2.9F + high}}, 48);
        for (const float z : {0.F, -.62F})
            m.use(trim).lathe(f.moved({0, 0, z}),
                              {{.62F, -.08F}, {.7F, -.02F}, {.7F, .04F}, {.6F, .04F}}, 48);
        for (int k = 0; k < 12; ++k) {
            const P2 d = polar(static_cast<float>(k) * pi / 6, .615F);
            m.use(pane).block(place(lift(c + d, high - .46F), std::atan2(d.y, d.x)),
                              {.02F, .11F, .26F}, .01F);
        }
        m.use(teal).lathe(f,
                          {{.6F, .04F},
                           {.66F, .16F},
                           {.64F, .34F},
                           {.5F, .56F},
                           {.28F, .72F},
                           {.1F, .82F},
                           {0, .86F}},
                          48);
        m.use(gold).rod(f.at({0, 0, .84F}), f.at({0, 0, 1.05F}), .016F),
            m.ball(f.moved({0, 0, .95F}), .045F, 14);
    }
    // Doves.
    const int dove = s.add(plain(rgb(0xdcd6cc)));
    for (int i = 0; i < 22; ++i) {
        const V c = lift(uv(r(-3.F, 15.F), r(-12.F, 1.F)), r(1.4F, 3.6F));
        const Frame f = place(c, r(0, 6.F), r(.8F, 1.2F));
        const float up = r(-.02F, .07F);
        m.use(dove).blob(f.sized({1.9F, .7F, .6F}), .035F, 6, [](V) { return 0.F; });
        for (const float side : {-1.F, 1.F})
            m.flat({f.at({.03F, 0, .01F}), f.at({-.04F, 0, .01F}), f.at({-.05F, side * .13F, up}),
                    f.at({.0F, side * .11F, up})}),
                m.flat({f.at({.0F, side * .11F, up}), f.at({-.05F, side * .13F, up}),
                        f.at({-.04F, 0, .01F}), f.at({.03F, 0, .01F})});
    }

    start_gantry(
        w,
        {.post = trim, .board = dark, .checks = checker(w), .lamp = s.add(plain(rgb(0x2c2430)))});
    mark(w, road, gold, {.paint = rgb(0xf6ead0), .wear = .1F});
    start_marks(w, trim, checker(w));
    paint_records(w);
}

const Register add{{28, "penrose", "Penrose", "An impossible palace",
                    "The roof walk of a palace out of an etching. It runs through its own gate, "
                    "climbs round the towers and comes back over the top.",
                    2, "square corners, two long straights, one gate to pass under and over",
                    layout, dress}};

} // namespace
} // namespace studio
