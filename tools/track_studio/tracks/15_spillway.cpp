#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// A dam at the end of a valley. The road runs over its crest, drops down the
// spillway, crosses the river below the outlets and climbs the side of the
// valley back to the top.
constexpr float crest = 2.6F;
// The dam bends away from the valley, like every arch dam.
constexpr P2 bow{-.5F, -7.5F}; // the middle of its circle, in u and v
constexpr float arch = 15.F;
P2 on_dam(float u, float out = 0) { // out: towards the viewer
    const float r = arch - out, x = u - bow.x;
    return {u, bow.y + std::sqrt(std::max(0.F, r * r - x * x))};
}

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 4, t.extent = 18;
    std::vector<Knot> k;
    const auto put = [&](float u, float v, float z, float width = 1.15F) {
        k.push_back(at_uv(u, v, z, width));
    };
    // Over the crest, from left to right.
    for (float u = -7.F; u < 7.1F; u += 2.F) {
        const P2 p = on_dam(u);
        put(p.x, p.y, crest);
    }
    put(9.4F, 5.2F, crest), put(11.4F, 3.8F, crest - .02F), put(12.1F, 1.9F, crest - .22F);
    // The spillway: a chute with a step in the middle.
    put(11.4F, 0, 1.95F, 1.5F), put(10.7F, -2.F, 1.4F, 1.6F), put(10.2F, -3.8F, .95F, 1.6F),
        put(9.7F, -5.6F, .4F, 1.6F), put(9.F, -7.2F, .1F, 1.5F);
    put(7.3F, -8.3F, .05F), put(5.4F, -7.6F, .05F), put(4.6F, -5.6F, .05F), put(4.4F, -3.2F, .1F),
        put(4.F, -.6F, .2F);
    // Along the foot of the dam, on a bridge over the river.
    put(2.7F, 1.4F, .32F), put(.6F, 2.3F, .4F), put(-1.8F, 2.2F, .4F), put(-3.8F, 1.F, .3F),
        put(-4.7F, -1.2F, .15F), put(-4.9F, -3.8F, .05F), put(-5.8F, -6.F, .05F),
        put(-7.8F, -7.2F, .1F);
    // Hairpins up the side of the valley: level bends, and the climb between them.
    const auto bend = [&](float u, float v, float radius, float from, float to, float z0,
                          float z1) {
        for (int i = 0; i <= 4; ++i) {
            const float f = static_cast<float>(i) / 4, a = mix(from, to, f) * pi / 180;
            put(u + radius * std::cos(a), v + radius * std::sin(a), mix(z0, z1, f));
        }
    };
    bend(-10.1F, -5.3F, 1.6F, -95, -275, .32F, .62F);
    bend(-8.4F, -1.5F, 1.55F, -80, 85, .92F, 1.16F);
    bend(-11.1F, 2.3F, 1.75F, -95, -250, 1.52F, 1.98F);
    auto &road = t.road("way", Path::smooth(k, true).graded());
    const auto at = [&](float u, float v) { return road.path.where(uv(u, v)); };
    t.start = at(-5.F, on_dam(-5.F).y);
    t.checkpoints = {at(7.F, on_dam(7.F).y), at(8.F, -8.F), at(-.6F, 2.3F), at(-9.8F, -3.5F),
                     at(-12.3F, 2.2F)};
    t.fall = [](P2) { return -1.F; };
}

constexpr float lake = crest - .42F; // the water behind the dam

