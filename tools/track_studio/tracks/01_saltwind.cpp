#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// Two islands around a bay: a harbour village, a lighthouse on the cape, a
// causeway through the shallows and a bridge back home.
void layout(Work &w) {
    Track &t = w.track;
    t.theme = 2, t.extent = 13;
    auto &road =
        t.road("coast", Path::smooth({at_uv(-6, -6.6F, .2F, 1.1F), at_uv(-1, -7.1F, .2F, 1.15F),
                                      at_uv(4, -6.7F, .2F, 1.1F), at_uv(8.2F, -5.2F, .3F),
                                      at_uv(9.6F, -1.6F, .5F), at_uv(9.7F, 2.2F, .85F, 1.05F),
                                      at_uv(7.6F, 4.6F, .85F, 1.1F), at_uv(5.2F, 3.F, .55F),
                                      at_uv(2.4F, 1.7F, .3F), at_uv(-1.8F, 2.6F, .22F, .95F),
                                      at_uv(-5.4F, 4.9F, .35F), at_uv(-8.8F, 5.7F, .55F, 1.05F),
                                      at_uv(-10.6F, 3.2F, .6F), at_uv(-9.4F, .2F, .5F, .95F),
                                      at_uv(-9.7F, -3.2F, .4F, .95F), at_uv(-8.9F, -5.6F, .25F)},
                                     true));
    t.start = road.path.where(uv(-1.6F, -7.1F));
    t.checkpoints = {road.path.where(uv(9.7F, 2.2F)), road.path.where(uv(2.4F, 1.7F)),
                     road.path.where(uv(-8.8F, 5.7F)), road.path.where(uv(-9.7F, -3.2F))};
    t.fall = [](P2) { return -.05F; };
}

