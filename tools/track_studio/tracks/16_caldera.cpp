#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// A volcano in the sea, seen from the front. The road climbs its right side,
// goes round the crater on the rim, jumps the breach where the lake of lava
// pours out, and comes down beside the glowing river, which it crosses twice.
constexpr P2 mouth{0, 3.1F}; // the middle of the crater, in u and v
constexpr float lake = 1.28F;

// The lava river, from the breach to the sea.
float river(float v) { return .05F + .42F * std::sin(v * .75F + .9F) * smooth(-1.4F, -3.F, v); }
float river_width(float v) {
    return .3F + .13F * std::sin(v * 1.9F) + .5F * smooth(-7.4F, -10.5F, v);
}

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 9, t.extent = 15;
    std::vector<Knot> k;
    const auto put = [&](float u, float v, float z, float width = 1.12F) {
        k.push_back(at_uv(u, v, z, width));
    };
    const auto bend = [&](float u, float v, float radius, float from, float to, float z0, float z1,
                          float tall = 1) {
        const int n = std::max(3, static_cast<int>(std::abs(to - from) / 40));
        for (int i = 0; i <= n; ++i) {
            const float f = static_cast<float>(i) / static_cast<float>(n),
                        a = mix(from, to, f) * pi / 180;
            put(u + radius * std::cos(a), v + radius * tall * std::sin(a), mix(z0, z1, f));
        }
    };
    // Along the black beach, over the mouth of the river.
    put(-4.6F, -8.4F, .22F), put(-2.6F, -8.6F, .24F), put(-.2F, -8.7F, .3F), put(2.2F, -8.7F, .24F),
        put(4.6F, -8.6F, .22F);
    // Up the right side.
    bend(6.9F, -6.5F, 2.1F, -80, 45, .26F, .5F);
    put(8.F, -3.2F, .82F), put(7.5F, -1.3F, 1.14F), put(7.3F, .7F, 1.46F);
    // Round the crater.
    put(6.6F, 2.7F, 1.76F), put(5.4F, 4.6F, 2.F), put(3.7F, 6.3F, 2.18F), put(1.3F, 7.3F, 2.28F),
        put(-1.3F, 7.3F, 2.28F), put(-3.6F, 6.3F, 2.2F), put(-5.F, 4.4F, 2.08F),
        put(-5.2F, 2.2F, 1.98F), put(-4.2F, .4F, 1.9F);
    // The breach.
    put(-2.7F, -.55F, 1.82F), put(-1.6F, -.86F, 1.84F), put(-.35F, -1.F, 2.08F),
        put(.15F, -1.F, 1.68F), put(1.1F, -1.F, 1.62F), put(2.6F, -1.05F, 1.5F);
    // Down the front: right, then left over the river and round to the beach.
    bend(3.6F, -2.65F, 1.5F, 75, -90, 1.42F, 1.14F);
    put(1.8F, -4.4F, .98F), put(-.1F, -4.75F, .84F), put(-2.2F, -4.7F, .7F);
    bend(-4.7F, -6.5F, 1.85F, 75, 265, .52F, .24F);
    auto &road = t.road("way", Path::smooth(k, true));
    const auto at = [&](float u, float v) { return road.path.where(uv(u, v)); };
    road.gap.set(at(-.62F, -.97F), at(.42F, -1.F), 1);
    // Inside the hairpins the ground is still hot: shorter, but it burns.
    road.extra_right.set(at(2.9F, -1.2F), at(3.F, -4.1F), .5F, .9F),
        road.extra_left.set(at(-4.F, -4.75F), at(-5.F, -8.35F), .6F, .7F);
    t.start = at(-3.2F, -8.5F);
    t.checkpoints = {at(5.6F, -8.4F), at(7.4F, .1F),  at(0, 7.4F),
                     at(-4.8F, 1.2F), at(4.9F, -3.F), at(-2.4F, -4.7F)};
    t.no_lines = {{at(-3.6F, 0), at(1.4F, -1.F), 1, 0}};
    t.boosters(road, at(2.2F, -8.7F), 0, 3);
    t.fall = [](P2) { return -.8F; };
}

float lava_height(float v) { // of the river
    if (v > .2F) return lake;
    if (v > -1.F) return mix(1.2F, lake, (v + 1) / 1.2F);
    if (v > -3.F) return mix(.86F, 1.2F, smooth(-3.F, -1.F, v));
    if (v > -5.6F) return mix(.36F, .86F, (v + 5.6F) / 2.6F);
    return mix(-.14F, .36F, clamp01((v + 9.6F) / 4.F));
}

