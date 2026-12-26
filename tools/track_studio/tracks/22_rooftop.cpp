#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// The roofs of an old town, by picture rectangle and height. The race runs
// across them and the street lies two units below.
struct Roof {
    const char *name;
    float u0, u1, v0, v1, z;
};
constexpr std::array<Roof, 6> roofs{{
    {"loft", -7.6F, -.9F, 1.4F, 4.9F, 2.3F},
    {"terrace", 0.F, 5.6F, .9F, 4.9F, 1.8F},
    {"glasshouse", 2.9F, 7.F, -3.2F, 0.F, 1.35F},
    {"court", -2.2F, 2.1F, -5.8F, -1.F, .95F},
    {"pool", -4.4F, 1.6F, -9.4F, -6.6F, .55F},
    {"garden", -9.8F, -5.4F, -6.4F, -2.4F, 1.F},
}};
constexpr float street = -2.F;

Area surface(const Roof &roof, std::vector<P2> outline) {
    Area area;
    area.name = roof.name;
    area.outline = std::move(outline);
    const float z = roof.z;
    area.z = [z](P2) { return z; };
    // Fine edges, so that an edge where a road leaves the roof is open, not a wall.
    area.grain = .25F;
    return area;
}

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 4, t.extent = 15, t.laps = 2;
    // Three drops from roof to roof, a slope down into the pool, then a scaffold ramp back up.
    // Every turn has a radius of about 1.2, so that a car can hold it after a landing.
    auto &road = t.road(
        "relay",
        Path::smooth({at_uv(-2.F, 3.2F, 2.3F, 1.3F),       at_uv(-.9F, 3.2F, 2.3F, 1.3F),
                      at_uv(0.F, 3.2F, 1.8F, 1.3F),        at_uv(1.8F, 3.2F, 1.8F, 1.3F),
                      at_uv(3.4F, 3.2F, 1.8F, 1.3F),       at_uv(4.012F, 3.078F, 1.8F, 1.3F),
                      at_uv(4.531F, 2.731F, 1.8F, 1.3F),   at_uv(4.878F, 2.212F, 1.8F, 1.3F),
                      at_uv(5.F, 1.6F, 1.8F, 1.3F),        at_uv(5.F, .9F, 1.8F, 1.3F),
                      at_uv(5.F, 0.F, 1.35F, 1.3F),        at_uv(5.F, -.4F, 1.35F, 1.3F),
                      at_uv(4.878F, -1.012F, 1.35F, 1.3F), at_uv(4.531F, -1.531F, 1.35F, 1.3F),
                      at_uv(4.012F, -1.878F, 1.35F, 1.3F), at_uv(3.4F, -2.F, 1.35F, 1.3F),
                      at_uv(2.9F, -2.F, 1.35F, 1.3F),      at_uv(2.1F, -2.F, .95F, 1.3F),
                      at_uv(.2F, -2.F, .95F, 1.3F),        at_uv(-.65F, -2.35F, .95F, 1.3F),
                      at_uv(-1.F, -3.2F, .95F, 1.3F),      at_uv(-1.F, -4.6F, .95F, 1.3F),
                      at_uv(-1.F, -5.8F, .95F, 1.3F),      at_uv(-1.F, -6.6F, .55F, 1.3F),
                      at_uv(-1.F, -7.F, .55F, 1.3F),       at_uv(-1.092F, -7.459F, .55F, 1.3F),
                      at_uv(-1.351F, -7.849F, .55F, 1.3F), at_uv(-1.741F, -8.108F, .55F, 1.3F),
                      at_uv(-2.2F, -8.2F, .55F, 1.3F),     at_uv(-3.4F, -8.2F, .55F, 1.3F),
                      at_uv(-3.859F, -8.108F, .55F, 1.3F), at_uv(-4.249F, -7.849F, .55F, 1.3F),
                      at_uv(-4.508F, -7.459F, .55F, 1.3F), at_uv(-4.6F, -7.F, .55F, 1.3F),
                      at_uv(-4.6F, -5.F, .97F, 1.3F),      at_uv(-4.6F, -3.F, 1.39F, 1.3F),
                      at_uv(-4.6F, -1.F, 1.81F, 1.3F),     at_uv(-4.6F, 0.F, 2.02F, 1.3F),
                      at_uv(-4.6F, 1.4F, 2.3F, 1.3F),      at_uv(-4.6F, 1.6F, 2.3F, 1.3F),
                      at_uv(-4.478F, 2.212F, 2.3F, 1.3F),  at_uv(-4.131F, 2.731F, 2.3F, 1.3F),
                      at_uv(-3.612F, 3.078F, 2.3F, 1.3F),  at_uv(-3.F, 3.2F, 2.3F, 1.3F)},
                     true, .4F));
    const auto at = [&](float u, float v) { return road.path.where(uv(u, v)); };
    // Each lip is the edge of its roof; the gap is the air between the roofs. The last roof
    // is a slope down into the pool: a gap there stalled every car, so it has no gap.
    const std::array<std::pair<P2, P2>, 3> drops{{{uv(-.9F, 3.2F), uv(0.F, 3.2F)},
                                                  {uv(5.F, .9F), uv(5.F, 0.F)},
                                                  {uv(2.9F, -2.F), uv(2.1F, -2.F)}}};
    t.no_lines.clear();
    for (const auto &[lip, landing] : drops) {
        road.gap.set(road.path.where(lip), road.path.where(landing), 1);
        const float s = road.path.where(lip);
        t.no_lines.push_back({s - 4.F, s, 0, 0});
    }
    for (const Roof &roof : roofs) {
        if (std::string(roof.name) == "pool") // a notch: the water is open to the east
            t.areas.push_back(surface(roof, {uv(-4.4F, -9.4F), uv(1.6F, -9.4F), uv(1.6F, -9.3F),
                                             uv(-.3F, -9.3F), uv(-.3F, -8.4F), uv(1.6F, -8.4F),
                                             uv(1.6F, -6.6F), uv(-4.4F, -6.6F)}));
        else
            t.areas.push_back(surface(roof, {uv(roof.u0, roof.v0), uv(roof.u1, roof.v0),
                                             uv(roof.u1, roof.v1), uv(roof.u0, roof.v1)}));
    }
    t.start = at(-2.F, 3.2F);
    t.checkpoints = {at(-1.3F, 3.2F), at(2.4F, 3.2F),   at(5.F, -.4F),  at(1.2F, -2.F),
                     at(-1.F, -5.F),  at(-3.2F, -8.2F), at(-4.6F, -4.F)};
    t.fall = [](P2) { return -1.7F; };
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const auto at = [&](float u, float v) { return road.path.where(uv(u, v)); };
    const Land city(t, [](P2) { return street; }, .02F, .9F); // only asked for heights
    sun(s, 18, 42, {2.75F, 2.35F, 1.75F}, rgb(0x6f8fc8), rgb(0xd8c0a4), .03F);
    s.saturation = 1.1F, s.bloom = .12F;
    s.air = [](V p, V c) {
        return mix(c, V{.62F, .66F, .74F}, .3F * (1 - smooth(street, .2F, p.z)));
    }; // morning haze in the streets

    // ---- paints
    const auto stucco = [](V a) {
        return [a](const Hit &h, Look &l) {
            const P2 q{h.p.x + h.p.y, h.p.z};
            const float big = fbm(q.x * .9F, q.y * 1.3F, 4, 3),
                        fine = fbm(q.x * 14, q.y * 14, 4, 4),
                        peel = smooth(.67F, .69F, fbm(q.x * 1.7F + 9, q.y * 1.9F, 5, 5));
            V c = a * (.78F + .3F * big + .1F * fine);
            const float row = std::floor(q.y / .05F),
                        x = q.x + (static_cast<int>(row) & 1 ? .06F : 0.F);
            const V brick =
                mix(rgb(0xa85a3e), rgb(0x8a4630),
                    hash(static_cast<int>(row), static_cast<int>(std::floor(x / .12F)), 6)) *
                (std::min(to_line(q.y, .05F), to_line(x, .12F)) < .005F ? .7F : 1.F);
            c = mix(c, brick, peel);
            c = c *
                (1 - .16F * smooth(.5F, .75F, fbm(q.x * 6, q.y * .7F, 4, 7))); // streaks of rain
            l.color = c;
        };
    };
    const std::array<int, 7> walls{s.add(stucco(rgb(0xf0c26a))), s.add(stucco(rgb(0xe8907a))),
                                   s.add(stucco(rgb(0x9cc4cc))), s.add(stucco(rgb(0xf2e2c4))),
                                   s.add(stucco(rgb(0xe8a85a))), s.add(stucco(rgb(0xb8cc9a))),
                                   s.add(stucco(rgb(0xd8a0b0)))};
    const auto painted = [&](std::uint32_t c) {
        return s.add([c](const Hit &h, Look &l) {
            l.color = rgb(c) * (.78F + .3F * noise(h.p * 22.F, 8)), l.shine = .15F;
        });
    };
    const std::array<int, 4> shutter{painted(0x3a7a5a), painted(0x3a6a9a), painted(0x8a4a34),
                                     painted(0x5a8a94)};
    const int white = painted(0xf4eee0), iron = s.add(metal(rgb(0x2e3034), .1F, .4F)),
              wood = painted(0x9a6e44), clay = painted(0xc8683c),
              steel = s.add(metal(rgb(0x9aa0a8), .2F, .3F));
    const int pane = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x33475a), rgb(0x7f9fb4), smooth(.4F, .7F, fbm(h.p * 2.5F, 3, 9))),
        l.mirror = .25F, l.shine = .6F;
    });
    const std::array<int, 3> roof_tile{s.add(tiles(rgb(0xc8683e), .06F, .055F)),
                                       s.add(tiles(rgb(0xb4583a), .06F, .055F)),
                                       s.add(tiles(rgb(0xd07c4c), .06F, .055F))};
    const auto crown = [&](V a, V b) {
        return s.add([a, b](const Hit &h, Look &l) {
            l.color = mix(a, b, noise(h.p * 7.F, 10)) * (.55F + .85F * noise(h.p * 42.F, 11)),
            l.through = V{.04F, .06F, .01F};
            bump(l, h.p, .012F, .05F, [](V p) { return noise(p * 40.F, 12); });
        });
    };
    const int green = crown(rgb(0x6fa03c), rgb(0x3f6f2a)),
              olive = crown(rgb(0x94a868), rgb(0x64784a)),
              geranium = crown(rgb(0xf04a3a), rgb(0x4f8a30)),
              bougain = crown(rgb(0xe03c94), rgb(0xb02878));
    const auto bush = [&](V c, float k, int paint) {
        const int seed = r.pick(999);
        m.use(paint).blob(place(c, r(0, 6.3F)).sized(V{1, 1, .85F}), k, 10,
                          [seed](V d) { return .55F * (noise(d * 3.F, seed) - .5F); });
    };
    const auto pot = [&](V foot, float k, int paint) {
        m.use(clay).lathe(place(foot),
                          {{k * .6F, 0},
                           {k * .9F, k * 1.3F},
                           {k, k * 1.3F},
                           {k, k * 1.6F},
                           {k * .8F, k * 1.6F},
                           {0, k * 1.45F}},
                          14),
            bush(foot + V{0, 0, k * 2.3F}, k * 1.35F, paint);
    };
    const float to_viewer = uv_yaw + pi / 2;

    // ---- washing: a line between two points with shirts, sheets and socks
    const std::array<int, 7> cloth{painted(0xf6f2e8),
                                   painted(0xe04a3a),
                                   painted(0x3a74c8),
                                   painted(0xf2c03a),
                                   painted(0x58a878),
                                   painted(0xf09ab4),
                                   s.add([](const Hit &h, Look &l) {
                                       l.color = fract(h.p.z / .045F) < .5F ? rgb(0xf4f0e6)
                                                                            : rgb(0x2f5fa8);
                                   })};
    const auto washing = [&](V a, V b, float k) {
        const float l_ = length(b - a);
        const auto sag = [&](float x) {
            V p = mix(a, b, x);
            p.z -= .05F * l_ * std::sin(pi * x);
            return p;
        };
        std::vector<V> rope;
        for (int i = 0; i <= 14; ++i) rope.push_back(sag(static_cast<float>(i) / 14));
        m.use(white).tube(rope, std::vector<float>(rope.size(), .006F), 5);
        for (float x = .12F; x < l_ - .2F;) {
            const float wide = k * r(.2F, .34F);
            const int kind = r.pick(4);
            m.use(cloth[static_cast<std::size_t>(r.pick(7))]);
            const Frame f = facing(sag((x + wide / 2) / l_), to_viewer + r(-.12F, .12F));
            const float lean = r(-.02F, .02F);
            const auto piece = [&](float x0, float y0, float x1, float y1) {
                m.flat({f.at({x0 + lean, y0, .02F}), f.at({x1 + lean, y0, .02F}), f.at({x1, y1, 0}),
                        f.at({x0, y1, 0})});
            };
            if (kind == 0)
                piece(-wide / 2, -k * .38F, wide / 2, 0); // a sheet
            else if (kind < 3) {
                const float b2 = wide * .3F;
                piece(-b2, -k * .27F, b2, 0);
                m.flat({f.at({-b2, 0, 0}), f.at({-wide * .56F, -k * .1F, 0}),
                        f.at({-wide * .46F, -k * .16F, 0}), f.at({-b2, -k * .1F, 0})}),
                    m.flat({f.at({b2, 0, 0}), f.at({b2, -k * .1F, 0}),
                            f.at({wide * .46F, -k * .16F, 0}), f.at({wide * .56F, -k * .1F, 0})});
            } // a shirt
            else {
                const float b2 = wide * .26F;
                piece(-b2, -k * .1F, b2, 0), piece(-b2, -k * .33F, -b2 * .14F, -k * .1F),
                    piece(b2 * .14F, -k * .33F, b2, -k * .1F);
            } // trousers
            x += wide + k * r(.05F, .16F);
        }
    };

    // ---- fronts of houses: shutters, balconies, flowers, awnings
    const int awning_red = s.add([](const Hit &h, Look &l) {
        l.color = fract((h.p.x + h.p.y) / .1F) < .5F ? rgb(0xd8402e) : rgb(0xf6f0e2);
    }),
              awning_blue = s.add([](const Hit &h, Look &l) {
                  l.color = fract((h.p.x + h.p.y) / .1F) < .5F ? rgb(0x2f6aa8) : rgb(0xf6f0e2);
              });
    const auto front = [&](float u0, float u1, float v, float top, int wall, bool rich) {
        const float wide = u1 - u0;
        const int n = std::max(1, static_cast<int>(wide / .5F));
        const int color = shutter[static_cast<std::size_t>(r.pick(4))];
        const Frame f =
            place(lift(uv(u0, v), 0), uv_yaw); // x along the front, -y towards the viewer
        m.use(white).box(f.moved({wide / 2, -.03F, top - .06F}), {wide + .05F, .07F, .06F}),
            m.use(walls[static_cast<std::size_t>(wall)])
                .box(f.moved({wide / 2, -.015F, top - .1F}), {wide + .02F, .04F, .04F});
        for (const float x : {.02F, wide - .02F})
            m.use(white).box(f.moved({x, -.008F, street}), {.035F, .03F, top - street - .1F});
        for (float z = top - .47F; z > street + .5F; z -= .5F)
            for (int i = 0; i < n; ++i) {
                const Frame g =
                    f.moved({wide * (static_cast<float>(i) + .5F) / static_cast<float>(n), 0, z});
                const bool balcony = rich && r.chance(.24F), shut = r.chance(.2F);
                const float low = balcony ? -.06F : 0.F;
                m.use(white).box(g, {-.1F, -.02F, low - .015F}, {.1F, 0, .295F}),
                    m.use(shut ? color : pane).box(g, {-.08F, -.026F, low}, {.08F, 0, .28F});
                if (!shut) {
                    m.use(white).box(g, {-.006F, -.032F, low}, {.006F, 0, .28F}),
                        m.box(g, {-.08F, -.032F, .16F}, {.08F, 0, .172F});
                    for (const float side : {-1.F, 1.F})
                        m.use(color).box(g.moved({side * .148F, -.015F, low}),
                                         {.085F, .02F, .28F - low});
                }
                if (balcony) {
                    m.use(white).box(g.moved({0, -.1F, -.1F}), {.44F, .2F, .03F});
                    for (int k = 0; k <= 10; ++k)
                        m.use(iron).rod(g.at({-.2F + .04F * static_cast<float>(k), -.19F, -.07F}),
                                        g.at({-.2F + .04F * static_cast<float>(k), -.19F, .06F}),
                                        .004F, 4);
                    m.rod(g.at({-.2F, -.19F, .06F}), g.at({.2F, -.19F, .06F}), .008F, 5);
                    for (int k = 0; k < 4; ++k)
                        bush(g.at({-.15F + .1F * static_cast<float>(k), -.17F, .05F}),
                             r(.04F, .06F),
                             r.chance(.6F)   ? geranium
                             : r.chance(.5F) ? bougain
                                             : green);
                } else {
                    m.use(white).box(g.moved({0, -.03F, -.035F}), {.24F, .07F, .02F});
                    if (r.chance(rich ? .4F : .2F))
                        for (int k = 0; k < 3; ++k)
                            bush(g.at({-.07F + .07F * static_cast<float>(k), -.045F, .0F}), .038F,
                                 r.chance(.7F) ? geranium : green);
                }
            }
        for (int i = 0; i < n; ++i) {
            const Frame g =
                f.moved({wide * (static_cast<float>(i) + .5F) / static_cast<float>(n), 0, street});
            m.use(color).box(g, {-.11F, -.02F, 0}, {.11F, 0, .34F});
            if (r.chance(.5F))
                m.use(r.chance(.5F) ? awning_red : awning_blue)
                    .flat({g.at({-.24F, -.26F, .34F}), g.at({.24F, -.26F, .34F}),
                           g.at({.24F, 0, .45F}), g.at({-.24F, 0, .45F})});
        }
    };

    // ---- the streets and the town
    const int cobbles = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const auto c = cells(q.x * 11, q.y * 11, 13);
        l.color = mix(rgb(0xb0a48e), rgb(0x80766a), hash(c.id, 1, 14)) *
                  (.7F + .35F * smooth(.02F, .12F, c.edge())) *
                  (.85F + .3F * fbm(q.x * .8F, q.y * .8F, 4, 15));
    });
    m.use(cobbles).flat({lift(uv(-22, -24), street), lift(uv(22, -24), street),
                         lift(uv(22, 24), street), lift(uv(-22, 24), street)});
    const Folk crowd = folk(w);
    const auto taken = [&](float u0, float u1, float v0, float v1, float margin) {
        for (const Roof &roof : roofs)
            if (u1 > roof.u0 - margin && u0 < roof.u1 + margin && v1 > roof.v0 - margin &&
                v0 < roof.v1 + margin)
                return true;
        return u1 > -5.4F && u0 < -3.8F && v1 > -7.6F && v0 < 1.6F;
    };
    const auto chimney = [&](V foot, float h) {
        m.use(white).box(place(foot, uv_yaw), {.13F, .11F, h}),
            m.use(clay).box(place(foot + V{0, 0, h}, uv_yaw), {.17F, .15F, .025F});
        for (const float x : {-.035F, .035F})
            m.lathe(place(foot + lift(uv(x, 0), h + .02F)), {{.022F, 0}, {.018F, .07F}, {0, .07F}},
                    8);
    };
    for (float v = -17.5F; v < 15; v += 2.25F)
        for (float u = -15.5F + r(0, .6F); u < 15;) {
            const float wide = r(1.1F, 1.9F), deep = 1.45F, u1 = u + wide;
            const float next = u1 + (r.chance(.22F) ? r(.5F, .8F) : 0.F);
            if (!taken(u, u1, v, v + deep, .3F)) {
                float room = 9;
                for (const float x : {u, (u + u1) / 2, u1})
                    for (const float y : {v, v + deep / 2, v + deep})
                        room = std::min(room, city.room(uv(x, y)));
                const float high = std::min(r(.75F, 1.7F), room - .38F);
                const P2 c = uv((u + u1) / 2, v + deep / 2);
                if (high > .5F && !r.chance(.08F)) {
                    const int wall = r.pick(7);
                    const float top = street + high;
                    const Frame f = place(lift(c, top), uv_yaw);
                    m.use(walls[static_cast<std::size_t>(wall)])
                        .box(place(lift(c, street - .02F), uv_yaw),
                             {wide - .01F, deep, high + .02F});
                    front(u, u1, v, top, wall, false);
                    const float a = wide / 2, b = deep / 2, up = r(.24F, .34F);
                    if (r.chance(.78F)) {
                        m.use(roof_tile[static_cast<std::size_t>(r.pick(3))])
                            .flat({f.at({-a - .03F, -b - .07F, -.03F}),
                                   f.at({a + .03F, -b - .07F, -.03F}), f.at({a + .03F, 0, up}),
                                   f.at({-a - .03F, 0, up})}),
                            m.flat({f.at({a + .03F, b + .07F, -.03F}),
                                    f.at({-a - .03F, b + .07F, -.03F}), f.at({-a - .03F, 0, up}),
                                    f.at({a + .03F, 0, up})});
                        m.use(clay).rod(f.at({-a - .03F, 0, up}), f.at({a + .03F, 0, up}), .022F,
                                        7);
                        if (r.chance(.6F))
                            chimney(f.at({r(-a * .7F, a * .7F), .1F, up - .06F}), .2F);
                        if (r.chance(.3F)) {
                            const Frame d = f.moved({r(-a * .4F, a * .4F), -b * .45F, up * .4F});
                            m.use(white).box(d, {.22F, .24F, .16F}),
                                m.use(pane).box(d, {-.07F, -.13F, .03F}, {.07F, 0, .14F}),
                                m.use(roof_tile[0])
                                    .flat({d.at({-.14F, -.15F, .15F}), d.at({.14F, -.15F, .15F}),
                                           d.at({.14F, .2F, .22F}), d.at({-.14F, .2F, .22F})});
                        }
                    } else {
                        m.use(clay).box(f, {wide - .02F, deep, .012F}),
                            m.use(white).box(f.moved({0, -b + .03F, 0}), {wide, .05F, .09F}),
                            m.box(f.moved({0, b - .03F, 0}), {wide, .05F, .09F});
                        for (int i = 0; i < 3; ++i)
                            pot(f.at({r(-a * .8F, a * .8F), r(-b * .5F, b * .7F), .01F}),
                                r(.05F, .08F), r.chance(.5F) ? green : bougain);
                        for (const float x : {-a * .8F, a * .8F})
                            m.use(iron).rod(f.at({x, 0, 0}), f.at({x, 0, .33F}), .01F, 5);
                        washing(f.at({-a * .8F, 0, .33F}), f.at({a * .8F, 0, .33F}), .6F);
                    }
                } else if (r.chance(.7F)) { // a little square with a tree, a stall and people
                    m.use(wood).rod(lift(c, street), lift(c, street + .3F), .03F, 7);
                    for (int i = 0; i < 5; ++i)
                        bush(lift(c + polar(static_cast<float>(i) * 1.3F, .13F),
                                  street + .38F + .05F * static_cast<float>(i % 3)),
                             .17F, olive);
                    const Frame f = place(lift(c + uv(.45F, -.3F), street), uv_yaw);
                    m.use(wood).box(f, {.4F, .2F, .14F}),
                        m.use(r.chance(.5F) ? awning_red : awning_blue)
                            .flat({f.at({-.26F, -.2F, .34F}), f.at({.26F, -.2F, .34F}),
                                   f.at({.26F, .16F, .42F}), f.at({-.26F, .16F, .42F})});
                    for (int i = 0; i < 5; ++i)
                        person(
                            m,
                            place(lift(c + uv(r(-.6F, .6F), r(-.65F, -.1F)), street), r(0, 6.3F)),
                            crowd, r);
                }
            }
            if (next > u1 + .3F && !taken(u1, next, v, v + deep, .1F))
                for (int i = 0; i < 3; ++i)
                    person(m,
                           place(lift(uv(r(u1 + .1F, next - .1F), v + r(-.3F, 1)), street),
                                 r(0, 6.3F)),
                           crowd, r);
            u = next;
        }

    // ---- the six houses of the race, each made of two or three old fronts
    for (std::size_t i = 0; i < roofs.size(); ++i) {
        const Roof &roof = roofs[i];
        const float wide = roof.u1 - roof.u0;
        const int n = std::max(2, static_cast<int>(wide / 1.9F));
        for (int k = 0; k < n; ++k) {
            const float a = roof.u0 - .06F +
                            (wide + .12F) * static_cast<float>(k) / static_cast<float>(n),
                        b = roof.u0 - .06F +
                            (wide + .12F) * static_cast<float>(k + 1) / static_cast<float>(n);
            const int wall = static_cast<int>((i * 2 + static_cast<std::size_t>(k) * 3) % 7);
            m.use(walls[static_cast<std::size_t>(wall)])
                .box(place(lift(uv((a + b) / 2, (roof.v0 + roof.v1) / 2), street), uv_yaw),
                     {b - a, roof.v1 - roof.v0 + .12F, roof.z - street - .008F});
            front(a, b, roof.v0 - .06F, roof.z - .02F, wall, true);
        }
    }
    // Their roofs: old cotto, a tiled terrace, timber, a ball court, a pool deck and a lawn.
    const int cotto = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const int a = static_cast<int>(std::floor(q.x / .2F)),
                  b = static_cast<int>(std::floor(q.y / .2F));
        l.color = mix(rgb(0xd08a5c), rgb(0xa86440), hash(a, b, 16)) *
                  (.75F + .3F * fbm(q.x * 7, q.y * 7, 4, 17)) *
                  (std::min(to_line(q.x, .2F), to_line(q.y, .2F)) < .007F ? .72F : 1.F);
        l.color = mix(l.color, rgb(0x8f8a6a),
                      .5F * smooth(.6F, .75F, fbm(q.x * 1.1F, q.y * 1.1F, 4, 18)));
    });
    const int zellige = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const float g = .36F;
        const P2 c{fract(q.x / g) - .5F, fract(q.y / g) - .5F};
        const float star = std::max(std::max(std::abs(c.x), std::abs(c.y)), 0.F),
                    turned = (std::abs(c.x) + std::abs(c.y)) * .7071F;
        V k = rgb(0xf0ead8);
        if (std::min(star, turned) < .28F) k = rgb(0x2f6fb0);
        if (std::max(star, turned) < .2F) k = rgb(0xf2c24a);
        if (star > .455F) k = rgb(0x3a9a94);
        l.color = k * (.82F + .22F * fbm(q.x * 8, q.y * 8, 4, 19)), l.shine = .3F,
        l.shine_size = 40;
    });
    const int timber = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const int row = static_cast<int>(std::floor(q.y / .14F));
        l.color =
            mix(rgb(0xb89468), rgb(0x8a6844),
                hash(row, static_cast<int>(std::floor(q.x / 1.4F + .37F * static_cast<float>(row))),
                     20)) *
            (.75F + .32F * noise(q.x * 5, q.y * 60, 21)) * (to_line(q.y, .14F) < .007F ? .4F : 1.F);
    });
    const int court = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p)) - P2{-.05F, -3.4F};
        const float n = fbm(q.x * 3, q.y * 3, 4, 22), fine = fbm(q.x * 24, q.y * 24, 3, 23);
        V c = std::abs(q.x) < 1.85F && std::abs(q.y) < 2.1F ? rgb(0x3a8a6a) : rgb(0xc8553a);
        const auto line = [&](float d) {
            if (std::abs(d) < .022F && n > .3F) c = rgb(0xf4f0e2);
        };
        if (std::abs(q.x) < 1.87F && std::abs(q.y) < 2.12F) {
            line(q.y), line(length(P2{q.x, q.y}) - .55F), line(std::abs(q.x) - 1.85F),
                line(std::abs(q.y) - 2.1F);
            if (std::abs(q.y) > 1.F) {
                line(length(P2{q.x, std::abs(q.y) - 2.1F}) - 1.05F);
                if (std::abs(q.x) < .42F) line(std::abs(q.y) - 1.35F);
                if (std::abs(q.y) > 1.35F) line(std::abs(q.x) - .4F);
            }
        }
        l.color = c * (.78F + .2F * n + .14F * fine);
    });
    const int deck = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const int a = static_cast<int>(std::floor(q.x / .3F)),
                  b = static_cast<int>(std::floor(q.y / .3F));
        l.color = ((a + b) & 1 ? rgb(0xf4ecda) : rgb(0x86c4c4)) *
                  (.84F + .2F * fbm(q.x * 7, q.y * 7, 4, 24)) *
                  (std::min(to_line(q.x, .3F), to_line(q.y, .3F)) < .007F ? .8F : 1.F),
        l.shine = .25F;
    });
    const int lawn = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        l.color = mix(rgb(0x86aa44), rgb(0x548234), fbm(q.x * 2.2F, q.y * 2.2F, 4, 25)) *
                  (.62F + .65F * fbm(q.x * 26, q.y * 26, 3, 26));
    });
    const std::array<int, 6> cover{cotto, zellige, timber, court, deck, lawn};
    for (std::size_t i = 0; i < roofs.size(); ++i) pave(m, t.areas[i], cover[i]);
    // The way of the race: arrows in worn yellow paint.
    const int arrow = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0xffd23a) * (.8F + .25F * noise(h.p * 30.F, 27));
    });
    const float ramp0 = at(-4.6F, -7.F), ramp1 = at(-4.6F, 1.4F), whole = road.path.length();
    for (float a = .5F; a < whole; a += .95F) {
        if (a > ramp0 && a < ramp1) continue;
        bool air = false;
        for (const auto &[from, to] : {std::pair{uv(-.9F, 3.2F), uv(0.F, 3.2F)},
                                       {uv(5.F, .9F), uv(5.F, 0.F)},
                                       {uv(2.9F, -2.F), uv(2.1F, -2.F)}})
            air = air || (a > road.path.where(from) - .4F && a < road.path.where(to) + .3F);
        if (air || std::abs(a - t.start) < .8F) continue;
        m.use(arrow);
        for (const float side : {-1.F, 1.F}) {
            const std::array<V, 4> c{
                road.on(a + .14F, 0, .005F), road.on(a - .02F, side * .2F, .005F),
                road.on(a - .12F, side * .2F, .005F), road.on(a + .04F, 0, .005F)};
            if (side > 0)
                m.flat({c[0], c[1], c[2], c[3]});
            else
                m.flat({c[3], c[2], c[1], c[0]});
        }
    }
    // Low walls with clay caps along the edges; striped boards where a car may jump.
    const auto on_ramp = [&](float a) { return a > ramp0 - .4F && a < ramp1 + .4F; };
    for (const auto &wall : t.walls) {
        if (on_ramp(road.path.where(flat(wall.points.front()))) &&
            std::abs(to_uv(flat(wall.points.front())).x + 4.6F) < .9F &&
            to_uv(flat(wall.points.front())).y > -7.2F && to_uv(flat(wall.points.front())).y < 1.3F)
            continue;
        const auto edge = beside(wall, .06F);
        sweep(m.use(white), edge, {{.045F, -.01F}, {.045F, .1F}, {-.045F, .1F}, {-.045F, -.01F}},
              false);
        sweep(m.use(clay), edge,
              {{.06F, .1F}, {.06F, .125F}, {0, .14F}, {-.06F, .125F}, {-.06F, .1F}}, false);
    }
    const int hazard = s.add([](const Hit &h, Look &l) {
        l.color = fract((h.t.x + h.t.y) / .16F) < .5F ? rgb(0xf2b81e) : rgb(0x26242a);
    });
    for (const auto &[from, to] : {std::pair{uv(-.9F, 3.2F), uv(0.F, 3.2F)},
                                   {uv(5.F, .9F), uv(5.F, 0.F)},
                                   {uv(2.9F, -2.F), uv(2.1F, -2.F)}})
        pave(m, road, hazard,
             {.from = road.path.where(from) - .14F,
              .to = road.path.where(from) - .01F,
              .lift = .006F}),
            pave(m, road, hazard,
                 {.from = road.path.where(to) + .01F,
                  .to = road.path.where(to) + .14F,
                  .lift = .006F});

    // ---- the painters' scaffold that leads back up
    const int boards = s.add([](const Hit &h, Look &l) {
        const float row = std::floor(h.t.y / .16F);
        l.color = mix(rgb(0xc89e68), rgb(0x9a7244),
                      hash(static_cast<int>(row),
                           static_cast<int>(std::floor(h.t.x / 1.7F + .3F * row)), 28)) *
                  (.72F + .35F * noise(h.t.x * 5, h.t.y * 60, 29)) *
                  (to_line(h.t.y, .16F) < .007F ? .4F : 1.F);
        if (fract(h.t.x / 1.7F) < .012F) l.color = l.color * .5F;
    });
    pave(m, road, boards, {.from = at(-3.95F, -8.05F), .to = ramp1, .lift = .003F, .thick = .05F}),
        pave(m, road, boards,
             {.from = at(-1.F, -5.72F), .to = at(-1.F, -6.68F), .lift = .003F, .thick = .05F});
    const int pipe = painted(0xf0a02a);
    for (const float side : {-.7F, .7F}) {
        for (const float up : {.07F, .15F}) {
            std::vector<V> line;
            for (float a = ramp0; a <= ramp1; a += .2F) line.push_back(road.on(a, side, up));
            m.use(pipe).tube(line, std::vector<float>(line.size(), .013F), 6);
        }
        for (float a = ramp0 + .1F; a < ramp1; a += .8F) {
            const V top = road.on(a, side, .17F), foot = lift(flat(top), street);
            m.use(pipe).rod(foot, top, .018F, 6);
            if (a + .8F < ramp1) {
                const V n = road.on(a + .8F, side, -.05F);
                for (float z = street; z + .8F < n.z; z += .8F)
                    m.rod(lift(flat(top), z), lift(flat(n), z + .8F), .009F, 5),
                        m.rod(lift(flat(top), z + .8F), lift(flat(n), z + .8F), .011F, 5);
            }
        }
    }
    for (float a = ramp0 + .5F; a < ramp1; a += 1.6F) {
        const V p = road.on(a, .82F, -.04F);
        m.use(boards).box(place(p, road.path.at(a).yaw()), {.5F, .2F, .03F}),
            m.use(cloth[static_cast<std::size_t>(r.pick(5))])
                .cylinder(place(p + V{0, 0, .03F}), .045F, .08F, 12),
            person(m, place(p + lift(polar(road.path.at(a).yaw(), .14F), .03F), r(0, 6)), crowd, r);
    }

    // ---- on the roofs
    const auto spot = [&](float u, float v, std::size_t roof) {
        return place(lift(uv(u, v), roofs[roof].z), uv_yaw);
    };
    const auto dish = [&](V foot, float yaw) {
        m.use(steel).rod(foot, foot + V{0, 0, .2F}, .014F, 6);
        const Frame f = facing(foot + V{0, 0, .24F}, yaw);
        m.use(white).lathe(f.pitched(-.5F),
                           {{0, 0}, {.08F, .012F}, {.13F, .04F}, {.125F, .046F}, {0, .012F}}, 20);
    };
    const auto parasol = [&](const Frame &f, float h, int paint) {
        m.use(white).rod(f.o, f.at({0, 0, h}), .012F, 6);
        for (int i = 0; i < 8; ++i) {
            const P2 a = polar(static_cast<float>(i) * pi / 4, .36F),
                     b = polar(static_cast<float>(i + 1) * pi / 4, .36F);
            m.use(i % 2 ? white : paint)
                .flat(
                    {f.at({a.x, a.y, h - .1F}), f.at({b.x, b.y, h - .1F}), f.at({0, 0, h + .02F})});
        }
    };
    const auto cat = [&](V foot, float yaw, int coat) {
        const Frame f = place(foot, yaw);
        m.use(coat).blob(f.moved({0, 0, .045F}).sized(V{1.5F, .8F, .9F}), .04F, 9,
                         [](V) { return 0.F; }),
            m.ball(f.moved({.065F, 0, .085F}), .026F, 8),
            m.rod(f.at({-.05F, 0, .05F}), f.at({-.12F, .02F, .12F}), .009F, 5);
        for (const float y : {-.014F, .014F})
            m.rod(f.at({.065F, y, .1F}), f.at({.067F, y * 1.3F, .122F}), .007F, 4);
    };
    const int ginger = painted(0xe08a3a), soot = painted(0x2a2628), red_cloth = cloth[1],
              blue_cloth = cloth[2];
    { // the loft: water tanks, a pigeon house, chimneys, dishes and the first washing line
        const float z = roofs[0].z;
        for (const float u : {-7.1F, -6.45F}) {
            const Frame f = spot(u, 4.45F, 0);
            for (const float x : {-.15F, .15F})
                for (const float y : {-.15F, .15F})
                    m.use(wood).rod(f.at({x, y, 0}), f.at({x, y, .22F}), .02F, 5);
            m.use(u < -6.8F ? white : clay)
                .lathe(f.moved({0, 0, .22F}), {{.24F, 0}, {.24F, .42F}, {.2F, .47F}, {0, .5F}}, 22);
        }
        const Frame f = spot(-5.4F, 4.45F, 0);
        m.use(shutter[1]).box(f, {.9F, .4F, .42F}),
            m.use(roof_tile[0])
                .flat({f.at({-.5F, -.26F, .4F}), f.at({.5F, -.26F, .4F}), f.at({.5F, .24F, .56F}),
                       f.at({-.5F, .24F, .56F})});
        for (int i = 0; i < 5; ++i)
            for (int k = 0; k < 2; ++k)
                m.use(soot).box(f.moved({-.34F + .17F * static_cast<float>(i), -.2F,
                                         .08F + .16F * static_cast<float>(k)}),
                                {.09F, .012F, .09F});
        for (const float u : {-3.9F, -1.35F})
            m.use(iron).rod(lift(uv(u, 4.6F), z), lift(uv(u, 4.6F), z + .62F), .016F, 6);
        washing(lift(uv(-3.9F, 4.6F), z + .6F), lift(uv(-1.35F, 4.6F), z + .6F), 1.F);
        chimney(lift(uv(-7.25F, 1.75F), z), .16F), chimney(lift(uv(-1.15F, 1.72F), z), .16F),
            dish(lift(uv(-4.35F, 4.55F), z), to_viewer - .5F),
            dish(lift(uv(-6.4F, 1.8F), z), to_viewer + .4F);
        cat(lift(uv(-2.6F, 1.4F), z + .13F), uv_yaw + .2F, ginger);
        const int dove = painted(0xa4aab8);
        for (int i = 0; i < 26; ++i) {
            const P2 p = uv(r(-7.3F, -5.2F), r(2.F, 3.9F));
            const Frame g = place(lift(p, z + .025F), r(0, 6.3F));
            m.use(r.chance(.3F) ? white : dove)
                .blob(g.sized(V{1.6F, .8F, .9F}), .026F, 7, [](V) { return 0.F; }),
                m.ball(g.moved({.035F, 0, .028F}), .014F, 6);
        }
    }
    { // the terrace: tables under parasols, a bar and lights on strings
        const float z = roofs[1].z;
        for (const auto &[u, v] : {std::pair{.7F, 4.4F},
                                   {1.7F, 4.45F},
                                   {2.7F, 4.4F},
                                   {3.6F, 4.5F},
                                   {1.2F, 1.45F},
                                   {2.3F, 1.4F},
                                   {3.2F, 1.5F}}) {
            const Frame f = spot(u, v, 1);
            parasol(f, v > 3 ? .6F : .42F, static_cast<int>(u * 10) % 2 ? red_cloth : blue_cloth);
            m.use(white).cylinder(f.moved({0, 0, .13F}), .14F, .015F, 16);
            for (int i = 0; i < 3; ++i)
                person(m,
                       f.moved(lift(polar(static_cast<float>(i) * 2.1F + u, .23F), 0))
                           .turned(static_cast<float>(i) * 2.1F + u + pi),
                       crowd, r);
        }
        const Frame bar = spot(4.9F, 4.5F, 1);
        m.use(wood).box(bar, {.9F, .24F, .22F}),
            m.use(awning_red)
                .flat({bar.at({-.52F, -.34F, .5F}), bar.at({.52F, -.34F, .5F}),
                       bar.at({.52F, .2F, .66F}), bar.at({-.52F, .2F, .66F})}),
            person(m, bar.moved({.1F, .2F, 0}).turned(-pi / 2), crowd, r);
        const int bulb = s.add(glowing({1.F, .85F, .5F}, 2.6F));
        for (const auto &[a, b] :
             {std::pair{P2{.1F, 4.8F}, P2{2.8F, 4.8F}}, {P2{2.8F, 4.8F}, P2{5.5F, 4.8F}}}) {
            const V p = lift(uv(a.x, a.y), z + .85F), q = lift(uv(b.x, b.y), z + .85F);
            m.use(iron).rod(lift(flat(p), z), p, .014F, 5), m.rod(lift(flat(q), z), q, .014F, 5);
            V last = p;
            for (int i = 1; i <= 14; ++i) {
                const float x = static_cast<float>(i) / 14;
                V n = mix(p, q, x);
                n.z -= .16F * std::sin(pi * x);
                m.use(iron).rod(last, n, .004F, 4),
                    m.use(bulb).ball(place(n - V{0, 0, .02F}), .018F, 7), last = n;
            }
        }
        for (float u = .3F; u < 4.3F; u += .42F)
            pot(lift(uv(u, 1.02F), z), .05F, r.chance(.5F) ? geranium : bougain);
    }
    { // the glasshouse
        const Frame f = spot(5.95F, -1.F, 2);
        const int glass = s.add([](const Hit &h, Look &l) {
            l.color = mix(rgb(0x8fc8a8), rgb(0x4f9a68), fbm(h.p * 7.F, 4, 30)), l.mirror = .3F,
            l.shine = .8F;
        });
        m.use(white).box(f, {1.7F, 1.1F, .06F}),
            m.use(glass).box(f, {-.82F, -.52F, .06F}, {.82F, .52F, .36F}),
            m.flat({f.at({-.86F, -.56F, .35F}), f.at({.86F, -.56F, .35F}), f.at({.86F, 0, .62F}),
                    f.at({-.86F, 0, .62F})}),
            m.flat({f.at({.86F, .56F, .35F}), f.at({-.86F, .56F, .35F}), f.at({-.86F, 0, .62F}),
                    f.at({.86F, 0, .62F})});
        for (int i = 0; i <= 8; ++i) {
            const float x = -.84F + .21F * static_cast<float>(i);
            m.use(white).rod(f.at({x, -.53F, .04F}), f.at({x, -.55F, .36F}), .012F, 5),
                m.rod(f.at({x, -.57F, .36F}), f.at({x, 0, .635F}), .012F, 5);
        }
        for (const float y : {.12F, .36F})
            m.rod(f.at({-.85F, -.545F, y}), f.at({.85F, -.545F, y}), .011F, 5);
        m.rod(f.at({-.86F, 0, .635F}), f.at({.86F, 0, .635F}), .016F, 6);
        for (const auto &[u, v] :
             {std::pair{3.3F, -.3F}, {6.4F, -2.5F}, {5.6F, -2.8F}, {6.5F, -2.95F}}) {
            const Frame g = spot(u, v, 2);
            m.use(wood).box(g, {.56F, .24F, .1F});
            for (int i = 0; i < 6; ++i)
                bush(g.at({-.22F + .09F * static_cast<float>(i), r(-.05F, .05F), .12F}), .05F,
                     i % 3 ? green : geranium);
        }
        for (int i = 0; i < 6; ++i)
            pot(lift(uv(3.1F + .32F * static_cast<float>(i), -3.05F), roofs[2].z), .06F,
                i % 2 ? green : olive);
        person(m, spot(5.F, -2.7F, 2), crowd, r),
            person(m, spot(3.8F, -.35F, 2).turned(4), crowd, r);
    }
    { // the ball court, with a match stopped by the race
        for (const float v : {-1.35F, -5.45F}) {
            const Frame f = spot(v > -3 ? -1.2F : .8F, v, 3);
            const float h = v > -3 ? .3F : .22F;
            for (const float x : {-.32F, .32F})
                m.use(white).rod(f.at({x, 0, 0}), f.at({x, 0, h}), .016F, 6);
            m.rod(f.at({-.32F, 0, h}), f.at({.32F, 0, h}), .016F, 6);
            for (int i = 0; i <= 8; ++i)
                m.rod(f.at({-.32F + .08F * static_cast<float>(i), .14F, 0}),
                      f.at({-.32F + .08F * static_cast<float>(i), 0, h}), .003F, 3);
            for (int i = 0; i < 4; ++i)
                m.rod(f.at({-.32F, .035F * static_cast<float>(i),
                            h * (1 - .25F * static_cast<float>(i))}),
                      f.at({.32F, .035F * static_cast<float>(i),
                            h * (1 - .25F * static_cast<float>(i))}),
                      .003F, 3);
        }
        for (const auto &[u, v] : {std::pair{.7F, -3.6F},
                                   {1.5F, -4.2F},
                                   {1.1F, -5.F},
                                   {.4F, -4.6F},
                                   {1.7F, -3.3F},
                                   {.6F, -1.25F},
                                   {1.6F, -1.2F}})
            person(m, spot(u, v, 3).turned(r(0, 6)), crowd, r, r.chance(.4F));
        m.use(white).ball(place(lift(uv(1.F, -4.4F), roofs[3].z + .035F)), .035F, 10),
            cat(lift(uv(1.9F, -5.8F), roofs[3].z + .13F), uv_yaw + 2, soot);
    }
    { // the pool
        const float z = roofs[4].z;
        const int water = s.add([](const Hit &h, Look &l) {
            const P2 q = to_uv(flat(h.p));
            const float net =
                cells(q.x * 5 + .4F * noise(q.x * 3, q.y * 3, 31), q.y * 5, 32).edge();
            l.color = mix(rgb(0x58d0dc), rgb(0x2a9ac4), smooth(0, .2F, net)), l.shine = .8F,
            l.shine_size = 80, l.mirror = .12F;
        });
        m.use(water).flat({lift(uv(-.3F, -9.3F), z + .004F), lift(uv(1.6F, -9.3F), z + .004F),
                           lift(uv(1.6F, -8.4F), z + .004F), lift(uv(-.3F, -8.4F), z + .004F)});
        const int ring = s.add([](const Hit &h, Look &l) {
            l.color = fract(std::atan2(h.p.y - uv(.9F, -8.9F).y, h.p.x - uv(.9F, -8.9F).x) /
                            (2 * pi) * 8) < .5F
                          ? rgb(0xf4564a)
                          : rgb(0xfaf4e8);
        });
        m.use(ring).torus(place(lift(uv(.9F, -8.9F), z + .03F)), .1F, .035F, 20, 8);
        for (const auto &[u, v] : {std::pair{-3.9F, -9.1F},
                                   {-3.F, -9.1F},
                                   {-2.1F, -9.1F},
                                   {.3F, -7.1F},
                                   {1.1F, -7.1F}}) {
            const Frame f = spot(u, v, 4);
            parasol(f.moved({.24F, .05F, 0}), .36F,
                    static_cast<int>(u * 10) % 2 ? red_cloth : blue_cloth);
            m.use(cloth[static_cast<std::size_t>(r.pick(6))])
                .box(f, {-.08F, -.22F, .05F}, {.08F, .14F, .07F}),
                m.flat({f.at({-.08F, .14F, .07F}), f.at({.08F, .14F, .07F}),
                        f.at({.08F, .26F, .17F}), f.at({-.08F, .26F, .17F})});
        }
        for (int i = 0; i < 5; ++i)
            person(m, spot(r(-.2F, 1.5F), r(-8.25F, -7.7F), 4).turned(r(0, 6)), crowd, r);
    }
    { // the garden: a pergola in flower, beehives, vegetables, trees
        const float z = roofs[5].z;
        const Frame f = place(lift(uv(-8.7F, -3.3F), z), uv_yaw);
        for (const float x : {-.7F, 0.F, .7F})
            for (const float y : {-.35F, .35F})
                m.use(white).box(f.moved({x, y, 0}), {.05F, .05F, .5F});
        for (int i = 0; i <= 8; ++i)
            m.use(white).box(f.moved({-.8F + .2F * static_cast<float>(i), 0, .5F}),
                             {.03F, .95F, .03F});
        for (int i = 0; i < 34; ++i)
            bush(f.at({r(-.85F, .85F), r(-.45F, .45F), .56F}), r(.07F, .13F),
                 r.chance(.6F) ? bougain : green);
        for (int i = 0; i < 4; ++i) {
            const Frame g = place(lift(uv(-9.3F + .36F * static_cast<float>(i), -5.9F), z), uv_yaw);
            m.use(cloth[static_cast<std::size_t>(i % 4)]).box(g, {.2F, .18F, .1F}),
                m.use(white).box(g.moved({0, 0, .1F}), {.2F, .18F, .08F}),
                m.use(steel).box(g.moved({0, 0, .18F}), {.23F, .21F, .02F});
        }
        for (int row = 0; row < 4; ++row)
            for (float u = -7.6F; u < -5.8F; u += .16F)
                bush(lift(uv(u, -5.8F + .34F * static_cast<float>(row)), z + .03F), r(.045F, .07F),
                     row % 2    ? green
                     : row == 0 ? geranium
                                : olive);
        for (const auto &[u, v] : {std::pair{-6.F, -3.2F}, {-7.3F, -3.F}, {-9.2F, -4.7F}}) {
            const V foot = lift(uv(u, v), z);
            m.use(wood).rod(foot, foot + V{0, 0, .3F}, .025F, 7);
            for (int i = 0; i < 6; ++i)
                bush(foot + lift(polar(static_cast<float>(i) * 2.2F, i ? .12F : 0.F),
                                 .36F + .04F * static_cast<float>(i % 4)),
                     .15F, i % 2 ? green : olive);
        }
        for (const auto &[u, v] : {std::pair{-8.F, -4.4F}, {-8.4F, -4.5F}, {-6.8F, -4.2F}})
            person(m, place(lift(uv(u, v), z), r(0, 6)), crowd, r);
        m.use(iron).rod(lift(uv(-7.4F, -2.5F), z), lift(uv(-7.4F, -2.5F), z + .5F), .014F, 5),
            m.rod(lift(uv(-5.6F, -2.5F), z), lift(uv(-5.6F, -2.5F), z + .5F), .014F, 5),
            washing(lift(uv(-7.4F, -2.5F), z + .48F), lift(uv(-5.6F, -2.5F), z + .48F), .8F);
    }
    // Washing across the lanes between the houses.
    for (const auto &[a, b] : {std::pair{V{-.84F, 1.36F, 1.1F}, V{-.06F, 1.36F, 1.1F}},
                               {V{2.16F, -3.1F, .55F}, V{2.84F, -3.1F, .6F}},
                               {V{-5.3F, -6.3F, .3F}, V{-4.5F, -6.3F, .1F}},
                               {V{-3.7F, -5.F, .3F}, V{-2.3F, -5.F, .35F}},
                               {V{-3.7F, -2.F, .55F}, V{-2.3F, -2.F, .5F}},
                               {V{-.84F, 1.36F, .2F}, V{-.06F, 1.36F, .3F}},
                               {V{1.7F, -9.F, -.2F}, V{3.4F, -9.F, -.1F}}})
        washing(lift(uv(a.x, a.y), a.z), lift(uv(b.x, b.y), b.z), .85F);

    start_gantry(w,
                 {.post = white, .board = painted(0xd8402e), .checks = checker(w), .lamp = iron});
    start_marks(w, white, checker(w));
    paint_records(w);
}

const Register add{{22, "rooftop", "Rooftop Relay", "Old town on washing day",
                    "Over the roofs of an old town on washing day: three drops from house to "
                    "house, past the terrace, the ball court and the pool, and a scaffold back up.",
                    4,
                    "three drops between roofs, a slope into a pool, a scaffold ramp, open roofs "
                    "without a fixed line",
                    layout, dress}};

} // namespace
} // namespace studio
