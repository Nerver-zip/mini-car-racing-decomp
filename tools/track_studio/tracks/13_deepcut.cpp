#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// An open-cast copper mine. A conveyor bridge, the longest straight of the
// league, spans the pit; the haul road winds down below it and passes under it
// three times on its way out.
void layout(Work &w) {
    Track &t = w.track;
    t.theme = 1, t.extent = 15;
    std::vector<Knot> k;
    const auto put = [&](float u, float v, float z, float width = 1.14F) {
        k.push_back(at_uv(u, v, z, width));
    };
    for (int i = 0; i <= 6; ++i) {
        const float a = static_cast<float>(i) / 6;
        put(mix(-8.6F, 8.4F, a), mix(3.4F, -1.9F, a), 1.1F, 1.2F);
    } // the bridge
    put(10.2F, -1.75F, 1.08F), put(11.5F, -.6F, 1.F), put(11.7F, 1.F, .92F), put(10.7F, 2.6F, .84F),
        put(8.6F, 3.9F, .7F), put(5.6F, 5.F, .5F), put(2.2F, 5.9F, .28F), put(-.8F, 6.F, .08F);
    put(-3.F, 5.1F, -.1F), put(-4.3F, 3.6F, -.25F), put(-4.9F, 1.6F, -.4F), put(-4.9F, -.3F, -.5F);
    put(-4.F, -2.F, -.55F), put(-2.4F, -2.9F, -.55F), put(-.8F, -2.6F, -.55F),
        put(.3F, -1.4F, -.55F), put(1.1F, .2F, -.55F), put(2.1F, 1.8F, -.55F);
    put(3.6F, 2.75F, -.55F), put(5.3F, 2.3F, -.54F), put(6.2F, .8F, -.5F), put(6.5F, -1.2F, -.46F),
        put(6.2F, -3.2F, -.42F), put(4.8F, -4.9F, -.36F);
    put(2.4F, -5.8F, -.28F), put(-.8F, -6.1F, -.18F), put(-4.F, -5.9F, 0.F),
        put(-7.2F, -5.2F, .26F), put(-9.7F, -3.8F, .54F), put(-11.2F, -1.8F, .8F),
        put(-11.6F, .4F, 1.F), put(-11.F, 2.3F, 1.08F), put(-9.9F, 3.3F, 1.1F);
    auto &road = t.road("haul", Path::smooth(k, true).graded());
    const float bridge = length(uv(17.F, -5.3F));
    const auto find = [&](float u, float v, float z) {
        float best = 1e9F, found = 0;
        for (float a = 0; a < road.path.length(); a += .02F)
            if (const float d = length(road.path.at(a).p - lift(uv(u, v), z)); d < best)
                best = d, found = a;
        return found;
    };
    for (const auto &[u, v] :
         {std::pair{-4.85F, 2.25F}, std::pair{1.F, .4F}, std::pair{6.45F, -1.3F}}) {
        const float up = find(u, v, 1.1F), down = find(u, v, -.45F);
        road.level.set(up - 1.4F, up + 1.4F, 1), t.no_lines.push_back({up - 1.3F, up + 1.3F, 0, 0}),
            t.no_lines.push_back({down - 1.3F, down + 1.3F, 0, 0});
    }
    t.start = find(-10.4F, -2.9F, .67F);
    t.checkpoints = {find(-7.2F, 2.95F, 1.1F), find(8.F, -1.8F, 1.1F),  find(5.6F, 5.F, .5F),
                     find(-4.F, -2.F, -.55F),  find(4.F, 2.75F, -.55F), find(-.8F, -6.1F, -.18F)};
    t.boosters(road, bridge * .5F, .28F, 2), t.boosters(road, find(2.8F, 5.75F, .3F), 0, 2);
    t.fall = [](P2) { return -1.6F; };
}

// Benches: flat steps with steep faces between them.
float bench(float z, float step = .32F) {
    const float n = std::floor(z / step), f = z / step - n;
    return (n + smooth(.74F, .98F, f)) * step;
}

