#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// A links course by the sea. The road is a fairway three times as wide as any
// other, so there is no fixed line: sand slows, ponds and golf balls stand in
// the way, and a burn can only be crossed by one of its bridges.
struct Hazard {
    float u, v, long_, wide, yaw;
};
constexpr std::array<Hazard, 13> bunkers{{{-6.6F, -4.75F, .95F, .48F, .15F},
                                          {-3.9F, -3.55F, .9F, .42F, .1F},
                                          {.1F, -3.F, .8F, .45F, -.5F},
                                          {7.F, -5.F, .85F, .42F, .2F},
                                          {9.75F, -3.1F, .55F, .8F, .3F},
                                          {10.6F, 1.5F, .5F, .75F, -.3F},
                                          {8.7F, 2.4F, .5F, .36F, .6F},
                                          {5.6F, 3.65F, .95F, .4F, .15F},
                                          {2.9F, 1.65F, .85F, .4F, -.1F},
                                          {-3.F, 4.75F, 1.F, .42F, -.05F},
                                          {-5.7F, 3.1F, .85F, .38F, .1F},
                                          {-10.F, 2.3F, .5F, .7F, .5F},
                                          {-11.4F, -.9F, .42F, .85F, 0}}};
constexpr std::array<Hazard, 2> ponds{
    {{4.35F, -4.5F, .95F, .5F, .25F}, {-.3F, 3.F, .85F, .46F, -.35F}}};
constexpr std::array<Hazard, 5> balls{{{-9.2F, -2.15F, .29F, .29F, 0},
                                       {7.F, -2.95F, .29F, .29F, 0},
                                       {10.F, -.6F, .29F, .29F, 0},
                                       {1.6F, 3.3F, .29F, .29F, 0},
                                       {-8.3F, 4.35F, .29F, .29F, 0}}};
constexpr float burn = 2.15F; // where the burn crosses the front fairway