float river(float v) { return -.6F + .7F * std::sin(v * .33F + .6F) * smooth(4.F, -4.F, v); }
float river_width(float v) { return mix(1.15F, 2.6F, smooth(2.4F, 4.2F, v)); }

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    const auto at = [&](float u, float v) { return path.where(uv(u, v)); };
    sun(s, 32, 40, {2.5F, 2.2F, 1.8F}, rgb(0x6f9ac4), rgb(0xb9c8cc), .02F);
    s.saturation = 1.1F, s.bloom = .12F;
    const float dam_from = .02F, dam_to = at(8.2F, on_dam(8.2F).y);
    const float chute_from = at(12.F, 1.2F), chute_to = at(8.9F, -7.3F),
                bridge_from = at(3.1F, .8F), bridge_to = at(-3.4F, 1.4F);

    // Land that leads from road to road: near any road it has its height.
    std::vector<V> marks;
    for (float a = 0; a < path.length(); a += .5F)
        if (!(a < dam_to - .8F) && !(a > bridge_from && a < bridge_to))
            marks.push_back(path.at(a).p);
    for (const V &e : {V{-14.5F, 5.5F, 3.3F},
                       {-15, 0, 2.8F},
                       {-14.5F, -5, 1.3F},
                       {-13, -10, .4F},
                       {14.5F, 5.5F, 3.2F},
                       {15, 1, 2.4F},
                       {13.6F, -4, .9F},
                       {13, -10, .2F},
                       {0, -8, .05F},
                       {-4, -12, .1F},
                       {5, -12, .1F},
                       {-5, 3.4F, .3F},
                       {-5.8F, 5, .55F},
                       {-4, 5.2F, .2F},
                       {5.4F, 3.2F, .3F},
                       {6, 5, .5F},
                       {4.4F, 5.2F, .2F}})
        for (int i = 0; i < 5; ++i) marks.push_back(lift(uv(e.x, e.y), e.z));
    const P2 yard = uv(7.45F, -3.3F);
    Land ground(
        t,
        [marks, &path, chute_from, chute_to, yard](P2 p) {
            float sum = 0, total = 0;
            for (const V &q : marks) {
                const P2 off = p - flat(q);
                const float d = dot(off, off) + .06F, k = 1 / (d * d);
                sum += k * q.z, total += k;
            }
            const P2 q = to_uv(p);
            float z = sum / total;
            const float rough = fbm(p.x * .8F, p.y * .8F, 5, 3) - .5F,
                        edge = q.y - on_dam(std::clamp(q.x, -9.F, 9.F)).y;
            // Behind the dam: the lake with wooded shores.
            if (edge > .2F) {
                const float shore = std::max(std::abs(q.x + .5F) - 9.5F + 1.1F * std::sin(q.y),
                                             q.y - 12.6F + .5F * std::sin(q.x * .9F));
                z = mix(z, lake + .28F * std::min(2.5F, shore) + rough * .8F,
                        smooth(.2F, .8F, edge));
            } else {
                z += rough * .45F;
                const float bank = std::abs(q.x - river(q.y)) - river_width(q.y);
                z = mix(std::min(z, -.34F), z, smooth(-.35F, .75F, bank + rough * .6F));
                const P2 off = to_uv(p - yard); // level ground for the power station
                z = mix(.06F, z,
                        smooth(0, .5F,
                               std::max(std::abs(off.x) - 1.5F, (std::abs(off.y) - 2.1F) * .6F)));
                const auto near = path.nearest(p, 1.6F);
                if (near.distance < 1.6F && near.s > chute_from && near.s < chute_to)
                    z = mix(near.z - .2F, z,
                            smooth(near.width / 2 + .22F,
                                   near.width / 2 + (near.side < 0 ? .3F : .8F), near.distance));
            }
            return z;
        },
        .22F, .85F);
    ground.skip("way", dam_from, dam_to)
        .skip("way", bridge_from, bridge_to)
        .skip("way", chute_from + .2F, chute_to - .5F);
    const int soil = s.add([ground](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float n = fbm(p.x * 2.2F, p.y * 2.2F, 5, 12), fine = fbm(p.x * 21, p.y * 21, 4, 13);
        V grass = mix(rgb(0x4c7431), rgb(0x8c9f48), n) * (.62F + .7F * fine);
        grass = mix(grass, rgb(0xa89a5a) * (.7F + .5F * fine),
                    smooth(.58F, .72F, fbm(p.x * .7F, p.y * .7F, 3, 14)));
        // Alpine flowers, in drifts of one colour.
        const auto flower = cells(p.x * 12, p.y * 12, 17);
        if (flower.near < .17F && fbm(p.x * .9F + 7, p.y * .9F, 3, 18) > .49F)
            grass = noise(p.x * .7F, p.y * .7F, 19) < .42F   ? rgb(0xf6f2e4)
                    : noise(p.x * .7F, p.y * .7F, 19) < .58F ? rgb(0xf5cf3a)
                                                             : rgb(0xb06ad8);
        const float layer = fbm(h.p.z * 9 + n * 2, p.x * .8F, 3, 15);
        const V stone = mix(rgb(0x9a9184), rgb(0x5c564e), layer) * (.65F + .65F * fine);
        const V pebble = rgb(0xb4aa94) * (.6F + .7F * noise(p.x * 34, p.y * 34, 16));
        l.color = mix(grass, stone, smooth(.8F, .62F, h.n.z + (fine - .5F) * .25F));
        l.color = mix(pebble, l.color, smooth(.02F, .16F, h.p.z + (n - .5F) * .2F));
        if (h.p.z < -.1F) l.color = l.color * .6F;
    });
    ground.lay(m, soil, {-24, -24}, {24, 24}, .055F, [](P2 p) {
        const P2 q = to_uv(p);
        return q.y > -17.5F && q.y < 16 && std::abs(q.x) < 18;
    });

    // ---- water: the lake above, the river below
    const auto water = [&](V shallow, V deep, float level, bool lively) {
        return s.add([=, &t](const Hit &h, Look &l) {
            const P2 p = flat(h.p), q = to_uv(p);
            const float depth = level - ground.quick(p);
            l.color = mix(shallow, deep, smooth(0, .55F, depth)) *
                      (.8F + .35F * fbm(p.x * .9F, p.y * .9F, 4, 21));
            float foam = smooth(.05F, .012F, depth + .04F * (fbm(p.x * 8, p.y * 8, 3, 22) - .5F));
            if (lively) {
                // Streaks along the current and boiling water below the outlets.
                const float side = (q.x - river(q.y)) * 6,
                            run = fbm(side, q.y * .55F + fbm(side * .6F, q.y, 3, 23) * 2, 5, 24);
                foam = std::max(foam, .85F * smooth(.56F, .72F, run) * smooth(-9.F, 1.F, q.y));
                const float boil = smooth(1.7F, .2F, std::abs(q.y - 3.95F)) *
                                   smooth(3.2F, 1.6F, std::abs(q.x + .5F));
                foam =
                    std::max(foam, boil * smooth(.34F, .62F,
                                                 fbm(p.x * 5.5F, p.y * 5.5F, 5, 25) + .25F * boil));
            }
            l.color = mix(l.color, rgb(0xd5dedd), foam);
            bump(l, h.p, .02F, lively ? .035F : .012F, [](V a) {
                return fbm(a.x * 6, a.y * 9, 3, 26) + .4F * noise(a.x * 25, a.y * 33, 27);
            });
            const float edge = std::pow(1 - clamp01(dot(h.view, l.n)), 3.F);
            l.mirror = (.05F + .4F * edge) * (1 - foam), l.shine = .8F * (1 - foam),
            l.shine_size = 90;
        });
    };
    m.use(water(rgb(0x5fae9a), rgb(0x1a6a78), -.09F, true));
    {
        const V z{0, 0, -.09F};
        m.flat({lift(uv(-6, -18)) + z, lift(uv(6, -18)) + z, lift(uv(6, 7.2F)) + z,
                lift(uv(-6, 7.2F)) + z});
    }
    m.use(water(rgb(0x3f8f8c), rgb(0x0f4a66), lake, false));
    for (int i = 0; i < 24; ++i) { // the edge towards the dam is bent
        const float a = -12.F + static_cast<float>(i), b = a + 1;
        const auto edge = [](float u) {
            return std::abs(u) < 9.2F ? on_dam(u, -.45F).y : on_dam(u < 0 ? -9.2F : 9.2F, -.45F).y;
        };
        m.flat({lift(uv(a, edge(a)), lake), lift(uv(b, edge(b)), lake), lift(uv(b, 16), lake),
                lift(uv(a, 16), lake)});
    }

    // ---- the dam
    constexpr float foot = -.5F;
    const auto face = [](float z) {
        return .74F + .3F * (crest - z) + .05F * (crest - z) * (crest - z);
    }; // how far it stands out
    const int wall = s.add([](const Hit &h, Look &l) {
        const float u = h.t.x, z = h.t.y;
        const float fine = fbm(u * 9, z * 9, 4, 31), broad = fbm(u * .6F, z * .9F, 4, 32);
        l.color = rgb(0xa9a294) * (.72F + .22F * fine + .3F * broad);
        const int nx = static_cast<int>(std::floor(u / .8F)),
                  nz = static_cast<int>(std::floor(z / .27F));
        l.color = l.color * (.93F + .12F * hash(nx, nz, 33));
        if (to_line(z, .27F) < .007F || to_line(u, .8F) < .007F) l.color = l.color * .62F;
        // Dark and white tears below the joints and the crest.
        const float tear =
            noise(u * 6.5F, 1.F, 34) * smooth(.2F, .9F, fbm(u * 17, z * .5F, 3, 35) + .2F);
        l.color =
            mix(l.color, rgb(0x4d4a42), .62F * smooth(.4F, .75F, tear) * smooth(0, .5F, crest - z));
        const float lime = noise(u * 4.3F + 9, 3.F, 36) * noise(u * 21, z * .7F, 37);
        l.color = mix(l.color, rgb(0xd6d0c0), .55F * smooth(.42F, .62F, lime));
        const float moss = smooth(.75F, -.1F, z + .5F * (broad - .5F) + .25F * (fine - .5F));
        l.color = mix(l.color, rgb(0x4e5a35) * (.7F + .6F * fine), .8F * moss);
    });
    m.use(wall);
    {
        const int columns = 150, rows = 26;
        const auto first = static_cast<std::uint32_t>(m.vertices.size());
        for (int j = 0; j <= rows; ++j)
            for (int i = 0; i <= columns; ++i) {
                const float u = mix(-10.2F, 10.4F, static_cast<float>(i) / columns),
                            z = mix(crest - .1F, foot, static_cast<float>(j) / rows);
                const P2 p = on_dam(u, face(z));
                const V out =
                    lift(uv(p.x, p.y) - uv(on_dam(u, face(z) - .3F).x, on_dam(u, face(z) - .3F).y));
                m.vertex(lift(uv(p.x, p.y), z), unit(unit(out) + V{0, 0, .33F}), {u, z, 0});
            }
        const auto width = static_cast<std::uint32_t>(columns + 1);
        for (std::uint32_t j = 0; j < static_cast<std::uint32_t>(rows); ++j)
            for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(columns); ++i) {
                const std::uint32_t c = first + j * width + i;
                m.quad(c, c + width, c + width + 1, c + 1);
            }
    }
    const int smooth_ = s.add([](const Hit &h, Look &l) {
        l.color =
            rgb(0xb0a997) * (.75F + .25F * fbm(h.p * 8.F, 4, 41) + .2F * fbm(h.p * 1.3F, 3, 42));
    });
    const int steel = s.add(metal(rgb(0x8f9aa2), .12F, .25F)),
              dark = s.add(plain(rgb(0x2c3238), .15F)), blue = s.add(gloss(rgb(0x2a5f8f), .05F)),
              yellow = s.add(gloss(rgb(0xd09a22), .04F)), red = s.add(gloss(rgb(0xa8322a), .04F));
    const int white = s.add(plain(rgb(0xb9b7ad), .1F));
    // A frame that stands on the face, x to the right and y up, z towards the valley.
    const auto on_face = [&](float u, float z, float out = 0) {
        const P2 p = on_dam(u, face(z) + out), q = on_dam(u + .05F, face(z) + out);
        const V x = unit(lift(uv(q.x, q.y) - uv(p.x, p.y)));
        return Frame{lift(uv(p.x, p.y), z), x, {0, 0, 1}, unit(cross(x, {0, 0, 1}))};
    };
    // The crest: a slab that stands out, brackets, and a line of lamps.
    const auto crest_line = [&](float out, float z) {
        Line3 line;
        for (float u = -9.6F; u <= 9.61F; u += .16F) {
            const P2 p = on_dam(u, out);
            line.points.push_back(lift(uv(p.x, p.y), z));
        }
        return line;
    };
    sweep(m.use(smooth_), crest_line(.6F, crest), {{.32F, -.16F}, {.32F, .02F}, {.0F, .02F}},
          false);
    sweep(m, crest_line(.6F, crest), {{.12F, -.26F}, {.32F, -.16F}}, false);
    for (float u = -9.F; u <= 9.F; u += .5F)
        m.use(smooth_).box(on_face(u, crest - .33F, -.04F), {-.05F, 0, -.1F}, {.05F, .2F, .2F});
    // Galleries, a stair on each side, and numbers for the height.
    for (const float z : {1.72F, 1.02F}) {
        Line3 line;
        for (float u = -5.6F; u <= 6.01F; u += .16F)
            line.points.push_back(on_face(u, z).at({0, 0, .02F}));
        sweep(m.use(steel), line, {{-.02F, -.02F}, {.13F, -.02F}, {.13F, 0}, {-.02F, 0}}, false);
        for (const float up : {.06F, .11F}) {
            auto rail = line;
            for (std::size_t i = 0; i < rail.points.size(); ++i)
                rail.points[i] = on_face(-5.6F + static_cast<float>(i) * .16F, z).at({0, up, .14F});
            m.use(yellow).tube(rail.points, .006F, 4);
        }
        every(line, .33F, [&](const Frame &f, int) {
            m.use(yellow).box(f, {-.006F, -.135F, 0}, {.006F, -.123F, .11F});
        });
        for (float u = -5.2F; u < 5.9F; u += 1.3F)
            m.use(dark).box(on_face(u, z), {-.06F, 0, -.05F}, {.06F, .19F, .015F}),
                m.use(s.add(glowing(rgb(0xffcf80), 1.6F)))
                    .box(on_face(u, z), {-.02F, .21F, -.02F}, {.02F, .235F, .04F});
    }
    for (int i = 0; i < 5; ++i)
        letters(m, on_face(4.4F, .72F + static_cast<float>(i) * .4F, .006F),
                std::to_string(120 + i * 20), .13F, white, 0),
            m.use(white).box(on_face(4.05F, .74F + static_cast<float>(i) * .4F), {0, 0, -.02F},
                             {.26F, .02F, .008F});
    const int paint = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0x2f5f86) * (.75F + .5F * fbm(h.p * 9.F, 4, 44));
    });
    const std::string name = "SPILLWAY";
    for (std::size_t i = 0; i < name.size(); ++i)
        letters(m, on_face(-2.F + .42F * static_cast<float>(i), 1.29F, .03F), name.substr(i, 1),
                .38F, paint, .5F);

    // ---- three outlets, their jets and the spray
    const int stream = s.add([](const Hit &h, Look &l) {
        const float n =
            noise(h.t.x * 7, h.t.y * 26, 51) * .6F + .4F * noise(h.t.x * 22, h.t.y * 50, 52);
        l.color = mix(rgb(0x8fb9bf), rgb(0xe2e8e6), smooth(.3F, .62F, n)), l.shine = .4F;
        l.through = V{.25F, .3F, .3F} * (1 - smooth(.2F, .5F, n));
    });
    for (const float u : {-2.3F, -.5F, 1.3F}) {
        const Frame f = on_face(u, .78F);
        m.use(smooth_).box(f, {-.3F, -.28F, -.4F}, {.3F, .3F, .16F});
        m.use(blue).lathe(Frame{f.at({0, 0, .1F}), f.x, f.y, f.z},
                          {{.2F, 0},
                           {.2F, .12F},
                           {.235F, .13F},
                           {.235F, .17F},
                           {.17F, .18F},
                           {.17F, .3F},
                           {.14F, .3F},
                           {.14F, .1F}},
                          26);
        for (int i = 0; i < 10; ++i)
            m.use(dark).ball(place(f.at({.218F * std::cos(static_cast<float>(i) * pi / 5),
                                         .218F * std::sin(static_cast<float>(i) * pi / 5), .28F})),
                             .014F, 6);
        // The jet falls and opens like a fan.
        constexpr int steps = 34, around_ = 18;
        const V from = f.at({0, 0, .36F});
        m.use(stream);
        const auto first = static_cast<std::uint32_t>(m.vertices.size());
        for (int i = 0; i <= steps; ++i) {
            const float a = static_cast<float>(i) / steps, far = 1.95F * a;
            const V c = from + f.z * far + V{0, 0, .05F * a - .92F * a * a};
            for (int k = 0; k < around_; ++k) {
                const float q = 2 * pi * static_cast<float>(k) / around_;
                const float wide = (.13F + .24F * a) *
                                   (.82F + .36F * noise(std::cos(q) * 2 + 7 * u,
                                                        std::sin(q) * 2 + a * 5, 53)),
                            high =
                                (.13F + .1F * a) * (.8F + .4F * noise(std::cos(q) * 3 + 3 * u,
                                                                      std::sin(q) * 3 + a * 9, 54));
                m.vertex(c + f.x * (wide * std::cos(q)) + V{0, 0, high * std::sin(q)},
                         unit(f.x * std::cos(q) + V{0, 0, std::sin(q)}),
                         {a * 2, static_cast<float>(k) / around_, 0});
            }
        }
        for (std::uint32_t i = 0; i < steps; ++i)
            for (std::uint32_t k = 0; k < around_; ++k) {
                const auto c = first + i * around_ + k, d = first + i * around_ + (k + 1) % around_;
                m.quad(c, c + around_, d + around_, d);
            }
        const int drops = s.add(plain(rgb(0xdce3e2), .1F));
        for (int i = 0; i < 700; ++i) {
            const float a = std::sqrt(r()), side = r(-1.F, 1.F);
            const V c = from + f.z * (1.95F * a + r(-.1F, .35F) * a) +
                        f.x * (side * (.16F + .34F * a)) +
                        V{0, 0, .06F * a - .9F * a * a + r(-.1F, .16F) * a};
            m.use(drops).ball(place(c), r(.005F, .014F), 4);
        }
    }
    // A piece of a rainbow stands in the spray, by place on the picture.
    s.air = [](V p, V c) {
        const P2 q = to_uv(flat(p));
        const float x = q.x + 1.2F,
                    y = (q.y * Camera::down * std::sqrt(2.F) + p.z * Camera::up) / 281.6F - .75F;
        // Spray hangs over the pool.
        const float ground_ = y + .75F, up = (ground_ - 1.35F) / .75F,
                    wide = std::abs(q.x + .5F) / 2.9F;
        if (q.y > 3.2F && up > -1 && up < 1.6F && wide < 1) {
            const float drift = fbm(q.x * 1.5F, ground_ * 2.2F, 5, 61);
            c = mix(c, rgb(0xd3dcdc),
                    .8F * smooth(1, .55F, wide) * smooth(1.6F, -.2F, up + (drift - .5F) * 2.6F) *
                        smooth(-1, -.4F, up));
        }
        const float d = (std::hypot(x, y) - 2.05F) / .3F;
        if (d < 0 || d > 1 || y < 0) return c;
        const V hue{smooth(.45F, .95F, d) + .6F * smooth(.2F, 0, d),
                    smooth(.15F, .5F, d) * smooth(.95F, .6F, d), smooth(.55F, .15F, d)};
        return c + hue * (.2F * smooth(0, .15F, d) * smooth(1, .85F, d) * smooth(0, .5F, y) *
                          smooth(2.2F, 1.2F, y));
    };

    // ---- the road
    Asphalt look;
    look.color = rgb(0x5f6062), look.marks.edge = .03F;
    const int tar = s.add(asphalt(look));
    pave(m, road, tar, {.from = 0, .to = chute_from}), pave(m, road, tar, {.from = chute_to});
    // The chute: concrete, with water that runs down on both sides.
    const int chute = s.add([](const Hit &h, Look &l) {
        const float side = std::abs(h.t.y), half = h.t.z / 2,
                    fine = fbm(h.t.x * 12, h.t.y * 12, 4, 71);
        l.color = rgb(0xa39c8c) *
                  (.62F + .4F * fine + .25F * (fbm(h.t.x * .5F, h.t.y * 2.4F, 4, 72) - .4F));
        if (to_line(h.t.x, 1.1F) < .012F) l.color = l.color * .55F;
        const float edge =
            half - side + .12F * (fbm(h.t.x * .8F, h.t.y > 0 ? 1.F : 7.F, 4, 73) - .5F);
        const float wet = smooth(.55F, .3F, edge), flow = smooth(.3F, .2F, edge);
        l.color = l.color * (1 - .38F * wet), l.shine = .8F * wet, l.shine_size = 60,
        l.mirror = .1F * wet;
        const float run = fbm(h.t.y * 24, h.t.x * 1.1F, 4, 74);
        l.color = mix(l.color, mix(rgb(0x5c9aa0), rgb(0xd8e0de), smooth(.42F, .62F, run)), flow);
        // Yellow blocks show the way.
        if (side < .04F && fract(h.t.x / .7F) < .5F)
            l.color = mix(l.color, rgb(0xc9951f), .75F * smooth(.3F, .45F, fine));
    });
    pave(m, road, chute, {.from = chute_from, .to = chute_to});
    pave(m, road, smooth_,
         {.from = bridge_from, .to = bridge_to, .lift = -.012F, .beyond = .13F, .thick = .1F});
    for (float a = bridge_from + .55F; a < bridge_to; a += 1.15F) {
        const auto p = path.at(a);
        m.use(smooth_).box(p.frame(), {-.09F, -p.width / 2 - .02F, -1.1F},
                           {.09F, p.width / 2 + .02F, -.1F});
        m.lathe(p.frame(-p.width / 2 - .02F, -1.1F), {{.09F, 0}, {.09F, 1.F}}, 16),
            m.lathe(p.frame(p.width / 2 + .02F, -1.1F), {{.09F, 0}, {.09F, 1.F}}, 16);
    }

    // ---- barriers by place: parapet, trough, bridge rail, stone and steel
    Random stones(5);
    for (const auto &edge : t.walls)
        for (const auto &[kind, line] : split(beside(edge, .06F), [&](P2 p) {
                 const float a = path.where(p);
                 return a > dam_from - .4F && a < dam_to + .3F         ? 0
                        : a > chute_from && a < chute_to               ? 1
                        : a > bridge_from - .2F && a < bridge_to + .2F ? 2
                        : a > at(-9.F, -7.2F)                          ? 3
                                                                       : 4;
             })) {
            if (line.points.size() < 3) continue;
            switch (kind) {
            case 0:
                sweep(m.use(smooth_), line,
                      {{-.02F, -.02F}, {-.02F, .07F}, {.06F, .07F}, {.06F, -.02F}}, false);
                for (const float z : {.1F, .135F}) {
                    auto rail = line;
                    for (V &p : rail.points) p.z += z;
                    m.use(blue).tube(rail.points, .009F, 5);
                }
                every(line, .3F, [&](const Frame &f, int) {
                    m.use(blue).box(f, {-.01F, -.03F, .06F}, {.01F, -.01F, .135F});
                });
                break;
            case 1: {
                const bool near =
                    to_uv(flat(line.points[line.points.size() / 2])).x <
                    to_uv(flat(path.at(path.where(flat(line.points[line.points.size() / 2]))).p)).x;
                sweep(m.use(smooth_), line,
                      {{-.02F, -.05F},
                       {-.02F, near ? .15F : .2F},
                       {.12F, near ? .15F : .2F},
                       {.14F, near ? -1.5F : -.7F}},
                      false);
                every(line, 1.1F, [&](const Frame &f, int) {
                    m.use(smooth_).box(f, {-.05F, -.2F, -.6F}, {.05F, -.1F, .12F});
                });
                break;
            }
            case 2:
                sweep(m.use(smooth_), line,
                      {{-.02F, -.02F}, {-.02F, .035F}, {.06F, .035F}, {.06F, -.02F}}, false);
                for (const float z : {.07F, .115F}) {
                    auto rail = line;
                    for (V &p : rail.points) p.z += z;
                    m.use(red).tube(rail.points, .01F, 5);
                }
                every(line, .28F, [&](const Frame &f, int) {
                    m.use(red).box(f, {-.01F, -.03F, .03F}, {.01F, -.01F, .115F});
                });
                break;
            case 3:
                stone_wall(m, line, s.add(rock(rgb(0xa79f90), rgb(0x67605a), 1.6F)), stones, .11F,
                           .1F);
                break;
            default: guard_rail(m, line, steel, dark, .1F); break;
            }
        }
    // Walls hold the land above the lower hairpins.
    const int mason = s.add(bricks(rgb(0x8f877a), rgb(0x5f594f), .16F, .075F, .08F));
    for (float a = at(-10.4F, -6.8F); a < at(-12.F, 3.F); a += .06F) {
        const auto p = path.at(a), q = path.at(a + .06F);
        for (const float side : {-1.F, 1.F}) {
            const float k = side * (p.width / 2 + .2F);
            const float fall = p.p.z - ground.at(flat(p.beside(k * 1.55F)));
            if (fall < .12F) continue;
            const V x = p.beside(k, .02F), y = q.beside(side * (q.width / 2 + .2F), .02F),
                    down{0, 0, -std::min(.6F, fall + .15F)};
            m.use(mason);
            const std::array<V, 4> c{x, y, y + down, x + down},
                tx{V{a, 0, 0}, V{a + .06F, 0, 0}, V{a + .06F, down.z, 0}, V{a, down.z, 0}};
            if (side < 0)
                m.flat(std::array<V, 4>{c[3], c[2], c[1], c[0]},
                       std::array<V, 4>{tx[3], tx[2], tx[1], tx[0]});
            else
                m.flat(c, tx);
        }
    }

    // ---- on the crest: lamps, two gate houses, the gates of the spillway
    const int bulb = s.add(glowing(rgb(0xffe0a8), 1.8F));
    for (float u = -7.4F; u <= 7.6F; u += 1.5F) {
        const P2 p = on_dam(u, -.74F);
        lamp_post(w, lift(uv(p.x, p.y), crest), uv_yaw - pi / 2, dark, bulb, {}, 0, .62F);
    }
    const auto gate_house = [&](float u, float tall) {
        const P2 p = on_dam(u, -1.25F);
        const Frame f = place(uv(p.x, p.y), crest - 1.2F, uv_yaw);
        m.use(smooth_).box(f, {-.55F, -.42F, 0}, {.55F, .42F, 1.2F + tall});
        m.use(dark).box(f, {-.6F, -.47F, 1.2F + tall}, {.6F, .47F, 1.25F + tall});
        for (float x = -.4F; x < .45F; x += .2F)
            m.use(s.add(windows({.wall = rgb(0xb0a997), .share = .3F})))
                .box(f, {x - .06F, -.44F, 1.4F}, {x + .06F, -.4F, 1.1F + tall});
        m.use(yellow).beam(f.at({-.5F, 0, 1.6F + tall}), f.at({1.1F, 0, 1.6F + tall}), .06F, .08F),
            m.beam(f.at({-.4F, 0, 1.2F + tall}), f.at({-.4F, 0, 1.6F + tall}), .05F, .05F),
            m.beam(f.at({.4F, 0, 1.2F + tall}), f.at({.4F, 0, 1.6F + tall}), .05F, .05F);
        m.use(dark).rod(f.at({1.F, 0, 1.6F + tall}), f.at({1.F, 0, 1.1F + tall}), .008F, 4),
            m.use(red).box(f, {.95F, -.04F, 1.F + tall}, {1.05F, .04F, 1.1F + tall});
    };
    gate_house(-3.4F, .8F), gate_house(3.8F, .62F);
    {
        // Three gates, where the lake runs into the chute.
        const Frame f = place(uv(12.6F, 4.F), lake - .5F, uv_yaw - .55F);
        for (int i = -1; i <= 1; ++i) {
            m.use(red).box(f, {static_cast<float>(i) * .8F - .33F, -.06F, .15F},
                           {static_cast<float>(i) * .8F + .33F, .04F, 1.F});
            for (const float x : {-.2F, .2F})
                m.use(dark).box(f, {static_cast<float>(i) * .8F + x - .02F, -.09F, .15F},
                                {static_cast<float>(i) * .8F + x + .02F, -.05F, 1.F});
        }
        for (int i = -1; i <= 2; ++i)
            m.use(smooth_).box(f, {static_cast<float>(i) * .8F - .47F, -.3F, -.3F},
                               {static_cast<float>(i) * .8F - .33F, .3F, 1.2F});
        m.use(smooth_).box(f, {-1.4F, -.2F, 1.18F}, {1.4F, .2F, 1.26F});
        for (int i = -1; i <= 1; ++i)
            m.use(yellow).block(f.moved({static_cast<float>(i) * .8F, 0, 1.26F}), {.2F, .16F, .14F},
                                .02F);
    }
    // Buoys keep the boats away, and boats.
    for (int i = 0; i < 40; ++i) {
        const float u = mix(-8.4F, 8.6F, static_cast<float>(i) / 39);
        const P2 p = on_dam(u, -2.3F - .3F * std::sin(static_cast<float>(i) * .4F));
        m.use(i % 4 ? yellow : red).blob(place(lift(uv(p.x, p.y), lake + .01F)), .05F, 7, [](V) {
            return 0.F;
        });
    }
    const int boat = s.add(gloss(rgb(0xbdb9ac), .06F)), sail = s.add([](const Hit &, Look &l) {
        l.color = rgb(0xc9c2b2), l.glow = l.color * .1F;
    });
    scatter(
        r, 400, uv(-8, 9.6F), uv(9, 12.4F), 1.7F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return ground.at(p) < lake - .15F &&
                   q.y > on_dam(std::clamp(q.x, -9.F, 9.F), -2.9F).y && q.y < 12.2F;
        },
        [&](P2 p) {
            const Frame f = place(lift(p, lake - .02F), r(0, 6.2F), r(.9F, 1.25F));
            m.use(r.chance(.5F) ? boat : blue)
                .prism(f,
                       std::vector<P2>{{.3F, 0},
                                       {.2F, .07F},
                                       {0, .1F},
                                       {-.22F, .085F},
                                       {-.24F, 0},
                                       {-.22F, -.085F},
                                       {0, -.1F},
                                       {.2F, -.07F}},
                       .08F, .012F);
            m.use(dark).rod(f.at({.05F, 0, .05F}), f.at({.05F, 0, .72F}), .008F, 6);
            m.use(sail);
            for (const bool turn : {false, true}) {
                const std::array<V, 3> c{f.at({.04F, 0, .13F}), f.at({-.2F, .05F, .14F}),
                                         f.at({.045F, 0, .68F})};
                turn ? m.flat({c[1], c[0], c[2]}) : m.flat({c[0], c[1], c[2]});
            }
        });

    // ---- the power station between the chute and the river
    const Frame hall = place(uv(7.45F, -2.9F), .06F, uv_yaw + .06F);
    {
        const int brick = s.add(bricks(rgb(0x9a5a42), rgb(0x8a7c6c), .06F, .026F, .12F)),
                  roof = s.add(tiles(rgb(0x5d6a70), .08F, .07F));
        const int arch = s.add([](const Hit &h, Look &l) {
            l.color = rgb(0x1a2831), l.shine = 1, l.shine_size = 90;
            if (to_line(h.t.x, .075F) < .008F || to_line(h.t.z, .09F) < .008F)
                l.color = rgb(0xb5ad9c);
            else
                l.glow = rgb(0xffc36a) *
                         (.28F + .3F * hash(static_cast<int>(std::floor(h.t.x / .075F)),
                                            static_cast<int>(std::floor(h.t.z / .09F)), 81));
        });
        house(m, hall, {2.9F, 1.5F, .72F}, brick, roof, arch, white, .3F, .06F);
        for (int i = 0; i < 6; ++i) {
            const float x = -1.2F + static_cast<float>(i) * .48F;
            m.use(arch).box(hall, {x - .15F, -.765F, .1F}, {x + .15F, -.74F, .5F});
            m.use(white).torus(Frame{hall.at({x, -.755F, .5F}), hall.x, hall.z, hall.y}, .15F,
                               .018F, 16, 5, 0, pi);
            m.use(brick).box(hall, {x + .19F, -.8F, 0}, {x + .29F, -.74F, .7F});
            m.use(steel).lathe(hall.moved({x, 0, .98F}),
                               {{.05F, 0}, {.05F, .1F}, {.09F, .12F}, {.07F, .17F}, {0, .18F}}, 14);
        }
        letters(m, Frame{hall.at({0, -.81F, .6F}), hall.x, hall.z, -hall.y}, "TURBINE HALL", .1F,
                white, .5F);
        // Water leaves the turbines for the river.
        const int pipe = s.add(gloss(rgb(0x3c6f5a), .06F));
        for (int i = 0; i < 3; ++i) {
            const V from = lift(uv(6.1F + .75F * static_cast<float>(i), 4.6F), 1.1F),
                    to = hall.at({-.7F + .7F * static_cast<float>(i), .8F, .3F});
            std::vector<V> line;
            for (int k = 0; k <= 16; ++k) {
                const float a = static_cast<float>(k) / 16;
                V p = mix(from, to, a);
                p.z = std::max(ground.at(flat(p)) + .16F, .25F);
                line.push_back(p);
            }
            m.use(pipe).tube(line, .12F, 18);
            for (std::size_t k = 1; k < line.size(); k += 3)
                m.use(smooth_).box(place(line[k] - V{0, 0, .4F}, uv_yaw), {-.18F, -.06F, 0},
                                   {.18F, .06F, .34F});
        }
        // The yard: transformers, insulators and a fence.
        for (int i = 0; i < 4; ++i) {
            const Frame f =
                place(uv(6.5F + .62F * static_cast<float>(i), -4.75F),
                      ground.at(uv(6.5F + .62F * static_cast<float>(i), -4.75F)), uv_yaw);
            m.use(smooth_).box(f, {-.24F, -.2F, -.2F}, {.24F, .2F, .03F});
            m.use(i % 2 ? steel : s.add(gloss(rgb(0x5f7a6a), .04F)))
                .block(f.moved({0, 0, .03F}), {.3F, .2F, .24F}, .02F);
            for (float x = -.13F; x < .14F; x += .035F)
                m.use(dark).box(f, {x, -.13F, .06F}, {x + .012F, -.1F, .24F});
            for (const float x : {-.09F, 0.F, .09F})
                m.use(red).lathe(f.moved({x, .04F, .27F}),
                                 {{.014F, 0},
                                  {.026F, .02F},
                                  {.014F, .035F},
                                  {.026F, .055F},
                                  {.014F, .07F},
                                  {.026F, .09F},
                                  {.01F, .12F},
                                  {0, .12F}},
                                 9);
        }
    }
    // A line of pylons carries the power away to the left, over the river.
    const auto pylon = [&](V foot_, float tall) {
        const Frame f = place(foot_, uv_yaw);
        std::array<V, 3> tips;
        for (const float x : {-1.F, 1.F})
            for (const float y : {-1.F, 1.F})
                m.use(steel).rod(f.at({x * .15F, y * .1F, -.1F}), f.at({x * .025F, y * .02F, tall}),
                                 .01F, 4);
        for (int i = 0; i < 6; ++i) {
            const float a = static_cast<float>(i) / 6, b = static_cast<float>(i + 1) / 6,
                        p = mix(.15F, .025F, a), q = mix(.15F, .025F, b);
            for (const float y : {-1.F, 1.F})
                m.rod(f.at({-p, y * p * .66F, tall * a}), f.at({q, y * q * .66F, tall * b}), .006F,
                      4),
                    m.rod(f.at({p, y * p * .66F, tall * a}), f.at({-q, y * q * .66F, tall * b}),
                          .006F, 4);
        }
        for (int i = 0; i < 3; ++i) {
            const float z = tall * (.72F + .12F * static_cast<float>(i)),
                        x = .3F - .06F * static_cast<float>(i);
            m.rod(f.at({-x, 0, z}), f.at({x, 0, z}), .01F, 4);
            for (const float k : {-1.F, 1.F})
                m.use(white).lathe(
                    f.moved({k * x, 0, z - .06F}),
                    {{.008F, 0}, {.016F, .02F}, {.008F, .035F}, {.016F, .05F}, {.004F, .06F}}, 6),
                    m.use(steel);
            tips[static_cast<std::size_t>(i)] = f.at({-x, 0, z - .06F});
        }
        return tips;
    };
    {
        std::vector<std::array<V, 3>> hung;
        for (const P2 q : {P2{8.6F, -5.9F}, P2{2.8F, -6.2F}, P2{-3.F, -8.9F}, P2{-9.F, -10.F}}) {
            const P2 p = uv(q.x, q.y);
            hung.push_back(pylon(lift(p, ground.at(p)), std::min(1.25F, ground.room(p) - .05F)));
        }
        for (std::size_t i = 0; i + 1 < hung.size(); ++i)
            for (std::size_t k = 0; k < 3; ++k) {
                std::vector<V> wire;
                for (int j = 0; j <= 20; ++j) {
                    const float a = static_cast<float>(j) / 20;
                    wire.push_back(mix(hung[i][k], hung[i + 1][k], a) -
                                   V{0, 0, 1.1F * a * (1 - a)});
                }
                m.use(dark).tube(wire, .0045F, 4);
            }
    }

    // ---- woods, rocks, a hut, walkers and an angler
    const int trunk = s.add(bark(rgb(0x6d543c))),
              needle = s.add(leaves(rgb(0x2a5a35), rgb(0x47763b), .12F)),
              leaf = s.add(leaves(rgb(0x4f8030), rgb(0x8ea43c))),
              stone = s.add(rock(rgb(0xa39b8e), rgb(0x5e574f), 1.4F));
    const auto keep_off = [&](P2 p) {
        const P2 q = to_uv(p);
        return std::hypot((q.x - 7.4F) / 2.2F, (q.y + 3.4F) / 2.2F) > 1 &&
               !(std::abs(q.x) < 9 && q.y > 4.6F &&
                 q.y < on_dam(std::clamp(q.x, -9.F, 9.F), -.9F).y);
    };
    scatter(
        r, 9000, {-18, -18}, {18, 18}, .5F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return q.y > -16.5F && q.y < 15 && std::abs(q.x) < 17 && keep_off(p) &&
                   ground.gap(p) > .34F && ground.at(p) > .1F &&
                   (q.y < 8 || ground.at(p) > lake + .08F) && ground.room(p) > .42F &&
                   fbm(p.x * .5F, p.y * .5F, 3, 91) > .42F;
        },
        [&](P2 p) {
            const float room = std::min(ground.room(p), 1.15F);
            if (to_uv(p).x < -6 || to_uv(p).y > 6 || r.chance(.35F))
                pine(m, ground.frame(p, r(0, 6)), trunk, needle, r(.5F, 1.F) * room, r);
            else
                broadleaf(m, ground.frame(p, r(0, 6)), trunk, leaf,
                          r(.5F, .75F) * std::min(room, .9F), r, .8F);
        });
    scatter(
        r, 5000, {-18, -18}, {18, 18}, .2F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return q.y > -16.5F && std::abs(q.x) < 17 && keep_off(p) && ground.gap(p) > .22F &&
                   ground.at(p) > -.3F && (q.y < 7 || q.y > 11) &&
                   (ground.at(p) < .06F || ground.normal(p).z < .8F);
        },
        [&](P2 p) {
            const float k = std::min(r(.05F, .2F), ground.room(p) * .8F);
            if (k > .02F)
                boulder(m.use(stone), lift(p, ground.at(p)), V{k * 1.3F, k, k * .8F}, r, 7);
        });
    m.use(s.add(leaves(rgb(0x7e9a40), rgb(0xb8a050))));
    scatter(
        r, 30000, {-18, -18}, {18, 18}, 0,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return q.y > -16.5F && std::abs(q.x) < 16 && ground.gap(p) > .12F &&
                   ground.at(p) > .1F && (q.y < 6 || ground.at(p) > lake + .05F) &&
                   noise(p.x * 2.6F, p.y * 2.6F, 9) > .55F;
        },
        [&](P2 p) { tuft(m, lift(p, ground.at(p)), 5, r(.03F, .07F), r, .04F); });
    // Bushes and alpine roses.
    const int bush_ = s.add(leaves(rgb(0x5f8a34), rgb(0x9aac48))),
              rose = s.add([](const Hit &h, Look &l) {
                  l.color =
                      mix(rgb(0xe0507c), rgb(0x55803a), smooth(.42F, .6F, noise(h.p * 30.F, 92))) *
                      (.7F + .5F * noise(h.p * 44.F, 93));
              });
    scatter(
        r, 30000, {-18, -18}, {18, 18}, .24F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return q.y > -16.5F && std::abs(q.x) < 17 && keep_off(p) && ground.gap(p) > .16F &&
                   ground.at(p) > .1F && (q.y < 6 || ground.at(p) > lake + .06F) &&
                   ground.room(p) > .12F && fbm(p.x * .8F + 2, p.y * .8F, 3, 94) > .54F;
        },
        [&](P2 p) {
            const float k = std::min(r(.05F, .13F), ground.room(p) * .8F);
            const int seed = r.pick(999);
            m.use(r.chance(.45F) ? rose : bush_)
                .blob(place(lift(p, ground.at(p) + k * .3F), r(0, 6)).sized(V{1, 1, .8F}), k, 12,
                      [seed](V d) { return .5F * (fbm(d * 3.F, 3, seed) - .5F); });
        });
    const Folk people = folk(w);
    // A camp on the meadows: tents, a fire, and canoes on the river.
    const std::array<int, 4> cloth{red, blue, s.add(plain(rgb(0xf0a82c))),
                                   s.add(plain(rgb(0x2f9a8c)))};
    int pitched = 0;
    scatter(
        r, 9000, {-18, -18}, {18, 18}, 1.1F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return q.y > -14.F && q.y < -1.F && std::abs(q.x) < 12 && keep_off(p) &&
                   ground.gap(p) > .4F && ground.gap(p) < 1.9F && ground.at(p) > .1F &&
                   ground.normal(p).z > .95F && ground.room(p) > .32F && pitched < 14;
        },
        [&](P2 p) {
            const Frame f = ground.frame(p, uv_yaw + r(-.5F, .5F));
            const int color = cloth[static_cast<std::size_t>(pitched++ % 4)];
            const std::array<V, 6> c{f.at({-.2F, -.14F, 0}), f.at({.2F, -.14F, 0}),
                                     f.at({.2F, .14F, 0}),   f.at({-.2F, .14F, 0}),
                                     f.at({-.17F, 0, .2F}),  f.at({.17F, 0, .2F})};
            m.use(color).flat({c[0], c[1], c[5], c[4]}), m.flat({c[2], c[3], c[4], c[5]});
            m.use(white).flat({c[1], c[2], c[5]}), m.flat({c[3], c[0], c[4]});
            m.use(dark).flat(
                {f.at({-.03F, -.146F, 0}), f.at({.05F, -.146F, 0}), f.at({.01F, -.05F, .145F})});
            person(m, f.moved({.3F, -.05F, 0}).turned(r(0, 6)), people, r, r.chance(.3F));
            if (r.chance(.6F)) person(m, f.moved({.28F, -.22F, 0}).turned(r(0, 6)), people, r);
        });
    for (const float v : {-2.2F, -4.1F, -5.6F, -8.F, -10.2F}) {
        const float u = river(v) + r(-.35F, .35F) * river_width(v);
        const Frame f = place(lift(uv(u, v), -.11F), uv_yaw - pi / 2 + r(-.3F, .3F));
        const std::vector<P2> hull{{.3F, 0},  {.18F, .055F},   {-.18F, .055F},
                                   {-.3F, 0}, {-.18F, -.055F}, {.18F, -.055F}};
        m.use(cloth[static_cast<std::size_t>(r.pick(3))]).prism(f, hull, .07F, .012F);
        for (const float x : {-.1F, .1F})
            person(m, f.moved({x, 0, .01F}).turned(0), people, r, false, .9F);
        m.use(white).rod(f.at({.05F, -.13F, .05F}), f.at({.13F, .12F, .17F}), .006F, 5);
    }
    for (const V &q : {V{-3.4F, -5.2F, 1.2F},
                       {-2.7F, -7.F, .6F},
                       {2.4F, -4.8F, 2.8F},
                       {-10.F, -2.F, 1.F},
                       {-9.7F, -2.1F, 2.F},
                       {-12.9F, 3.8F, 0},
                       {10.6F, 5.1F, 3.6F}})
        if (const P2 p = uv(q.x, q.y); ground.gap(p) > .1F)
            person(m, ground.frame(p, q.z), people, r, false);
    for (float u = -6.5F; u < 7.5F; u += .9F)
        if (r.chance(.55F)) {
            const P2 p = on_dam(u + r(-.3F, .3F), -.72F);
            person(m, place(uv(p.x, p.y), crest, uv_yaw - pi / 2 + r(-.6F, .6F)), people, r,
                   r.chance(.5F));
        }
    {
        const P2 p = uv(-9.3F, -5.F);
        house(m, ground.frame(p, uv_yaw + .15F), {.55F, .4F, .24F},
              s.add(planks(rgb(0x7a5636), .05F, .6F)), s.add(tiles(rgb(0x8a3a2a), .05F, .06F)),
              s.add(glowing(rgb(0xffc46a), .9F)), white, .5F);
    }

    start_gantry(w, {.post = steel, .board = blue, .checks = checker(w), .lamp = dark});
    start_marks(w, white, checker(w));
    paint_records(w);
}

const Register add{{15, "spillway", "Spillway", "A dam and its valley",
                    "Over the crest of the dam, down the spillway with the water, across the river "
                    "below the outlets, and all the way up again.",
                    3, "a long fast drop, a river bridge, climbing hairpins", layout, dress}};

} // namespace
} // namespace studio