float shore(P2 p) {
    const P2 q = to_uv(p);
    const auto isle = [&](float u, float v, float ru, float rv) {
        return 1 - std::hypot((q.x - u) / ru, (q.y - v) / rv);
    };
    float land =
        std::max({isle(-1, -8.5F, 12, 3.4F), isle(10, -1, 3.2F, 7), isle(8.2F, 3.8F, 3.6F, 3),
                  isle(-9, 5, 3.4F, 3.1F), isle(-9.5F, -7, 3, 3)});
    land += (fbm(p.x * .45F + 5, p.y * .45F, 5, 3) - .5F) * .55F;
    return land;
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    sun(s, 24, 44, {2.7F, 2.4F, 1.9F}, rgb(0x5b8fd0), rgb(0xc4d4d8), .03F);
    s.saturation = 1.08F, s.bloom = .12F;
    const float bridge_from = path.where(uv(-9.7F, 1.6F)),
                bridge_to = path.where(uv(-9.75F, -3.6F));
    const auto harbour = [](P2 q) {
        return smooth(6.3F, 5.6F, std::abs(q.x + .2F)) * smooth(-7.2F, -6.8F, q.y);
    };
    Land ground(
        t,
        [&](P2 p) {
            const float in = shore(p), hills = fbm(p.x * .5F + 9, p.y * .5F, 4, 8);
            const float z =
                in < 0 ? std::max(-.7F, in * 1.5F) : in * .7F + smooth(.12F, .6F, in) * hills * .9F;
            return std::min(z, mix(z, .02F, harbour(to_uv(p))));
        },
        .22F, .6F);
    ground.skip("coast", bridge_from, bridge_to);

    // ---- land and sea
    const int soil = s.add([ground](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float n = fbm(p.x * 1.3F, p.y * 1.3F, 5, 2), fine = fbm(p.x * 24, p.y * 24, 4, 4),
                    mid = fbm(p.x * 5, p.y * 5, 4, 5);
        V grass = mix(rgb(0x86a83e), rgb(0x56802e), n) * (.62F + .4F * fine + .25F * mid);
        const auto c0 = cells(p.x * 13, p.y * 13, 6);
        if (c0.near < .16F && fbm(p.x * 1.1F, p.y * 1.1F, 3, 7) > .5F)
            grass = hash(c0.id, 1, 8) < .55F  ? rgb(0xf09ac0)
                    : hash(c0.id, 2, 8) < .5F ? rgb(0xf8f4e6)
                                              : rgb(0xf4cc3a);
        const float ripple = std::sin((p.x * .6F + p.y) * 60 + 6 * fbm(p.x * 3, p.y * 3, 3, 9));
        const V sand =
            mix(rgb(0xecd6a0), rgb(0xd6b880), mid) * (.82F + .22F * fine + .04F * ripple);
        const float layer = fbm(h.p.z * 9 + .5F * n, n * 2, 3, 10);
        const V stone = mix(rgb(0xa89a86), rgb(0x6f665c), layer) * (.66F + .55F * fine);
        V c = mix(sand, grass, smooth(.12F, .22F, h.p.z + (mid - .5F) * .16F));
        c = mix(c, stone, smooth(.84F, .7F, h.n.z + (fine - .5F) * .12F));
        c = mix(c, rgb(0x9c8458) * .6F, smooth(.045F, -.02F, h.p.z));
        l.color = c;
        bump(l, h.p, .016F, .05F, [](V q) { return fbm(q.x * 12, q.y * 12 + q.z * 9, 3, 11); });
    });
    ground.lay(m, soil, {-17, -17}, {17, 17}, .05F);
    const int sea = s.add([ground](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float deep = clamp01(-ground.quick(p) * 1.7F),
                    swell = fbm(p.x * 1.1F + p.y * .4F, p.y * 1.3F, 4, 17);
        V c = mix(rgb(0x5cc8b8), rgb(0x12568a), std::pow(deep, .55F));
        const float reef = smooth(.52F, .62F, fbm(p.x * 1.6F, p.y * 1.6F, 4, 12)) *
                           smooth(.95F, .4F, deep) * smooth(.05F, .2F, deep);
        c = mix(c, mix(rgb(0x2a7a6a), rgb(0x3f6a4a), noise(p.x * 9, p.y * 9, 13)), .6F * reef);
        const float net = cells(p.x * 4.5F + .3F * swell, p.y * 4.5F, 14).edge();
        c = c * (.78F + .3F * swell) +
            V{.12F, .16F, .14F} * (smooth(.07F, 0, net) * smooth(.6F, .1F, deep));
        const float edge = ground.quick(p) + .05F * (fbm(p.x * 7, p.y * 7, 4, 5) - .5F);
        const float foam =
            std::max({smooth(-.055F, -.012F, edge), .8F * smooth(.012F, 0, std::abs(edge + .115F)),
                      .5F * smooth(.008F, 0, std::abs(edge + .19F))});
        c = mix(c, rgb(0xf6faf6), foam * .85F);
        c = mix(c, rgb(0xf6faf6),
                .7F * smooth(.72F, .8F, fbm(p.x * 2.6F + 3, p.y * 6, 5, 15)) *
                    smooth(.5F, .9F, deep)); // white horses
        l.color = c;
        bump(l, h.p, .02F, .016F,
             [](V q) { return fbm(q.x * 6, q.y * 9, 3, 6) + .4F * noise(q.x * 26, q.y * 34, 2); });
        const float edge_on = std::pow(1 - clamp01(dot(h.view, l.n)), 3.F);
        l.mirror = (.05F + .3F * edge_on) * (1 - foam), l.shine = .7F * (1 - foam),
        l.shine_size = 90;
    });
    m.use(sea).flat({{-24, -24, 0}, {24, -24, 0}, {24, 24, 0}, {-24, 24, 0}});

    // ---- paints
    const auto painted = [&](std::uint32_t c, float shine = .15F) {
        return s.add([c, shine](const Hit &h, Look &l) {
            l.color = rgb(c) * (.8F + .28F * noise(h.p * 22.F, 16)), l.shine = shine;
        });
    };
    const auto boarded = [&](std::uint32_t c) {
        return s.add([c](const Hit &h, Look &l) {
            l.color = rgb(c) * (.82F + .2F * noise(h.p.x * 7, h.p.y * 7 + h.p.z * 40, 17)) *
                      (to_line(h.p.z, .045F) < .005F ? .62F : 1.F);
        });
    };
    const int white = painted(0xf4f0e4), dark = painted(0x2c3036), red = painted(0xd03a2c),
              navy = painted(0x24507f), teal = painted(0x2f9088), yellow = painted(0xf2bc2e),
              wood = painted(0x9a7448), rope = painted(0xd8c090),
              iron = s.add(metal(rgb(0x8d959b), .15F));
    const std::array<int, 6> gay{red, navy, teal, yellow, painted(0xe87a9a), painted(0x6fb04a)};
    const std::array<int, 5> clap{boarded(0xf6f2e6), boarded(0xbcd8e0), boarded(0xf2dca0),
                                  boarded(0xf0c0b0), boarded(0xc8dcb4)};
    const int slate = s.add(tiles(rgb(0x5f7488), .055F, .05F)),
              thatch = s.add(tiles(rgb(0x7f6a5a), .055F, .05F)),
              blue_tile = s.add(tiles(rgb(0x3f78a0), .055F, .05F));
    const int pane = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x33506a), rgb(0x8fb8cc), smooth(.4F, .7F, fbm(h.p * 3.F, 3, 18))),
        l.mirror = .25F, l.shine = .5F;
    });
    const int masonry = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0xb8ac96), rgb(0x857b6c), noise(h.p * 7.F, 19)) *
                  (.7F + .45F * noise(h.p * 34.F, 20));
    });
    const auto crown = [&](V a_, V b_) {
        return s.add([a_, b_](const Hit &h, Look &l) {
            l.color = mix(a_, b_, fbm(h.p * 4.F, 3, 21)) * (.55F + .85F * noise(h.p * 40.F, 22)),
            l.through = V{.04F, .06F, .01F};
            bump(l, h.p, .013F, .05F, [](V p) { return noise(p * 38.F, 23); });
        });
    };
    const int pine_ = crown(rgb(0x4f8038), rgb(0x2f5a2c)),
              bushy = crown(rgb(0x7fa440), rgb(0x4f7c2e)),
              heather = crown(rgb(0xe07ab0), rgb(0x7f8a48)), bark_ = s.add(bark(rgb(0x7a6248)));
    const auto bush = [&](V c, float k, int paint, float squash = .8F) {
        const int seed = r.pick(999);
        m.use(paint).blob(place(c, r(0, 6.3F)).sized(V{1, 1, squash}), k, 12,
                          [seed](V d) { return .5F * (fbm(d * 3.F, 3, seed) - .5F); });
    };

    // ---- the road
    Asphalt look;
    look.color = rgb(0x6d6c6b), look.marks.edge = .03F;
    pave(m, road, s.add(asphalt(look)));
    const int slab = s.add([](const Hit &h, Look &l) {
        const float row = std::floor(h.p.z / .09F),
                    x = (h.p.x - h.p.y) * .7F + (static_cast<int>(row) & 1 ? .1F : 0.F);
        l.color = mix(rgb(0xcbbfa8), rgb(0x9a8e7a),
                      hash(static_cast<int>(row), static_cast<int>(std::floor(x / .2F)), 24)) *
                  (.72F + .4F * fbm(h.p * 12.F, 4, 25)) *
                  (std::min(to_line(h.p.z, .09F), to_line(x, .2F)) < .007F ? .6F : 1.F);
    });
    pave(m, road, slab,
         {.from = bridge_from, .to = bridge_to, .lift = -.012F, .beyond = .12F, .thick = .1F});
    for (float a = bridge_from + .35F; a < bridge_to; a += .8F) {
        const auto p = path.at(a);
        m.use(slab).box(p.frame(), {-.1F, -p.width / 2 - .08F, -1.4F},
                        {.1F, p.width / 2 + .08F, -.1F});
        for (const float side : {-1.F, 1.F}) {
            Line3 arch;
            for (int i = 0; i <= 12; ++i) {
                const float x = static_cast<float>(i) / 12 * 2 - 1;
                arch.points.push_back(
                    p.frame(side * (p.width / 2 + .09F), -.42F + .3F * std::sqrt(1 - x * x * .98F))
                        .at({.4F + x * .36F, 0, 0}));
            }
            sweep(m, arch, {{-.02F, -.03F}, {-.02F, .3F}, {.02F, .3F}, {.02F, -.03F}}, false, true);
        }
    }
    // Stone walls by the village and on the bridge, white rails above the sea.
    const auto kind_of = [&](P2 p) {
        const P2 q = to_uv(p);
        const float a_ = path.nearest(p).s;
        return a_ > bridge_from - .2F && a_ < bridge_to + .2F ? 2
               : q.y < -5.5F && std::abs(q.x) < 7             ? 1
                                                              : 0;
    };
    for (const auto &wall : t.walls)
        for (const auto &[kind, part] : split(beside(wall, .06F), kind_of)) {
            if (part.points.size() < 2) continue;
            if (kind == 1) {
                stone_wall(m, part, masonry, r, .12F, .1F);
                continue;
            }
            if (kind == 2) {
                sweep(m.use(slab), part,
                      {{.05F, -.05F}, {.05F, .15F}, {-.05F, .15F}, {-.05F, -.05F}}, false);
                continue;
            }
            every(part, .3F, [&](const Frame &f, int i) {
                m.use(white).block(f.moved({0, 0, -.03F}), {.05F, .05F, .2F}, .01F);
                if (i % 4 == 0) m.use(red).box(f.moved({0, 0, .13F}), {.054F, .054F, .022F});
            });
            for (const float up : {.07F, .13F}) {
                Line3 rail = part;
                for (V &p : rail.points) p.z += up;
                m.use(white).tube(rail.points, std::vector<float>(rail.points.size(), .012F), 6);
            }
        }

    std::vector<std::pair<P2, float>> kept;
    const auto free_at = [&](P2 p, float need) {
        for (const auto &[q, size] : kept)
            if (length(p - q) < need + size) return false;
        return ground.gap(p) > need;
    };

    // ---- a cottage: boards, a steep roof, door, windows with boxes, a chimney
    const auto cottage = [&](const Frame &f, V size, int wall, int roof, int color) {
        const float a = size.x / 2, b = size.y / 2, top = size.z + b * 1.15F;
        m.use(masonry).box(f, {-a - .015F, -b - .015F, -.3F}, {a + .015F, b + .015F, .035F}),
            m.use(wall).box(f, {-a, -b, 0}, {a, b, size.z});
        m.use(roof).flat({f.at({-a - .05F, -b - .06F, size.z - .04F}),
                          f.at({a + .05F, -b - .06F, size.z - .04F}), f.at({a + .05F, 0, top}),
                          f.at({-a - .05F, 0, top})}),
            m.flat({f.at({a + .05F, b + .06F, size.z - .04F}),
                    f.at({-a - .05F, b + .06F, size.z - .04F}), f.at({-a - .05F, 0, top}),
                    f.at({a + .05F, 0, top})});
        m.use(wall).flat({f.at({a, -b, size.z}), f.at({a, b, size.z}), f.at({a, 0, top - .015F})}),
            m.flat({f.at({-a, b, size.z}), f.at({-a, -b, size.z}), f.at({-a, 0, top - .015F})});
        m.use(white).rod(f.at({-a - .05F, 0, top}), f.at({a + .05F, 0, top}), .014F, 5),
            m.rod(f.at({-a - .05F, -b - .06F, size.z - .035F}),
                  f.at({a + .05F, -b - .06F, size.z - .035F}), .012F, 5);
        const int n = std::max(2, static_cast<int>(size.x / .19F));
        const int door = r.pick(n);
        for (float z = .07F; z + .15F < size.z; z += .24F)
            for (int i = 0; i < n; ++i) {
                const Frame g = f.moved(
                    {-a + size.x * (static_cast<float>(i) + .5F) / static_cast<float>(n), -b, z});
                if (i == door && z < .1F) {
                    m.use(white).box(g, {-.055F, -.012F, -.05F}, {.055F, 0, .155F}),
                        m.use(color).box(g, {-.042F, -.018F, -.05F}, {.042F, 0, .14F});
                    continue;
                }
                m.use(white).box(g, {-.052F, -.012F, 0}, {.052F, 0, .115F}),
                    m.use(pane).box(g, {-.04F, -.016F, .012F}, {.04F, 0, .103F}),
                    m.use(white).box(g, {-.004F, -.02F, .012F}, {.004F, 0, .103F}),
                    m.box(g, {-.04F, -.02F, .054F}, {.04F, 0, .061F});
                for (const float x : {-.068F, .068F})
                    m.use(color).box(g.moved({x, -.008F, 0}), {.026F, .012F, .115F});
                if (r.chance(.55F))
                    for (int k = 0; k < 3; ++k)
                        bush(g.at({-.03F + .03F * static_cast<float>(k), -.026F, -.005F}), .02F,
                             heather);
            }
        m.use(masonry).box(f.moved({a * .6F, b * .1F, size.z}), {.075F, .075F, b * 1.15F + .09F}),
            m.use(red).cylinder(place(f.at({a * .6F, b * .1F, top + .08F})), .018F, .05F, 8);
        if (r.chance(.5F)) {
            const Frame d = f.moved({-a * .35F, -b * .55F, size.z + b * .22F});
            m.use(wall).box(d, {.14F, .16F, .12F}),
                m.use(pane).box(d, {-.04F, -.086F, .02F}, {.04F, 0, .1F}),
                m.use(roof).flat({d.at({-.1F, -.11F, .11F}), d.at({.1F, -.11F, .11F}),
                                  d.at({.1F, .14F, .17F}), d.at({-.1F, .14F, .17F})});
        }
    };
    const std::array<int, 3> roofs{slate, blue_tile, thatch};
    const Folk crowd = folk(w);

    // ---- boats
    const auto shell = [&](const Frame &f, float k, int body,
                           int stripe) { // a hull with a pointed bow
        const std::array<std::array<float, 2>, 9> plan{{{-.5F, .15F},
                                                        {-.4F, .18F},
                                                        {-.2F, .2F},
                                                        {0, .2F},
                                                        {.2F, .18F},
                                                        {.35F, .13F},
                                                        {.46F, .07F},
                                                        {.54F, .02F},
                                                        {.56F, .0F}}};
        const auto ring = [&](float z, float grow) {
            std::vector<V> c;
            for (const auto &p : plan)
                c.push_back(f.at({p[0] * k * grow, -p[1] * k * grow,
                                  z * k + .05F * k * std::max(0.F, p[0]) * z * 5}));
            for (std::size_t i = plan.size() - 1; i-- > 0;)
                c.push_back(f.at({plan[i][0] * k * grow, plan[i][1] * k * grow,
                                  z * k + .05F * k * std::max(0.F, plan[i][0]) * z * 5}));
            return c;
        };
        const auto low = ring(-.08F, .8F), mid = ring(.1F, .97F), top = ring(.2F, 1.05F);
        for (std::size_t i = 0; i < low.size(); ++i) {
            const std::size_t j = (i + 1) % low.size();
            m.use(body).flat({low[i], low[j], mid[j], mid[i]}),
                m.use(stripe).flat({mid[i], mid[j], top[j], top[i]});
        }
        m.use(wood).flat(std::span<const V>(ring(.14F, 1.F)));
    };
    const int sail = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0xf9f5ea) * (.9F + .1F * noise(h.p * 8.F, 26)), l.glow = l.color * .1F;
    });
    const auto sailing = [&](const Frame &f, float k, int stripe, int jib) {
        shell(f, k, white, stripe);
        m.use(wood).rod(f.at({.06F * k, 0, .1F * k}), f.at({.06F * k, 0, 1.7F * k}), .014F, 6);
        for (const float flip : {-1.F, 1.F}) {
            std::array<V, 3> c{f.at({.04F * k, 0, .3F * k}), f.at({-.48F * k, .1F * k, .32F * k}),
                               f.at({.045F * k, 0, 1.62F * k})},
                d{f.at({.1F * k, 0, 1.4F * k}), f.at({.12F * k, .05F * k, .28F * k}),
                  f.at({.52F * k, 0, .24F * k})};
            if (flip > 0) std::swap(c[0], c[1]), std::swap(d[0], d[1]);
            m.use(sail).flat(c), m.use(jib).flat(d);
        }
        person(m, f.moved({-.25F * k, 0, .14F * k}), crowd, r);
    };
    const auto trawler = [&](const Frame &f, float k, int stripe) {
        shell(f, k, white, stripe);
        m.use(white).box(f.moved({-.12F * k, 0, .14F * k}), {.24F * k, .2F * k, .26F * k}),
            m.use(pane).box(f.moved({-.12F * k, 0, .27F * k}), {.245F * k, .205F * k, .07F * k}),
            m.use(stripe).box(f.moved({-.12F * k, 0, .4F * k}), {.29F * k, .25F * k, .025F * k});
        m.use(wood).rod(f.at({.16F * k, 0, .14F * k}), f.at({.16F * k, 0, .8F * k}),
                        .012F * k + .004F, 6),
            m.rod(f.at({.16F * k, 0, .7F * k}), f.at({-.4F * k, 0, .55F * k}), .006F, 5),
            m.rod(f.at({.16F * k, 0, .78F * k}), f.at({.5F * k, 0, .24F * k}), .004F, 4);
        for (const float x : {.27F, -.38F})
            crate(m, f.moved({x * k, 0, .14F * k}), .09F * k, wood, dark);
        person(m, f.moved({-.32F * k, .06F * k, .14F * k}), crowd, r);
    };
    const auto gull = [&](V c, float yaw) {
        const Frame f = place(c, yaw);
        m.use(white).ball(Frame{c, f.x * 1.7F, f.y * .7F, f.z * .6F}, .024F, 7);
        for (const float side : {-1.F, 1.F}) {
            const std::array<V, 4> v{
                f.at({.018F, side * .01F, .005F}), f.at({.01F, side * .07F, .035F}),
                f.at({-.035F, side * .13F, .01F}), f.at({-.02F, side * .01F, .005F})};
            m.use(white);
            if (side < 0)
                m.flat({v[0], v[3], v[2], v[1]});
            else
                m.flat(v);
        }
    };

    // ---- the harbour: a quay with cottages, an inn, pots, lamps and moored boats
    const int setts = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const auto c = cells(q.x * 10, q.y * 10, 27);
        l.color = mix(rgb(0xc0b49c), rgb(0x948a7a), hash(c.id, 1, 28)) *
                  (.7F + .35F * smooth(.02F, .1F, c.edge()));
        if (h.n.z < .5F)
            l.color = mix(rgb(0xa89a84), rgb(0x5f6a50), smooth(.12F, .0F, h.p.z)) *
                      (.7F + .4F * noise(h.p * 18.F, 29));
    });
    constexpr float quay_back = -4.95F;
    const auto quay_z = [&](float u) { return path.at(path.where(uv(u, -7.3F))).p.z; };
    for (float u = -5.4F; u < 5.F; u += .2F) {
        float v = -7.2F;
        while (ground.gap(uv(u, v)) < .13F && v < -5) v += .03F;
        const float z = quay_z(u) - .01F;
        m.use(setts).box(place(lift(uv(u + .1F, (v + quay_back) / 2), -.5F), uv_yaw),
                         {.202F, quay_back - v, .5F + z});
        if (static_cast<int>(std::round((u + 5.4F) / .2F)) % 5 == 2)
            m.use(dark).lathe(place(lift(uv(u, quay_back - .08F), z)),
                              {{.035F, 0}, {.03F, .07F}, {.045F, .08F}, {.045F, .1F}, {0, .11F}},
                              12);
    }
    const auto on_quay = [&](float u, float v, float yaw = 0) {
        return place(lift(uv(u, v), quay_z(u) - .01F), uv_yaw + yaw);
    };
    int which = 0;
    for (const auto &[u, wide, high] : {std::tuple{-4.9F, .8F, .5F},
                                        {-4.05F, .72F, .3F},
                                        {-3.3F, .62F, .52F},
                                        {1.35F, .74F, .32F},
                                        {2.1F, .66F, .54F},
                                        {2.85F, .76F, .3F},
                                        {4.35F, .8F, .5F}}) {
        cottage(on_quay(u, -5.45F), {wide - .06F, .46F, high},
                clap[static_cast<std::size_t>(which % 5)],
                roofs[static_cast<std::size_t>(which % 3)],
                gay[static_cast<std::size_t>(which * 2 % 6)]);
        kept.push_back({uv(u, -5.45F), .5F}), ++which;
    }
    { // the inn, the fish stall, lobster pots and nets
        const Frame f = on_quay(-.65F, -5.4F);
        cottage(f, {1.5F, .55F, .52F}, clap[0], blue_tile, navy);
        m.use(navy).box(f, {-.62F, -.31F, .27F}, {.62F, -.275F, .4F}),
            letters(m, facing(f.at({0, -.315F, .295F}), uv_yaw + pi / 2), "THE LAZY GULL", .08F,
                    yellow, .5F, .004F);
        for (const float x : {-.5F, .1F, .55F}) {
            const Frame g = f.moved({x, -.52F, 0});
            m.use(wood).cylinder(g.moved({0, 0, .09F}), .09F, .012F, 14),
                m.rod(g.o, g.at({0, 0, .09F}), .01F, 5),
                m.use(white).rod(g.o, g.at({0, 0, .34F}), .008F, 5);
            for (int i = 0; i < 8; ++i) {
                const P2 a_ = polar(static_cast<float>(i) * pi / 4, .2F),
                         b_ = polar(static_cast<float>(i + 1) * pi / 4, .2F);
                m.use(i % 2 ? white : red)
                    .flat({g.at({a_.x, a_.y, .29F}), g.at({b_.x, b_.y, .29F}), g.at({0, 0, .36F})});
            }
            person(m, g.moved({.15F, .02F, 0}).turned(3), crowd, r);
        }
        const Frame g = on_quay(3.6F, -5.55F);
        m.use(wood).box(g, {.6F, .22F, .13F}),
            m.use(iron).box(g.moved({0, -.02F, .13F}), {.56F, .2F, .012F});
        for (int i = 0; i < 9; ++i)
            m.use(i % 3 ? iron : painted(0xf08a5a))
                .blob(g.moved({-.24F + .06F * static_cast<float>(i), -.02F, .155F})
                          .turned(.4F)
                          .sized(V{1.9F, .6F, .5F}),
                      .03F, 7, [](V) { return 0.F; });
        for (int i = 0; i < 6; ++i) {
            const float x = -.36F + .12F * static_cast<float>(i);
            m.use(i % 2 ? white : teal)
                .flat({g.at({x, -.2F, .32F}), g.at({x + .12F, -.2F, .32F}),
                       g.at({x + .12F, .14F, .42F}), g.at({x, .14F, .42F})});
        }
        person(m, g.moved({.05F, .17F, 0}).turned(-pi / 2), crowd, r),
            person(m, g.moved({-.2F, -.25F, 0}).turned(pi / 2), crowd, r);
        for (const auto &[u, v] : {std::pair{.35F, -5.3F},
                                   {.5F, -5.55F},
                                   {.72F, -5.35F},
                                   {-2.45F, -5.3F},
                                   {-2.6F, -5.55F},
                                   {3.35F, -5.2F}})
            for (int i = 0; i < 2; ++i) {
                const Frame q =
                    on_quay(u, v, r(-.3F, .3F)).moved({0, 0, .1F * static_cast<float>(i)});
                m.use(wood).box(q, {.17F, .11F, .012F});
                for (int k = 0; k < 4; ++k) {
                    const float x = -.075F + .05F * static_cast<float>(k);
                    Line3 hoop;
                    for (int j = 0; j <= 6; ++j) {
                        const float e = static_cast<float>(j) / 6 * pi;
                        hoop.points.push_back(
                            q.at({x, .05F * std::cos(e), .01F + .08F * std::sin(e)}));
                    }
                    m.use(rope).tube(hoop.points, std::vector<float>(hoop.points.size(), .005F), 4);
                }
            }
        for (int i = 0; i < 9; ++i)
            person(m, on_quay(r(-5, 4.7F), r(-6.05F, -5.8F), r(0, 6)), crowd, r);
    }
    for (const auto &[u, k] : {std::pair{.2F, .75F}, {-2.4F, .7F}, {3.45F, .7F}, {-5.7F, .8F}})
        trawler(place(lift(uv(u, -4.55F), -.02F), uv_yaw + r(-.1F, .1F)), k * 1.15F,
                gay[static_cast<std::size_t>(r.pick(4))]);
    // Behind the road to the south: more of the village, gardens and the beach.
    scatter(
        r, 3000, uv(-9, -17), uv(9, -2), .74F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return q.y < -8.1F && q.y > -10.2F && std::abs(q.x) < 6.8F && free_at(p, .5F) &&
                   ground.at(p) > .1F && ground.room(p) > .5F;
        },
        [&](P2 p) {
            cottage(ground.frame(p, uv_yaw + r(-.12F, .12F)),
                    {r(.46F, .62F), r(.32F, .4F), std::min(r(.24F, .46F), ground.room(p) - .24F)},
                    clap[static_cast<std::size_t>(r.pick(5))],
                    roofs[static_cast<std::size_t>(r.pick(3))],
                    gay[static_cast<std::size_t>(r.pick(6))]);
            kept.push_back({p, .42F});
        });
    // Beach huts in stripes, towels, parasols, sand castles, bathers.
    const auto stripes = [&](std::uint32_t c) {
        return s.add([c](const Hit &h, Look &l) {
            l.color = fract((h.p.x + h.p.y) / .075F) < .5F ? rgb(c) : rgb(0xf8f4ea);
        });
    };
    const std::array<int, 5> hut{stripes(0xd8443a), stripes(0x2f6fb0), stripes(0x2f9a8c),
                                 stripes(0xf0b02e), stripes(0xe07aa0)};
    const auto beach = [&](P2 p) {
        const float z = ground.at(p);
        return z > .02F && z < .12F;
    };
    int huts = 0;
    for (float u = -9; u < 10; u += .34F)
        for (float v = -8.6F; v > -12.2F; v -= .08F) {
            const P2 p = uv(u, v);
            if (ground.at(p) > .115F) continue;
            if (ground.at(p) < .06F || !free_at(p, .18F) || std::sin(u * .9F) < -.35F) break;
            const Frame f = place(lift(p, ground.at(p) - .03F), uv_yaw + r(-.03F, .03F));
            const int paint = hut[static_cast<std::size_t>(huts++ % 5)];
            m.use(paint).box(f, {.25F, .24F, .27F}),
                m.use(slate).flat({f.at({-.15F, -.15F, .25F}), f.at({0, -.15F, .37F}),
                                   f.at({0, .14F, .37F}), f.at({-.15F, .14F, .25F})}),
                m.flat({f.at({0, -.15F, .37F}), f.at({.15F, -.15F, .25F}), f.at({.15F, .14F, .25F}),
                        f.at({0, .14F, .37F})}),
                m.use(paint).flat({f.at({-.125F, -.121F, .265F}), f.at({.125F, -.121F, .265F}),
                                   f.at({0, -.121F, .362F})}),
                m.use(white).box(f, {-.055F, -.128F, .02F}, {.055F, -.12F, .2F});
            kept.push_back({p, .16F});
            break;
        }
    scatter(
        r, 60000, {-15, -15}, {15, 15}, .34F,
        [&](P2 p) { return beach(p) && free_at(p, .14F) && ground.room(p) > .3F; },
        [&](P2 p) {
            const Frame f = place(lift(p, ground.at(p)), r(0, 6.3F));
            const int color = gay[static_cast<std::size_t>(r.pick(6))];
            switch (r.pick(5)) {
            case 0:
                m.use(color).box(f, {.2F, .1F, .006F}), person(m, f.moved({.1F, .1F, 0}), crowd, r);
                break;
            case 1:
                m.use(white).rod(f.o, f.at({.03F, 0, .3F}), .007F, 5);
                for (int i = 0; i < 8; ++i) {
                    const P2 a_ = polar(static_cast<float>(i) * pi / 4, .17F),
                             b_ = polar(static_cast<float>(i + 1) * pi / 4, .17F);
                    m.use(i % 2 ? white : color)
                        .flat({f.at({a_.x + .03F, a_.y, .25F}), f.at({b_.x + .03F, b_.y, .25F}),
                               f.at({.03F, 0, .32F})});
                }
                m.use(gay[static_cast<std::size_t>(r.pick(6))])
                    .box(f.moved({-.1F, 0, 0}), {.1F, .2F, .006F});
                break;
            case 2: {
                const int damp = rope;
                m.use(damp).lathe(
                    f, {{.09F, 0}, {.07F, .06F}, {.05F, .06F}, {.04F, .11F}, {0, .11F}}, 14);
                for (int i = 0; i < 4; ++i)
                    m.lathe(f.moved(lift(polar(static_cast<float>(i) * pi / 2 + .7F, .09F), 0)),
                            {{.026F, 0}, {.02F, .08F}, {.028F, .08F}, {0, .12F}}, 8);
                m.use(red).rod(f.at({0, 0, .1F}), f.at({0, 0, .17F}), .004F, 4);
                break;
            }
            case 3:
                person(m, f, crowd, r, r.chance(.4F)),
                    m.use(color).ball(f.moved({.2F, .06F, .035F}), .035F, 9);
                break;
            default: boulder(m.use(masonry), f.o, V{1.2F, 1, .7F} * r(.04F, .1F), r, 6);
            }
            kept.push_back({p, .1F});
        });

    // ---- the lighthouse on the cape, with its keeper's house
    const P2 cape_at = uv(8.1F, 2.6F);
    const Frame cape = ground.frame(cape_at);
    for (int i = 0; i < 44; ++i)
        if (const V c = cape.at({r(-.85F, .85F), r(-.85F, .85F), 0}); ground.gap(flat(c)) > .3F)
            boulder(m.use(masonry), c, V{1, .8F, .6F} * r(.1F, .24F), r);
    const int bands = s.add([](const Hit &h, Look &l) {
        l.color = (fract(h.t.z / .56F) < .5F ? rgb(0xd23a2c) : rgb(0xf6f2e6)) *
                  (.86F + .16F * noise(h.p * 14.F, 30)),
        l.shine = .15F;
    });
    m.use(bands).lathe(cape, {{.3F, 0}, {.28F, .1F}, {.2F, 1.5F}}, 32),
        m.use(dark).lathe(cape, {{.2F, 1.5F}, {.29F, 1.52F}, {.29F, 1.56F}, {.13F, 1.56F}}, 28,
                          false),
        m.use(s.add(glowing({1, .85F, .5F}, 3))).cylinder(cape.moved({0, 0, 1.56F}), .1F, .2F, 14),
        m.use(red).lathe(cape, {{.17F, 1.76F}, {.15F, 1.8F}, {.02F, 1.95F}, {0, 2.F}}, 20),
        m.use(iron).torus(cape.moved({0, 0, 1.64F}), .28F, .007F, 28, 5);
    {
        const Frame f = place(cape.o, uv_yaw);
        m.use(dark).box(f, {-.06F, -.31F, .05F}, {.06F, -.2F, .25F});
        for (const float z : {.55F, .95F, 1.3F})
            m.use(pane).box(f, {-.03F, -.29F + .06F * z, z}, {.03F, 0, z + .09F});
        for (int i = 0; i < 16; ++i) {
            const P2 d = polar(static_cast<float>(i) * pi / 8, .28F);
            m.use(iron).rod(cape.at({d.x, d.y, 1.56F}), cape.at({d.x, d.y, 1.64F}), .005F, 4);
        }
    }
    kept.push_back({cape_at, .95F});
    // A chapel on the hill in the west.
    {
        const P2 p = uv(-8.4F, 7.35F);
        const Frame f = place(lift(p, ground.at(p) - .02F), uv_yaw + .1F);
        m.use(white).box(f, {.8F, .5F, .4F}), m.box(f.moved({-.5F, 0, 0}), {.3F, .34F, .95F}),
            m.use(blue_tile).flat({f.at({-.44F, -.3F, .38F}), f.at({.45F, -.3F, .38F}),
                                   f.at({.45F, 0, .66F}), f.at({-.44F, 0, .66F})}),
            m.lathe(f.moved({-.5F, 0, .95F}), {{.24F, 0}, {0, .5F}}, 4),
            m.use(yellow).rod(f.at({-.5F, 0, 1.4F}), f.at({-.5F, 0, 1.6F}), .01F, 5),
            m.rod(f.at({-.56F, 0, 1.54F}), f.at({-.44F, 0, 1.54F}), .01F, 5);
        for (const float x : {-.12F, .1F, .3F})
            m.use(pane).box(f, {x - .035F, -.257F, .12F}, {x + .035F, 0, .3F});
        m.use(dark).box(f, {-.56F, -.177F, 0}, {-.44F, 0, .22F}),
            m.box(f, {-.55F, -.177F, .68F}, {-.45F, 0, .84F}), kept.push_back({p, .7F});
    }

    // ---- out at sea: a whale, sails, dolphins, buoys, gulls
    {
        const int hide = s.add([](const Hit &h, Look &l) {
            l.color = mix(rgb(0x3f6078), rgb(0x2a4458), noise(h.p * 9.F, 31)), l.shine = .8F,
            l.shine_size = 50;
        }),
                  belly = s.add([](const Hit &h, Look &l) {
                      l.color = rgb(0xe8ecec) *
                                (fract(std::atan2(h.p.y - 4.F, h.p.z) * 9) < .2F ? .75F : 1.F);
                  }),
                  spray = s.add([](const Hit &h, Look &l) {
                      l.color = rgb(0xf8fcfc) * (.85F + .2F * noise(h.p * 30.F, 32)),
                      l.through = V{.2F, .2F, .2F};
                  });
        const Frame f = place(lift(uv(.9F, 4.75F), -.18F), uv_yaw + .35F);
        std::vector<V> spine;
        std::vector<float> girth;
        for (int i = 0; i <= 18; ++i) {
            const float x = static_cast<float>(i) / 18;
            spine.push_back(f.at({-.55F + 1.25F * x, 0, 1.12F * x + .06F * std::sin(x * pi)})),
                girth.push_back(.34F * std::sqrt(std::max(.0F, 1 - x * x * x * x)) *
                                smooth(-.4F, .35F, x));
        }
        m.use(hide).tube(spine, girth, 24);
        m.use(belly).blob(Frame{f.at({.2F, -.05F, .5F}), unit(f.x * .72F + f.z * .69F), f.y,
                                unit(f.z * .72F - f.x * .69F)}
                              .sized(V{1.7F, .9F, .8F}),
                          .29F, 20, [](V) { return 0.F; });
        for (const float side : {-1.F, 1.F})
            m.use(hide).blob(
                Frame{f.at({.12F, side * .42F, .55F}), unit(f.y * side + f.z * .5F), f.x, f.z}
                    .sized(V{1.8F, .6F, .2F}),
                .19F, 12, [](V) { return 0.F; });
        m.use(white).ball(place(f.at({.42F, -.27F, .82F})), .025F, 8),
            m.use(dark).ball(place(f.at({.425F, -.285F, .82F})), .016F, 8);
        for (int i = 0; i < 90; ++i) {
            const float a_ = r(0, 6.3F), d = r(.3F, .62F);
            m.use(spray).ball(place(f.at({-.3F + d * std::cos(a_), d * std::sin(a_),
                                          .2F + r(0, .4F) * (1 - std::abs(d - .45F) * 2)})),
                              r(.012F, .05F), 7);
        }
    }
    for (const auto &[u, v, k, yaw] : {std::tuple{-3.4F, 5.3F, .75F, .4F},
                                       {4.6F, 5.4F, .8F, -.3F},
                                       {-1.2F, 1.05F, .6F, 2.6F},
                                       {3.1F, .6F, .7F, .3F},
                                       {-5.5F, .2F, .6F, 3.F},
                                       {.8F, -1.8F, .8F, .2F},
                                       {-3.2F, -2.2F, .75F, 2.9F},
                                       {4.9F, -2.F, .7F, .5F},
                                       {11.8F, -8.F, .7F, 2.F}}) {
        const P2 p = uv(u, v);
        if (ground.at(p) < -.2F && ground.gap(p) > .5F && ground.room(p) > 1.7F * k * .9F - .05F)
            sailing(place(lift(p, -.01F), uv_yaw + yaw), k,
                    gay[static_cast<std::size_t>(r.pick(4))],
                    gay[static_cast<std::size_t>(r.pick(6))]);
        else if (ground.at(p) < -.2F && ground.gap(p) > .5F)
            trawler(place(lift(p, -.01F), uv_yaw + yaw), std::min(.7F, ground.room(p) * 1.1F), red);
    }
    for (const auto &[u, v] :
         {std::pair{-1.9F, 4.3F}, {-1.5F, 4.5F}, {3.F, 4.6F}, {-9.F, -.6F}, {-11.3F, -1.4F}}) {
        const Frame f = place(lift(uv(u, v), -.05F), uv_yaw + r(-.4F, .4F));
        std::vector<V> back;
        std::vector<float> size;
        for (int i = 0; i <= 12; ++i) {
            const float x = static_cast<float>(i) / 12;
            back.push_back(f.at({-.2F + .4F * x, 0, .2F * std::sin(pi * x)})),
                size.push_back(.05F * std::sin(pi * std::min(1.F, x * .85F + .12F)));
        }
        const int grey = navy;
        m.use(grey).tube(back, size, 12),
            m.flat({f.at({-.03F, 0, .22F}), f.at({.05F, 0, .22F}), f.at({-.04F, 0, .32F})}),
            m.flat({f.at({.05F, 0, .22F}), f.at({-.03F, 0, .22F}), f.at({-.04F, 0, .32F})});
    }
    scatter(
        r, 900, {-15, -15}, {15, 15}, 1.6F,
        [&](P2 p) {
            return ground.at(p) < -.3F && ground.gap(p) > .45F && ground.gap(p) < 2.4F &&
                   ground.room(p) > .35F;
        },
        [&](P2 p) {
            const Frame f = place(lift(p, -.03F), 0);
            m.use(r.chance(.5F) ? red : yellow)
                .lathe(f.moved({.0F, .0F, 0}),
                       {{.08F, 0}, {.09F, .05F}, {.05F, .08F}, {.025F, .24F}, {0, .25F}}, 14),
                m.use(white).torus(f.moved({0, 0, .04F}), .088F, .018F, 16, 6);
        });
    for (int i = 0; i < 70; ++i) {
        const P2 p = uv(r(-12, 12), r(-12, 8));
        if (const float up = ground.room(p); up > .5F && harbour(to_uv(p)) < .1F)
            gull(lift(p, std::max(0.F, ground.at(p)) + r(.3F, std::min(1.F, up))), r(0, 6.3F));
    }

    // ---- what grows here
    scatter(
        r, 9000, {-14, -14}, {14, 14}, .5F,
        [&](P2 p) {
            return ground.at(p) > .2F && free_at(p, .3F) && ground.room(p) > .45F &&
                   fbm(p.x * .6F, p.y * .6F, 3, 60) > .47F && harbour(to_uv(p)) < .1F;
        },
        [&](P2 p) { // pines bent by the wind
            const float h = std::min(r(.5F, .9F), ground.room(p) - .05F);
            const V foot = lift(p, ground.at(p) - .04F), lean = lift(uv(.22F * h, .05F * h), 0);
            std::vector<V> stem;
            for (int i = 0; i <= 5; ++i) {
                const float x = static_cast<float>(i) / 5;
                stem.push_back(foot + lean * (x * x) + V{0, 0, h * .72F * x});
            }
            m.use(bark_).tube(stem,
                              std::vector<float>{.05F * h + .01F, .043F * h, .037F * h, .032F * h,
                                                 .026F * h, .02F * h},
                              8);
            for (int i = 0; i < 7; ++i) {
                const float a_ = static_cast<float>(i) * 2.4F;
                bush(foot + lean * r(.7F, 1.3F) +
                         lift(polar(a_, i ? h * r(.12F, .26F) : 0.F), h * r(.62F, .86F)),
                     h * r(.15F, .22F), pine_, .55F);
            }
            kept.push_back({p, .2F});
        });
    scatter(
        r, 40000, {-14, -14}, {14, 14}, .17F,
        [&](P2 p) {
            return ground.at(p) > .15F && free_at(p, .08F) && ground.room(p) > .08F &&
                   fbm(p.x * .9F + 4, p.y * .9F, 3, 61) > .53F;
        },
        [&](P2 p) {
            const float k = std::min(r(.05F, .12F), ground.room(p) * .8F);
            bush(lift(p, ground.at(p) + k * .25F), k, r.chance(.45F) ? heather : bushy);
        });
    scatter(
        r, 9000, {-14, -14}, {14, 14}, .12F,
        [&](P2 p) {
            const float z = ground.at(p);
            return z > -.12F && z < .05F && ground.gap(p) > .12F &&
                   fbm(p.x * 1.1F, p.y * 1.1F, 2, 31) > .5F && harbour(to_uv(p)) < .1F;
        },
        [&](P2 p) {
            const float k = r(.03F, .11F);
            boulder(m.use(masonry), lift(p, ground.at(p)), V{k * 1.2F, k, k * .7F}, r, 5);
        });
    const int blade = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x86a840), rgb(0xd0c478), noise(h.p.x * 2, h.p.y * 2, 33));
    });
    scatter(
        r, 60000, {-14, -14}, {14, 14}, 0,
        [&](P2 p) {
            return ground.at(p) > .1F && ground.gap(p) > .05F && noise(p.x * 3, p.y * 3, 9) > .4F &&
                   harbour(to_uv(p)) < .1F;
        },
        [&](P2 p) {
            tuft(m.use(blade), lift(p, ground.at(p)), 5,
                 std::min(r(.04F, .09F), ground.room(p) + .04F), r, .035F);
        });

    start_gantry(w, {.post = white, .board = navy, .checks = checker(w), .lamp = dark});
    start_marks(w, white, checker(w));
    const int arrow = s.add([](const Hit &h, Look &l) {
        l.color = fract(h.t.x / .09F + std::abs(h.t.y - .07F) / .07F * .5F) < .5F ? rgb(0xf5f3ec)
                                                                                  : rgb(0xc42a22);
    });
    bend_signs(w, road, path.where(uv(9.6F, 3.0F)), path.where(uv(7, 4.6F)), -1, arrow, dark),
        bend_signs(w, road, path.where(uv(-9.8F, 5.2F)), path.where(uv(-10.6F, 2.6F)), -1, arrow,
                   dark);
    paint_records(w);
}

const Register add{{1, "saltwind", "Saltwind Causeway", "Harbour islands",
                    "A holiday road around a bay: village quay, lighthouse cape, a causeway "
                    "through the shallows and an arched bridge home.",
                    1, "flowing bends, sea on both sides, gentle hills", layout, dress}};

} // namespace

} // namespace studio
