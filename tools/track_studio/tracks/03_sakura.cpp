#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// The road is drawn like a cherry blossom: five petals round a pond, each with
// a notch at its tip and a garden of its own.
P2 from_centre(float degrees, float reach) {
    const float a = degrees * pi / 180;
    return {reach * std::cos(a) * 1.12F, reach * std::sin(a)};
}

float height(float v) { return .68F + .075F * v; }

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 1, t.extent = 14, t.laps = 2;
    std::vector<Knot> k;
    for (int i = 0; i < 5; ++i) {
        const float tip = 90 + 72 * static_cast<float>(i);
        for (const auto &[turn, reach, round] : {std::tuple{-36.F, 3.75F, 1.2F},
                                                 {-20.5F, 8.25F, 1.5F},
                                                 {0.F, 7.F, 1.9F},
                                                 {20.5F, 8.25F, 1.5F}}) {
            const P2 q = from_centre(tip + turn, reach);
            k.push_back(at_uv(q.x, q.y, height(q.y), 1.16F, round));
        }
    }
    const Path way = Path::corners(k, true);
    // Two arched bridges, where the stream leaves the pond.
    std::vector<Knot> arched;
    for (float a = 0; a < way.length() - .05F; a += .1F) {
        const auto p = way.at(a);
        arched.push_back({p.p.x, p.p.y, p.p.z, p.width});
    }
    for (const float turn : {198.F, 342.F}) {
        const P2 q = from_centre(turn, 4.3F);
        const float over = way.where(uv(q.x, q.y));
        for (std::size_t i = 0; i < arched.size(); ++i) {
            float off = std::abs(way.where({arched[i].x, arched[i].y}) - over);
            off = std::min(off, way.length() - off);
            arched[i].z += .17F * smooth(1.6F, 0.F, off);
        }
    }
    auto &road = t.road("blossom", Path::smooth(arched, true).graded());
    const auto at = [&](float degrees, float reach) {
        const P2 q = from_centre(degrees, reach);
        return road.path.where(uv(q.x, q.y));
    };
    t.start = at(306 - 9.F, 7.1F);
    t.checkpoints = {at(342, 5.F), at(18, 7),  at(54, 5), at(90, 7),
                     at(126, 5),   at(162, 7), at(234, 7)};
    w.margin_y = 460;
    t.fall = [](P2 p) { return height(to_uv(p).y) - .6F; };
}

