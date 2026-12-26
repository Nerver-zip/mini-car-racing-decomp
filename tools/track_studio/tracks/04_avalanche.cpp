#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// Down from the summit over a viaduct that winds once round and passes below
// itself, across the gap an avalanche has torn, and over a lake to the village.
void layout(Work &w) {
    Track &t = w.track;
    t.theme = 3, t.extent = 15, w.margin_y = 430;
    std::vector<Knot> k;
    const auto put = [&](float u, float v, float z, float width = 1.12F) {
        k.push_back(at_uv(u, v, z, width));
    };
    const auto bend = [&](P2 c, P2 size, float from, float to, float z0, float z1, int n = 5) {
        for (int i = 0; i <= n; ++i) {
            const float x = static_cast<float>(i) / static_cast<float>(n),
                        a = mix(from, to, x) * pi / 180;
            put(c.x + size.x * std::cos(a), c.y + size.y * std::sin(a), mix(z0, z1, x));
        }
    };
    put(-10.F, 7.2F, 2.95F), put(-8.F, 7.2F, 2.95F), put(-5.F, 7.3F, 2.92F), put(-2.F, 7.3F, 2.86F);
    bend({.8F, 5.F}, {2.5F, 2.2F}, 90, 0, 2.76F, 2.56F, 4);
    put(3.3F, 3.4F, 2.42F);
    bend({6.2F, 1.4F}, {2.9F, 2.7F}, 180, 450, 2.32F, 1.58F, 14);
    put(4.4F, 4.1F, 1.53F), put(2.4F, 4.1F, 1.44F), put(.6F, 4.1F, 1.34F), put(-.4F, 4.1F, 1.3F),
        put(-1.05F, 4.1F, 1.41F), put(-1.9F, 4.1F, 1.12F, 1.18F), put(-3.3F, 4.1F, .98F, 1.18F),
        put(-5.F, 4.05F, .9F);
    bend({-7.2F, .3F}, {3.1F, 3.6F}, 85, 265, .84F, .12F, 9);
    put(-5.F, -3.4F, .06F), put(-2.4F, -3.7F, .03F), put(.4F, -4.3F, .03F), put(3.F, -4.4F, .04F),
        put(6.F, -4.1F, .08F), put(8.6F, -4.F, .1F), put(10.8F, -4.F, .1F);
    auto &road = t.road("pass", Path::smooth(k, false, .35F));
    const auto find = [&](float u, float v, float z) {
        float best = 1e9F, found = 0;
        for (float a = 0; a < road.path.length(); a += .02F)
            if (const float d = length(road.path.at(a).p - lift(uv(u, v), z)); d < best)
                best = d, found = a;
        return found;
    };
    road.gap.set(find(-1.08F, 4.1F, 1.41F), find(-1.86F, 4.1F, 1.13F), 1);
    const float over = find(3.3F, 4.1F, 2.47F), under = find(3.3F, 4.1F, 1.49F);
    road.level.set(over - 1.4F, over + 1.4F, 1);
    road.surface.set(find(-4.6F, -3.4F, .05F), find(3.6F, -4.4F, .05F),
                     static_cast<float>(surface_ice));
    t.no_lines = {{over - 1.2F, over + 1.2F, 0, 0},
                  {under - 1.2F, under + 1.2F, 0, 0},
                  {find(.2F, 4.1F, 1.32F), find(-3.6F, 4.1F, .97F), 0, 0}};
    t.start = find(-8.7F, 7.2F, 2.95F), t.finish = find(8.7F, -4.F, .1F);
    t.checkpoints = {find(-2.F, 7.3F, 2.86F), find(6.2F, -1.3F, 2.08F), find(6.2F, 4.1F, 1.58F),
                     find(-4.F, 4.1F, .95F),  find(-10.3F, .3F, .5F),   find(-1.F, -4.F, .03F),
                     find(5.F, -4.2F, .07F)};
    t.boosters(road, find(-5.F, 7.3F, 2.92F), 0, 2), t.boosters(road, find(1.F, 4.1F, 1.36F), 0, 2);
    t.fall = [](P2) { return -.6F; };
}