std::vector<P2> blob(const Hazard &h, float grow = 0) {
    std::vector<P2> points;
    const float seed = h.u * 3 + h.v;
    const bool round = h.long_ < .3F;
    for (int i = 0; i < 20; ++i) {
        const float a = static_cast<float>(i) * pi / 10,
                    k = round ? 1
                              : 1 + .17F * std::sin(2 * a + seed) + .11F * std::sin(3 * a - seed);
        const P2 p = P2{std::cos(a) * (h.long_ * k + grow), std::sin(a) * (h.wide * k + grow)};
        const float c = std::cos(h.yaw), d = std::sin(h.yaw);
        points.push_back(uv(h.u + p.x * c - p.y * d, h.v + p.x * d + p.y * c));
    }
    return points;
}

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 2, t.extent = 15, t.laps = 2;
    std::vector<Knot> k;
    for (const auto &[u, v, wide] : {std::tuple{-9.F, -3.4F, 2.9F},
                                     {-6.4F, -4.1F, 3.F},
                                     {-3.2F, -4.2F, 3.F},
                                     {0, -3.7F, 3.F},
                                     {2.6F, -3.45F, 2.9F},
                                     {5.4F, -3.75F, 3.1F},
                                     {8.4F, -3.8F, 3.F},
                                     {10.5F, -2.F, 2.9F},
                                     {10.6F, .6F, 2.9F},
                                     {8.8F, 2.7F, 2.9F},
                                     {6.F, 2.9F, 3.F},
                                     {3.F, 2.4F, 2.9F},
                                     {.2F, 3.3F, 3.F},
                                     {-3.F, 4.F, 3.F},
                                     {-6.2F, 3.9F, 2.9F},
                                     {-9.2F, 3.F, 2.9F},
                                     {-11.F, .8F, 2.8F},
                                     {-10.9F, -1.6F, 2.8F}})
        k.push_back(at_uv(u, v, 0, wide));
    auto &road = t.road("fairway", Path::smooth(k, true, .3F));
    const Path &path = road.path;
    const float whole = path.length();
    road.no_deck = true;
    const auto find = [&](float u, float v) { return path.where(uv(u, v)); };

    // The fairway is cut across at the burn and through the middle of every
    // hazard, so that each piece has a simple outline without holes.
    const float cut = find(burn, -3.5F);
    const auto side_of = [&](float s, int side) {
        return flat(road.on(s, static_cast<float>(side) * path.at(s).width / 2));
    };
    struct Across {
        float s;
        std::vector<P2> before, after; // from the right edge to the left
    };
    std::vector<Across> cuts{{cut,
                              {side_of(cut - .24F, -1), side_of(cut - .24F, 1)},
                              {side_of(cut + .24F, -1), side_of(cut + .24F, 1)}}};
    std::vector<std::vector<P2>> shapes;
    for (const auto &h : bunkers) shapes.push_back(blob(h));
    for (const auto &h : ponds) shapes.push_back(blob(h));
    for (const auto &h : balls) shapes.push_back(blob(h));
    std::vector<bool> done(shapes.size());
    const auto hits = [](const std::vector<P2> &shape, P2 from,
                         P2 way) { // first and last corner near a line
        int left = 0;
        for (const P2 &p : shape) left += cross(way, p - from) > 0;
        return left > 1 && left + 1 < static_cast<int>(shape.size());
    };
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        if (done[i]) continue;
        P2 centre{0, 0};
        for (const P2 &p : shapes[i])
            centre = centre + p * (1.F / static_cast<float>(shapes[i].size()));
        const float at = path.where(centre);
        Across one{at, {side_of(at, -1)}, {side_of(at, -1)}};
        const P2 right = side_of(at, -1), way = unit(side_of(at, 1) - right);
        std::vector<std::pair<float, std::size_t>> met;
        for (std::size_t j = 0; j < shapes.size(); ++j) {
            P2 middle{0, 0};
            for (const P2 &p : shapes[j])
                middle = middle + p * (1.F / static_cast<float>(shapes[j].size()));
            if (length(middle - centre) < 4 && hits(shapes[j], right, way) && done[j])
                throw std::runtime_error("hazards " + std::to_string(i) + " and " +
                                         std::to_string(j) + " are too close along the fairway");
            if (length(middle - centre) < 4 && hits(shapes[j], right, way))
                met.push_back({dot(middle - right, way), j}), done[j] = true;
        }
        std::sort(met.begin(), met.end());
        for (const auto &[d, j] : met) {
            const auto &shape = shapes[j];
            const auto n = shape.size();
            std::size_t near = 0, far = 0;
            float low = 1e9F, high = 1e9F;
            for (std::size_t q = 0; q < n; ++q) {
                const float off = std::abs(cross(way, shape[q] - right)),
                            along = dot(shape[q] - right, way);
                if (along < d && off < low) low = off, near = q;
                if (along >= d && off < high) high = off, far = q;
            }
            std::vector<P2> up, down; // both ways round, the shape being counterclockwise
            for (std::size_t q = near;; q = (q + 1) % n) {
                up.push_back(shape[q]);
                if (q == far) break;
            }
            for (std::size_t q = near;; q = (q + n - 1) % n) {
                down.push_back(shape[q]);
                if (q == far) break;
            }
            const bool up_ahead = dot(up[up.size() / 2] - centre, polar(path.at(at).yaw())) >
                                  dot(down[down.size() / 2] - centre, polar(path.at(at).yaw()));
            for (const P2 &p : up_ahead ? up : down) one.after.push_back(p);
            for (const P2 &p : up_ahead ? down : up) one.before.push_back(p);
        }
        one.before.push_back(side_of(at, 1)), one.after.push_back(side_of(at, 1));
        cuts.push_back(one);
    }
    std::sort(cuts.begin(), cuts.end(), [](const Across &a, const Across &b) { return a.s < b.s; });
    for (std::size_t i = 0; i < cuts.size(); ++i) {
        const auto &a = cuts[i], &b = cuts[(i + 1) % cuts.size()];
        const float from = a.s + (a.s == cut ? .24F : 0),
                    to = (b.s > a.s ? b.s : b.s + whole) - (b.s == cut ? .24F : 0);
        const int parts = std::max(1, static_cast<int>((to - from) / .4F));
        Area grass;
        grass.name = "fairway", grass.z = [](P2) { return 0.F; }, grass.grain = .6F,
        grass.reach = .012F;
        for (int j = 0; j < parts; ++j)
            grass.outline.push_back(side_of(
                std::fmod(mix(from, to, static_cast<float>(j) / static_cast<float>(parts)), whole),
                -1));
        for (const P2 &p : b.before) grass.outline.push_back(p);
        for (int j = parts - 1; j > 0; --j)
            grass.outline.push_back(side_of(
                std::fmod(mix(from, to, static_cast<float>(j) / static_cast<float>(parts)), whole),
                1));
        for (std::size_t j = a.after.size(); j-- > 1;) grass.outline.push_back(a.after[j]);
        t.areas.push_back(grass);
    }
    for (const auto &h : bunkers) {
        Area sand;
        sand.name = "sand", sand.outline = blob(h), sand.z = [](P2) { return 0.F; },
        sand.grain = .6F, sand.reach = .012F, sand.surface = surface_mud;
        t.areas.push_back(sand);
    }
    // Two bridges.
    for (const float side : {-.72F, .72F}) {
        std::vector<Knot> way;
        for (const auto &[d, z] :
             {std::pair{-.75F, 0.F}, {-.4F, .0F}, {0.F, .035F}, {.4F, .0F}, {.75F, 0.F}}) {
            const V p = road.on(cut + d, side);
            way.push_back({p.x, p.y, z, .92F});
        }
        t.road(side < 0 ? "bridge" : "plank", Path::smooth(way, false));
    }
    t.start = find(-4.8F, -4.2F);
    t.checkpoints = {find(5.F, -3.7F), find(10.6F, -1.F),  find(7.4F, 2.9F), find(1.4F, 2.9F),
                     find(-4.4F, 4.F), find(-10.8F, 1.6F), find(-9.8F, -3.F)};
    t.no_lines = {{cut - 1.1F, cut + 1.1F, 0, 0}};
    t.boosters(road, find(-6.8F, -3.F), .75F, 2), t.boosters(road, find(4.3F, 2.6F), -.2F, 2);
    t.fall = [](P2) { return -.6F; };
    w.margin_y = 300;
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Path &path = t.route().path;
    const auto find = [&](float u, float v) { return path.where(uv(u, v)); };
    sun(s, 60, 27, {3.1F, 2.35F, 1.45F}, rgb(0x5f7fb4), rgb(0xc8b094), .03F);
    s.saturation = 1.06F, s.bloom = .12F;
    const auto shore = [](float u) {
        return 6.75F + .5F * std::sin(u * .55F + 1) + .22F * std::sin(u * 1.7F);
    }; // where the beach begins
    // ---- dunes, beach and sea
    const float stream = find(burn, -3.5F);
    const auto in_burn = [&](P2 p) {
        const P2 q = to_uv(p);
        const float centre =
            burn + .22F * std::sin(q.y * 1.4F + 4.6F) * smooth(.9F, 2.4F, std::abs(q.y + 3.5F));
        return q.y < -.4F ? std::abs(q.x - centre) : 9.F;
    };
    Land ground(
        t,
        [&](P2 p) {
            const P2 q = to_uv(p);
            const float n = fbm(p.x * .55F, p.y * .55F, 5, 3),
                        hump = fbm(p.x * 1.5F, p.y * 1.5F, 4, 4);
            float z = -.02F + .5F * smooth(.42F, .85F, n) + .12F * (hump - .35F);
            z = mix(z, .07F,
                    smooth(1.25F, 1.F, std::hypot((q.x + 5.4F) / 2.F, (q.y + 1.3F) / 1.1F)));
            z = mix(z, .05F,
                    smooth(1.3F, 1.F, std::hypot((q.x + 2.3F) / 1.5F, (q.y + 1.75F) / .3F)));
            z = mix(z, -.32F - .1F * (q.y - shore(q.x)), smooth(-.55F, .35F, q.y - shore(q.x)));
            z = mix(z, -.36F, smooth(.42F, .2F, in_burn(p)));
            return z;
        },
        .05F, .55F);
    ground.skip("fairway", stream - .34F, stream + .34F);
    const int soil = s.add([&, shore](const Hit &h, Look &l) {
        const P2 p = flat(h.p), q = to_uv(p);
        const float n = fbm(p.x * .9F, p.y * .9F, 5, 5), fine = fbm(p.x * 21, p.y * 21, 4, 6),
                    blade = noise(q.x * 90, q.y * 26, 7);
        V c = mix(rgb(0x6a8a3c), rgb(0xc2a65c), smooth(.35F, .62F, n)) *
              (.62F + .4F * fine + .25F * blade);
        c = mix(c, rgb(0x7a4a64) * (.6F + .7F * fine),
                .6F * smooth(.6F, .68F, fbm(p.x * 1.3F, p.y * 1.3F, 4, 8))); // heather
        const float sand =
            smooth(-.3F, .1F, q.y - shore(q.x) + .5F * (fine - .5F)) + smooth(.6F, .4F, h.n.z);
        c = mix(c, mix(rgb(0xe6d2a2), rgb(0xc2a676), n) * (.85F + .2F * fine), clamp01(sand));
        if (h.p.z < -.42F) c = c * .7F;
        l.color = c;
    });
    ground.lay(m, soil, {-19, -19}, {19, 19}, .06F, [](P2 p) {
        const P2 q = to_uv(p);
        return std::abs(q.x) < 16.5F && q.y > -9.5F && q.y < 9.6F;
    });
    const int sea = s.add([shore](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const float off = q.y - shore(q.x), swell = fbm(q.x * .9F, q.y * 2.4F, 4, 9);
        l.color = mix(rgb(0x3f9a98), rgb(0x1a4f78), smooth(.8F, 3.4F, off + swell - .5F)),
        l.mirror = .16F, l.shine = 1.F, l.shine_size = 90;
        const float wave = fract(off * .8F + .22F * fbm(q.x * .7F, 2, 3, 10) * 4),
                    foam = smooth(.12F, .02F, wave) * smooth(3.2F, 1.F, off) *
                           smooth(.35F, .55F, fbm(q.x * 3, q.y * 9, 4, 11));
        l.color = mix(
            l.color, rgb(0xf2f4ee),
            clamp01(foam +
                    smooth(1.02F, .86F, off + .16F * std::sin(q.x * 2.3F) + .1F * swell) * .8F));
        bump(l, h.p, .02F, .05F, [](V p) {
            const P2 g = to_uv(flat(p));
            return fbm(g.x * 3, g.y * 8, 4, 12);
        });
    });
    m.use(sea).flat({lift(uv(-18, 6.2F), -.44F), lift(uv(18, 6.2F), -.44F), lift(uv(18, 13), -.44F),
                     lift(uv(-18, 13), -.44F)});

    // ---- fairway, greens and sand
    const auto turf = [&](bool fair) {
        return [&path, fair](const Hit &h, Look &l) {
            const P2 p = flat(h.p);
            const auto near = path.nearest(p);
            const float fine = fbm(p.x * 34, p.y * 34, 3, 13),
                        n = fbm(p.x * 1.1F, p.y * 1.1F, 4, 14),
                        edge = near.width / 2 - std::abs(near.side);
            const bool one = fract(near.s / 1.1F) < .5F, two = fract(near.side / .75F + .25F) < .5F;
            V c = fair ? (one == two ? rgb(0x6ea243) : rgb(0x52873a)) : rgb(0x7ec04c);
            c = c * (.8F + .28F * fine + .18F * (n - .5F));
            c = mix(c, rgb(0x8a9a46) * (.75F + .4F * fine),
                    .8F * smooth(.3F, .2F, edge + .06F * (fine - .5F)));
            for (const float x : {.16F, -.16F})
                c = c * (1 - .1F * smooth(.09F, .03F, std::abs(near.side - x)));
            l.color = c;
        };
    };
    const int grass = s.add(turf(true));
    const int sand = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const float fine = noise(q.x * 90, q.y * 90, 15),
                    warp = 2.4F * fbm(q.x * .8F, q.y * .8F, 3, 16);
        l.color =
            mix(rgb(0xf0dcaa), rgb(0xd9bd84), fbm(q.x * 2, q.y * 2, 4, 17)) * (.9F + .12F * fine);
        bump(l, h.p, .012F, .022F, [warp](V p) {
            const P2 g = to_uv(flat(p));
            return .5F + .5F * std::sin((g.x * .5F + g.y + warp * .2F) * 2 * pi / .06F);
        });
    }),
              lip = s.add([](const Hit &h, Look &l) {
                  const float row = fract(h.p.z / .022F), fine = fbm(h.p * 24.F, 3, 18);
                  l.color = h.n.z > .72F
                                ? rgb(0x6a9a3c) * (.7F + .5F * fine)
                                : mix(rgb(0x6e5434), rgb(0x8f7a48), row) * (.6F + .6F * fine);
              });
    for (const auto &area : t.areas)
        if (area.name != "sand") pave(m, area, grass);
    const auto rim = [](const std::vector<P2> &shape) {
        Line3 line;
        line.closed = true;
        std::vector<Knot> k;
        for (const P2 &q : shape) k.push_back({q.x, q.y, 0, .1F});
        const Path way = Path::smooth(k, true, .05F);
        for (float a = 0; a < way.length() - .03F; a += .05F) line.points.push_back(way.at(a).p);
        return line;
    };
    for (const auto &h : bunkers) {
        const Line3 line = rim(blob(h));
        std::vector<V> floor;
        for (const V &p : line.points) floor.push_back(p + V{0, 0, .003F});
        const V centre = lift(uv(h.u, h.v), .003F);
        for (std::size_t i = 0; i < floor.size(); ++i)
            m.use(sand).flat({centre, floor[i], floor[(i + 1) % floor.size()]});
        // The far side has a face of stacked turf, too low to matter to a car.
        for (std::size_t i = 0; i < line.points.size(); ++i) {
            const V a = line.points[i], b = line.points[(i + 1) % line.points.size()];
            const auto up = [&](V p) {
                return .012F + .06F * smooth(-.1F, .8F, (to_uv(flat(p)).y - h.v) / h.wide);
            };
            const auto out = [&](V p) { return unit(flat(p - centre)) * .07F; };
            m.use(lip).flat({a, b, b + V{0, 0, up(b)}, a + V{0, 0, up(a)}});
            m.flat({a + V{0, 0, up(a)}, b + V{0, 0, up(b)}, lift(flat(b) + out(b), .003F),
                    lift(flat(a) + out(a), .003F)});
        }
        if (r.chance(.6F)) {
            const V foot = lift(uv(h.u + r(-.2F, .2F), h.v - h.wide * .4F), .012F);
            const P2 way = polar(uv_yaw + r(-.5F, .5F));
            m.use(s.add(plain(rgb(0x9a7a4a)))).rod(foot, foot + lift(way * .4F, .01F), .008F, 6),
                m.box(place(foot, std::atan2(way.y, way.x)), {.03F, .14F, .02F});
        }
    }
    // ---- ponds and the burn
    const int water = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        l.color = mix(rgb(0x2f6a78), rgb(0x1d4350), fbm(q.x * 2, q.y * 2, 4, 19)), l.mirror = .35F,
        l.shine = 1.F, l.shine_size = 120;
        bump(l, h.p, .012F, .04F, [](V p) { return fbm(p.x * 5, p.y * 5, 3, 20); });
    });
    const int rock_ = s.add(rock(rgb(0x9a948a), rgb(0x5d5a58), 5.F)),
              reed = s.add([](const Hit &h, Look &l) {
                  l.color = mix(rgb(0x5f7a34), rgb(0xb0a050), smooth(.0F, .16F, h.p.z));
              }),
              pad = s.add(plain(rgb(0x4f8a3a), .2F));
    constexpr float wet = -.008F;
    for (const auto &h : ponds) {
        const Line3 line = rim(blob(h));
        const V centre = lift(uv(h.u, h.v), wet);
        for (std::size_t i = 0; i < line.points.size(); ++i)
            m.use(water).flat({centre, line.points[i] + V{0, 0, wet},
                               line.points[(i + 1) % line.points.size()] + V{0, 0, wet}});
        every(line, .085F, [&](const Frame &f, int) {
            boulder(m.use(rock_), f.at({0, 0, -.012F}),
                    {r(.035F, .05F), r(.03F, .045F), r(.03F, .05F)}, r, 6, .25F);
        });
        for (int i = 0; i < 9; ++i) {
            const float a = r(0, 6.3F), d = r(.55F, .82F);
            tuft(m.use(reed),
                 lift(uv(h.u + std::cos(a) * h.long_ * d, h.v + std::sin(a) * h.wide * d), wet), 14,
                 r(.1F, .2F), r, .05F);
        }
        for (int i = 0; i < 12; ++i) {
            const V c =
                lift(uv(h.u + r(-.5F, .5F) * h.long_, h.v + r(-.5F, .5F) * h.wide), wet + .003F);
            m.use(pad).lathe(place(c), {{r(.03F, .05F), 0}, {0, .002F}}, 12);
        }
    }
    m.use(water).flat({lift(uv(burn - 1.2F, -9.5F), -.2F), lift(uv(burn + 1.2F, -9.5F), -.2F),
                       lift(uv(burn + 1.2F, -.2F), -.2F), lift(uv(burn - 1.2F, -.2F), -.2F)});
    const int stone = s.add([](const Hit &h, Look &l) {
        const Cells c = cells(h.t.x * 11, (h.t.y + h.p.z) * 14, 21);
        l.color = mix(rgb(0xa69c88), rgb(0x6f6a62), hash(c.id, 3, 22)) *
                  (.7F + .45F * noise(h.p * 40.F, 23)) *
                  (.45F + .55F * smooth(.03F, .12F, c.edge()));
    });
    for (const float side : {-1.F, 1.F}) { // walls of the burn where the fairway ends
        const V a = t.route().on(stream + side * .24F, -1.62F),
                b = t.route().on(stream + side * .24F, 1.62F);
        const P2 out = unit(flat(t.route().on(stream, 0) - t.route().on(stream + side * .24F, 0)));
        const int n = 26;
        for (int i = 0; i < n; ++i) {
            const V p = mix(a, b, (static_cast<float>(i) + .5F) / n) + lift(out * .03F, -.12F);
            m.use(stone).box(
                place(p - V{0, 0, .12F}, std::atan2(out.y, out.x)).turned(r(-.03F, .03F)),
                {.08F, length(b - a) / n * .96F, .125F + r(0, .02F) + .12F});
        }
    }
    for (const auto &road : t.roads)
        if (road.name != "fairway") {
            pave(m, road, stone, {.lift = .002F, .beyond = .02F, .thick = .06F});
            for (const float side : {-1.F, 1.F}) {
                const Line3 edge = beside(road, .32F, road.path.length() - .32F,
                                          side * (road.path.at(.7F).width / 2 + .035F));
                sweep(m.use(stone), edge,
                      {{-.03F, -.05F}, {-.03F, .085F}, {.0F, .1F}, {.03F, .085F}, {.03F, -.05F}},
                      false, true);
            }
        }

    // ---- balls in the way
    for (std::size_t i = 0; i < balls.size(); ++i) {
        const auto &b = balls[i];
        const Frame f = place(lift(uv(b.u, b.v), .27F), uv_yaw + r(-.4F, .4F));
        const int number = static_cast<int>(i) * 4 + 3;
        const int white = s.add([f, number](const Hit &h, Look &l) {
            const V d = unit(h.p - f.o);
            l.color = rgb(0xf4f3ee), l.mirror = .04F, l.shine = .9F, l.shine_size = 60;
            // Dimples on a spiral, which spreads them evenly.
            const auto dent = [f](V p) {
                const V q = unit(p - f.o);
                constexpr float n = 230, golden = 2.39996323F;
                const float guess = (1 - q.z) * n / 2;
                float best = 9;
                for (int k = std::max(0, static_cast<int>(guess) - 24);
                     k < std::min(static_cast<int>(n), static_cast<int>(guess) + 24); ++k) {
                    const float z = 1 - (2 * static_cast<float>(k) + 1) / n,
                                w_ = std::sqrt(1 - z * z), a = static_cast<float>(k) * golden;
                    best = std::min(best, length(q - V{w_ * std::cos(a), w_ * std::sin(a), z}));
                }
                return smooth(.03F, .062F, best);
            };
            bump(l, h.p, .012F, .008F, dent);
            l.color = l.color * (.86F + .14F * dent(h.p));
            const float x = dot(d, f.x) / .5F, y = (d.z - .42F) / .34F;
            const std::string text = std::to_string(number);
            if (dot(d, f.y) < 0 && std::abs(x) < .5F * static_cast<float>(text.size()) * .62F &&
                y > 0 && y < 1) {
                const float at = (x + .31F * static_cast<float>(text.size())) / .62F;
                const int c =
                    std::clamp(static_cast<int>(at), 0, static_cast<int>(text.size()) - 1);
                if (ink(text[static_cast<std::size_t>(c)], at - static_cast<float>(c), y))
                    l.color = rgb(0x1f3f8a);
            }
        });
        m.use(white).ball(f, .285F, 64);
        m.use(s.add(plain(rgb(0x38561f))))
            .lathe(place(lift(uv(b.u, b.v), .002F)), {{.15F, 0}, {0, .001F}}, 24);
    }

    // ---- a rope with people behind it, as on the last day of the Open
    const int post = s.add(plain(rgb(0x2f5a34), .1F)), rope = s.add(plain(rgb(0xf0ead8), .05F)),
              white = s.add(gloss(rgb(0xf2efe6), .03F, .4F));
    const Folk crowd = folk(w);
    const int straw = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x8a8a3e), rgb(0xe0c47a), smooth(-.02F, .13F, h.p.z)),
        l.through = V{.08F, .07F, .03F};
    });
    const auto border = [&](int side, float out) { // follows the width of the fairway
        Line3 line;
        for (float a = stream + .3F; a < stream + path.length() - .3F; a += .06F) {
            const float at = std::fmod(a, path.length());
            line.points.push_back(
                t.route().on(at, static_cast<float>(side) * (path.at(at).width / 2 + out)));
        }
        return line;
    };
    for (const int side : {-1, 1}) {
        rope_fence(m, border(side, .05F), post, rope, .1F, .42F);
        every(border(side, .15F), .06F, [&](const Frame &f, int) {
            const P2 p = flat(f.o) + polar(r(0, 6.3F), r(0, .07F));
            if (in_burn(p) > .34F)
                tuft(m.use(straw), lift(p, ground.at(p) - .01F), 9,
                     std::min(r(.07F, .13F), .05F + .4F * std::max(0.F, ground.room(p))), r, .05F);
        });
    }
    std::vector<std::pair<P2, float>> kept;
    const auto free_at = [&](P2 p, float need) {
        for (const auto &[q, size] : kept)
            if (length(p - q) < need + size) return false;
        return in_burn(p) > .3F + need && to_uv(p).y < shore(to_uv(p).x) - .2F;
    };
    // ---- the clubhouse, whose bar gives the hole its name
    {
        const int harl = s.add([](const Hit &h, Look &l) {
            l.color = rgb(0xefe6d2) * (.86F + .16F * fbm(h.p * 8.F, 4, 24));
        }),
                  slate = s.add(tiles(rgb(0x4f5866), .05F, .045F)),
                  trim = s.add(plain(rgb(0x2d4a3a), .06F)), pane = s.add([](const Hit &h, Look &l) {
                      l.color = rgb(0x2a3440), l.mirror = .2F,
                      l.glow = V{.55F, .34F, .12F} * (.6F + .6F * noise(h.p * 3.F, 25));
                  }),
                  brass = s.add(metal(rgb(0xc8a040), .25F, .15F)),
                  dark = s.add(plain(rgb(0x22302a)));
        const V foot = lift(uv(-5.4F, -1.15F), ground.at(uv(-5.4F, -1.15F)) - .02F);
        const Frame f = place(foot, uv_yaw);
        m.use(stone).box(f, {2.9F, 1.1F, .06F});
        house(m, f.moved({0, .12F, .05F}), {2.F, .62F, .36F}, harl, slate, pane, trim);
        house(m, f.moved({-.95F, .02F, .05F}).turned(pi / 2), {.95F, .5F, .4F}, harl, slate, pane,
              trim);
        house(m, f.moved({.95F, .02F, .05F}).turned(pi / 2), {.95F, .5F, .4F}, harl, slate, pane,
              trim);
        const Frame c = f.moved({0, .02F, .05F});
        m.use(stone).box(c, {.34F, .34F, .82F}),
            m.use(slate).prism(c.moved({0, 0, .82F}),
                               {{-.2F, -.2F}, {.2F, -.2F}, {.2F, .2F}, {-.2F, .2F}}, .02F);
        for (int k = 0; k < 4; ++k) {
            const float a = static_cast<float>(k) * pi / 2;
            m.use(slate).flat({c.at({.2F * std::cos(a - pi / 4) * 1.414F,
                                     .2F * std::sin(a - pi / 4) * 1.414F, .84F}),
                               c.at({.2F * std::cos(a + pi / 4) * 1.414F,
                                     .2F * std::sin(a + pi / 4) * 1.414F, .84F}),
                               c.at({0, 0, 1.1F})});
        }
        m.use(brass).rod(c.at({0, 0, 1.08F}), c.at({0, 0, 1.24F}), .01F, 6);
        const int dial = s.add([](const Hit &h, Look &l) {
            const float d = length(P2{h.t.x, h.t.y}), a = std::atan2(h.t.y, h.t.x);
            l.color = d > .92F ? rgb(0xc8a040) : rgb(0xf6f2e6);
            if (d < .88F && d > .72F && to_line(a, pi / 6) < .06F) l.color = rgb(0x20242a);
            if ((std::abs(h.t.x) < .05F && h.t.y > 0 && h.t.y < .7F) ||
                (std::abs(h.t.y + .35F * h.t.x) < .06F && h.t.x > 0 && d < .5F))
                l.color = rgb(0x20242a);
        });
        {
            std::vector<V> ring, tex;
            for (int k = 0; k < 28; ++k) {
                const P2 d = polar(static_cast<float>(k) * 2 * pi / 28);
                ring.push_back(c.at({d.x * .125F, -.174F, .66F + d.y * .125F})),
                    tex.push_back({d.x, d.y, 0});
            }
            m.use(dial).flat(ring, tex);
        }
        m.use(trim).box(f.moved({0, -.25F, .37F}), {1.3F, .03F, .17F}),
            letters(m, facing(f.at({0, -.268F, .395F}), uv_yaw + pi / 2), "THE 19TH HOLE", .11F,
                    brass, .5F, .01F);
        for (int k = 0; k < 6; ++k) {
            const Frame q =
                f.moved({-1.05F + .42F * static_cast<float>(k), -.86F,
                         ground.at(flat(f.at({-1.05F + .42F * static_cast<float>(k), -.86F, 0}))) -
                             foot.z});
            m.use(white).lathe(q, {{.09F, .1F}, {.09F, .11F}, {0, .11F}}, 16),
                m.rod(q.at({0, 0, 0}), q.at({0, 0, .3F}), .007F, 6),
                m.use(k % 2 ? trim : dark).lathe(q, {{.19F, .25F}, {0, .33F}}, 8),
                person(m, q.moved({.14F, 0, 0}).turned(pi), crowd, r),
                person(m, q.moved({-.13F, .03F, 0}), crowd, r, k % 3 == 0);
        }
        kept.push_back({uv(-5.4F, -1.15F), 1.55F}), kept.push_back({uv(-6.6F, -1.3F), .7F}),
            kept.push_back({uv(-4.2F, -1.3F), .7F});
    }
    // Greens with flags; a big one between the fairways.
    const int green = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        l.color = (fract((q.x + q.y) / .5F) < .5F ? rgb(0x86c852) : rgb(0x74b848)) *
                  (.9F + .14F * noise(q.x * 60, q.y * 60, 26));
    }),
              hole = s.add(plain(rgb(0x10140e))), red = s.add(plain(rgb(0xd8302a), .05F)),
              yellow = s.add(plain(rgb(0xf2c02a), .05F)),
              little = s.add(gloss(rgb(0xf8f8f4), .03F, .6F));
    int count = 1;
    const auto green_at = [&](float u, float v, float a, float b) {
        const P2 c = uv(u, v);
        const float z = ground.at(c);
        std::vector<V> ring;
        for (int i = 0; i < 40; ++i) {
            const float x = static_cast<float>(i) * pi / 20;
            const P2 p = uv(u + std::cos(x) * a * (1 + .1F * std::sin(3 * x + u)),
                            v + std::sin(x) * b * (1 + .1F * std::sin(2 * x + v)));
            ring.push_back(lift(p, ground.at(p) + .012F));
        }
        for (std::size_t i = 0; i < ring.size(); ++i)
            for (int k = 0; k < 6; ++k) {
                const auto at = [&](std::size_t j, int step) {
                    const P2 p = mix(c, flat(ring[j % ring.size()]), static_cast<float>(step) / 6);
                    return lift(p, ground.at(p) + .012F);
                };
                if (k == 0)
                    m.use(green).flat({at(i, 0), at(i, 1), at(i + 1, 1)});
                else
                    m.use(green).flat({at(i, k), at(i, k + 1), at(i + 1, k + 1), at(i + 1, k)});
            }
        m.use(hole).lathe(place(lift(c, z + .014F)), {{.03F, 0}, {0, .001F}}, 14),
            m.use(white).rod(lift(c, z), lift(c, z + .42F), .009F, 6);
        flag(m, place(lift(c, z), uv_yaw), white, count++ % 2 ? red : yellow, .44F, {.2F, .13F});
        for (int i = 0; i < 3; ++i) {
            const P2 p = c + polar(r(0, 6.3F), r(.1F, .3F));
            m.use(little).ball(place(lift(p, ground.at(p) + .024F)), .014F, 8);
        }
        const P2 man = c + polar(r(0, 6.3F), .26F);
        person(m, place(lift(man, ground.at(man) + .01F), r(0, 6.3F)), crowd, r),
            kept.push_back({c, std::max(a, b)});
    };
    green_at(-1.7F, -.55F, .85F, .55F), green_at(4.6F, -.5F, .9F, .5F),
        green_at(7.9F, .1F, .5F, .45F), green_at(-8.F, .2F, .55F, .45F),
        green_at(-12.2F, -5.F, .6F, .5F), green_at(-1.6F, -6.3F, .8F, .45F),
        green_at(11.F, -5.6F, .7F, .45F), green_at(12.6F, 3.7F, .5F, .4F);
    // ---- buggies and flowering gorse
    const CarParts parts = car_parts(w);
    const std::array<int, 3> paint{s.add(gloss(rgb(0xf2f0e8), .06F, .8F)),
                                   s.add(gloss(rgb(0x3c7a4c), .06F, .8F)),
                                   s.add(gloss(rgb(0xc8503a), .06F, .8F))};
    const auto buggy = [&](P2 p, float yaw, int body) {
        const Frame f = place(lift(p, ground.at(p)), yaw);
        m.use(body).box(f.moved({0, 0, .035F}), {.3F, .15F, .05F}),
            m.box(f.moved({.11F, 0, .08F}), {.05F, .14F, .05F}),
            m.use(paint[0]).box(f.moved({-.01F, 0, .235F}), {.26F, .16F, .012F}),
            m.use(parts.tyre).box(f.moved({-.03F, 0, .08F}), {.07F, .13F, .04F});
        for (const float x : {-.11F, .11F})
            for (const float y : {-.07F, .07F})
                m.use(paint[0]).rod(f.at({x, y, .1F}), f.at({x, y, .235F}), .005F, 5),
                    m.use(parts.tyre)
                        .rod(f.at({x * .9F, y * 1.05F - .012F, .035F}),
                             f.at({x * .9F, y * 1.05F + .012F, .035F}), .035F, 12);
        m.use(red).box(f.moved({-.15F, -.03F, .07F}), {.04F, .045F, .13F}),
            m.use(paint[1]).box(f.moved({-.15F, .035F, .07F}), {.04F, .045F, .12F});
        kept.push_back({p, .2F});
    };
    for (int i = 0; i < 7; ++i)
        buggy(uv(-3.2F + .28F * static_cast<float>(i), -1.75F + .02F * static_cast<float>(i)),
              uv_yaw + pi / 2 + r(-.06F, .06F), paint[static_cast<std::size_t>(i % 3)]);
    for (const auto &[u, v] :
         {std::pair{4.F, .35F}, {-.4F, -.3F}, {-9.F, -5.7F}, {9.7F, -5.7F}, {11.7F, 4.2F}})
        buggy(uv(u, v), r(0, 6.3F), paint[static_cast<std::size_t>(r.pick(3))]);
    // People along the rope.
    for (const int side : {-1, 1})
        every(border(side, .24F), .13F, [&](const Frame &f, int) {
            const P2 p = flat(f.o), q = to_uv(p);
            if (noise(q.x * .55F, q.y * .55F, 27) < .47F || !free_at(p, .03F)) return;
            for (int row = 0; row < 2; ++row) {
                const P2 c = p + flat(f.y) * (static_cast<float>(row * side) * .12F) +
                             polar(r(0, 6.3F), .025F);
                if (ground.room(c) > .2F && t.floors(c).empty())
                    person(m,
                           place(lift(c, ground.at(c)),
                                 std::atan2(f.y.y, f.y.x) + (side > 0 ? pi : 0)),
                           crowd, r, r.chance(.3F));
            }
            kept.push_back({p, .06F});
        });
    const int gorse = s.add([](const Hit &h, Look &l) {
        const float fine = noise(h.p * 60.F, 28), n = fbm(h.p * 5.F, 3, 29);
        l.color = mix(rgb(0x3a5722), rgb(0x5f7c32), n) * (.55F + .8F * fine);
        const float flower = noise(h.p * 46.F, 30) + .35F * (n - .5F) + .12F * h.n.z;
        l.color = mix(
            l.color, mix(rgb(0xffd42a), rgb(0xe8a412), noise(h.p * 21.F, 31)) * (.75F + .4F * fine),
            smooth(.55F, .62F, flower));
        bump(l, h.p, .015F, .05F, [](V p) { return noise(p * 34.F, 32); });
    });
    scatter(
        r, 60000, {-19, -19}, {19, 19}, .4F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 15.5F && q.y > -8.6F && ground.gap(p) > .3F &&
                   ground.room(p) > .2F && free_at(p, .22F) &&
                   fbm(p.x * .8F, p.y * .8F, 4, 29) > .5F;
        },
        [&](P2 p) {
            const float k = std::min(r(.15F, .3F), ground.room(p) * .8F);
            for (int i = 0; i < 4; ++i) {
                const P2 c = p + polar(r(0, 6.3F), i ? k * .75F : 0.F);
                const float a = k * (i ? r(.45F, .7F) : 1.F);
                const int seed = r.pick(999);
                m.use(gorse).blob(place(lift(c, ground.at(c) + a * .28F)).sized(V{a, a, a * .72F}),
                                  1.F, 14,
                                  [seed](V d) { return .5F * (fbm(d * 2.6F, 4, seed) - .5F); });
            }
        });
    scatter(
        r, 60000, {-19, -19}, {19, 19}, .11F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 15.5F && q.y > -8.6F && ground.gap(p) > .14F &&
                   ground.room(p) > .06F && free_at(p, .02F) &&
                   fbm(p.x * .7F, p.y * .7F, 4, 30) > .42F;
        },
        [&](P2 p) {
            tuft(m.use(straw), lift(p, ground.at(p) - .01F), 10,
                 std::min(r(.09F, .19F), ground.room(p) + .04F), r, .06F);
        });

    // ---- the lighthouse and boats
    {
        const int tower_ = s.add([](const Hit &h, Look &l) {
            l.color = (h.p.z > .42F && h.p.z < .72F ? rgb(0xc83a2c) : rgb(0xf4f0e6)) *
                      (.9F + .12F * fbm(h.p * 7.F, 3, 31));
        }),
                  lamp = s.add(glowing({1.F, .85F, .5F}, 2.F)), black = s.add(plain(rgb(0x20242a)));
        const P2 c = uv(7.9F, 5.45F);
        const Frame f = place(lift(c, ground.at(c) - .03F));
        m.use(stone).lathe(f, {{.42F, 0}, {.42F, .1F}, {0, .1F}}, 30),
            m.use(tower_).lathe(f, {{.21F, .1F}, {.17F, .5F}, {.135F, 1.F}}, 30),
            m.use(black).lathe(f, {{.2F, 1.F}, {.2F, 1.03F}, {.1F, 1.03F}}, 24),
            m.use(lamp).lathe(f, {{.09F, 1.03F}, {.09F, 1.17F}}, 16),
            m.use(black).lathe(f, {{.12F, 1.17F}, {.1F, 1.2F}, {0, 1.29F}}, 20);
        house(m, place(lift(uv(8.75F, 5.4F), ground.at(uv(8.75F, 5.4F)) - .02F), uv_yaw),
              {.7F, .4F, .24F}, white, s.add(tiles(rgb(0xb8543a))), s.add(plain(rgb(0x30404c))),
              black);
        const int hull = s.add(gloss(rgb(0x2a5a86), .06F, .6F)),
                  sail = s.add(plain(rgb(0xf8f2e2), .05F));
        for (const auto &[u, v, k] : {std::tuple{-9.F, 8.F, 1.F},
                                      {-4.4F, 7.9F, .8F},
                                      {1.2F, 8.1F, 1.1F},
                                      {4.6F, 8.6F, .9F},
                                      {12.4F, 7.7F, 1.F}}) {
            const Frame b = place(lift(uv(u, v), -.44F), uv_yaw + r(-.5F, .5F), k);
            m.use(hull).prism(
                b, {{-.36F, -.09F}, {.12F, -.1F}, {.4F, 0}, {.12F, .1F}, {-.36F, .09F}}, .1F, .01F),
                m.use(white).rod(b.at({.05F, 0, .1F}), b.at({.05F, 0, .95F}), .008F, 6);
            m.use(sail).flat(
                {b.at({.03F, 0, .17F}), b.at({-.38F, .06F, .17F}), b.at({.03F, 0, .92F})}),
                m.flat({b.at({.07F, 0, .16F}), b.at({.38F, .04F, .14F}), b.at({.06F, 0, .75F})});
        }
        for (int i = 0; i < 26; ++i) {
            const P2 p = uv(r(-13, 13), 0);
            const float u = to_uv(p).x;
            const P2 q = uv(u, shore(u) + r(.1F, .5F));
            if (r.chance(.5F)) {
                const Frame g = place(lift(q, ground.at(q)), r(0, 6.3F));
                m.use(std::array{red, yellow, post}[static_cast<std::size_t>(r.pick(3))])
                    .lathe(g, {{.14F, .22F}, {0, .29F}}, 8),
                    m.use(white).rod(g.o, g.at({0, 0, .26F}), .006F, 5);
            }
            person(m, place(lift(q + polar(1, .16F), ground.at(q)), r(0, 6.3F)), crowd, r);
        }
    }
    start_gantry(
        w,
        {.post = post, .board = s.add(plain(rgb(0x1f4a34))), .checks = checker(w), .lamp = hole});
    start_marks(w, white, checker(w));
    paint_records(w);
}

const Register add{{10, "nineteenth", "Nineteenth Hole", "Golf links by the sea",
                    "A fairway three cars wider than any road. Find your own line between bunkers, "
                    "ponds and golf balls, and pick a bridge over the burn.",
                    2,
                    "wide open ground, sand that slows, obstacles in the way, two narrow bridges",
                    layout, dress}};

} // namespace
} // namespace studio