// A tiled roof with sweeping eaves over a rectangle of a by b, h high.
void curved_roof(Mesh &m, const Frame &f, P2 half, float h, float ridge, float lift_) {
    constexpr int along = 14, up = 7;
    for (int side = 0; side < 4; ++side) {
        const Frame g = f.turned(static_cast<float>(side) * pi / 2);
        const float a = side % 2 ? half.y : half.x, b = side % 2 ? half.x : half.y,
                    top_a = side % 2 ? 0.F : ridge, top_b = side % 2 ? ridge : 0.F;
        const auto at = [&](int i, int j) {
            const float x = static_cast<float>(i) / along * 2 - 1, t = static_cast<float>(j) / up;
            return g.at(
                {x * mix(a, top_a, t), -mix(b, top_b, t),
                 h * std::pow(t, 1.55F) + lift_ * std::pow(std::abs(x), 5.F) * (1 - t) * (1 - t)});
        };
        for (int i = 0; i < along; ++i)
            for (int j = 0; j < up; ++j) {
                const auto tex = [&](int p, int q) {
                    return V{(static_cast<float>(p) / along * 2 - 1) * a,
                             static_cast<float>(q) / up * b, 0};
                };
                m.flat(std::array{at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)},
                       std::array{tex(i, j), tex(i + 1, j), tex(i + 1, j + 1), tex(i, j + 1)});
                if (j == 0)
                    m.flat({at(i, 0) - V{0, 0, .022F}, at(i + 1, 0) - V{0, 0, .022F}, at(i + 1, 0),
                            at(i, 0)});
            }
    }
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    const auto spot = [](float degrees, float reach) {
        const P2 q = from_centre(degrees, reach);
        return uv(q.x, q.y);
    };
    sun(s, 12, 38, {2.35F, 1.95F, 1.55F}, rgb(0x7d92c0), rgb(0xd0b4ae), .03F);
    s.saturation = 1.05F, s.bloom = .15F;
    constexpr float wet = .17F; // level of the pond
    const auto pond = [](P2 q) { // below 0 in the water
        const float a = std::atan2(q.y, q.x), d = std::hypot(q.x / 1.1F, q.y),
                    shore = 3.05F + .13F * std::sin(3 * a + 1) + .1F * std::sin(5 * a);
        float edge = d - shore;
        for (const float turn : {198.F, 342.F}) {
            const float c = turn * pi / 180;
            const P2 way{std::cos(c), std::sin(c)};
            const float on = q.x * way.x + q.y * way.y,
                        off = std::abs(q.x * -way.y + q.y * way.x + .16F * std::sin(on * 1.5F));
            if (on > 2) edge = std::min(edge, off - .36F - .05F * std::sin(on * 2.3F));
        }
        const P2 koi = P2{q.x - 5.95F, q.y - 1.75F}; // the pond in the right petal
        return std::min(edge, (std::hypot(koi.x / 1.25F, koi.y / .72F) - 1 +
                               .08F * std::sin(3 * std::atan2(koi.y, koi.x))) *
                                  .8F);
    };
    std::vector<float> bridges;
    for (const float turn : {198.F, 342.F}) bridges.push_back(path.where(spot(turn, 4.3F)));
    const auto on_bridge = [&](float a) {
        for (const float b : bridges)
            if (std::abs(a - b) < .95F) return true;
        return false;
    };
    Land ground(
        t,
        [&](P2 p) {
            const P2 q = to_uv(p);
            const float n = fbm(p.x * .6F, p.y * .6F, 4, 3) - .5F, d = std::hypot(q.x / 1.12F, q.y);
            float z = height(q.y) - .02F + .1F * n +
                      .5F * smooth(8.6F, 11.5F, d) * smooth(-2.F, 5.F, q.y);
            const float in = pond(q);
            z = mix(std::min(z, wet + .1F + .55F * std::max(0.F, in)), z, smooth(.1F, .8F, in));
            if (in < .06F) z = mix(wet - .16F, wet + .05F, smooth(-.12F, .06F, in));
            if (length(q - P2{0.F, .5F}) < 1.35F)
                z = std::max(z, mix(wet + .16F, wet - .16F,
                                    smooth(.85F, 1.3F, length(q - P2{0.F, .5F}) + .15F * n)));
            return z;
        },
        .04F, .3F);
    for (const float b : bridges) ground.skip("blossom", b - .8F, b + .8F);

    // ---- moss, sand, water
    const P2 sand_mid = P2{0.F, 5.45F};
    const auto in_sand = [sand_mid](P2 q) {
        return std::hypot((q.x - sand_mid.x) / 1.75F, (q.y - sand_mid.y) / .82F);
    };
    const std::array<std::tuple<P2, float>, 5> stones{{{P2{-.75F, 5.55F}, .2F},
                                                       {P2{-.5F, 5.35F}, .12F},
                                                       {P2{.55F, 5.75F}, .24F},
                                                       {P2{.9F, 5.6F}, .13F},
                                                       {P2{.3F, 5.F}, .11F}}};
    const int moss = s.add([&, in_sand, pond, stones](const Hit &h, Look &l) {
        const P2 p = flat(h.p), q = to_uv(p);
        const float n = fbm(p.x * 1.1F, p.y * 1.1F, 5, 4), fine = fbm(p.x * 22, p.y * 22, 4, 5);
        V c = mix(rgb(0x7fa04a), rgb(0x55803a), n) * (.68F + .5F * fine);
        const float drift = fbm(p.x * 1.7F + 9, p.y * 1.7F, 4, 6); // fallen blossom
        const Cells f = cells(p.x * 17, p.y * 17, 7);
        if (f.near < .3F + .5F * smooth(.5F, .62F, drift) && drift > .44F)
            c = mix(rgb(0xf8c8d6), rgb(0xee9ab6), hash(f.id, 1, 8)) * (.88F + .2F * fine);
        const float sand = in_sand(q);
        if (sand < 1.06F) {
            c = rgb(0x8d8a84) * (.8F + .4F * fine);
            if (sand < 1) {
                float ring = 1e9F, wave = q.y;
                for (const auto &[o, size] : stones) {
                    const float d = length(q - o) - size;
                    if (d < ring) ring = d;
                }
                wave = ring < .36F ? ring : q.y + .02F * std::sin(q.x * 3);
                c = rgb(0xe9e4d8) * (.84F + .14F * fine) *
                    (.82F + .18F * std::sin(wave * 2 * pi / .075F));
            }
        }
        if (pond(q) < .1F) c = mix(rgb(0x7a7466), rgb(0x57604a), n) * (.7F + .5F * fine);
        l.color = c;
    });
    ground.lay(m, moss, {-18, -18}, {18, 18}, .055F, [](P2 p) {
        const P2 q = to_uv(p);
        return std::abs(q.x) < 12.6F && q.y > -11.5F && q.y < 12.F;
    });
    const int water = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        l.color = mix(rgb(0x2f6f6a), rgb(0x1c4a52), fbm(q.x * 1.2F, q.y * 1.2F, 4, 9)),
        l.mirror = .32F, l.shine = 1.F, l.shine_size = 120;
        const Cells f = cells(q.x * 9, q.y * 13, 10);
        if (f.near < .3F && fbm(q.x * 1.5F, q.y * 1.5F + 4, 4, 11) > .55F)
            l.color = rgb(0xf6c4d4), l.mirror = 0;
        else
            bump(l, h.p, .012F, .035F, [](V p) { return fbm(p.x * 4, p.y * 4, 3, 12); });
    });
    m.use(water).flat({lift(uv(-13, -4.9F), wet), lift(uv(13, -4.9F), wet), lift(uv(13, 4), wet),
                       lift(uv(-13, 4), wet)});

    // ---- the road
    const int granite = s.add([](const Hit &h, Look &l) {
        const float n = fbm(h.p.x * 1.5F, h.p.y * 1.5F, 5, 13),
                    fine = noise(h.p.x * 75, h.p.y * 75, 14), side = std::abs(h.t.y),
                    edge = h.t.z / 2 - side;
        l.color =
            mix(rgb(0xc9b592), rgb(0xa8926c), n) * (.8F + .28F * fine) *
            (1 - .15F * smooth(.09F, .02F, std::abs(side - .16F + .015F * std::sin(h.t.x * 2))));
        const Cells f = cells(h.p.x * 17, h.p.y * 17, 15);
        const float drift =
            smooth(.42F, .05F, edge) + .7F * (fbm(h.p.x * 1.2F, h.p.y * 1.2F + 5, 4, 16) - .45F);
        if (f.near < .18F + .4F * drift && drift > .22F)
            l.color = mix(rgb(0xfad0dc), rgb(0xf0a0ba), hash(f.id, 1, 17));
        if (edge < .06F)
            l.color =
                rgb(0x8d8a84) * (.75F + .3F * fine) * (to_line(h.t.x, .24F) < .008F ? .5F : 1.F);
    });
    const int deck = s.add([](const Hit &h, Look &l) {
        const float row = std::floor(h.t.x / .11F), fine = noise(h.t.x * 60, h.t.y * 5, 18);
        l.color = mix(rgb(0x9a5a3a), rgb(0x77422a), hash(static_cast<int>(row), 1, 19)) *
                  (.75F + .4F * fine) * (to_line(h.t.x, .11F) < .006F ? .4F : 1.F);
    });
    const int red = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0xd8381f) * (.84F + .2F * fbm(h.p * 8.F, 4, 20)), l.shine = .4F;
    }),
              black = s.add(plain(rgb(0x1d1a1c), .12F)),
              gold = s.add(metal(rgb(0xd8aa40), .2F, .2F));
    std::sort(bridges.begin(), bridges.end());
    pave(m, road, granite, {.from = 0, .to = bridges[0] - .95F}),
        pave(m, road, granite, {.from = bridges[0] + .95F, .to = bridges[1] - .95F}),
        pave(m, road, granite, {.from = bridges[1] + .95F});
    const int bamboo_dry = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0xcaa860) * (.8F + .25F * noise(h.p * 14.F, 21));
    }),
              twine = s.add(plain(rgb(0x2a2420)));
    for (const float b : bridges) {
        pave(m, road, deck, {.from = b - .95F, .to = b + .95F, .thick = .06F});
        for (const float side : {-1.F, 1.F}) {
            const auto rail = [&](float up) {
                return beside(road, b - .95F, b + .95F, side * (path.at(b).width / 2 + .05F), up);
            };
            sweep(m.use(red), rail(0),
                  {{-.035F, -.1F}, {-.035F, .01F}, {.035F, .01F}, {.035F, -.1F}}, false, true),
                m.tube(rail(.17F).points, std::vector<float>(rail(.17F).points.size(), .022F), 8),
                m.tube(rail(.09F).points, std::vector<float>(rail(.09F).points.size(), .012F), 6);
            every(rail(0), .31F, [&](const Frame &f, int) {
                m.use(red).rod(f.o, f.at({0, 0, .21F}), .024F, 8),
                    m.use(gold).ball(f.moved({0, 0, .23F}), .03F, 8);
            });
        }
    }
    for (const auto &wall : t.walls)
        for (const auto &[kind, part] : split(
                 beside(wall, .07F), [&](P2 p) { return on_bridge(path.nearest(p).s) ? 1 : 0; })) {
            if (kind == 1 || part.points.size() < 2) continue;
            // A fence of bamboo tied with black twine.
            Line3 high = part, low = part;
            for (V &p : high.points) p.z += .125F;
            for (V &p : low.points) p.z += .06F;
            m.use(bamboo_dry).tube(high.points, std::vector<float>(high.points.size(), .013F), 7),
                m.tube(low.points, std::vector<float>(low.points.size(), .011F), 7);
            every(part, .16F, [&](const Frame &f, int i) {
                const float k = i % 5 == 0 ? .17F : .15F, thick = i % 5 == 0 ? .018F : .01F;
                m.use(bamboo_dry).rod(f.at({0, 0, -.03F}), f.at({0, 0, k}), thick, 7),
                    m.use(twine).ball(f.moved({0, 0, .125F}), .02F, 5);
            });
        }
    std::vector<std::pair<P2, float>> kept;
    const auto free_at = [&](P2 p, float need) {
        for (const auto &[q, size] : kept)
            if (length(p - q) < need + size) return false;
        return ground.gap(p) > need;
    };

    // ---- buildings
    const int slate = s.add([](const Hit &h, Look &l) {
        const float wave = fract(h.t.x / .055F), row = fract(h.t.y / .07F);
        l.color = mix(rgb(0x4a5a66), rgb(0x2e3a46), noise(h.p * 6.F, 22)) *
                  (.7F + .5F * std::sin(wave * pi)) * (row < .16F ? .6F : 1.F),
        l.shine = .5F;
    }),
              plaster = s.add(plain(rgb(0xf4ecdc), .06F)), stone = s.add([](const Hit &h, Look &l) {
                  l.color = mix(rgb(0xa8a498), rgb(0x757468), fbm(h.p * 5.F, 4, 23)) *
                            (.7F + .5F * noise(h.p * 40.F, 24));
                  l.color =
                      mix(l.color, rgb(0x6f8a4a),
                          .5F * smooth(.55F, .7F, fbm(h.p * 3.F, 4, 25)) * smooth(.2F, .9F, h.n.z));
              }),
              glow = s.add(glowing({1.F, .72F, .34F}, 1.5F, rgb(0xf4d8a0))),
              wood = s.add(planks(rgb(0x7a5236), .08F, 1.F, .008F, 1)),
              paper = s.add([](const Hit &h, Look &l) {
                  l.color = rgb(0xf8f0dc), l.glow = V{.3F, .2F, .08F};
                  if (std::min(to_line(h.t.x, .09F), to_line(h.t.y, .1F)) < .008F)
                      l.color = rgb(0x4a3020), l.glow = V{};
              });
    const auto storey = [&](const Frame &f, float a, float b, float h,
                            bool doors) { // walls between red posts
        m.use(plaster).box(f, {2 * a - .03F, 2 * b - .03F, h});
        for (int side = 0; side < 4; ++side) {
            const Frame g = f.turned(static_cast<float>(side) * pi / 2);
            const float x = side % 2 ? b : a, y = side % 2 ? a : b;
            const int n = std::max(2, static_cast<int>(std::lround(2 * x / .28F)));
            for (int i = 0; i <= n; ++i)
                m.use(red).box(
                    g.moved({-x + 2 * x * static_cast<float>(i) / static_cast<float>(n), -y, 0}),
                    {.03F, .03F, h});
            for (const float z : {0.F, h * .62F, h - .03F})
                m.box(g.moved({0, -y, z}), {2 * x, .025F, .03F});
            if (doors)
                for (int i = 0; i < n; ++i) {
                    const float x0 = -x +
                                     2 * x * (static_cast<float>(i) + .1F) / static_cast<float>(n),
                                x1 = -x +
                                     2 * x * (static_cast<float>(i) + .9F) / static_cast<float>(n);
                    m.use(paper).flat(std::array{g.at({x0, -y - .003F, .03F}),
                                                 g.at({x1, -y - .003F, .03F}),
                                                 g.at({x1, -y - .003F, h * .6F}),
                                                 g.at({x0, -y - .003F, h * .6F})},
                                      std::array{V{x0, 0, 0}, V{x1, 0, 0}, V{x1, h * .57F, 0},
                                                 V{x0, h * .57F, 0}});
                }
        }
    };
    const auto pagoda = [&](V foot, float yaw, float size, int floors) {
        Frame f = place(foot, yaw, size);
        m.use(stone).box(f, {1.F, 1.F, .1F}), m.box(f.moved({0, 0, .1F}), {.86F, .86F, .05F}),
            f = f.moved({0, 0, .15F});
        for (int i = 0; i < floors; ++i) {
            const float k = 1 - .11F * static_cast<float>(i);
            storey(f, .3F * k, .3F * k, .26F, i == 0),
                f = f.moved({0, 0, .25F}),
                curved_roof(m.use(slate), f, {.58F * k, .58F * k}, .2F,
                            i + 1 == floors ? .0F : .16F * k, .07F),
                f = f.moved({0, 0, i + 1 == floors ? .19F : .12F});
        }
        m.use(gold).rod(f.o, f.at({0, 0, .5F}), .012F, 8);
        for (int i = 0; i < 6; ++i)
            m.torus(f.moved({0, 0, .1F + .05F * static_cast<float>(i)}),
                    .05F - .005F * static_cast<float>(i), .008F, 16, 6);
        m.ball(f.moved({0, 0, .5F}), .025F, 10);
    };
    const auto hall = [&](V foot, float yaw, P2 half, float h, bool doors) {
        const Frame f = place(foot, yaw);
        m.use(stone).box(f, {2 * half.x + .3F, 2 * half.y + .3F, .08F}),
            m.use(wood).box(f.moved({0, 0, .08F}), {2 * half.x + .22F, 2 * half.y + .22F, .03F}),
            storey(f.moved({0, 0, .11F}), half.x, half.y, h, doors);
        const Frame top = f.moved({0, 0, .1F + h});
        curved_roof(m.use(slate), top, {half.x + .22F, half.y + .22F}, half.y * .95F, half.x * .72F,
                    .08F);
        m.use(slate).box(top.moved({0, 0, half.y * .93F}), {half.x * 1.5F, .06F, .06F});
        for (const float x : {-1.F, 1.F})
            m.use(gold).box(top.moved({x * half.x * .75F, 0, half.y * .93F}), {.05F, .07F, .12F});
    };
    const auto torii = [&](const Frame &f, float half, float h) { // stands across the x axis
        for (const float side : {-1.F, 1.F})
            m.use(red).rod(f.at({0, side * (half + .03F), -.05F}), f.at({0, side * half, h}), .035F,
                           12),
                m.use(black).cylinder(f.moved({0, side * (half + .03F), -.02F}), .05F, .07F, 14);
        m.use(red).box(f.moved({0, 0, h * .78F}), {.04F, 2 * half + .22F, .05F}),
            m.box(f.moved({0, 0, h * .82F}), {.03F, .09F, h * .16F});
        std::vector<V> beam;
        for (int i = -8; i <= 8; ++i) {
            const float y = static_cast<float>(i) / 8;
            beam.push_back(f.at({0, y * (half + .2F), h + .06F * y * y}));
        }
        for (std::size_t i = 1; i < beam.size(); ++i)
            for (int part = 0; part < 2; ++part) {
                const float x = part ? .055F : .042F, z0 = part ? .05F : -.02F,
                            z1 = part ? .085F : .05F;
                const auto c = [&](std::size_t j, float sx, float z) {
                    return beam[j] + f.x * (sx * x) + V{0, 0, z};
                };
                m.use(part ? black : red)
                    .flat({c(i - 1, -1, z1), c(i - 1, 1, z1), c(i, 1, z1), c(i, -1, z1)}),
                    m.flat({c(i - 1, 1, z0), c(i, 1, z0), c(i, 1, z1), c(i - 1, 1, z1)}),
                    m.flat({c(i, -1, z0), c(i - 1, -1, z0), c(i - 1, -1, z1), c(i, -1, z1)});
                if (i == 1) m.flat({c(0, 1, z0), c(0, -1, z0), c(0, -1, z1), c(0, 1, z1)});
                if (i + 1 == beam.size())
                    m.flat({c(i, -1, z0), c(i, 1, z0), c(i, 1, z1), c(i, -1, z1)});
            }
    };
    const auto lantern = [&](P2 p, float size) {
        const Frame f = place(lift(p, ground.at(p) - .02F), uv_yaw + .4F, size);
        m.use(stone).lathe(f,
                           {{.13F, 0},
                            {.13F, .05F},
                            {.06F, .08F},
                            {.055F, .27F},
                            {.12F, .32F},
                            {.12F, .35F},
                            {0, .35F}},
                           6),
            m.use(glow).lathe(f, {{.07F, .35F}, {.07F, .46F}}, 6),
            m.use(stone).lathe(f, {{.19F, .46F}, {.16F, .5F}, {.05F, .56F}, {.04F, .6F}, {0, .64F}},
                               6);
        for (int i = 0; i < 6; ++i) {
            const P2 d = polar(static_cast<float>(i) * pi / 3, .078F);
            m.rod(f.at({d.x, d.y, .35F}), f.at({d.x, d.y, .47F}), .012F, 5);
        }
        kept.push_back({p, .14F * size});
    };
    // The island in the pond, with the great pagoda; the red gate in the water.
    pagoda(lift(uv(0.F, .55F), wet + .14F), uv_yaw, 1.05F, 5),
        kept.push_back({uv(0.F, .55F), .75F});
    torii(place(lift(uv(0.F, -2.42F), wet - .02F), uv_yaw + pi / 2), .5F, .78F);
    // Shrine with gates over the road before the finish.
    {
        const float a0 = path.where(spot(274.F, 4.6F)), a1 = path.where(spot(283.5F, 7.7F));
        for (int i = 0; i < 5; ++i) {
            const float a = mix(a0, a1, static_cast<float>(i) / 4);
            torii(path.at(a).frame(), path.at(a).width / 2 + .13F, .6F);
        }
        const float b0 = path.where(spot(258.5F, 7.2F));
        torii(path.at(b0).frame(), path.at(b0).width / 2 + .16F, .74F);
        const P2 c = spot(306, 4.75F);
        hall(lift(c, ground.at(c) - .02F), uv_yaw, {.62F, .34F}, .3F, true),
            kept.push_back({c, .85F});
        for (const float side : {-.8F, .8F}) lantern(c + uv(side, -.62F), .8F);
        for (const float x : {-.3F, 0.F, .3F})
            m.use(glow).blob(
                place(lift(c + uv(x, -.58F), ground.at(c) + .36F)).sized(V{1, 1, 1.25F}), .055F, 10,
                [](V) { return 0.F; });
    }
    // Tea house in the petal on the left.
    {
        const P2 c = spot(233, 5.1F);
        hall(lift(c, ground.at(c) - .02F), uv_yaw, {.75F, .42F}, .28F, true),
            kept.push_back({c, 1.F});
        const P2 bench = c + uv(1.25F, -.35F);
        const Frame f = place(lift(bench, ground.at(bench)), uv_yaw);
        m.use(red).box(f.moved({0, 0, .06F}), {.5F, .24F, .03F}),
            m.use(wood).box(f, {.42F, .16F, .06F}),
            m.use(red).lathe(f.moved({0, .1F, 0}), {{.34F, .5F}, {.0F, .62F}}, 16),
            m.use(wood).rod(f.at({0, .1F, 0}), f.at({0, .1F, .62F}), .012F, 6),
            kept.push_back({bench, .35F});
        for (int i = 0; i < 7; ++i) {
            const P2 p = c + uv(-.1F + .16F * std::sin(static_cast<float>(i) * 1.4F),
                                -.75F - .16F * static_cast<float>(i));
            if (ground.gap(p) > .1F)
                m.use(stone).lathe(place(lift(p, ground.at(p) - .01F)),
                                   {{.085F, 0}, {.08F, .03F}, {0, .035F}}, 9);
        }
    }
    // The temple behind the road, a bell and a smaller pagoda.
    hall(lift(uv(-4.95F, 6.55F), ground.at(uv(-4.95F, 6.F)) - .02F), uv_yaw, {1.15F, .6F}, .42F,
         true),
        kept.push_back({uv(-4.95F, 6.55F), 1.45F});
    pagoda(lift(uv(4.6F, 6.35F), ground.at(uv(4.6F, 6.1F)) - .02F), uv_yaw, .85F, 3),
        kept.push_back({uv(4.6F, 6.35F), .7F});
    {
        const P2 c = uv(6.1F, 6.15F);
        const Frame f = place(lift(c, ground.at(c) - .02F), uv_yaw);
        m.use(stone).box(f, {.8F, .8F, .16F});
        for (const float x : {-.3F, .3F})
            for (const float y : {-.3F, .3F})
                m.use(red).rod(f.at({x, y, .16F}), f.at({x * .9F, y * .9F, .72F}), .03F, 9);
        curved_roof(m.use(slate), f.moved({0, 0, .7F}), {.52F, .52F}, .3F, .2F, .07F),
            m.use(gold).lathe(f.moved({0, 0, .34F}),
                              {{.13F, 0}, {.12F, .04F}, {.1F, .2F}, {.06F, .27F}, {0, .29F}}, 20),
            m.use(wood).rod(f.at({-.42F, -.05F, .42F}), f.at({-.16F, -.05F, .42F}), .025F, 8),
            kept.push_back({c, .6F});
    }
    // Stones in the raked sand.
    const int rock_ = s.add(rock(rgb(0x8a8680), rgb(0x4a4c4e), 6.F));
    for (const auto &[o, size] : stones)
        boulder(m.use(rock_), lift(uv(o.x, o.y), ground.at(uv(o.x, o.y)) + size * .3F),
                {size * .85F, size * .8F, size * 1.2F}, r, 10);
    kept.push_back({uv(sand_mid.x, sand_mid.y), .9F}), kept.push_back({uv(-1.F, 5.45F), .85F}),
        kept.push_back({uv(1.F, 5.45F), .85F});
    // Banks of the pond, koi, lilies and a plank path in the right petal.
    scatter(
        r, 60000, {-13, -13}, {13, 13}, .12F,
        [&](P2 p) {
            const float in = pond(to_uv(p));
            return std::abs(in - .03F) < .05F && std::hypot(to_uv(p).x, to_uv(p).y) < 11 &&
                   (ground.gap(p) > .05F || ground.at(p) < .1F);
        },
        [&](P2 p) {
            boulder(m.use(rock_), lift(p, wet + r(.0F, .05F)),
                    {r(.05F, .1F), r(.05F, .09F), r(.05F, .1F)}, r, 7);
        });
    const int pad = s.add(plain(rgb(0x5f9a4a), .15F)), lotus = s.add(plain(rgb(0xfae0ec), .05F)),
              koi_red = s.add(plain(rgb(0xf0582a), .1F)),
              koi_white = s.add(plain(rgb(0xf8f0e8), .05F)),
              iris = s.add(plain(rgb(0x6a4ac8), .2F)), reed = s.add(plain(rgb(0x5f8a3a), .2F));
    const float plank_z = wet + .09F;
    for (int i = 0; i < 6; ++i) {
        const float u = 5.05F + .36F * static_cast<float>(i), v = 1.75F + (i % 2 ? .1F : -.1F);
        m.use(wood).box(place(lift(uv(u, v), plank_z), uv_yaw + (i % 2 ? .25F : -.25F)),
                        {.4F, .15F, .025F});
        for (const float side : {-.05F, .05F})
            m.rod(lift(uv(u, v + side), wet - .1F), lift(uv(u, v + side), plank_z), .014F, 6);
    }
    for (int i = 0; i < 900; ++i) {
        const P2 p{r(-8, 8), r(-8, 8)}, q = to_uv(p);
        if (pond(q) > -.1F || std::hypot(q.x, q.y) > 7.6F || !free_at(p, -9.F) ||
            std::abs(q.x) + std::abs(q.y + 2.4F) < .5F)
            continue;
        if (length(q - P2{0.F, .5F}) < 1.35F) continue;
        const float dice = r(0, 1);
        if (dice < .13F) {
            const Frame f = place(lift(p, wet + .004F), r(0, 6.3F));
            m.use(r.chance(.6F) ? koi_red : koi_white)
                .flat({f.at({.09F, 0, 0}), f.at({.04F, .025F, 0}), f.at({-.04F, .018F, 0}),
                       f.at({-.1F, .035F, 0}), f.at({-.08F, 0, 0}), f.at({-.1F, -.035F, 0}),
                       f.at({-.04F, -.018F, 0}), f.at({.04F, -.025F, 0})});
        } else if (dice < .4F && noise(q.x * .9F, q.y * .9F, 26) > .5F) {
            m.use(pad).lathe(place(lift(p, wet + .004F)), {{r(.04F, .075F), 0}, {0, .003F}}, 12);
            if (r.chance(.3F))
                m.use(lotus).lathe(place(lift(p, wet + .006F)),
                                   {{.01F, 0}, {.04F, .035F}, {.02F, .04F}, {0, .015F}}, 7);
        }
    }
    for (int i = 0; i < 90; ++i) {
        const float a = r(0, 6.3F);
        const P2 p = uv(5.95F + 1.36F * std::cos(a), 1.75F + .8F * std::sin(a));
        if (ground.gap(p) < .12F) continue;
        tuft(m.use(reed), lift(p, ground.at(p)), 5, .16F, r, .025F),
            m.use(iris).ball(place(lift(p, ground.at(p) + .16F)).sized(V{1, 1, 1.4F}), .02F, 7);
    }

    // ---- trees
    const int bark_ = s.add(bark(rgb(0x5a4038)));
    const auto petals = [&](V a, V b) {
        return s.add([a, b](const Hit &h, Look &l) {
            const float n = noise(h.p * 30.F, 27), k = fbm(h.p * 5.F, 3, 28);
            l.color = mix(a, b, k) * (.72F + .5F * n), l.through = V{.1F, .06F, .07F};
            bump(l, h.p, .014F, .04F, [](V p) { return noise(p * 32.F, 29); });
        });
    };
    const std::array<int, 3> pink{petals(rgb(0xffdbe6), rgb(0xf7a8c2)),
                                  petals(rgb(0xfcc2d4), rgb(0xf088ac)),
                                  petals(rgb(0xfff0f2), rgb(0xfbcad8))};
    const int needles = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x4c7a3a), rgb(0x2c5230), fbm(h.p * 5.F, 3, 30)) *
                  (.6F + .75F * noise(h.p * 44.F, 31));
        bump(l, h.p, .01F, .04F, [](V p) { return noise(p * 46.F, 32); });
    });
    const auto cloud = [&](V c, float k, float flat_, int material, float rough) {
        const int seed = r.pick(999);
        m.use(material).blob(place(c).sized(V{1, 1, flat_}), k, 14,
                             [seed, rough](V d) { return rough * (fbm(d * 2.8F, 4, seed) - .5F); });
    };
    const auto cherry = [&](P2 p, float h) {
        const V foot = lift(p, ground.at(p) - .04F);
        const int kind = r.pick(3);
        const P2 lean = polar(r(0, 6.3F), h * .12F);
        const V fork = foot + lift(lean, h * .42F);
        m.use(bark_).tube(std::vector<V>{foot, foot + lift(lean * .7F, h * .2F), fork},
                          std::vector<float>{.075F * h + .02F, .05F * h + .012F, .04F * h + .01F},
                          9);
        const int n = 8;
        for (int i = 0; i < n; ++i) {
            const float a = static_cast<float>(i) * 2.4F + r(-.3F, .3F),
                        d = h * (i == 0 ? 0.F : r(.2F, .38F));
            const V c = fork + lift(polar(a, d), h * r(.16F, .34F) + (i == 0 ? h * .16F : 0));
            m.use(bark_).tube(std::vector<V>{fork, mix(fork, c, .6F) + V{0, 0, .03F}, c},
                              std::vector<float>{.025F * h + .005F, .015F * h + .004F, .008F}, 6);
            cloud(c, h * r(.2F, .29F), .72F, pink[static_cast<std::size_t>(kind)], .55F);
        }
        kept.push_back({p, h * .3F});
    };
    const auto cloud_pine = [&](P2 p, float h) {
        const V foot = lift(p, ground.at(p) - .03F);
        std::vector<V> stem;
        std::vector<float> size;
        const float a = r(0, 6.3F);
        for (int i = 0; i <= 8; ++i) {
            const float x = static_cast<float>(i) / 8;
            stem.push_back(foot + lift(polar(a + 3 * x, h * .14F * std::sin(x * 5)), h * .85F * x)),
                size.push_back(h * mix(.055F, .018F, x));
        }
        m.use(bark_).tube(stem, size, 8);
        for (int i = 2; i <= 8; ++i) {
            const V from = stem[static_cast<std::size_t>(i)],
                    c = from +
                        lift(polar(a + 2.3F * static_cast<float>(i), i == 8 ? 0.F : h * .26F),
                             h * .03F);
            if (i < 8) m.use(bark_).rod(from, c, h * .016F, 6);
            cloud(c + V{0, 0, h * .03F}, h * mix(.24F, .17F, static_cast<float>(i) / 8), .42F,
                  needles, .3F);
        }
        kept.push_back({p, h * .28F});
    };
    const auto grove = [&](P2 q) {
        return std::hypot((q.x + 5.95F) / 1.7F, (q.y - 1.9F) / 1.1F);
    }; // bamboo in the left petal
    cherry(uv(.95F, .2F), .75F), cherry(uv(-1.F, .75F), .7F);
    scatter(
        r, 4000, {-13, -13}, {13, 13}, .62F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 11.6F && q.y > -10.2F && q.y < 10.8F && pond(q) > .3F &&
                   grove(q) > 1.1F && free_at(p, .32F) && ground.room(p) > .42F;
        },
        [&](P2 p) {
            const float room = ground.room(p) - .04F, h = std::min(room, r(.7F, 1.15F));
            if (r.chance(.2F))
                cloud_pine(p, std::min(h, .85F));
            else
                cherry(p, h);
        });
    const int cane = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x8fb84a), rgb(0x5f8f34), noise(h.p.x * 9, h.p.y * 9, 33)) *
                  (to_line(h.p.z, .13F) < .008F ? 1.4F : 1.F),
        l.shine = .4F;
    }),
              cane_leaf = s.add(leaves(rgb(0x8ab84a), rgb(0x5a8a30), .3F));
    scatter(
        r, 9000, {-13, -13}, {13, 13}, .13F,
        [&](P2 p) { return grove(to_uv(p)) < 1.F && free_at(p, .12F) && ground.room(p) > .4F; },
        [&](P2 p) {
            const float h = std::min(ground.room(p) - .02F, r(.75F, 1.2F));
            const V foot = lift(p, ground.at(p) - .02F),
                    top = foot + lift(polar(r(0, 6.3F), h * .1F), h);
            m.use(cane).rod(foot, top, .017F, 7);
            for (int i = 0; i < 26; ++i) {
                const V c =
                    mix(foot, top, r(.45F, 1.F)) + lift(polar(r(0, 6.3F), r(.03F, .12F)), 0);
                const P2 d = polar(r(0, 6.3F));
                const V tip = c + lift(d * .09F, -.035F), side = lift(P2{-d.y, d.x} * .011F, 0);
                m.use(cane_leaf).flat({c, mix(c, tip, .4F) + side, tip, mix(c, tip, .4F) - side});
            }
        });
    // Azaleas clipped into cushions, lanterns, visitors in bright clothes, and blossom in the air.
    const std::array<int, 3> cushion{needles, petals(rgb(0xe8407a), rgb(0xb02a5a)), needles};
    scatter(
        r, 9000, {-13, -13}, {13, 13}, .34F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 12.F && q.y > -10.6F && q.y < 9.5F && pond(q) > .22F &&
                   grove(q) > 1.05F && free_at(p, .15F) && ground.room(p) > .1F &&
                   fbm(p.x * .9F, p.y * .9F, 4, 34) > .47F;
        },
        [&](P2 p) {
            const float k = std::min(r(.09F, .17F), ground.room(p) * .9F);
            cloud(lift(p, ground.at(p) + k * .25F), k, .72F,
                  cushion[static_cast<std::size_t>(r.pick(3))], .12F),
                kept.push_back({p, k});
        });
    for (const auto &[degrees, reach] : {std::pair{65.F, 5.6F},
                                         {115.F, 5.6F},
                                         {250.F, 5.2F},
                                         {290.F, 5.2F},
                                         {330.F, 6.F},
                                         {210.F, 6.F},
                                         {36.F, 5.6F},
                                         {145.F, 5.6F},
                                         {90.F, 4.3F},
                                         {270.F, 8.4F},
                                         {240.F, 8.9F},
                                         {300.F, 8.9F}})
        if (const P2 p = spot(degrees, reach); ground.gap(p) > .2F && ground.room(p) > .3F)
            lantern(p, std::min(.85F, (ground.room(p)) / .66F));
    const Folk crowd = folk(w);
    const int parasol = s.add(plain(rgb(0xe8483a))), parasol2 = s.add(plain(rgb(0xf4ecd8)));
    scatter(
        r, 5000, {-12, -12}, {12, 12}, .3F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 11 && q.y > -9.4F && q.y < 8.9F && pond(q) > .25F &&
                   in_sand(q) > 1.15F && free_at(p, .12F) && ground.gap(p) < .9F &&
                   ground.room(p) > .3F && r.chance(.55F);
        },
        [&](P2 p) {
            const Frame f = place(lift(p, ground.at(p)), r(0, 6.3F));
            person(m, f, crowd, r);
            if (r.chance(.35F)) {
                m.use(r.chance(.5F) ? parasol : parasol2)
                    .lathe(f, {{.12F, .27F}, {.05F, .31F}, {0, .32F}}, 14),
                    m.use(wood).rod(f.at({0, 0, .14F}), f.at({0, 0, .31F}), .005F, 5);
            }
            kept.push_back({p, .08F});
        });
    const int flying = s.add(
        [](const Hit &, Look &l) { l.color = rgb(0xfcccd9), l.through = V{.2F, .13F, .15F}; });
    for (int i = 0; i < 2600; ++i) {
        const P2 p = uv(r(-11.5F, 11.5F), r(-9.5F, 9.5F));
        const Frame f = place(lift(p, ground.quick(p) + r(.05F, .7F)), r(0, 6.3F));
        const V a = unit(V{r(-1, 1), r(-1, 1), r(-1, 1)}) * .017F,
                b = unit(cross(a, V{r(-1, 1), r(-1, 1), r(-1, 1)})) * .012F;
        m.use(flying).flat({f.o - a, f.o - b, f.o + a, f.o + b}),
            m.flat({f.o + b, f.o + a, f.o - b, f.o - a});
    }
    start_gantry(w, {.post = red, .board = black, .checks = checker(w), .lamp = black});
    mark(w, road, black,
         {.paint = rgb(0xf4ece0), .board = rgb(0xf2e9dc), .stripes = rgb(0xb3281e), .edges = true});
    start_marks(w, plaster, checker(w));
    paint_records(w);
}

const Register add{{3, "sakura", "Sakura Garden", "Five gardens in blossom",
                    "Seen from above the road is a cherry blossom. Every petal holds another "
                    "garden: torii, raked sand, bamboo, a tea house and a pond with koi.",
                    2, "flowing bends left and right, one gentle climb, two laps", layout, dress}};

} // namespace
} // namespace studio