// The colours of the rock by height, a little folded.
V strata(V p) {
    const float z = p.z + .12F * fbm(p.x * .5F, p.y * .5F, 3, 3) +
                    .05F * std::sin(p.x * .9F + p.y * .5F),
                f = fract(z * 2.9F), fine = fbm(p.x * 3, p.z * 40 + p.y * 3, 4, 4);
    static const std::array<V, 7> bands{rgb(0x9c4f32), rgb(0xc58a4c), rgb(0x7a3f3c), rgb(0xd0aa72),
                                        rgb(0x8f5f6a), rgb(0xb4663a), rgb(0x5f8f86)};
    const int n = static_cast<int>(std::floor(z * 2.9F));
    const V one = bands[static_cast<std::size_t>(((n * 3) % 7 + 7) % 7)],
            two = bands[static_cast<std::size_t>((((n + 1) * 3) % 7 + 7) % 7)];
    return mix(one, two, smooth(.8F, 1.F, f)) * (.66F + .55F * fine);
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    sun(s, 24, 34, {2.9F, 2.3F, 1.55F}, rgb(0x5f86b8), rgb(0xc9a890), .02F); // early morning
    s.saturation = 1.08F, s.bloom = .1F;
    const float bridge = length(uv(17.F, -5.3F)), from = .25F, to = bridge - .2F;

    // ---- the pit
    const auto lake = [](P2 p) {
        const P2 q = to_uv(p);
        return std::hypot((q.x + 1.9F) / 1.75F, (q.y + .25F) / 1.15F) +
               .2F * (fbm(p.x * 1.3F, p.y * 1.3F, 3, 5) - .5F);
    };
    Land ground(
        t,
        [=](P2 p) {
            const P2 q = to_uv(p);
            const float n = fbm(p.x * .55F, p.y * .55F, 4, 6) - .5F,
                        deep = std::hypot((q.x - .7F) / 9.2F, (q.y - .4F) / 6.2F) + .16F * n;
            float z = mix(-.6F, 1.35F, smooth(.5F, 1.18F, deep));
            // The working bench behind the last road keeps the machines in the picture.
            const float shelf = mix(.36F, .84F, smooth(4.F, 11.F, q.x));
            z = mix(z, std::min(z, shelf),
                    smooth(4.2F, 5.6F, q.y + .45F * std::max(0.F, q.x - 4)) *
                        smooth(-2.6F, -1.2F, q.x + n));
            z = bench(z) + .05F * (fbm(p.x * 3, p.y * 3, 4, 7) - .5F);
            z = mix(z, -.66F,
                    smooth(-6.75F, -7.05F,
                           q.y - .06F * std::max(0.F, std::abs(q.x + .5F) - 3) +
                               .5F * n)); // the river in front
            return mix(-1.05F, z, smooth(.72F, 1.05F, lake(p)));
        },
        .2F, .55F);
    ground.skip("haul", from + .3F, to - .3F);
    const int soil = s.add([=](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float n = fbm(p.x * 1.1F, p.y * 1.1F, 5, 8), fine = fbm(p.x * 20, p.y * 20, 4, 9),
                    steep = smooth(.93F, .72F, h.n.z + .1F * (fine - .5F));
        V dust = mix(rgb(0xc08a5c), rgb(0x9c6848), n) * (.72F + .5F * fine);
        const float ruts =
            std::sin((p.x * .8F + p.y * .6F) * 26 + 6 * fbm(p.x * .5F, p.y * .5F, 3, 10));
        dust = dust * (1 - .14F * smooth(.3F, .9F, ruts) *
                               smooth(.45F, .6F, fbm(p.x * .8F, p.y * .8F, 3, 11)));
        l.color = mix(dust, strata(h.p) * (h.n.z < .5F ? 1.F : 1.1F), steep);
        const float wet = smooth(1.3F, .98F, lake(p)) * smooth(-.2F, -.5F, h.p.z),
                    river = smooth(-.38F, -.5F, h.p.z) * smooth(-6.2F, -6.6F, to_uv(p).y);
        l.color = mix(l.color, rgb(0x6fae9c) * (.6F + .5F * fine), .8F * std::max(wet, river)),
        l.color = mix(l.color, rgb(0xd8d2b4),
                      .7F * std::max(smooth(.86F, .93F, lake(p)) * smooth(1.05F, .95F, lake(p)) *
                                         (h.p.z < -.3F ? 1.F : 0.F),
                                     0.F));
        bump(l, h.p, .03F, .05F, [](V v) { return fbm(v * 9.F, 3, 12); });
    });
    ground.lay(m, soil, {-19, -19}, {19, 19}, .055F, [](P2 p) {
        const P2 q = to_uv(p);
        return std::abs(q.x) < 15.F && q.y > -12.5F && q.y < 14;
    });
    const int water = s.add([](const Hit &h, Look &l) {
        const float n = fbm(h.p.x * .8F, h.p.y * .8F, 4, 13);
        l.color = mix(rgb(0x1f9a94), rgb(0x57c2aa), n) * .85F, l.mirror = .14F, l.shine = 1.F,
        l.shine_size = 140;
        bump(l, h.p, .02F, .025F, [](V v) { return fbm(v.x * 6, v.y * 12, 3, 14); });
    });
    {
        const P2 c = uv(-1.9F, -.25F);
        m.use(water).flat({lift(c + uv(-2.2F, -1.6F), -.8F), lift(c + uv(2.2F, -1.6F), -.8F),
                           lift(c + uv(2.2F, 1.6F), -.8F), lift(c + uv(-2.2F, 1.6F), -.8F)});
    }
    m.flat({lift(uv(-16, -14), -.47F), lift(uv(16, -14), -.47F), lift(uv(16, -6.4F), -.47F),
            lift(uv(-16, -6.4F), -.47F)});

    // ---- roads: rolled earth, and steel plates on the bridge
    const int haul = s.add([](const Hit &h, Look &l) {
        const float n = fbm(h.p.x * 1.2F, h.p.y * 1.2F, 4, 21),
                    fine = fbm(h.p.x * 24, h.p.y * 24, 4, 22), side = std::abs(h.t.y),
                    half = h.t.z / 2;
        V c = mix(rgb(0x8d7462), rgb(0x73604f), n) * (.75F + .42F * fine);
        const float track = smooth(.1F, .03F, std::abs(side - .27F)); // where the great tyres run
        c = c * (1 - .2F * track) *
            (1 - .1F * track * smooth(.2F, .5F, std::abs(fract(h.t.x * 14 + side * 9) - .5F)));
        c = mix(c, rgb(0x5a4c44),
                .5F * smooth(.56F, .66F,
                             fbm(h.t.x * .5F, h.t.y * 1.7F, 3, 23))); // sprayed against dust
        l.color = mix(c, rgb(0xb98a62) * (.75F + .4F * fine),
                      smooth(half - .13F, half, side + .08F * (fine - .5F)));
        bump(l, h.p, .02F, .025F, [](V v) { return fbm(v.x * 15, v.y * 15, 3, 24); });
    });
    const int plates = s.add([](const Hit &h, Look &l) {
        const float fine = fbm(h.t.x * 6, h.t.y * 30, 4, 25), side = std::abs(h.t.y),
                    half = h.t.z / 2;
        const int a = static_cast<int>(std::floor(h.t.x / .62F)), b = h.t.y > 0;
        V c = mix(rgb(0x7a8088), rgb(0x666c74), hash(a, b, 26)) * (.8F + .35F * fine);
        const P2 q{fract((h.t.x + h.t.y) * 18) - .5F, fract((h.t.x - h.t.y) * 18) - .5F};
        c = c * (1 + .14F * smooth(.3F, .12F, std::hypot(q.x, q.y * 2.4F)));
        if (to_line(h.t.x, .62F) < .008F || side < .007F) c = c * .4F;
        c = mix(c, rgb(0x8a4f30) * (.7F + .5F * fine),
                .75F * smooth(.56F, .7F, fbm(h.p.x * 1.6F, h.p.y * 1.6F, 5, 27)));
        if (side > half - .1F && side < half - .03F)
            c = fract(h.t.x * 2.2F + side * 3) < .5F ? rgb(0xd9a520) * (.75F + .3F * fine)
                                                     : rgb(0x1d1d1f);
        l.color = c, l.shine = .35F, l.shine_size = 30;
    });
    pave(m, road, haul, {.from = to}),
        pave(m, road, plates, {.from = from, .to = to, .thick = .05F}),
        pave(m, road, haul, {.from = 0, .to = from});

    // ---- materials
    const int yellow = s.add([](const Hit &h, Look &l) {
        l.color =
            mix(rgb(0xe0a21c), rgb(0x9a6a2a), .8F * smooth(.5F, .72F, fbm(h.p * 5.F, 4, 31))) *
            (.85F + .25F * fbm(h.p * 17.F, 3, 32)),
        l.shine = .5F;
    });
    const int steel = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x6f7a80), rgb(0x8a5034), smooth(.5F, .68F, fbm(h.p * 3.F, 4, 33))) *
                  (.8F + .35F * fbm(h.p * 15.F, 3, 34));
    }),
              dark = s.add(plain(rgb(0x26282c), .2F)), rubber = s.add(plain(rgb(0x24211f), .25F)),
              pane = s.add(gloss(rgb(0x1d2f3d), .25F, 1.F)),
              white = s.add(plain(rgb(0xd8d2c4), .12F)), red = s.add(plain(rgb(0xb5321f), .15F)),
              copper = s.add(rock(rgb(0x7fa88f), rgb(0x8a4f34), 5.F)),
              lamp = s.add(glowing(V{1.F, .88F, .6F}, 2.4F)),
              sheet = s.add(corrugated(rgb(0x8fa0a6), .04F, .5F)),
              roof = s.add(corrugated(rgb(0xa04a30), .04F, .4F));
    const auto lattice = [&](V a, V b, V c, V d, int n,
                             float thick) { // between the lines a-b and c-d
        m.rod(a, b, thick, 6), m.rod(c, d, thick, 6);
        for (int i = 0; i <= n; ++i) {
            const float x = static_cast<float>(i) / static_cast<float>(n),
                        y = static_cast<float>(i + 1) / static_cast<float>(n);
            m.rod(mix(a, b, x), mix(c, d, x), thick * .7F, 5);
            if (i < n)
                i % 2 ? m.rod(mix(a, b, x), mix(c, d, y), thick * .6F, 5)
                      : m.rod(mix(c, d, x), mix(a, b, y), thick * .6F, 5);
        }
    };
    const auto crawler = [&](const Frame &f, float long_, float wide, float high) {
        m.use(rubber).prism(Frame{f.at({0, wide / 2, 0}), f.x, f.z, f.y * -1.F},
                            {{-long_ / 2 + high * .4F, 0},
                             {long_ / 2 - high * .4F, 0},
                             {long_ / 2, high * .5F},
                             {long_ / 2 - high * .4F, high},
                             {-long_ / 2 + high * .4F, high},
                             {-long_ / 2, high * .5F}},
                            wide);
        for (float x = -long_ / 2 + high * .5F; x < long_ / 2 - high * .3F; x += high * .7F)
            m.use(steel).box(f, {x - .02F, -wide / 2 - .012F, high * .22F},
                             {x + high * .4F, wide / 2 + .012F, high * .72F});
    };

    // ---- the bridge: trusses under both edges, a running belt with ore, legs on crawlers
    {
        const auto on = [&](float a, float side, float up) { return road.on(a, side, up); };
        for (const float side : {-.66F, .66F})
            m.use(yellow),
                lattice(on(from, side, -.03F), on(to, side, -.03F), on(from, side * .92F, -.4F),
                        on(to, side * .92F, -.4F), 44, .02F);
        for (float a = from; a < to; a += .82F)
            m.use(steel).rod(on(a, -.62F, -.4F), on(a, .62F, -.4F), .014F, 5),
                m.rod(on(a, -.66F, -.06F), on(a, .66F, -.06F), .018F, 5);
        for (const float side : {-1.F, 1.F}) {
            const auto rail = beside(road, from, to, side * .635F);
            sweep(m.use(yellow), rail,
                  {{-.012F, .11F}, {-.012F, .14F}, {.012F, .14F}, {.012F, .11F}}, false, true),
                sweep(m, rail, {{-.008F, .05F}, {-.008F, .07F}, {.008F, .07F}, {.008F, .05F}},
                      false, true);
            every(rail, .41F, [&](const Frame &f, int) {
                m.box(f, {-.012F, -.012F, -.04F}, {.012F, .012F, .13F});
            });
        }
        const auto belt = beside(road, from - .2F, to + .2F, .92F, -.12F); // on the far side
        sweep(m.use(rubber), belt, {{-.16F, .06F}, {-.08F, 0}, {.08F, 0}, {.16F, .06F}}),
            sweep(m.use(steel), belt, {{-.18F, .05F}, {-.18F, -.05F}, {.18F, -.05F}, {.18F, .05F}},
                  false);
        every(belt, .1F, [&](const Frame &f, int) {
            for (int i = 0; i < 2; ++i)
                boulder(m.use(copper), f.at({r(-.05F, .05F), r(-.07F, .07F), .035F}),
                        {r(.03F, .055F), r(.03F, .05F), r(.03F, .05F)}, r, 5);
        });
        every(belt, 1.64F, [&](const Frame &f, int) {
            m.use(steel).rod(f.at({0, .2F, -.02F}), f.at({0, .2F, .34F}), .012F, 5),
                m.use(lamp).box(f, {-.05F, .12F, .33F}, {.05F, .22F, .35F});
        });
        for (const auto &[u, v] : {std::pair{-1.9F, 1.31F}, std::pair{3.85F, -.48F}}) {
            const float a = path.nearest(uv(u, v), 2.F).s;
            for (const float side : {-1.F, 1.F}) {
                const V top = on(a, side * .5F, -.4F), foot_ = on(a, side * 1.0F, 0);
                const Frame f = place(lift(flat(foot_), std::max(ground.at(flat(foot_)), -.8F)),
                                      std::atan2(path.at(a).frame().x.y, path.at(a).frame().x.x));
                crawler(f, .85F, .22F, .2F);
                m.use(yellow);
                for (const float end : {-1.F, 1.F})
                    m.beam(f.at({end * .3F, 0, .18F}), top + path.at(a).frame().x * (end * .1F),
                           .07F, .06F);
                m.box(f, {-.36F, -.07F, .17F}, {.36F, .07F, .24F}),
                    m.rod(f.at({-.2F, 0, .55F}), f.at({.2F, 0, .55F}), .02F, 6);
            }
        }
        for (const float a : {from, to}) {
            const auto p = path.at(a);
            m.use(s.add(concrete(rgb(0x9a958c), .5F)))
                .box(place(p.beside(0, 0), std::atan2(p.frame().x.y, p.frame().x.x)),
                     {-.3F, -.85F, -.62F}, {.3F, 1.15F, -.05F});
        }
    }

    // ---- banks of stones and posts along the haul road
    const int stone = s.add(rock(rgb(0xb58a68), rgb(0x7a4a3a), 3.F));
    for (const auto &wall : t.walls)
        for (const auto &[kind, line] : split(beside(wall, .09F), [&](P2 p) {
                 const auto n = path.nearest(p, 3.F, nullptr);
                 return n.s > from - .1F && n.s < to + .1F ? 1 : 0;
             })) {
            if (kind || line.points.size() < 4) continue;
            sweep(m.use(stone), line,
                  {{-.07F, -.02F}, {-.03F, .055F}, {.03F, .06F}, {.09F, -.03F}});
            every(line, .085F, [&](const Frame &f, int) {
                const float k = r(.03F, .06F);
                boulder(m.use(stone), f.at({0, r(-.02F, .03F), .04F}), {k * 1.3F, k, k}, r, 6);
            });
            every(line, 1.1F, [&](const Frame &f, int) {
                m.use(white).box(f, {-.012F, -.03F, 0}, {.012F, -.006F, .22F}),
                    m.use(red).box(f, {-.013F, -.031F, .13F}, {.013F, -.005F, .18F});
            });
        }

    // ---- haul trucks as tall as houses, for small cars
    const auto hauler = [&](const Frame &f, bool full) {
        for (const float x : {-.3F, .3F})
            for (const float y : {-.2F, .2F}) {
                const Frame g{f.at({x, y, .13F}), f.x, f.z, f.y * -1.F};
                m.use(rubber).cylinder(Frame{g.at({0, 0, -.07F}), g.x, g.y, g.z}, .13F, .14F, 18),
                    m.use(yellow).cylinder(Frame{g.at({0, 0, -.075F}), g.x, g.y, g.z}, .065F, .15F,
                                           12);
            }
        m.use(dark).box(f, {-.42F, -.11F, .12F}, {.45F, .11F, .2F});
        m.use(yellow).box(f, {.2F, -.26F, .24F}, {.5F, .26F, .3F}),
            m.box(f, {.34F, -.2F, .12F}, {.5F, .2F, .3F}),
            m.box(f, {.24F, .04F, .3F}, {.42F, .24F, .33F});
        m.use(dark).box(f, {.501F, -.14F, .15F}, {.505F, .14F, .27F}),
            m.use(yellow).box(f, {.24F, .06F, .32F}, {.4F, .23F, .46F}),
            m.use(pane).box(f, {.3F, .055F, .37F}, {.405F, .235F, .44F});
        m.use(white).rod(f.at({.5F, -.25F, .16F}), f.at({.42F, -.26F, .3F}), .008F, 4);
        for (const float y : {-.17F, .17F})
            m.use(lamp).box(f, {.5F, y - .03F, .2F}, {.51F, y + .03F, .23F});
        // The body, open at the back.
        const std::array<P2, 6> side{P2{-.52F, .3F}, {-.3F, .23F}, {.18F, .25F},
                                     {.24F, .48F},   {.5F, .49F},  {.5F, .51F}};
        for (const float y : {-.27F, .25F})
            m.use(yellow).prism(Frame{f.at({0, y + .02F, 0}), f.x, f.z, f.y * -1.F},
                                {side[0], side[1], side[2], side[3], {.2F, .51F}, {-.5F, .46F}},
                                .02F);
        m.beam(f.at({-.52F, 0, .3F}), f.at({-.3F, 0, .23F}), .52F, .02F),
            m.beam(f.at({-.3F, 0, .23F}), f.at({.18F, 0, .25F}), .52F, .02F),
            m.beam(f.at({.18F, 0, .25F}), f.at({.22F, 0, .49F}), .52F, .02F),
            m.box(f, {.2F, -.26F, .49F}, {.5F, .26F, .51F});
        if (full)
            for (int i = 0; i < 46; ++i) {
                const float x = r(-.44F, .16F), y = r(-.2F, .2F), k = r(.04F, .08F);
                boulder(m.use(copper),
                        f.at({x, y, .4F + .15F * (1 - std::hypot((x + .13F) / .32F, y / .22F))}),
                        {k, k, k * .8F}, r, 6);
            }
    };
    std::vector<P2> used;
    const auto free = [&](P2 p, float need) {
        if (ground.gap(p) < need || lake(p) < 1.12F || (ground.at(p) < -.42F && to_uv(p).y < -6.F))
            return false;
        for (const P2 &q : used)
            if (length(p - q) < .8F) return false;
        return true;
    };
    const auto bridge_near = [&](P2 p) {
        const auto n = path.nearest(p, 3.F, nullptr);
        return n.s > from && n.s < to && n.distance < 1.35F;
    };
    int count = 0;
    // The bucket-wheel excavator at the face, the reason for all of this.
    {
        const P2 p = uv(2.9F, 7.4F);
        for (float x = -2.4F; x < 2.F; x += .6F) used.push_back(p + uv(x, 0));
        const Frame f = place(lift(p, ground.at(p)), uv_yaw - .1F, .72F);
        for (const float x : {-.75F, .0F, .75F}) crawler(f.moved({x, -.35F, 0}), .66F, .5F, .24F);
        crawler(f.moved({-.4F, .5F, 0}), .66F, .5F, .24F),
            crawler(f.moved({.4F, .5F, 0}), .66F, .5F, .24F);
        m.use(yellow).cylinder(f.moved({0, 0, .24F}), .62F, .12F, 30),
            m.use(steel).cylinder(f.moved({0, 0, .36F}), .5F, .07F, 30);
        m.use(yellow).box(f, {-.55F, -.4F, .43F}, {.75F, .4F, .52F});
        m.use(sheet).box(f, {.05F, -.34F, .52F}, {.7F, .3F, .95F}),
            m.use(pane).box(f, {.12F, -.345F, .68F}, {.64F, -.335F, .82F}),
            m.use(roof).box(f, {.0F, -.38F, .95F}, {.75F, .34F, .98F});
        const V mast = f.at({.0F, 0, 2.7F}), hub = f.at({-3.F, -.1F, .86F}),
                tail = f.at({2.9F, 0, 1.75F});
        m.use(yellow);
        for (const float y : {-.3F, .3F}) {
            const V o = f.y * y;
            lattice(f.at({-.4F, 0, .52F}) + o, mast + o * .4F, f.at({.3F, 0, .52F}) + o,
                    mast + f.x * .12F + o * .4F, 9, .022F);
            lattice(f.at({-.4F, 0, .75F}) + o, hub + o * .5F, f.at({-.35F, 0, 1.05F}) + o,
                    hub + f.z * .16F + o * .5F, 11, .02F);
            lattice(f.at({.3F, 0, 1.05F}) + o, tail + o * .7F, f.at({.3F, 0, 1.4F}) + o,
                    tail + f.z * .24F + o * .7F, 11, .02F);
            for (const float k : {.35F, .68F, 1.F})
                m.use(dark).rod(mast + o * .4F,
                                mix(f.at({-.35F, 0, 1.05F}), hub + f.z * .16F, k) + o * .5F, .009F,
                                4),
                    m.rod(mast + o * .4F, mix(f.at({.3F, 0, 1.4F}), tail + f.z * .24F, k) + o * .7F,
                          .009F, 4),
                    m.use(yellow);
        }
        m.use(steel).box(place(tail, uv_yaw), {-.42F, -.32F, -.1F}, {.2F, .32F, .34F}),
            m.use(red).box(place(tail, uv_yaw), {-.43F, -.325F, .08F}, {.21F, .325F, .15F});
        m.use(lamp).ball(place(mast + f.z * .06F), .035F, 8);
        const Frame g{hub - f.y * .3F, f.x, f.z, f.y * -1.F}; // the wheel stands in the picture
        for (const float y : {-.07F, .11F}) {
            std::vector<V> rim;
            for (int i = 0; i < 40; ++i) {
                const P2 d = polar(static_cast<float>(i) * 2 * pi / 40, .8F);
                rim.push_back(g.at({d.x, d.y, y}));
            }
            m.use(yellow).tube(rim, .045F, 7, true);
        }
        for (int i = 0; i < 10; ++i) {
            const float a = static_cast<float>(i) * 2 * pi / 10;
            const P2 d = polar(a), n{-d.y, d.x};
            m.use(yellow).beam(g.at({d.x * .1F, d.y * .1F, .02F}),
                               g.at({d.x * .8F, d.y * .8F, .02F}), .05F, .12F);
            m.use(steel).prism(Frame{g.at({d.x * .82F, d.y * .82F, -.1F}), g.x * n.x + g.y * n.y,
                                     g.x * d.x + g.y * d.y, g.z},
                               {{-.13F, -.02F},
                                {.11F, -.02F},
                                {.17F, .17F},
                                {.1F, .2F},
                                {-.04F, .11F},
                                {-.14F, .1F}},
                               .26F);
        }
        m.use(steel).cylinder(Frame{g.at({0, 0, -.12F}), g.x, g.y, g.z}, .17F, .3F, 18),
            m.use(red).cylinder(Frame{g.at({0, 0, .16F}), g.x, g.y, g.z}, .09F, .05F, 14);
        for (int i = 0; i < 60; ++i) {
            const P2 q = p + uv(-2.2F + r(-.8F, .7F), r(-.6F, .5F));
            const float k = r(.05F, .16F);
            boulder(m.use(copper), lift(q, ground.at(q)), {k * 1.2F, k, k * .8F}, r, 7);
        }
    }
    // Mine train along the rim behind.
    {
        Line3 rails;
        for (int i = 0; i <= 90; ++i) {
            const float a = static_cast<float>(i) / 90;
            const P2 q = uv(mix(5.4F, 14.6F, a), 6.5F - .4F * a - 5.2F * a * a);
            rails.points.push_back(lift(q, ground.at(q) + .05F));
        }
        for (std::size_t pass = 0; pass < 6; ++pass)
            for (std::size_t i = 1; i + 1 < rails.points.size(); ++i)
                rails.points[i].z = std::max(ground.at(flat(rails.points[i])) + .03F,
                                             (rails.points[i - 1].z + rails.points[i + 1].z) / 2);
        for (const float side : {-.08F, .08F}) {
            Line3 one = rails;
            for (std::size_t i = 0; i < one.points.size(); ++i) {
                const V d = unit(rails.points[std::min(i + 1, rails.points.size() - 1)] -
                                 rails.points[i ? i - 1 : 0]);
                one.points[i] += V{-d.y, d.x, 0} * side;
            }
            sweep(m.use(steel), one, {{-.01F, 0}, {-.01F, .025F}, {.01F, .025F}, {.01F, 0}}, false);
        }
        const int sleeper = s.add(plain(rgb(0x4f3a2a), .2F));
        every(rails, .11F, [&](const Frame &f, int) {
            m.use(sleeper).box(f, {-.025F, -.14F, -.03F}, {.025F, .14F, .003F});
        });
        every(rails, .64F, [&](const Frame &f, int i) {
            used.push_back(flat(f.o));
            if (i == 1) {
                m.use(red).box(f, {-.3F, -.13F, .08F}, {.28F, .13F, .27F}),
                    m.box(f, {-.3F, -.13F, .27F}, {-.08F, .13F, .42F}),
                    m.use(pane).box(f, {-.27F, -.135F, .3F}, {-.11F, .135F, .39F}),
                    m.use(yellow).box(f, {-.31F, -.132F, .14F}, {.285F, .132F, .175F}),
                    m.use(dark).cylinder(f.moved({.12F, 0, .27F}), .03F, .1F, 10);
            } else if (i > 1) {
                m.use(steel).prism(Frame{f.at({-.27F, 0, .07F}), f.y, f.z, f.x},
                                   {{-.08F, 0}, {.08F, 0}, {.15F, .2F}, {-.15F, .2F}}, .54F);
                for (int k = 0; k < 16; ++k)
                    boulder(m.use(copper), f.at({r(-.22F, .22F), r(-.1F, .1F), .27F}),
                            {.05F, .05F, .045F}, r, 5);
            }
            if (i)
                for (const float x : {-.18F, .18F})
                    for (const float y : {-.08F, .08F})
                        m.use(dark).cylinder(
                            Frame{f.at({x, y + .015F, .055F}), f.x, f.z, f.y * -1.F}, .05F, .03F,
                            12);
        });
    }
    // A shovel loads a truck in the pit; the crusher and its silos stand on the right.
    {
        const P2 p = uv(4.25F, .55F);
        used.push_back(p);
        const Frame f = place(lift(p, ground.at(p)), uv_yaw + .5F);
        for (const float y : {-.2F, .2F}) crawler(f.moved({0, y, 0}), .62F, .14F, .15F);
        m.use(yellow).box(f, {-.34F, -.2F, .17F}, {.2F, .2F, .4F}),
            m.use(dark).box(f, {-.4F, -.18F, .19F}, {-.34F, .18F, .37F}),
            m.use(yellow).box(f, {.0F, .03F, .4F}, {.2F, .2F, .52F}),
            m.use(pane).box(f, {.03F, .02F, .42F}, {.205F, .205F, .5F});
        m.use(yellow).beam(f.at({.15F, -.05F, .32F}), f.at({.55F, -.05F, .55F}), .09F, .07F),
            m.beam(f.at({.55F, -.05F, .55F}), f.at({.8F, -.05F, .25F}), .07F, .06F),
            m.use(steel).rod(f.at({.2F, -.05F, .24F}), f.at({.45F, -.05F, .47F}), .02F, 6);
        m.use(steel).prism(Frame{f.at({0, .12F, 0}), f.x, f.z, f.y * -1.F},
                           {{.74F, .1F}, {.98F, .08F}, {1.F, .12F}, {.86F, .3F}, {.74F, .3F}},
                           .34F);
    }
    {
        const P2 p = uv(10.4F, -4.5F);
        used.push_back(p), used.push_back(p + uv(1.F, 0)), used.push_back(p + uv(-1.F, 0));
        const Frame f =
            place(lift(p, ground.at(p)), uv_yaw, std::min(.75F, ground.room(p) / 1.95F));
        for (const float x : {-.9F, -.2F, .5F})
            m.use(sheet).lathe(f.moved({x, .3F, 0}),
                               {{.3F, 0}, {.3F, 1.5F}, {.18F, 1.72F}, {.06F, 1.76F}, {0, 1.76F}},
                               24),
                m.use(yellow).lathe(f.moved({x, .3F, 0}),
                                    {{.306F, 1.1F}, {.31F, 1.1F}, {.31F, 1.22F}, {.306F, 1.22F}},
                                    24);
        m.use(sheet).box(f, {.9F, -.3F, 0}, {1.7F, .5F, 1.15F}),
            m.use(roof).box(f, {.86F, -.35F, 1.15F}, {1.74F, .55F, 1.2F}),
            m.use(pane).box(f, {1.F, -.305F, .7F}, {1.6F, -.295F, .9F});
        m.use(yellow),
            lattice(f.at({-1.2F, .2F, 1.85F}), f.at({1.3F, .2F, 1.4F}), f.at({-1.2F, .2F, 1.68F}),
                    f.at({1.3F, .2F, 1.24F}), 14, .016F),
            m.use(rubber).beam(f.at({-1.2F, .3F, 1.8F}), f.at({1.3F, .3F, 1.35F}), .2F, .05F);
    }
    // A row of charges goes up on the left.
    {
        const int smoke = s.add([](const Hit &h, Look &l) {
            l.color = mix(rgb(0xcaa684), rgb(0x8f6a54), fbm(h.p * 4.F, 5, 41)) *
                      (.6F + .75F * fbm(h.p * 16.F, 4, 42)),
            l.through = V{.1F, .08F, .06F};
        });
        for (int i = 0; i < 6; ++i) {
            const P2 p =
                uv(-9.5F + .62F * static_cast<float>(i), -.6F + .16F * static_cast<float>(i));
            used.push_back(p);
            const float high = std::min(1.35F - .16F * static_cast<float>(i), ground.room(p) * .8F),
                        lean = .3F;
            for (int k = 0; k < 130; ++k) {
                const float a = r(), size = mix(.05F, .17F, a) * r(.6F, 1.1F) * (high / 1.3F);
                m.use(smoke).blob(
                    place(lift(p + uv(lean * a * a + r(-.26F, .26F) * (.2F + a),
                                      r(-.16F, .16F) * (.3F + a)),
                               ground.at(p) + high * a)),
                    size, 14, [&, k](V n) {
                        return .9F * (fbm(n * 2.6F + V{static_cast<float>(k), 0, 0}, 4, 43) - .5F);
                    });
            }
            for (int k = 0; k < 14; ++k) {
                const float a = r(0, 6.3F), d = r(.2F, .8F) * high;
                boulder(m.use(stone),
                        lift(p + polar(a, d * .7F), ground.at(p) + high * r(.3F, 1.2F)),
                        {.04F, .035F, .035F}, r, 6);
            }
        }
    }
    scatter(
        r, 9000, {-14, -14}, {14, 14}, 1.9F,
        [&](P2 p) {
            return free(p, .5F) && ground.room(p) > .62F && ground.normal(p, .3F).z > .97F &&
                   !bridge_near(p) && std::abs(to_uv(p).x) < 13;
        },
        [&](P2 p) {
            if (count < 16) {
                const auto n = path.at(path.nearest(p, 5.F).s).frame().x;
                hauler(ground.frame(p, std::atan2(n.y, n.x) + r(-.25F, .25F) +
                                           (r.chance(.5F) ? pi : 0)),
                       count++ % 3 != 0),
                    used.push_back(p);
            }
        });
    // Light masts, pick-ups, drill rigs, heaps, drums, workers, stones.
    const CarParts parts = car_parts(w);
    const Folk people = folk(w);
    const auto drill = [&](const Frame &f, float k) {
        for (const float y : {-.12F, .12F}) crawler(f.moved({0, y, 0}).sized(k), .4F, .09F, .1F);
        const Frame g = f.sized(k);
        m.use(red).box(g, {-.2F, -.12F, .1F}, {.12F, .12F, .26F}),
            m.use(pane).box(g, {.0F, -.125F, .18F}, {.13F, .0F, .25F}), m.use(yellow);
        lattice(g.at({.18F, -.04F, .02F}), g.at({.18F, -.04F, .9F}), g.at({.24F, .04F, .02F}),
                g.at({.24F, .04F, .9F}), 9, .01F * k),
            m.use(steel).rod(g.at({.21F, 0, 0}), g.at({.21F, 0, .84F}), .014F * k, 6);
    };
    scatter(
        r, 14000, {-14, -14}, {14, 14}, .85F,
        [&](P2 p) {
            return free(p, .3F) && ground.room(p) > .34F && ground.normal(p, .15F).z > .96F &&
                   std::abs(to_uv(p).x) < 14 && to_uv(p).y < 12 && !bridge_near(p);
        },
        [&](P2 p) {
            const Frame f = ground.frame(p, r(0, 6.3F));
            const float room = ground.room(p);
            switch (r.pick(room > 1.F ? 14 : 11)) {
            case 0:
                vehicle(m, f, r.chance(.6F) ? Vehicle::pickup : Vehicle::truck,
                        r.chance(.5F) ? white : yellow, parts);
                break;
            case 1:
            case 5:
                for (int i = 0; i < 40; ++i) {
                    const float a = r(0, 6.3F), d = r(0, .34F), k = r(.04F, .08F);
                    const P2 q = p + polar(a, d);
                    boulder(m.use(r.chance(.75F) ? copper : stone),
                            lift(q, ground.at(q) + .26F * std::max(0.F, 1 - d / .34F)),
                            {k, k, k * .8F}, r, 6);
                }
                break;
            case 2:
                for (int i = 0; i < 5; ++i)
                    barrel(m, ground.frame(p + polar(static_cast<float>(i) * 1.3F, .1F)), .14F,
                           i % 2 ? red : steel, white);
                break;
            case 3:
                for (int i = 0; i < 3; ++i)
                    person(m, ground.frame(p + polar(static_cast<float>(i) * 2.1F, .13F), r(0, 6)),
                           people, r);
                break;
            case 4: drill(f, std::min(1.F, room / .95F)); break;
            case 6:
                container(m, f, r.chance(.5F) ? sheet : roof, steel, std::min(1.F, room / .3F));
                break;
            case 7:
                for (int i = 0; i < 6; ++i) {
                    const float y = i < 3   ? -.09F + .09F * static_cast<float>(i)
                                    : i < 5 ? -.045F + .09F * static_cast<float>(i - 3)
                                            : 0;
                    m.use(steel).rod(f.at({-.36F, y,
                                           i < 3   ? .045F
                                           : i < 5 ? .12F
                                                   : .195F}),
                                     f.at({.36F, y,
                                           i < 3   ? .045F
                                           : i < 5 ? .12F
                                                   : .195F}),
                                     .043F, 10);
                }
                break;
            case 8:
                for (int i = 0; i < 4; ++i) {
                    const Frame g = f.moved(
                        {i < 3 ? 0.F : .24F, 0, i < 3 ? .09F * static_cast<float>(i) : 0.F});
                    m.use(rubber).lathe(
                        g, {{.07F, .01F}, {.12F, 0}, {.13F, .045F}, {.12F, .09F}, {.07F, .08F}},
                        16);
                }
                break;
            case 9: vehicle(m, f, Vehicle::van, r.chance(.5F) ? white : yellow, parts); break;
            case 10:
                m.use(white).box(f, {-.3F, -.14F, .03F}, {.3F, .14F, .26F}),
                    m.use(roof).box(f, {-.32F, -.17F, .26F}, {.32F, .17F, .285F}), m.use(pane);
                for (const float x : {-.2F, .0F, .2F})
                    m.box(f, {x - .06F, -.145F, .12F}, {x + .06F, .145F, .21F});
                break;
            default:
                m.use(steel).rod(f.o, f.at({0, 0, .95F}), .018F, 6),
                    m.use(dark).box(f, {-.14F, -.02F, .9F}, {.14F, .02F, .99F});
                for (const float x : {-.09F, .0F, .09F})
                    m.use(lamp).box(f, {x - .03F, -.03F, .92F}, {x + .03F, .03F, .97F});
                m.use(yellow).box(f, {-.14F, -.09F, 0}, {.14F, .09F, .13F});
            }
        });
    scatter(
        r, 16000, {-15, -15}, {15, 15}, .16F,
        [&](P2 p) {
            return ground.gap(p) > .17F && ground.room(p) > .1F && lake(p) > 1.F &&
                   fbm(p.x * 1.2F, p.y * 1.2F, 3, 44) > .53F;
        },
        [&](P2 p) {
            const float k = std::min(ground.room(p) * .6F, r(.025F, .1F));
            boulder(m.use(stone), lift(p, ground.at(p)), {k * 1.3F, k, k * .8F}, r, 6);
        });
    const int scrub = s.add(leaves(rgb(0x6f7a3a), rgb(0x8f8a4a), .2F));
    scatter(
        r, 9000, {-15, -15}, {15, 15}, .2F,
        [&](P2 p) {
            return free(p, .15F) && ground.room(p) > .14F &&
                   std::max(ground.at(p) - .7F, -.6F - ground.at(p)) > 0 &&
                   fbm(p.x * .9F, p.y * .9F, 3, 45) > .52F;
        },
        [&](P2 p) {
            m.use(scrub), tuft(m, lift(p, ground.at(p)), 16,
                               std::min(ground.room(p), r(.08F, .17F)), r, .06F);
        });
    // Barges on the river.
    for (const V &c : {V{-6.2F, -7.75F, .06F}, {1.6F, -7.95F, -.04F}, {7.4F, -7.4F, .1F}}) {
        const Frame f = place(uv(c.x, c.y), -.47F, 1).moved({0, 0, 0}),
                    g = place(f.o, uv_yaw + c.z);
        m.use(red).prism(g.moved({0, 0, -.05F}),
                         {{-1.1F, -.28F}, {1.F, -.28F}, {1.3F, 0}, {1.F, .28F}, {-1.1F, .28F}},
                         .2F),
            m.use(dark).box(g, {-.75F, -.2F, .15F}, {.95F, .2F, .17F});
        for (int i = 0; i < 90; ++i) {
            const float x = r(-.7F, .9F), y = r(-.17F, .17F), k = r(.04F, .08F);
            boulder(
                m.use(copper),
                g.at({x, y, .17F + .16F * (1 - std::abs(y) / .2F) * (.7F + .3F * std::sin(x * 7))}),
                {k, k, k * .8F}, r, 6);
        }
        m.use(white).box(g, {-1.06F, -.17F, .15F}, {-.8F, .17F, .42F}),
            m.use(pane).box(g, {-1.07F, -.175F, .3F}, {-.79F, .175F, .37F}),
            m.use(red).box(g, {-1.09F, -.2F, .42F}, {-.77F, .2F, .44F});
    }

    s.air = [](V p, V c) { // dust in the low light
        const P2 q = to_uv(flat(p));
        c = mix(c, V{.78F, .58F, .42F},
                .08F + .3F * smooth(7.F, 13.F, q.y) +
                    .13F * smooth(.0F, -.7F, p.z) *
                        smooth(.42F, .62F, fbm(q.x * .5F, q.y * .6F, 3, 51)));
        return c;
    };
    mark(w, road, steel, {.paint = V{.9F, .86F, .76F}, .edges = true});
    start_gantry(w, {.post = steel, .board = yellow, .checks = checker(w), .lamp = dark});
    start_marks(w, white, checker(w));
    paint_records(w);
}

const Register add{{13, "deepcut", "Deepcut", "Open-cast copper mine",
                    "Flat out over the conveyor bridge, then down the haul road that winds back "
                    "under it three times.",
                    3,
                    "the longest straight of the league on a bridge, a road that weaves under "
                    "itself three times, a deep pit",
                    layout, dress}};

} // namespace
} // namespace studio