// Molten rock: dark plates that drift on a bright flood.
Paint lava(float heat, bool flows) {
    return [heat, flows](const Hit &h, Look &l) {
        const P2 q = flows ? P2{h.t.x * 1.9F, h.t.y * .8F} : to_uv(flat(h.p));
        const float bend = fbm(q.x * 1.6F, q.y * 1.1F, 3, 3) * 1.1F;
        const Cells big = cells(q.x * 2.1F + bend, q.y * 1.25F + bend, 4),
                    small = cells(q.x * 6.4F + bend * 2, q.y * 4.2F, 5);
        const float seam = (big.edge()), fine = small.edge();
        const float grain = fbm(q.x * 9, q.y * 7, 4, 6), broad = fbm(q.x * .8F, q.y * .6F, 3, 7);
        float hot = smooth(.24F, .02F, seam - .16F * (grain - .5F) - .1F * (broad - .4F)) +
                    .4F * smooth(.12F, .0F, fine) * smooth(.5F, .7F, broad);
        hot = clamp01(hot * (.7F + heat) + smooth(.62F, .8F, broad) * heat);
        const V crust = mix(rgb(0x1b1312), rgb(0x47322b), grain);
        l.color = mix(crust, rgb(0x5a1405), smooth(0, .25F, hot));
        const V fire = hot < .5F ? mix(V{.35F, .02F, .0F}, V{1.5F, .28F, .02F}, hot * 2)
                                 : mix(V{1.5F, .28F, .02F}, V{1.7F, .8F, .14F}, hot * 2 - 1);
        l.glow = fire * smooth(.04F, .3F, hot);
        bump(l, h.p, .02F, .025F, [](V a) { return fbm(a.x * 9, a.y * 9, 3, 8); });
    };
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    const auto at = [&](float u, float v) { return path.where(uv(u, v)); };
    sun(s, 40, 30, {2.2F, 1.55F, 1.05F}, rgb(0x55699a), rgb(0xc58d78), .03F);
    s.saturation = 1.1F, s.bloom = .3F, s.bloom_from = .9F;
    const float jump = at(-.62F, -.97F), land_ = at(.42F, -1.F);
    const float high_from = at(1.25F, -4.5F), high_to = at(-1.2F, -4.75F),
                low_from = at(-1.35F, -8.65F), low_to = at(1.5F, -8.7F);

    // ---- the mountain
    std::vector<V> marks;
    for (float a = 0; a < path.length(); a += .45F) marks.push_back(path.at(a).p);
    for (int i = 0; i < 26; ++i) { // the outer foot, and slopes behind
        const float a = static_cast<float>(i) / 26 * 2 * pi, u = mouth.x + 9.6F * std::cos(a),
                    v = mouth.y + 9.8F * std::sin(a);
        if (v > -3.F)
            for (int k = 0; k < 3; ++k)
                marks.push_back(lift(uv(u * (1 + .12F * static_cast<float>(k)), v),
                                     v > 6 ? -.4F : .1F - .25F * static_cast<float>(k)));
    }
    Land ground(
        t,
        [marks](P2 p) {
            float sum = 0, total = 0;
            for (const V &q : marks) {
                const P2 off = p - flat(q);
                const float d = dot(off, off) + .05F, k = 1 / (d * d);
                sum += k * q.z, total += k;
            }
            const P2 q = to_uv(p);
            float z = sum / total;
            const float rough = fbm(p.x * .9F, p.y * .9F, 5, 3) - .5F;
            // Gullies run down the flanks.
            const float round_ = std::atan2(q.y - mouth.y, q.x - mouth.x),
                        far = std::hypot((q.x - mouth.x) / 5.2F, (q.y - mouth.y) / 4.2F);
            z += rough * .42F + .1F * std::sin(round_ * 19 + rough * 5) *
                                    smooth(1.05F, 1.35F, far) * smooth(2.4F, 1.6F, far);
            // The crater: a rim of rock, then steep walls down to the lake.
            const float in = std::hypot((q.x - mouth.x) / 4.35F, (q.y - mouth.y) / 3.35F);
            if (in < 1.15F)
                z = mix(lake - .35F, z + .06F, smooth(.74F + rough * .16F, 1.1F + rough * .1F, in));
            // The bed of the river, with banks of cooled lava.
            if (q.y < .9F) {
                const float side = std::abs(q.x - river(q.y)) - river_width(q.y),
                            level = lava_height(q.y);
                const float bank = level + .1F * smooth(.02F, .16F, side) * (1 + rough) -
                                   .3F * smooth(.05F, -.12F, side);
                z = mix(bank, z, smooth(.1F, .75F, side));
            }
            // The shore.
            const float beach = std::max(std::abs(q.x) - 8.6F - rough * 1.4F, -q.y - 9.9F - rough);
            return mix(z, -.5F, smooth(-.9F, .9F, beach));
        },
        .2F, .8F);
    ground.skip("way", jump - .1F, land_ + .1F)
        .skip("way", high_from, high_to)
        .skip("way", low_from, low_to);
    const int soil = s.add([ground](const Hit &h, Look &l) {
        const P2 p = flat(h.p), q = to_uv(p);
        const float n = fbm(p.x * 1.8F, p.y * 1.8F, 5, 12), fine = fbm(p.x * 19, p.y * 19, 4, 13);
        const float layer = fbm(h.p.z * 11 + n * 3, p.x * .7F, 3, 15);
        const V ash = mix(rgb(0x4a4246), rgb(0x6f625f), n) * (.6F + .75F * fine),
                stone = mix(rgb(0x57494a), rgb(0x2a2226), layer) * (.65F + .65F * fine);
        const V rust = mix(rgb(0x7d3f2c), rgb(0x9a6a3a), fine) * (.6F + .6F * n);
        V c = mix(ash, stone, smooth(.84F, .6F, h.n.z + (fine - .5F) * .2F));
        c = mix(c, rust, .75F * smooth(.5F, .68F, fbm(p.x * .8F, p.y * .8F, 4, 16)));
        // Sulphur near the crater, green on the lower slopes, black sand by the sea.
        const float in = std::hypot((q.x - mouth.x) / 4.35F, (q.y - mouth.y) / 3.35F);
        c = mix(c, rgb(0xb59a2e) * (.6F + .6F * fine),
                .8F * smooth(.6F, .72F, fbm(p.x * 2.4F, p.y * 2.4F, 4, 17)) *
                    smooth(1.5F, 1.F, in));
        const float moss = smooth(.95F, .3F, h.p.z) * smooth(.08F, .25F, h.p.z) *
                           smooth(.44F, .58F, n + .2F * (h.n.z - .8F)) *
                           smooth(1.F, 2.6F, std::abs(q.x - river(q.y)));
        c = mix(c, mix(rgb(0x3e5a2a), rgb(0x7c8a35), fine), .85F * moss);
        c = mix(rgb(0x322c30) * (.7F + .6F * noise(p.x * 40, p.y * 40, 18)), c,
                smooth(.04F, .16F, h.p.z + (n - .5F) * .14F));
        if (h.p.z < .02F) c = c * .6F;
        l.color = c;
        // Cracks glow close to the river and inside the crater.
        const float near = std::min(q.y < .9F ? std::abs(q.x - river(q.y)) - river_width(q.y) : 9.F,
                                    in < 1 ? .1F + smooth(lake, lake + .5F, h.p.z) : 9.F);
        if (near < 1) {
            const Cells crack = cells(p.x * 5 + n * 2, p.y * 5, 19);
            const float hot =
                smooth(.09F, .0F, crack.edge()) * smooth(.75F, .05F, near + (fine - .5F) * .3F);
            l.glow = V{1.3F, .27F, .03F} * hot,
            l.color = l.color * (1 - .5F * smooth(.6F, 0, near));
        }
    });
    ground.lay(m, soil, {-19, -19}, {19, 19}, .055F, [](P2 p) {
        const P2 q = to_uv(p);
        return q.y > -13 && q.y < 17 && std::abs(q.x) < 14;
    });

    // ---- the sea, with the evening light on it
    const int sea = s.add([ground](const Hit &h, Look &l) {
        const P2 p = flat(h.p), q = to_uv(p);
        const float depth = std::abs(q.x) < 13 && std::abs(q.y) < 15 ? -ground.quick(p) : .6F,
                    swell = fbm(p.x * 1.1F + p.y * .4F, p.y * 1.3F, 4, 17);
        l.color = mix(rgb(0x2f7f86), rgb(0x12344f), smooth(.0F, .45F, depth)) * (.7F + .4F * swell);
        const float edge = depth + .05F * (fbm(p.x * 7, p.y * 7, 4, 5) - .5F),
                    foam = std::max(smooth(.07F, .015F, edge),
                                    .7F * smooth(.014F, 0, std::abs(edge - .13F)));
        l.color = mix(l.color, rgb(0xb9b2b4), foam * .8F);
        bump(l, h.p, .02F, .02F,
             [](V a) { return fbm(a.x * 6, a.y * 9, 3, 6) + .4F * noise(a.x * 26, a.y * 34, 2); });
        const float edge_on = std::pow(1 - clamp01(dot(h.view, l.n)), 3.F);
        l.mirror = (.06F + .5F * edge_on) * (1 - foam), l.shine = .9F * (1 - foam),
        l.shine_size = 80;
        // Where the lava meets it, the water glows.
        l.glow =
            V{.9F, .24F, .04F} *
            (.55F * smooth(2.2F, .2F, std::hypot(q.x - .1F, (q.y + 10.4F) * .6F)) * (.4F + swell));
    });
    m.use(sea).flat({{-30, -30, -.02F}, {30, -30, -.02F}, {30, 30, -.02F}, {-30, 30, -.02F}});

    // ---- lava: the lake, the river and the light they give
    m.use(s.add(lava(.35F, false)));
    {
        std::vector<P2> rim;
        for (int i = 0; i < 48; ++i) {
            const float a = static_cast<float>(i) / 48 * 2 * pi;
            rim.push_back(uv(mouth.x + 4.F * std::cos(a), mouth.y + 3.F * std::sin(a)));
        }
        const auto first = static_cast<std::uint32_t>(m.vertices.size());
        m.vertex(lift(uv(mouth.x, mouth.y), lake), {0, 0, 1}, {});
        for (const P2 &p : rim) m.vertex(lift(p, lake), {0, 0, 1}, {});
        for (std::uint32_t i = 0; i < 48; ++i)
            m.face(first, first + 1 + i, first + 1 + (i + 1) % 48);
    }
    m.use(s.add(lava(.75F, true)));
    {
        std::uint32_t last = 0;
        float run = 0;
        for (int i = 0; i <= 150; ++i) {
            const float v = mix(.9F, -11.F, static_cast<float>(i) / 150), u = river(v),
                        half = river_width(v) + .1F, z = lava_height(v);
            if (i) run += std::hypot(11.9F / 150, z - lava_height(v + 11.9F / 150));
            const auto first = static_cast<std::uint32_t>(m.vertices.size());
            for (int k = 0; k <= 4; ++k) {
                const float x = static_cast<float>(k) / 2 - 1;
                const V slope =
                    unit(V{0, 0, 1} -
                         lift(uv(0, 1)) * ((lava_height(v + .05F) - lava_height(v - .05F)) / .1F));
                m.vertex(lift(uv(u + x * half, v), z + .035F * (1 - x * x)), slope,
                         {x * half, run, 0});
            }
            if (i)
                for (std::uint32_t k = 0; k < 4; ++k)
                    m.quad(last + k, first + k, first + k + 1, last + k + 1);
            last = first;
        }
    }
    const auto shine = [&](float u, float v, float z, float k, float reach) {
        s.lights.push_back({lift(uv(u, v), z), V{1.F, .3F, .06F} * k, reach, .3F});
    };
    for (float v = .6F; v < 5.8F; v += 1.F)
        for (float u = -3.3F; u < 3.4F; u += 1.1F)
            if (std::hypot(u / 4, (v - mouth.y) / 3) < .95F) shine(u, v, lake + .3F, .5F, 3.F);
    for (float v = -.2F; v > -9.8F; v -= .55F) shine(river(v), v, lava_height(v) + .22F, .32F, 2.F);
    // Fountains leap from the lake.
    const int swell_ = s.add(lava(.9F, false));
    const int drop = s.add(glowing({1.9F, .75F, .12F}, 1)),
              dull = s.add(glowing({1.2F, .2F, .02F}, 1));
    for (const V &f : {V{-1.7F, 3.6F, .95F}, {1.5F, 4.6F, .8F}, {.4F, 2.2F, .5F}}) {
        // Every spark flies its own arc.
        for (int i = 0; i < 46; ++i) {
            const float turn = r(0, 6.3F), out = r(.05F, .5F), high = f.z * r(.45F, 1.F),
                        size = r(.012F, .03F), stop = r(.55F, 1.F);
            for (int k = 1; k < 12; ++k) {
                const float a_ = static_cast<float>(k) / 11 * stop;
                const P2 q =
                    uv(f.x + std::cos(turn) * out * a_, f.y + std::sin(turn) * out * a_ * 1.6F);
                m.use(a_ < .55F ? drop : dull)
                    .ball(place(q, lake + high * 4 * a_ * (1 - a_)),
                          size * (1.05F - .6F * std::abs(a_ - stop * .8F)), 5);
            }
        }
        m.use(swell_).blob(place(uv(f.x, f.y), lake - .06F), .24F, 12,
                           [](V n) { return .1F * (fbm(n * 3.F, 3, 71) - .4F); });
        shine(f.x, f.y, lake + f.z * .7F, 1.3F, 3.4F);
    }

    // ---- the road: dark, with embers in the cracks near the crater
    Asphalt look;
    look.color = rgb(0x4b474a), look.cracks = .9F, look.marks.paint = rgb(0xd9a63a),
    look.marks.centre_paint = rgb(0xd9a63a), look.marks.edge = .03F;
    const auto tar_paint = asphalt(look);
    const float rim_from = at(6.9F, 2.F), rim_to = at(2.4F, -1.F);
    const int tar = s.add([tar_paint, rim_from, rim_to](const Hit &h, Look &l) {
        const float side = std::abs(h.t.y) - h.t.z / 2, grain = fbm(h.p.x * 14, h.p.y * 14, 4, 81);
        const Cells crack = cells(h.p.x * 3.1F + grain, h.p.y * 3.1F, 82);
        const float seam = crack.edge();
        if (side > -.03F * grain) { // the hot ground inside a hairpin
            const Cells coal = cells(h.p.x * 9 + grain, h.p.y * 9, 83);
            const float hot = smooth(.22F, .03F, coal.edge()) *
                              (.45F + .8F * fbm(h.p.x * 2.6F, h.p.y * 2.6F, 3, 84));
            l.color = mix(rgb(0x1d1615), rgb(0x3d2c28), grain),
            l.glow = mix(V{.5F, .05F, 0}, V{1.7F, .5F, .06F}, hot) * smooth(.12F, .7F, hot);
            return;
        }
        tar_paint(h, l);
        const float along_ =
            smooth(rim_from, rim_from + 3, h.t.x) * smooth(rim_to + 1, rim_to - 2, h.t.x);
        const float hot =
            along_ * smooth(.05F, .005F, seam) * smooth(-.42F, -.08F, side + .3F * (grain - .5F));
        l.color = l.color * (1 - .5F * hot), l.glow = V{1.2F, .26F, .03F} * hot;
    });
    pave(m, road, tar);
    // Steel plates carry it over the river.
    const int plate = s.add(metal(rgb(0x5f5a5c), .08F, .35F)),
              rust = s.add(metal(rgb(0x8a4a30), .03F, .5F)),
              black = s.add(plain(rgb(0x1f1c1f), .2F)), red = s.add(gloss(rgb(0xa8322a), .04F)),
              white = s.add(plain(rgb(0xb5aea6), .1F));
    for (const auto &[a, b, deep] : {std::array{high_from - .1F, high_to + .1F, .6F},
                                     std::array{low_from - .1F, low_to + .1F, .45F}}) {
        pave(m, road, plate, {.from = a, .to = b, .lift = -.012F, .beyond = .1F, .thick = .06F});
        for (const float side : {-1.F, 1.F}) {
            const auto girder = beside(road, a, b, side * (.56F + .09F), -.05F);
            sweep(m.use(rust), girder, {{-.02F, -.14F}, {.02F, -.14F}, {.02F, 0}, {-.02F, 0}},
                  false, true);
            every(girder, .3F, [&](const Frame &f, int) {
                m.use(black).box(f, {-.012F, -.03F, -.14F}, {.012F, .03F, 0});
            });
        }
        for (const float place_ : {a + .12F, b - .12F}) {
            const auto p = path.at(place_);
            m.use(s.add(concrete(rgb(0x6b6264))))
                .box(p.frame(), {-.14F, -p.width / 2 - .12F, -deep},
                     {.14F, p.width / 2 + .12F, -.07F});
        }
    }
    // The ramp of the breach and its landing: stacked steel on rocks.
    for (const auto &[a, b] : {std::pair{jump - .5F, jump}, std::pair{land_, land_ + .5F}})
        pave(m, road, plate, {.from = a, .to = b, .lift = -.012F, .beyond = .1F, .thick = .09F});
    const int stripes = s.add([](const Hit &h, Look &l) {
        l.color = fract((h.t.x + h.t.y) / .13F) < .5F ? rgb(0xd29a1c) : rgb(0x1f1c1e);
    });
    stripe(m, road, stripes, jump - .22F, jump - .02F, 0, 1.06F),
        stripe(m, road, stripes, land_ + .02F, land_ + .16F, 0, 1.06F);
    chevrons(m, road, jump - 1.25F, 0, s.add(plain(rgb(0xd9a63a), .1F)), .2F, 3, .24F);

    // ---- barriers: basalt columns on the mountain, bamboo by the beach, steel on the bridges
    const int basalt = s.add([](const Hit &h, Look &l) {
        l.color =
            mix(rgb(0x3a3438), rgb(0x6a6062), fbm(h.p * 7.F, 4, 91)) * (h.n.z > .7F ? 1.25F : .85F),
        l.shine = .15F;
    });
    const int bamboo = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0xb08a45), rgb(0x7f8a3e), noise(h.p.x * 5, h.p.y * 5, 92)) *
                  (.75F + .4F * noise(h.p.x * 60, h.p.y * 60, 93));
    });
    for (const auto &wall : t.walls)
        for (const auto &[kind, line] : split(beside(wall, .075F), [&](P2 p) {
                 const float a = path.where(p);
                 return (a > high_from - .2F && a < high_to + .2F) ||
                                (a > low_from - .2F && a < low_to + .2F)
                            ? 1
                        : a < at(6.F, -8.4F) || a > at(-5.8F, -5.F) ? 2
                                                                    : 0;
             })) {
            if (line.points.size() < 3) continue;
            if (kind == 0) {
                m.use(basalt);
                every(line, .118F, [&](const Frame &f, int i) {
                    const float high = .07F + .085F * hash(i, 3, 94) +
                                       (hash(i, 5, 95) > .9F ? .05F : 0.F),
                                wide = r(.062F, .076F);
                    std::vector<P2> six;
                    for (int k = 0; k < 6; ++k)
                        six.push_back(
                            polar(static_cast<float>(k) * pi / 3 + .2F * static_cast<float>(i % 3),
                                  wide));
                    m.prism(f.moved({0, r(-.015F, .005F), -.25F}), six, high + .25F, .008F);
                });
            } else if (kind == 1) {
                for (const float z : {.05F, .11F}) {
                    auto rail = line;
                    for (V &p : rail.points) p.z += z;
                    m.use(red).tube(rail.points, .011F, 6);
                }
                every(line, .25F, [&](const Frame &f, int) {
                    m.use(black).box(f, {-.012F, -.03F, -.06F}, {.012F, -.008F, .12F});
                });
            } else {
                for (const float z : {.055F, .105F}) {
                    auto rail = line;
                    for (V &p : rail.points) p.z += z;
                    m.use(bamboo).tube(rail.points, .013F, 6);
                }
                every(line, .3F, [&](const Frame &f, int i) {
                    m.use(bamboo).cylinder(f.moved({0, -.01F, -.1F}), .017F,
                                           .24F + .02F * static_cast<float>(i % 2), 7);
                });
            }
        }

    // ---- rocks, columns and glass on the flanks
    const int stone = s.add(rock(rgb(0x665a5a), rgb(0x2b2426), 1.3F)),
              glassy = s.add([](const Hit &h, Look &l) {
                  l.color = rgb(0x17141b) * (1 + noise(h.p.x * 9, h.p.y * 9, 96)), l.mirror = .22F,
                  l.shine = 1, l.shine_size = 90;
              });
    const auto dry = [&](P2 p, float far = .35F) {
        const P2 q = to_uv(p);
        return std::abs(q.x - river(q.y)) - river_width(q.y) > far || q.y > 7;
    };
    const auto crater = [](P2 p) {
        const P2 q = to_uv(p);
        return std::hypot((q.x - mouth.x) / 4.35F, (q.y - mouth.y) / 3.35F);
    };
    scatter(
        r, 9000, {-16, -16}, {16, 16}, .17F,
        [&](P2 p) {
            const float z = ground.at(p);
            return z > -.2F && ground.gap(p) > .22F && dry(p) && crater(p) > .8F &&
                   (z < .1F || ground.normal(p).z < .86F || fbm(p.x, p.y, 3, 97) > .56F);
        },
        [&](P2 p) {
            const float k = std::min(r(.04F, .22F), ground.room(p) * .8F);
            if (k > .02F)
                boulder(m.use(stone), lift(p, ground.at(p)), V{k * 1.3F, k, k * .85F}, r, 7);
        });
    scatter(
        r, 1500, {-13, -13}, {13, 13}, .75F,
        [&](P2 p) {
            return ground.at(p) > .3F && ground.gap(p) > .32F && dry(p) && crater(p) > 1.03F &&
                   ground.room(p) > .3F && noise(p.x * .8F, p.y * .8F, 98) > .48F;
        },
        [&](P2 p) {
            const int n = 3 + r.pick(5);
            const bool shiny = r.chance(.3F);
            const float tall = std::min(ground.room(p) - .05F, r(.3F, .8F));
            for (int i = 0; i < n; ++i) {
                const P2 q = p + polar(r(0, 6.3F), r(0, .17F));
                std::vector<P2> six;
                for (int k = 0; k < 6; ++k)
                    six.push_back(polar(static_cast<float>(k) * pi / 3, r(.06F, .075F)));
                m.use(shiny ? glassy : basalt)
                    .prism(ground.frame(q, 0, 1, .15F), six, .15F + tall * r(.3F, 1.F), .008F);
            }
        });
    // Burnt trees above, palms and ferns below.
    const int char_ = s.add(bark(rgb(0x2e2523))), trunk = s.add(bark(rgb(0x7a6248))),
              frond = s.add(leaves(rgb(0x3f7a35), rgb(0x86963a))),
              fern = s.add(leaves(rgb(0x4f7a2f), rgb(0x8f9a3f)));
    scatter(
        r, 2600, {-14, -14}, {14, 14}, .8F,
        [&](P2 p) {
            const float z = ground.at(p);
            return z > .55F && z < 1.6F && ground.gap(p) > .3F && dry(p) && crater(p) > 1.05F &&
                   ground.room(p) > .5F && noise(p.x, p.y, 99) > .5F;
        },
        [&](P2 p) {
            const Frame f = ground.frame(p, r(0, 6));
            const float tall = std::min(ground.room(p) - .05F, r(.45F, .8F));
            V top = f.at({r(-.08F, .08F), r(-.08F, .08F), tall});
            m.use(char_).rod(f.at({0, 0, -.05F}), top, .022F, 6);
            for (int i = 0; i < 6; ++i) {
                const V from = mix(f.o, top, r(.35F, .95F));
                m.rod(from, from + V{r(-.2F, .2F), r(-.2F, .2F), r(.03F, .14F)}, .009F, 4);
            }
        });
    scatter(
        r, 4000, {-14, -14}, {14, 14}, .6F,
        [&](P2 p) {
            const float z = ground.at(p);
            return z > .1F && z < .42F && ground.gap(p) > .28F && dry(p, .9F) &&
                   ground.room(p) > .6F && noise(p.x * .8F, p.y * .8F, 100) > .36F;
        },
        [&](P2 p) {
            palm(m, ground.frame(p, r(0, 6)), trunk, frond,
                 std::min(ground.room(p) - .05F, r(.6F, 1.15F)), r);
        });
    m.use(fern);
    scatter(
        r, 16000, {-14, -14}, {14, 14}, 0,
        [&](P2 p) {
            const float z = ground.at(p);
            return z > .12F && z < .95F && ground.gap(p) > .12F && dry(p, .9F) &&
                   noise(p.x * 2.2F, p.y * 2.2F, 101) > .55F;
        },
        [&](P2 p) { tuft(m, lift(p, ground.at(p)), 6, r(.04F, .1F), r, .05F); });

    // ---- people: huts and torches on the beach, a station on the rim
    const int wood = s.add(planks(rgb(0x7a5636), .04F, .5F)),
              thatch = s.add([](const Hit &h, Look &l) {
                  l.color = mix(rgb(0xa98a4a), rgb(0x6d5630), noise(h.p.x * 40, h.p.z * 9, 102));
              }),
              lit = s.add(glowing(rgb(0xffb45a), 1.3F)),
              flame = s.add(glowing({1.8F, .8F, .2F}, 1));
    const auto hut = [&](float u, float v, float size) {
        const P2 p = uv(u, v);
        if (ground.gap(p) < .3F * size) return;
        const Frame f = ground.frame(p, uv_yaw + r(-.3F, .3F), size);
        for (const float x : {-.25F, .25F})
            for (const float y : {-.2F, .2F})
                m.use(trunk).rod(f.at({x, y, -.2F}), f.at({x, y, .4F}), .02F, 6);
        m.use(wood).box(f, {-.29F, -.24F, .1F}, {.29F, .24F, .13F}),
            m.box(f, {-.24F, -.19F, .13F}, {.24F, .19F, .36F});
        m.use(lit).box(f, {-.08F, -.2F, .15F}, {.06F, -.185F, .32F});
        m.use(thatch).lathe(f, {{.42F, .32F}, {.24F, .52F}, {.05F, .74F}, {0, .76F}}, 14);
        s.lights.push_back({f.at({0, -.35F, .3F}), V{1.F, .55F, .2F} * .35F, 1.6F, .1F});
    };
    for (const V &h : {V{-5.1F, -9.7F, .8F},
                       {-3.9F, -9.9F, .75F},
                       {-2.7F, -9.8F, .7F},
                       {-3.7F, -6.6F, .85F},
                       {-2.9F, -6.9F, .7F},
                       {4.4F, -9.8F, .75F},
                       {5.5F, -9.6F, .7F}})
        hut(h.x, h.y, h.z);
    const auto torch = [&](V p, float high) {
        m.use(bamboo).rod(p - V{0, 0, .1F}, p + V{0, 0, high}, .012F, 6),
            m.lathe(place(p + V{0, 0, high}), {{.012F, 0}, {.035F, .05F}, {.03F, .055F}}, 8);
        m.use(flame).blob(place(p + V{0, 0, high + .09F}), .035F, 7,
                          [](V n) { return .022F * std::max(0.F, n.z); });
        s.lights.push_back({p + V{0, 0, high + .13F}, V{1.F, .5F, .15F} * .3F, 1.7F, .06F});
    };
    for (float a = at(-4.6F, -8.4F); a < at(5.F, -8.6F); a += 1.15F)
        for (const float side : {-1.F, 1.F})
            if (a < low_from - .2F || a > low_to + .2F) {
                const V p = road.on(a, side * .82F);
                if (const P2 q = flat(p); ground.room(q) > .4F && ground.gap(q) > .1F)
                    torch(lift(q, ground.at(q)), .3F);
            }
    {
        // The station: a dome, a hut on legs, instruments that lean over the lake.
        const Frame f = ground.frame(uv(-6.55F, 3.3F), uv_yaw);
        const int panel = s.add(plain(rgb(0xa9a49c), .08F)),
                  orange = s.add(gloss(rgb(0xc25a1c), .05F));
        m.use(rust).box(f, {-.7F, -.45F, .1F}, {.7F, .45F, .16F});
        for (const float x : {-.62F, 0.F, .62F})
            for (const float y : {-.4F, .4F})
                m.rod(f.at({x, y, -.8F}), f.at({x, y, .12F}), .025F, 6);
        m.use(orange).block(f.moved({.25F, 0, .16F}), {.7F, .5F, .38F}, .05F),
            m.use(lit).box(f, {-.03F, -.26F, .3F}, {.5F, -.24F, .42F});
        m.use(panel).ball(f.moved({-.38F, 0, .3F}), .27F, 20);
        m.use(plate).rod(f.at({.5F, .1F, .5F}), f.at({.5F, .1F, 1.35F}), .014F, 5),
            m.use(red).ball(f.moved({.5F, .1F, 1.37F}), .03F, 8);
        for (int i = 0; i < 4; ++i)
            m.use(plate).rod(f.at({.5F - .09F, .1F, .75F + .15F * static_cast<float>(i)}),
                             f.at({.5F + .09F, .1F, .75F + .15F * static_cast<float>(i)}), .006F,
                             4);
        s.lights.push_back({f.at({.2F, -.6F, .5F}), V{1.F, .6F, .3F} * .5F, 1.8F, .1F});
    }
    const int suit = s.add(metal(rgb(0xa8a6a0), .2F, .3F));
    const auto silver = [&](float u, float v) {
        const P2 p = uv(u, v);
        const Frame f = ground.frame(p, r(0, 6), 1.1F);
        m.use(suit).lathe(f, {{.035F, 0}, {.045F, .06F}, {.05F, .13F}, {.03F, .16F}}, 10),
            m.ball(f.moved({0, 0, .185F}), .034F, 10),
            m.use(black).box(f, {.02F, -.02F, .17F}, {.037F, .02F, .2F});
        m.use(plate).rod(f.at({.05F, 0, .1F}), f.at({.22F, .03F, .05F}), .005F, 4);
    };
    for (const V &p :
         {V{-4.1F, 3.6F}, {-3.95F, 4.F}, {4.6F, 3.3F}, {1.8F, -2.F}, {-1.9F, -2.6F}, {3.1F, .1F}})
        if (ground.gap(uv(p.x, p.y)) > .08F) silver(p.x, p.y);
    const Folk folk_ = folk(w);
    scatter(
        r, 500, uv(-6.5F, -10.4F), uv(6.5F, -6), .5F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return ground.at(p) > .06F && ground.gap(p) > .14F && ground.gap(p) < .8F &&
                   dry(p, .8F) && ground.room(p) > .3F && (q.y < -9.F || q.x < -2);
        },
        [&](P2 p) { person(m, ground.frame(p, r(0, 6)), folk_, r, r.chance(.5F)); });
    // Signs where it is dangerous.
    const int board = s.add([](const Hit &h, Look &l) {
        const float x = std::abs(h.t.x), z = h.t.z;
        l.color = x < (.16F - z) * .5F && z > .02F
                      ? (x < .008F && z > .045F && z < .1F ? rgb(0x201c1c) : rgb(0xd6a021))
                      : rgb(0x201c1c);
    });
    for (const auto &[u, v] : {std::pair{-1.9F, -1.75F}, std::pair{1.55F, -1.9F},
                               std::pair{4.F, -4.95F}, std::pair{1.9F, -7.9F}}) {
        const P2 p = uv(u, v);
        if (ground.gap(p) < .1F) continue;
        const Frame f = ground.frame(p, uv_yaw);
        m.use(black).rod(f.at({0, 0, -.05F}), f.at({0, 0, .16F}), .008F, 5),
            m.use(board).box(f.moved({0, 0, .14F}), {-.09F, -.006F, 0}, {.09F, .006F, .16F});
    }
    // Two boats wait off the beach.
    for (const V &b : {V{-6.4F, -10.9F, .5F}, {6.7F, -10.6F, 2.4F}}) {
        const Frame f = place(uv(b.x, b.y), -.03F, b.z, 1.5F);
        m.use(wood).prism(f,
                          std::vector<P2>{{.36F, 0},
                                          {.22F, .07F},
                                          {0, .085F},
                                          {-.24F, .07F},
                                          {-.3F, 0},
                                          {-.24F, -.07F},
                                          {0, -.085F},
                                          {.22F, -.07F}},
                          .09F, .012F);
        for (const float x : {-.1F, .12F})
            m.use(bamboo).rod(f.at({x, -.05F, .09F}), f.at({x, .26F, .05F}), .008F, 5);
        m.rod(f.at({-.24F, .26F, .03F}), f.at({.26F, .26F, .03F}), .018F, 6);
    }

    // ---- smoke from the crater and steam from the sea, by place on the picture
    s.air = [](V p, V c) {
        const P2 q = to_uv(flat(p));
        const float x = q.x, y = (q.y * Camera::down * std::sqrt(2.F) + p.z * Camera::up) / 281.6F;
        const float steam = smooth(1.9F, .3F, std::hypot((x - .1F) * .8F, (y + 3.45F) * 2.4F)) *
                            smooth(.35F, .72F, fbm(x * 2.1F, y * 3.1F, 5, 111) + .12F);
        c = mix(c, V{.62F, .5F, .47F}, .7F * steam);
        const float away =
            smooth(8.6F, 10.5F, q.y + 2.76F * std::min(0.F, p.z)); // haze over the far sea
        c = mix(c, V{.62F, .42F, .36F}, .5F * away);
        if (q.y > 1.F) {
            const float lean = x + .55F * (y - 1.6F),
                        fume = smooth(.52F, .78F, fbm(lean * 1.3F, y * 1.5F, 5, 112)) *
                               smooth(3.6F, 1.8F, std::abs(lean - .3F)) * smooth(1.45F, 2.1F, y);
            c = mix(c, V{.34F, .25F, .25F}, .34F * fume);
        }
        return c;
    };

    start_gantry(w, {.post = trunk, .board = red, .checks = checker(w), .lamp = black});
    start_marks(w, white, checker(w));
    const int arrow = s.add([](const Hit &h, Look &l) {
        l.color = fract(h.t.x / .09F + std::abs(h.t.y - .07F) / .07F * .5F) < .5F ? rgb(0xc9c1b6)
                                                                                  : rgb(0xb8321f);
    });
    bend_signs(w, road, at(8.4F, -7.9F), at(8.6F, -5.6F), -1, arrow, black);
    bend_signs(w, road, at(-5.2F, 5.F), at(-5.1F, 1.7F), -1, arrow, black);
    paint_records(w);
}

const Register add{{16, "caldera", "Caldera Run", "Living volcano",
                    "Climb a volcano, race round the rim of its boiling crater, jump the breach "
                    "and dive down beside the river of lava.",
                    4, "long climb, crater rim, jump over lava, hairpins, burning ground", layout,
                    dress}};

} // namespace
} // namespace studio