// Arches of stone below a road, on piers that stand on the ground but never on
// a road that passes below.
void viaduct(Mesh &m, const Road &road, float from, float to,
             const std::function<float(P2)> &ground, const std::function<bool(P2, float)> &free,
             int stone, int trim) {
    std::vector<float> piers;
    const int n = std::max(2, static_cast<int>((to - from) / .86F));
    for (int i = 0; i <= n; ++i) {
        const float s = mix(from, to, static_cast<float>(i) / static_cast<float>(n));
        if (i == 0 || i == n || free(flat(road.path.at(s).p), road.path.at(s).p.z))
            piers.push_back(s);
    }
    constexpr float out = .07F, half_pier = .1F;
    for (std::size_t i = 0; i < piers.size(); ++i) {
        const auto p = road.path.at(piers[i]);
        const float low = ground(flat(p.p)) - .1F, wide = p.width / 2 + out, spring = p.p.z - .5F;
        if (spring > low) {
            const Frame f = place(lift(flat(p.p), 0), p.yaw());
            m.use(stone).box(f, {-half_pier, -wide, low}, {half_pier, wide, p.p.z - .1F}),
                m.box(f, {-half_pier - .035F, -wide - .035F, low},
                      {half_pier + .035F, wide + .035F, low + .24F}),
                m.use(trim).box(f, {-half_pier - .025F, -wide - .025F, spring - .03F},
                                {half_pier + .025F, wide + .025F, spring + .015F});
        }
        if (i + 1 == piers.size()) break;
        const float a = piers[i] + half_pier, b = piers[i + 1] - half_pier;
        constexpr int parts = 14;
        std::array<V, 4> last{};
        for (int j = 0; j <= parts; ++j) {
            const float x = static_cast<float>(j) / parts, c = 2 * x - 1;
            const auto q = road.path.at(mix(a, b, x));
            const float h = q.width / 2 + out,
                        under = -.13F - .37F * (1 - std::sqrt(std::max(0.F, 1 - c * c)));
            const std::array<V, 4> now{q.beside(-h, -.02F), q.beside(-h, under), q.beside(h, under),
                                       q.beside(h, -.02F)};
            if (j)
                for (std::size_t e = 0; e < 3; ++e) {
                    m.use(stone).flat({last[e], now[e], now[e + 1], last[e + 1]}),
                        m.flat({last[e + 1], now[e + 1], now[e], last[e]});
                }
            last = now;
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
    const auto find = [&](float u, float v, float z) {
        float best = 1e9F, found = 0;
        for (float a = 0; a < path.length(); a += .02F)
            if (const float d = length(path.at(a).p - lift(uv(u, v), z)); d < best)
                best = d, found = a;
        return found;
    };
    sun(s, 18, 27, {2.15F, 1.32F, .74F}, rgb(0x4a68ac), rgb(0x75759c),
        .03F); // the last sun, blue in the shade
    s.saturation = 1.1F, s.bloom = .2F, s.bloom_from = 1.1F;
    const float onto = find(1.9F, 6.9F, 2.7F), off = find(1.6F, 4.1F, 1.4F),
                take = find(-1.08F, 4.1F, 1.41F), land_ = find(-1.86F, 4.1F, 1.13F),
                ice0 = find(-4.6F, -3.4F, .05F), ice1 = find(3.6F, -4.4F, .05F);

    // ---- the mountain
    const auto lake = [](P2 p) {
        const P2 q = to_uv(p) - P2{-.6F, -4.F};
        return std::hypot(q.x / 4.9F, q.y / 1.75F) - 1 + .07F * std::sin(q.x * 2.1F + q.y);
    };
    Land snow(
        t,
        [lake](P2 p) {
            const P2 q = to_uv(p);
            const float n = fbm(p.x * .55F, p.y * .55F, 4, 2) - .5F;
            const float ridge = 6.05F + .5F * (fbm(q.x * .6F, 1.F, 3, 3) - .5F);
            float z = mix(.32F, 1.F, smooth(-2.5F, 4.4F, q.y)) + .25F * n; // the valley
            z = mix(z, 2.86F,
                    smooth(4.75F, ridge + .3F, q.y) *
                        smooth(4.4F, 1.6F, q.x)); // the shoulder with the first road
            z += (1.9F * (fbm(q.x * .42F + 3, q.y * .42F, 4, 4) - .2F) + .5F) *
                 smooth(8.F, 10.5F, q.y); // peaks
            z += 1.5F * smooth(9.8F, 13.5F, q.x + .4F * q.y) +
                 .9F * smooth(-11.6F, -14.F, q.x); // sides of the valley
            z -= .62F * std::exp(-std::pow((q.x + 1.47F + .12F * std::sin(q.y * 2)) / .52F, 2.F)) *
                 smooth(-.6F, 2.5F, q.y) * smooth(6.6F, 6.F, q.y); // the avalanche's track
            z = mix(z, .1F, smooth(1.F, -2.6F, q.y)) + .05F * n;
            return mix(-.06F, z, smooth(-.02F, .12F, lake(p)));
        },
        .12F, .75F);
    snow.skip("pass", onto, off).skip("pass", take - .12F, land_ + .12F);
    const int white_ = s.add([](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float n = fbm(p.x * .8F, p.y * .8F, 5, 11), fine = fbm(p.x * 13, p.y * 13, 4, 12),
                    steep = h.n.z + .16F * (fbm(h.p.x * 3, h.p.y * 3 + h.p.z * 2, 5, 13) - .5F);
        V c = mix(rgb(0xeef1fa), rgb(0xdde4f2), n) * (.95F + .08F * fine);
        const P2 q = to_uv(p);
        const float layers = fbm(q.x * 1.3F, h.p.z * 7 + .3F * q.x, 5, 14),
                    blocks = std::abs(fbm(q.x * 3.4F, h.p.z * 2.2F, 5, 18) - .5F),
                    ledge = smooth(.52F, .62F, fbm(q.x * 1.6F + 5, h.p.z * 5.5F, 5, 19));
        const V bare = mix(rgb(0x9a8478), rgb(0x4d4450), smooth(.3F, .7F, layers)) *
                       (.55F + .5F * smooth(.0F, .03F, blocks));
        c = mix(c, mix(bare, c, .9F * ledge), smooth(.66F, .57F, steep));
        l.color = c, l.shine = .25F, l.shine_size = 16;
        if (hash(static_cast<int>(std::floor(p.x * 90)), static_cast<int>(std::floor(p.y * 90)),
                 15) > .996F)
            l.glow = V{.5F, .45F, .4F}; // glitter
        bump(l, h.p, .02F, .035F, [](V q) {
            return fbm(q.x * 2.2F + q.z, q.y * 2.2F, 5, 16) +
                   .25F * fbm(q.x * 9, q.y * 9 + q.z, 3, 17);
        });
    });
    const int ice = s.add([lake](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float n = fbm(p.x * 1.1F, p.y * 1.1F, 5, 21),
                    crack = std::abs(fbm(p.x * .9F + 4, p.y * .9F, 5, 22) - .5F),
                    hair = std::abs(fbm(p.x * 2.6F, p.y * 2.6F + 7, 5, 23) - .5F);
        V c = mix(rgb(0x4f9cc4), rgb(0x2f6f9e), n);
        c = mix(c, rgb(0xd8f0fa),
                .85F * smooth(.009F, .001F, crack) + .4F * smooth(.006F, .0F, hair));
        c = mix(c, rgb(0xe6edf8),
                .9F * smooth(.55F, .66F, fbm(p.x * .8F + 9, p.y * .8F, 5, 24)) *
                    smooth(-.6F, -.1F, lake(p)));
        l.color = c, l.mirror = .16F, l.shine = .9F, l.shine_size = 70;
    });
    snow.lay(m, white_, {-19, -19}, {19, 19}, .07F, [lake](P2 p) {
        const P2 q = to_uv(p);
        return std::abs(q.x) < 17 && q.y > -10 && q.y < 15 && lake(p) > -.05F;
    });
    snow.lay(m, ice, {-8, -10}, {8, 6}, .1F, [lake](P2 p) { return lake(p) < .0F; });

    // ---- roads
    const auto wheels = [](const Hit &h) {
        return smooth(.1F, .02F, std::abs(std::abs(h.t.y + .06F * std::sin(h.t.x * .7F)) - .15F));
    };
    const int tar = s.add([wheels](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float n = fbm(p.x * 1.3F, p.y * 1.3F, 5, 31), fine = noise(p.x * 50, p.y * 50, 32),
                    side = std::abs(h.t.y), half = h.t.z / 2;
        V c = mix(rgb(0x565a68), rgb(0x434754), n) * (.86F + .28F * fine);
        const float drift =
            smooth(half - .3F, half - .02F,
                   side + .34F * (fbm(p.x * 2.4F, p.y * 2.4F, 5, 33) - .5F)) +
            .5F * smooth(.6F, .76F, fbm(p.x * 1.7F, p.y * 1.7F, 5, 34)) * (1 - .9F * wheels(h));
        if (side < .018F && fract(h.t.x / .5F) < .5F) c = rgb(0xe6b03a) * .9F;
        l.color = mix(c, rgb(0xe4e9f5), std::min(1.F, drift)), l.shine = .5F, l.shine_size = 30,
        l.mirror = .03F * (1 - std::min(1.F, drift));
    });
    const int slide = s.add([wheels](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float n = fbm(p.x * 1.1F, p.y * 1.1F, 5, 21),
                    crack = std::abs(fbm(p.x * .9F + 4, p.y * .9F, 5, 22) - .5F),
                    scratch = noise(h.t.x * 1.2F, h.t.y * 45, 35);
        V c = mix(rgb(0x6fbcdf), rgb(0x3f8ab8), n);
        c = mix(c, rgb(0xe0f4fc),
                .9F * smooth(.009F, .001F, crack) + .4F * wheels(h) * smooth(.5F, .8F, scratch));
        l.color = c, l.mirror = .13F, l.rough = .05F, l.shine = 1.F, l.shine_size = 80;
    });
    pave(m, road, tar, {.from = 0, .to = onto, .lift = .003F}),
        pave(m, road, tar, {.from = onto, .to = off, .thick = .06F}),
        pave(m, road, tar, {.from = off, .to = take, .lift = .003F, .thick = .05F}),
        pave(m, road, tar, {.from = land_, .to = ice0, .lift = .003F, .thick = .05F}),
        pave(m, road, slide, {.from = ice0, .to = ice1, .lift = .002F}),
        pave(m, road, tar, {.from = ice1, .to = path.length(), .lift = .003F});

    const int stone = s.add([](const Hit &h, Look &l) {
        const float z = h.p.z / .075F, row = std::floor(z), a = h.p.x * .9F + h.p.y * .35F,
                    along = a / .17F + .5F * std::fmod(row, 2.F);
        const float gap = std::min(to_line(z, 1.F) * .075F, to_line(along, 1.F) * .17F);
        l.color = mix(rgb(0xb79f8a), rgb(0x8d7c74),
                      hash(static_cast<int>(std::floor(along)), static_cast<int>(row), 41)) *
                  (.82F + .26F * fbm(h.p * 12.F, 3, 42)) * (gap < .006F ? .62F : 1.F);
        l.color = mix(l.color, rgb(0xeaeef8), smooth(.6F, .85F, h.n.z));
    }),
              trim = s.add(plain(rgb(0xc7b4a0), .12F)), bank = s.add([](const Hit &h, Look &l) {
                  l.color = rgb(0xeef1fa) * (.93F + .1F * fbm(h.p * 9.F, 3, 43)),
                  l.through = V{.05F, .07F, .1F};
                  bump(l, h.p, .02F, .05F, [](V q) { return fbm(q * 7.F, 4, 44); });
              }),
              red = s.add(gloss(rgb(0xd0382a), .04F, .5F)),
              wood = s.add(planks(rgb(0x8a5a38), .07F, .9F)),
              dark = s.add(plain(rgb(0x3a3036), .15F)),
              iron = s.add(metal(rgb(0x9aa2ae), .15F, .25F)),
              glow = s.add(glowing(V{1.F, .66F, .26F}, 1.25F));
    const auto free_of_road = [&](P2 p, float z) {
        const float want = z - .9F;
        const auto n = path.nearest(p, 6.F, &want);
        return std::abs(n.z) > .35F || n.distance > n.width / 2 + .2F ||
               std::abs(n.z + want - z) < .3F;
    };
    viaduct(
        m, road, onto + .1F, off - .1F, [&](P2 p) { return snow.at(p); }, free_of_road, stone,
        trim);
    for (const auto &wall : t.walls)
        for (const auto &[kind, line] : split(beside(wall, .05F), [&](P2 p) {
                 float z = 0;
                 for (const auto &q : wall.points)
                     if (std::hypot(q.x - p.x, q.y - p.y) < .13F) {
                         z = q.z;
                         break;
                     }
                 const auto n = path.nearest(p, 3.F, &z);
                 const P2 away = flat(path.at(n.s).p) - p;
                 // Low between road and viewer, or it would hide a car.
                 if (n.s > onto && n.s < off) return away.y - away.x > .2F ? 3 : 1;
                 return n.s > ice0 && n.s < ice1 ? 2 : 0;
             })) {
            if (line.points.size() < 2) continue;
            if (kind == 1 || kind == 3) {
                const float top = kind == 3 ? .045F : .1F;
                sweep(m.use(stone), line,
                      {{-.045F, -.08F}, {-.045F, top}, {.045F, top}, {.045F, -.08F}}, false),
                    sweep(m.use(bank), line,
                          {{-.05F, top}, {-.03F, top + .035F}, {.03F, top + .035F}, {.05F, top}},
                          true);
                continue;
            }
            if (kind == 0)
                sweep(m.use(bank), line,
                      {{-.05F, -.03F}, {-.035F, .06F}, {.015F, .09F}, {.08F, .06F}, {.14F, -.04F}},
                      true);
            else
                every(line, .16F, [&](const Frame &f, int) {
                    m.use(bank).blob(place(f.o + V{0, 0, .01F}).sized(V{.085F, .07F, .06F}), 1.F, 9,
                                     [](V d) { return .5F * (fbm(d * 1.7F, 3, 45) - .5F); });
                });
            every(line, 1.F, [&](const Frame &f, int i) {
                m.use(i % 2 ? red : white_).cylinder(f, .014F, .3F, 8),
                    m.use(red).cylinder(f.moved({0, 0, .2F}), .016F, .06F, 8);
            });
        }

    // ---- what the avalanche left: blocks of snow and broken trees
    const int bark_ = s.add(bark(rgb(0x5a4336))), needles = s.add([](const Hit &h, Look &l) {
        l.color = mix(mix(rgb(0x2c5a48), rgb(0x1f4038), noise(h.p * 6.F, 51)), rgb(0xe9eef9),
                      .92F * smooth(.5F, .72F, h.n.z + .6F * (noise(h.p * 22.F, 52) - .5F)));
    });
    const auto lump = [&](V c, float k) {
        const int seed = r.pick(999);
        m.use(bank).blob(place(c, r(0, 6.3F)).sized(V{k, k * r(.7F, 1.1F), k * r(.6F, .9F)}), 1.F,
                         10, [seed](V d) { return .75F * (fbm(d * 1.5F, 3, seed) - .5F); });
    };
    for (int i = 0; i < 620; ++i) {
        const float v = r(-1.7F, 5.2F), spread = mix(1.9F, .42F, smooth(-1.6F, 3.4F, v));
        const P2 p = uv(-1.47F + spread * r(-1, 1) * r(.3F, 1), v);
        const float k = r(.04F, .15F) * mix(1.25F, .75F, smooth(-1.F, 4.F, v));
        if (snow.gap(p) < k + .1F || snow.room(p) < k * .9F || lake(p) < .05F) continue;
        lump(lift(p, snow.at(p) + k * .25F), k);
        if (i % 17 == 0)
            m.use(bark_).rod(snow.frame(p).at({0, 0, 0}),
                             snow.frame(p, r(0, 6)).at({.32F, 0, .16F}), .022F, 7);
    }
    // ---- woods, rocks
    std::vector<P2> kept;
    const auto clear = [&](P2 p, float need) {
        if (snow.gap(p) < need || lake(p) < .06F) return false;
        for (const P2 &q : kept)
            if (length(p - q) < need + .42F) return false;
        if (const P2 q = to_uv(p); std::abs(q.x + 1.47F) < mix(2.F, .8F, smooth(-1.6F, 3.F, q.y)) &&
                                   q.y > -2 && q.y < 6.2F)
            return false;
        return free_of_road(p, snow.at(p) + .9F);
    };
    const auto house_at = [&](P2 p, float yaw, V size, int wall) {
        kept.push_back(p), kept.push_back(p + polar(yaw, size.x * .4F)),
            kept.push_back(p - polar(yaw, size.x * .4F));
        const Frame f = snow.frame(p, yaw, 1, .03F);
        house(m, f, size, wall, bank, glow, dark, .5F, .09F);
        s.lights.push_back(
            {f.at({0, -size.y * .8F, size.z * .5F}), V{1.F, .62F, .25F} * .22F, 1.3F, .1F});
        m.use(stone).box(f, {size.x * .2F, -.05F, size.z},
                         {size.x * .2F + .1F, .05F, size.z + size.y * .5F}),
            m.use(bank).box(f, {size.x * .2F - .012F, -.06F, size.z + size.y * .5F},
                            {size.x * .2F + .112F, .06F, size.z + size.y * .5F + .03F});
    };
    const int plaster = s.add(plain(rgb(0xe8d9c2), .1F)), ochre = s.add(plain(rgb(0xcf8f5a), .1F)),
              rose = s.add(plain(rgb(0xc87868), .1F));
    // The village beside the lake, with a church.
    {
        const std::array<std::tuple<float, float, float, int>, 9> homes{{{4.9F, -2.1F, .1F, 0},
                                                                         {6.F, -1.9F, -.15F, 1},
                                                                         {9.F, -2.3F, .05F, 2},
                                                                         {10.4F, -1.7F, .2F, 0},
                                                                         {11.8F, -2.6F, -.1F, 1},
                                                                         {12.6F, -4.2F, 1.5F, 2},
                                                                         {7.F, -6.3F, .1F, 1},
                                                                         {9.F, -6.F, -.1F, 0},
                                                                         {10.8F, -6.4F, .12F, 2}}};
        for (const auto &[u, v, yaw, c] : homes)
            if (snow.gap(uv(u, v)) > .45F)
                house_at(
                    uv(u, v), uv_yaw + yaw, {.86F, .56F, .4F},
                    std::array{wood, plaster, c == 2 ? ochre : rose}[static_cast<std::size_t>(c)]);
        const P2 c = uv(7.5F, -2.15F);
        kept.push_back(c), kept.push_back(c + uv(-.5F, 0)), kept.push_back(c + uv(.4F, 0));
        const Frame f = snow.frame(c, uv_yaw, 1, .02F);
        house(m, f.moved({.25F, 0, 0}), {.8F, .44F, .42F}, plaster, bank, glow, dark, .7F, .05F),
            m.use(plaster).box(f, {-.42F, -.16F, 0}, {-.1F, .16F, .82F}),
            m.use(dark).lathe(Frame{f.at({-.26F, 0, .82F}), f.x, f.y, f.z}.turned(pi / 4),
                              {{.26F, 0}, {.06F, .35F}, {0, .62F}}, 4, false),
            m.use(glow).box(f, {-.31F, -.165F, .58F}, {-.21F, -.155F, .7F}),
            m.box(f, {-.3F, -.165F, .3F}, {-.22F, -.155F, .42F});
        const Frame g = snow.frame(uv(4.1F, -3.2F), uv_yaw);
        kept.push_back(flat(g.o)), kept.push_back(uv(4.1F, -3.8F));
        m.use(dark).box(g, {-.3F, -.012F, 0}, {-.27F, .012F, .34F}),
            m.box(g, {.27F, -.012F, 0}, {.3F, .012F, .34F}),
            m.use(red).box(g, {-.42F, -.02F, .14F}, {.42F, .0F, .34F}),
            letters(m, facing(g.at({0, -.022F, .18F}), uv_yaw + pi / 2), "TINYTAL", .12F, white_),
            m.use(bank).box(g, {-.43F, -.03F, .34F}, {.43F, .015F, .365F});
    }
    // The summit station and the cable down to the village.
    {
        const P2 c = uv(-6.9F, 8.45F);
        kept.push_back(c), kept.push_back(uv(-7.6F, 8.4F)), kept.push_back(uv(-6.2F, 8.4F));
        const Frame f = snow.frame(c, uv_yaw, 1, .04F);
        m.use(stone).box(f, {-.95F, -.45F, -.3F}, {.95F, .45F, .24F}),
            m.use(wood).box(f, {-.9F, -.42F, .24F}, {.9F, .42F, .62F}), m.use(glow);
        for (float x = -.78F; x < .8F; x += .26F)
            m.box(f, {x, -.43F, .34F}, {x + .16F, -.415F, .5F});
        m.use(bank).prism(Frame{f.at({0, .5F, .62F}), f.x, {0, 0, 1}, f.y * -1.F},
                          {{-1.F, 0}, {1.F, 0}, {.9F, .16F}, {-.9F, .16F}}, 1.02F),
            m.use(dark).box(f, {-1.F, -.5F, .6F}, {1.F, .5F, .64F}),
            letters(m, facing(f.at({0, -.46F, .06F}), uv_yaw + pi / 2), "SUMMIT 2950", .13F,
                    white_);
        s.lights.push_back({f.at({0, -.9F, .4F}), V{1.F, .7F, .35F} * .6F, 2.F, .1F});
        const V top = f.at({.95F, .1F, .5F}), bottom = snow.frame(uv(11.F, -.6F)).at({0, 0, 1.1F}),
                side = f.y * .09F;
        const auto rope = [&](float x) {
            V p = mix(top, bottom, x);
            p.z -= .7F * 4 * x * (1 - x) * .55F;
            return p;
        };
        for (const float d : {-1.F, 1.F}) {
            std::vector<V> line;
            for (int i = 0; i <= 40; ++i)
                line.push_back(rope(static_cast<float>(i) / 40) + side * d);
            m.use(dark).tube(line, .007F, 5);
        }
        for (const auto &[x, d] :
             {std::pair{.13F, 1.F}, std::pair{.52F, -1.F}, std::pair{.83F, 1.F}}) {
            const V p = rope(x) + side * d;
            const Frame g = place(p, uv_yaw - .5F);
            m.use(dark).box(g, {-.012F, -.012F, -.2F}, {.012F, .012F, .02F}),
                m.use(red).box(g, {-.17F, -.1F, -.42F}, {.17F, .1F, -.2F}),
                m.use(glow).box(g, {-.14F, -.104F, -.33F}, {.14F, .104F, -.24F}),
                m.use(white_).box(g, {-.18F, -.11F, -.2F}, {.18F, .11F, -.18F});
        }
        const Frame g = snow.frame(uv(11.F, -.6F), uv_yaw);
        m.use(iron).box(g, {-.05F, -.05F, 0}, {.05F, .05F, 1.12F}),
            m.box(g, {-.05F, -.2F, 1.05F}, {.05F, .2F, 1.12F});
    }
    const Folk people = folk(w);
    scatter(
        r, 26000, {-16, -16}, {16, 16}, .34F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 14 && q.y > -8.6F && q.y < 12 && clear(p, .26F) &&
                   snow.normal(p).z > .6F &&
                   fbm(p.x * .5F, p.y * .5F, 4, 61) + .12F * r(-1, 1) > (q.y > 6 ? .5F : .4F) &&
                   snow.room(p) > .34F;
        },
        [&](P2 p) {
            pine(m, snow.frame(p, r(0, 6), 1, .03F), bark_, needles,
                 std::min({snow.room(p), r(.5F, 1.05F)}), r, 6);
        });
    scatter(
        r, 5000, {-16, -16}, {16, 16}, .7F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 14 && std::abs(q.y) < 9 && clear(p, .2F) &&
                   snow.room(p) > .22F && fbm(p.x * .5F, p.y * .5F, 4, 61) < .47F;
        },
        [&](P2 p) {
            const Frame f = snow.frame(p, r(0, 6.3F));
            switch (r.pick(5)) {
            case 0:
                boulder(m.use(stone), f.at({0, 0, .02F}),
                        {r(.1F, .2F), r(.08F, .15F), r(.07F, .13F)}, r);
                break;
            case 1: { // a snowman
                m.use(bank).ball(f.moved({0, 0, .05F}), .07F, 12),
                    m.ball(f.moved({0, 0, .14F}), .05F, 12),
                    m.ball(f.moved({0, 0, .205F}), .035F, 12),
                    m.use(dark).cylinder(f.moved({0, 0, .232F}), .034F, .006F, 12),
                    m.cylinder(f.moved({0, 0, .236F}), .022F, .035F, 12),
                    m.use(red).rod(f.at({.03F, 0, .205F}), f.at({.075F, 0, .2F}), .006F, 5);
            } break;
            default: { // skiers
                const Frame g = snow.frame(p, uv_yaw - pi / 2 + r(-.6F, .6F));
                person(m, g.moved({0, 0, .008F}), people, r, false);
                for (const float y : {-.022F, .022F})
                    m.use(red).box(g, {-.12F, y - .008F, 0}, {.13F, y + .008F, .008F});
                for (const float y : {-.06F, .06F})
                    m.use(dark).rod(g.at({.03F, y, .09F}), g.at({-.02F, y * 1.3F, 0}), .003F, 4);
            }
            }
        });
    chevrons(m, road, find(-10.3F, .6F, .52F), 1, red, .12F);
    s.air = [](V p, V c) {
        const P2 q = to_uv(flat(p));
        c = mix(c, V{.52F, .56F, .78F},
                .3F * smooth(3.F, -.2F, p.z) * smooth(2.F, 6.F, q.y) +
                    .3F * smooth(8.F, 13.F, q.y));
        const float dust =
            smooth(.42F, .7F, fbm(q.x * 1.4F + q.y * .3F, q.y * 1.F + p.z * 2, 5, 71)) *
            std::exp(-std::pow((q.x + 1.4F) / 1.F, 2.F)) * smooth(.4F, 3.F, q.y) *
            smooth(6.6F, 5.4F, q.y);
        return mix(c, V{1.F, .9F, .84F}, .45F * dust);
    };
    start_gantry(w, {.post = iron, .board = red, .checks = checker(w), .lamp = dark});
    start_marks(w, white_, checker(w)), finish_line(w, white_, checker(w));
    paint_records(w);
}

const Register add{
    {4, "avalanche", "Avalanche Alley", "Mountain in deep snow",
     "From the summit down a viaduct that winds below itself, over the gap an avalanche has torn, "
     "and across the frozen lake.",
     3, "a downhill sprint, a spiral viaduct that passes under itself, a jump, slippery ice",
     layout, dress}};

} // namespace
} // namespace studio
