#include "../catalogue.hpp"
#include "../props.hpp"

#include <cmath>

namespace studio {
namespace {

// A palace garden in the morning. The road turns through a clipped hedge maze,
// crosses a canal, circles a fountain on a bastion and climbs to the roof of
// the palace, whose promenade it follows from end to end before a long ramp
// brings it down again. A gap in the first hedge is the false way.
constexpr float walk = -6.5F, terrace = 8.6F, cut_v = 3.5F;
constexpr float court_u = 5.5F, court_v = 1.3F, canal_u = 4.9F;

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 4, t.extent = 18, t.laps = 1;
    w.margin_y = 450.F;
    auto &road =
        t.road("garden",
               Path::smooth(
                   {at_uv(-10.000F, -6.500F, 0.000F, 1.3F), at_uv(-9.250F, -6.500F, 0.000F, 1.3F),
                    at_uv(-8.926F, -6.457F, 0.000F, 1.3F),  at_uv(-8.625F, -6.333F, 0.000F, 1.3F),
                    at_uv(-8.366F, -6.134F, 0.000F, 1.3F),  at_uv(-8.167F, -5.875F, 0.000F, 1.3F),
                    at_uv(-8.043F, -5.574F, 0.000F, 1.3F),  at_uv(-8.000F, -5.250F, 0.000F, 1.3F),
                    at_uv(-8.000F, 3.750F, 0.000F, 1.3F),   at_uv(-7.957F, 4.074F, 0.000F, 1.3F),
                    at_uv(-7.833F, 4.375F, 0.000F, 1.3F),   at_uv(-7.634F, 4.634F, 0.000F, 1.3F),
                    at_uv(-7.375F, 4.833F, 0.000F, 1.3F),   at_uv(-7.074F, 4.957F, 0.000F, 1.3F),
                    at_uv(-6.750F, 5.000F, 0.000F, 1.3F),   at_uv(-6.250F, 5.000F, 0.000F, 1.3F),
                    at_uv(-5.926F, 4.957F, 0.000F, 1.3F),   at_uv(-5.625F, 4.833F, 0.000F, 1.3F),
                    at_uv(-5.366F, 4.634F, 0.000F, 1.3F),   at_uv(-5.167F, 4.375F, 0.000F, 1.3F),
                    at_uv(-5.043F, 4.074F, 0.000F, 1.3F),   at_uv(-5.000F, 3.750F, 0.000F, 1.3F),
                    at_uv(-5.000F, -1.750F, 0.000F, 1.3F),  at_uv(-4.957F, -2.074F, 0.000F, 1.3F),
                    at_uv(-4.833F, -2.375F, 0.000F, 1.3F),  at_uv(-4.634F, -2.634F, 0.000F, 1.3F),
                    at_uv(-4.375F, -2.833F, 0.000F, 1.3F),  at_uv(-4.074F, -2.957F, 0.000F, 1.3F),
                    at_uv(-3.750F, -3.000F, 0.000F, 1.3F),  at_uv(-3.250F, -3.000F, 0.000F, 1.3F),
                    at_uv(-2.926F, -2.957F, 0.000F, 1.3F),  at_uv(-2.625F, -2.833F, 0.000F, 1.3F),
                    at_uv(-2.366F, -2.634F, 0.000F, 1.3F),  at_uv(-2.167F, -2.375F, 0.000F, 1.3F),
                    at_uv(-2.043F, -2.074F, 0.000F, 1.3F),  at_uv(-2.000F, -1.750F, 0.000F, 1.3F),
                    at_uv(-2.000F, 3.750F, 0.000F, 1.3F),   at_uv(-1.957F, 4.074F, 0.000F, 1.3F),
                    at_uv(-1.833F, 4.375F, 0.000F, 1.3F),   at_uv(-1.634F, 4.634F, 0.000F, 1.3F),
                    at_uv(-1.375F, 4.833F, 0.000F, 1.3F),   at_uv(-1.074F, 4.957F, 0.000F, 1.3F),
                    at_uv(-0.750F, 5.000F, 0.000F, 1.3F),   at_uv(-0.250F, 5.000F, 0.000F, 1.3F),
                    at_uv(0.074F, 4.957F, 0.000F, 1.3F),    at_uv(0.375F, 4.833F, 0.000F, 1.3F),
                    at_uv(0.634F, 4.634F, 0.000F, 1.3F),    at_uv(0.833F, 4.375F, 0.000F, 1.3F),
                    at_uv(0.957F, 4.074F, 0.000F, 1.3F),    at_uv(1.000F, 3.750F, 0.000F, 1.3F),
                    at_uv(1.000F, -5.250F, 0.000F, 1.3F),   at_uv(1.043F, -5.574F, 0.000F, 1.3F),
                    at_uv(1.167F, -5.875F, 0.000F, 1.3F),   at_uv(1.366F, -6.134F, 0.000F, 1.3F),
                    at_uv(1.625F, -6.333F, 0.000F, 1.3F),   at_uv(1.926F, -6.457F, 0.000F, 1.3F),
                    at_uv(2.250F, -6.500F, 0.000F, 1.3F),   at_uv(8.250F, -6.500F, 0.000F, 1.3F),
                    at_uv(8.574F, -6.457F, 0.008F, 1.3F),   at_uv(8.875F, -6.333F, 0.030F, 1.3F),
                    at_uv(9.134F, -6.134F, 0.067F, 1.3F),   at_uv(9.333F, -5.875F, 0.114F, 1.3F),
                    at_uv(9.457F, -5.574F, 0.168F, 1.3F),   at_uv(9.500F, -5.250F, 0.227F, 1.3F),
                    at_uv(9.500F, -2.250F, 0.773F, 1.3F),   at_uv(9.457F, -1.926F, 0.832F, 1.3F),
                    at_uv(9.333F, -1.625F, 0.886F, 1.3F),   at_uv(9.134F, -1.366F, 0.933F, 1.3F),
                    at_uv(8.875F, -1.167F, 0.970F, 1.3F),   at_uv(8.574F, -1.043F, 0.992F, 1.3F),
                    at_uv(8.250F, -1.000F, 1.000F, 1.3F),   at_uv(5.500F, -1.000F, 1.000F, 1.3F),
                    at_uv(4.988F, -0.942F, 1.000F, 1.3F),   at_uv(4.502F, -0.772F, 1.000F, 1.3F),
                    at_uv(4.066F, -0.498F, 1.000F, 1.3F),   at_uv(3.702F, -0.134F, 1.000F, 1.3F),
                    at_uv(3.428F, 0.302F, 1.000F, 1.3F),    at_uv(3.258F, 0.788F, 1.000F, 1.3F),
                    at_uv(3.200F, 1.300F, 1.000F, 1.3F),    at_uv(3.258F, 1.812F, 1.000F, 1.3F),
                    at_uv(3.428F, 2.298F, 1.000F, 1.3F),    at_uv(3.702F, 2.734F, 1.000F, 1.3F),
                    at_uv(4.066F, 3.098F, 1.000F, 1.3F),    at_uv(4.502F, 3.372F, 1.000F, 1.3F),
                    at_uv(4.988F, 3.542F, 1.000F, 1.3F),    at_uv(5.500F, 3.600F, 1.000F, 1.3F),
                    at_uv(7.500F, 3.600F, 1.000F, 1.3F),    at_uv(8.018F, 3.668F, 1.014F, 1.3F),
                    at_uv(8.500F, 3.868F, 1.054F, 1.3F),    at_uv(8.914F, 4.186F, 1.117F, 1.3F),
                    at_uv(9.232F, 4.600F, 1.200F, 1.3F),    at_uv(9.432F, 5.082F, 1.296F, 1.3F),
                    at_uv(9.500F, 5.600F, 1.400F, 1.3F),    at_uv(9.500F, 6.600F, 1.600F, 1.3F),
                    at_uv(9.432F, 7.118F, 1.704F, 1.3F),    at_uv(9.232F, 7.600F, 1.800F, 1.3F),
                    at_uv(8.914F, 8.014F, 1.883F, 1.3F),    at_uv(8.500F, 8.332F, 1.946F, 1.3F),
                    at_uv(8.018F, 8.532F, 1.986F, 1.3F),    at_uv(7.500F, 8.600F, 2.000F, 1.3F),
                    at_uv(-10.000F, 8.600F, 2.000F, 1.3F),  at_uv(-10.518F, 8.532F, 1.991F, 1.3F),
                    at_uv(-11.000F, 8.332F, 1.965F, 1.3F),  at_uv(-11.414F, 8.014F, 1.922F, 1.3F),
                    at_uv(-11.732F, 7.600F, 1.868F, 1.3F),  at_uv(-11.932F, 7.118F, 1.804F, 1.3F),
                    at_uv(-12.000F, 6.600F, 1.735F, 1.3F),  at_uv(-12.000F, -5.250F, 0.166F, 1.3F),
                    at_uv(-11.957F, -5.574F, 0.123F, 1.3F), at_uv(-11.833F, -5.875F, 0.083F, 1.3F),
                    at_uv(-11.634F, -6.134F, 0.048F, 1.3F), at_uv(-11.375F, -6.333F, 0.022F, 1.3F),
                    at_uv(-11.074F, -6.457F, 0.006F, 1.3F), at_uv(-10.750F, -6.500F, 0.000F, 1.3F)},
                   true, .3F));
    const auto at = [&](float u, float v) { return road.path.where(uv(u, v)); };
    // The false way: a cut across the top of the first bend, narrower and rough.
    const float leave = at(-8.F, cut_v), rejoin = at(-5.F, cut_v);
    auto &cut = t.road("cut", Path::smooth({at_uv(-8.F, cut_v, 0, .9F), at_uv(-7.F, cut_v, 0, .9F),
                                            at_uv(-6.F, cut_v, 0, .9F), at_uv(-5.F, cut_v, 0, .9F)},
                                           false, .3F));
    cut.rough.set(0.F, cut.path.length(), 1.F);
    t.branches.push_back({1, leave, rejoin, {}});
    t.start = at(-10.F, walk);
    t.checkpoints = {at(-5.F, 0.F), at(1.F, 0.F),      at(9.5F, -4.F),
                     at(9.5F, 5.F), at(-2.F, terrace), at(-12.F, 0.F)};
    t.fall = [](P2) { return -.8F; };
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route(), &cut = t.roads[1];
    const Path &path = road.path;
    const auto at = [&](float u, float v) { return path.where(uv(u, v)); };
    sun(s, 2, 40, {2.15F, 1.85F, 1.4F}, rgb(0x5f80b4), rgb(0xa8a49c), .03F);
    s.saturation = 1.05F, s.bloom = .1F;
    const float bridge_from = at(3.7F, walk), bridge_to = at(6.1F, walk), up = at(9.5F, -5.6F),
                down = at(-12.F, -5.6F);
    const auto in_canal = [](P2 q) { return q.y < -1.75F ? std::abs(q.x - canal_u) : 9.F; };
    Land ground(
        t,
        [&](P2 p) {
            const P2 q = to_uv(p);
            if (in_canal(q) < .8F) return -.42F;
            const bool raised = q.y > -1.F && q.y < 3.6F && q.x < 9.7F &&
                                (q.x > court_u || std::hypot(q.x - court_u, q.y - court_v) < 2.3F);
            return raised ? .985F : -.014F;
        },
        .02F, .12F);
    ground.skip("garden", bridge_from, bridge_to).skip("garden", up, down);

    // ---- grounds
    const auto speckle = [](V p, int seed) {
        return .62F + .38F * noise(p * 46.F, seed) + .3F * (noise(p * 17.F, seed + 1) - .5F);
    };
    const int lawn = s.add([speckle](const Hit &h, Look &l) {
        const P2 p = flat(h.p), q = to_uv(p);
        const float fine = fbm(p.x * 24, p.y * 24, 4, 3),
                    band = fract(q.x / .62F) < .5F ? 1.F : 0.F;
        const V grass = mix(rgb(0x5f8f38), rgb(0x79a849), band) * (.74F + .42F * fine);
        const V gravel = mix(rgb(0xd9c7a0), rgb(0xbca67c), fbm(p.x * 1.4F, p.y * 1.4F, 4, 4)) *
                         (.8F + .3F * noise(p.x * 70, p.y * 70, 5));
        const V box = rgb(0x35601f) * speckle(h.p, 6);
        V c = grass;
        const auto bed = [&](P2 o, P2 half,
                             int kind) { // a bed of box scrolls, flowers and coloured gravel
            const P2 d{q.x - o.x, q.y - o.y};
            const float edge = std::min(half.x - std::abs(d.x), half.y - std::abs(d.y));
            if (edge < -.24F) return;
            if (edge < 0) {
                c = gravel;
                return;
            }
            if (edge < .07F || (edge > .27F && edge < .33F)) {
                c = box;
                return;
            }
            const float x = std::abs(d.x), y = std::abs(d.y);
            if (edge < .27F) {
                const Cells f = cells(p.x * 13, p.y * 13, 8);
                c = f.near < .4F
                        ? (kind == 0   ? mix(rgb(0xd8286a), rgb(0xf27aa8), hash(f.id, 1, 9))
                           : kind == 1 ? mix(rgb(0xf2c02a), rgb(0xf08a1e), hash(f.id, 1, 9))
                                       : mix(rgb(0x7a4ac0), rgb(0xc8a8f0), hash(f.id, 1, 9)))
                        : box;
                return;
            }
            c = mix(rgb(0xf0e6d0), rgb(0xd8c8a8), fine);
            const float a = std::sin(x * 6.4F + 2.1F * std::sin(y * 5.2F)) +
                            std::cos(y * 7.4F + 1.7F * std::sin(x * 4.4F)),
                        b = std::sin(x * 3.1F - y * 4.6F + 1.2F * std::sin(x * 7.F));
            if (std::abs(a) < .27F)
                c = box;
            else if (a > .27F && b > .62F)
                c = kind == 1 ? rgb(0xc83a2c) * (.7F + .5F * fine)
                              : rgb(0xb8482c) * (.8F + .4F * fine);
            else if (a < -1.25F)
                c = grass;
        };
        if (q.y < -7.35F)
            for (int i = -4; i < 4; ++i)
                bed({-10.35F + 3.55F * static_cast<float>(i + 4) + (i > -1 ? .75F : 0.F), -8.8F},
                    {1.42F, .98F}, (i + 9) % 3);
        if (q.y > 5.8F && q.y < 8.2F) c = gravel;
        if (q.x > court_u - 3.9F && q.x < 9.7F && h.p.z > .5F) {
            const float ring = std::hypot(q.x - court_u, q.y - court_v),
                        turn = std::atan2(q.y - court_v, q.x - court_u);
            c = mix(rgb(0xd2c6ac), rgb(0xb0a286),
                    hash(static_cast<int>(ring / .28F),
                         static_cast<int>(std::floor(turn / (2 * pi) * 26)), 10)) *
                (.86F + .2F * fine);
            if (to_line(ring, .28F) < .01F || to_line(turn * ring, 2 * pi / 26 * ring) < .01F)
                c = c * .6F;
        }
        for (const float u : {-6.5F, -3.5F, -.5F})
            if (std::abs(q.x - u) < .5F && q.y > -2.6F && q.y < 4.6F) {
                const Cells f = cells(p.x * 12, p.y * 12, 11);
                c = f.near < .38F
                        ? (u < -6   ? mix(rgb(0xe23a72), rgb(0xf6a0c0), hash(f.id, 1, 12))
                           : u < -3 ? mix(rgb(0xf6cf3a), rgb(0xf4ecd8), hash(f.id, 1, 12))
                                    : mix(rgb(0x6a4ac8), rgb(0xb8a0f0), hash(f.id, 1, 12)))
                        : rgb(0x3f6a24) * speckle(h.p, 13);
            }
        l.color = c;
        if (h.n.z < .6F) l.color = rgb(0xb8aa8c) * (.7F + .3F * fine);
    });
    ground.lay(m, lawn, {-24, -24}, {24, 24}, .055F, [&](P2 p) {
        const P2 q = to_uv(p);
        return std::abs(q.x + 1.3F) < 14.8F && q.y > -12.F && q.y < 18.F;
    });

    // ---- the road
    const int gravel = s.add([](const Hit &h, Look &l) {
        const float n = fbm(h.p.x * 1.6F, h.p.y * 1.6F, 5, 14),
                    grit = noise(h.p.x * 80, h.p.y * 80, 15), side = std::abs(h.t.y);
        l.color =
            mix(rgb(0xe0cfa6), rgb(0xc4ad80), n) * (.82F + .26F * grit) *
            (1 - .16F * smooth(.09F, .02F, std::abs(side - .17F + .02F * std::sin(h.t.x * 2))));
        const float edge = h.t.z / 2 - side;
        if (edge < .05F)
            l.color = rgb(0xd8d0bc) *
                      (to_line(h.t.x, .22F) < .006F ? .5F : .8F + .25F * noise(h.p * 20.F, 16));
    });
    const int paving = s.add([](const Hit &h, Look &l) {
        const float x = h.t.x / .325F, y = h.t.y / .325F, fine = fbm(h.p.x * 18, h.p.y * 18, 4, 17);
        const int a = static_cast<int>(std::floor(x)), b = static_cast<int>(std::floor(y));
        l.color = ((a + b) & 1 ? rgb(0xe4dccb) : rgb(0xb0725a)) *
                  (.78F + .14F * hash(a, b, 18) + .2F * fine);
        const float joint = std::min(to_line(h.t.x, .325F), to_line(h.t.y, .325F));
        l.color = l.color * (.6F + .4F * smooth(.002F, .01F, joint)) *
                  (1 - .12F * smooth(.1F, .02F, std::abs(std::abs(h.t.y) - .17F)));
        if (h.t.z / 2 - std::abs(h.t.y) < .06F) l.color = rgb(0xd8d0bc) * (.85F + .2F * fine);
        l.shine = .25F, l.mirror = .02F;
    });
    pave(m, road, gravel, {.from = 0, .to = bridge_from}),
        pave(m, road, paving, {.from = bridge_from, .to = down, .thick = .06F}),
        pave(m, road, gravel, {.from = down});
    pave(m, cut, s.add(dirt(rgb(0x9a7a4c), rgb(0x5f4a30), 1.F)), {.lift = -.003F});

    // ---- masonry under everything that is raised
    const int ashlar = s.add([](const Hit &h, Look &l) {
        const float row = std::floor(h.t.y / .13F), x = h.t.x / .3F + fract(row * .5F),
                    fine = fbm(h.p * 14.F, 4, 19);
        l.color = mix(rgb(0xe2d6ba), rgb(0xc4b490),
                      hash(static_cast<int>(std::floor(x)), static_cast<int>(row), 20)) *
                  (.78F + .3F * fine);
        const float joint = std::min(to_line(h.t.y, .13F), to_line(x, 1.F) * .3F);
        l.color = l.color * (.62F + .38F * smooth(.002F, .012F, joint));
        l.color = mix(l.color, rgb(0x6f7a4a),
                      .4F * smooth(.5F, .7F, fbm(h.p * 2.F, 4, 21)) * smooth(.5F, .0F, h.p.z));
    }),
              white_stone = s.add([](const Hit &h, Look &l) {
                  l.color = rgb(0xe6dfcc) * (.8F + .2F * fbm(h.p * 11.F, 4, 22));
              }),
              shade = s.add(plain(rgb(0x2a2c30), .15F));
    const auto skirt = [&](float from, float to, int side) {
        V last{};
        float foot_last = 0;
        bool first = true;
        for (float a = from; a <= to; a += .07F) {
            const V p = road.on(a, static_cast<float>(side) * (path.at(a).width / 2 + .1F), -.012F);
            const P2 out = unit(flat(p - road.on(a, 0)));
            const float foot =
                std::min(ground.at(flat(p) + out * .2F), ground.at(flat(p) + out * .05F)) - .04F;
            if (!first &&
                last.z - foot_last > .06F) { // both faces, as either may look at the viewer
                const std::array<V, 4> c{lift(flat(last), foot_last), lift(flat(p), foot), p, last},
                    tex{V{a, foot_last, 0}, V{a + .07F, foot, 0}, V{a + .07F, p.z, 0},
                        V{a, last.z, 0}};
                m.use(ashlar).flat(c, tex), m.flat(std::array{c[3], c[2], c[1], c[0]},
                                                   std::array{tex[3], tex[2], tex[1], tex[0]});
            }
            last = p, foot_last = foot, first = false;
        }
    };
    for (const int side : {-1, 1}) skirt(up, down, side), skirt(bridge_from, bridge_to, side);
    const auto wall_between = [&](P2 a, P2 b, float low, float high) {
        const float l = length(b - a);
        m.use(ashlar).flat(std::array{lift(a, low), lift(b, low), lift(b, high), lift(a, high)},
                           std::array{V{0, low, 0}, V{l, low, 0}, V{l, high, 0}, V{0, high, 0}});
        m.flat(std::array{lift(a, high), lift(b, high), lift(b, low), lift(a, low)},
               std::array{V{0, high, 0}, V{l, high, 0}, V{l, low, 0}, V{0, low, 0}});
    };
    wall_between(uv(9.72F, -.9F), uv(9.72F, 3.6F), -.05F, 1.F);
    for (const float side : {-1.F, 1.F})
        for (const auto &[v0, v1] : {std::pair{-10.4F, -7.F}, {-6.F, -1.7F}}) {
            wall_between(uv(canal_u + side * .8F, v0), uv(canal_u + side * .8F, v1), -.45F, .03F);
            m.use(white_stone)
                .box(place(lift(uv(canal_u + side * .86F, (v0 + v1) / 2), -.02F), uv_yaw),
                     {.14F, v1 - v0, .06F});
        }

    // ---- balustrades on stone, hedges on earth
    const auto balustrade = [&](const Line3 &line, float high) {
        sweep(m.use(white_stone), line, {{-.05F, 0}, {-.05F, .03F}, {.05F, .03F}, {.05F, 0}},
              false),
            sweep(m.use(white_stone), line,
                  {{-.045F, high - .03F},
                   {-.055F, high - .015F},
                   {-.055F, high},
                   {.055F, high},
                   {.055F, high - .015F},
                   {.045F, high - .03F}},
                  false, true);
        const float k = high - .055F;
        every(line, .085F, [&](const Frame &f, int i) {
            if (i % 14 == 0) {
                m.use(white_stone).box(f, {.1F, .11F, high + .02F});
                return;
            }
            m.use(white_stone)
                .lathe(f.moved({0, 0, .028F}),
                       {{.016F, 0}, {.027F, .3F * k}, {.012F, .75F * k}, {.02F, k}}, 8);
        });
    };
    const int box_ = s.add([speckle](const Hit &h, Look &l) {
        const float k = speckle(h.p, 23), n = fbm(h.p * 2.F, 3, 24);
        l.color = mix(rgb(0x3f7026), rgb(0x5f8f34), n + .35F * h.n.z - .2F) * k * k * 1.12F;
        bump(l, h.p, .011F, .035F, [](V p) { return noise(p * 42.F, 25); });
    });
    const auto hedge = [&](const Line3 &line, float from, float thick, float want) {
        std::vector<Frame> frames;
        every(line, .06F, [&](const Frame &f, int) { frames.push_back(f); });
        std::vector<float> high;
        for (const Frame &f : frames)
            high.push_back(std::clamp(std::min(ground.room(flat(f.at({0, -from, 0}))),
                                               ground.room(flat(f.at({0, -from - thick, 0})))) +
                                          .03F,
                                      .09F, want));
        for (int pass = 0; pass < 2; ++pass) {
            std::vector<float> smoothed = high;
            for (std::size_t i = 0; i < high.size(); ++i) {
                float low = 9;
                for (int j = -6; j <= 6; ++j)
                    low = std::min(
                        low, high[static_cast<std::size_t>(std::clamp(
                                 static_cast<int>(i) + j, 0, static_cast<int>(high.size()) - 1))]);
                smoothed[i] = low;
            }
            if (pass == 0)
                high = smoothed;
            else
                for (std::size_t i = 0; i < high.size(); ++i) {
                    float sum = 0;
                    int n = 0;
                    for (int j = -5; j <= 5; ++j) {
                        const int q = static_cast<int>(i) + j;
                        if (q >= 0 && q < static_cast<int>(high.size()))
                            sum += high[static_cast<std::size_t>(q)], ++n;
                    }
                    smoothed[i] = sum / static_cast<float>(n);
                }
            high = smoothed;
        }
        std::vector<V> last;
        for (std::size_t i = 0; i < frames.size(); ++i) {
            const Frame &f = frames[i];
            const float h = high[i];
            std::vector<V> now;
            for (const P2 c : {P2{0, -.02F},
                               {.0F, .34F},
                               {0, .68F},
                               {.06F, .97F},
                               {.35F, 1.F},
                               {.65F, 1.F},
                               {.94F, .97F},
                               {1, .68F},
                               {1, .34F},
                               {1, -.02F}}) {
                V p = f.at({0, -from - thick * c.x, 0});
                p.z = ground.at(flat(p)) + h * c.y;
                const float n = noise(p * 13.F, 26) - .5F;
                now.push_back(p +
                              (f.y * (c.x < .5F ? 1.F : -1.F) + V{0, 0, c.y > .9F ? 1.F : 0.F}) *
                                  (n * .035F));
            }
            if (!last.empty())
                for (std::size_t j = 0; j + 1 < now.size(); ++j)
                    m.use(box_).flat({last[j], now[j], now[j + 1], last[j + 1]}),
                        m.flat({last[j + 1], now[j + 1], now[j], last[j]});
            else
                for (std::size_t j = 1; j + 2 < now.size(); ++j)
                    m.use(box_).flat({now[0], now[j], now[j + 1]}),
                        m.flat({now[0], now[j + 1], now[j]});
            if (i + 1 == frames.size())
                for (std::size_t j = 1; j + 2 < now.size(); ++j)
                    m.use(box_).flat({now[0], now[j], now[j + 1]}),
                        m.flat({now[0], now[j + 1], now[j]});
            last = now;
        }
    };
    const auto high_at = [&](P2 p) {
        float z = 0;
        const auto n = path.nearest(p);
        const float a = n.s;
        z = (a > up - .05F && a < down + .05F) || (a > bridge_from - .25F && a < bridge_to + .25F)
                ? 1.F
                : 0.F;
        return z > .5F && n.distance < .9F ? 1 : 0;
    };
    for (const auto &wall : t.walls)
        for (const auto &[kind, part] : split(beside(wall, 0), high_at)) {
            if (part.points.size() < 2) continue;
            if (kind == 1) {
                Line3 moved = part;
                for (V &p : moved.points) {
                    const auto n = path.nearest(flat(p));
                    p = lift(flat(p) + unit(flat(p) - flat(road.on(n.s, 0))) * .055F, p.z);
                }
                // The near side stays low, or it would hide a car that hugs it.
                for (const auto &[front, piece] :
                     split(moved, [&](P2 p) { return near_side(road, p) ? 1 : 0; }))
                    if (piece.points.size() > 1) balustrade(piece, front ? .08F : .13F);
            } else
                hedge(part, .03F, .2F, .27F);
        }

    // ---- clipped shapes
    std::vector<std::pair<P2, float>> kept;
    const auto topiary = [&](P2 p, int kind, float want) {
        const float z = ground.at(p), h = std::min(want, ground.room(p) - .02F);
        if (h < .16F) return;
        kept.push_back({p, .2F});
        const Frame f = place(lift(p, z - .01F), r(0, 6.3F));
        m.use(box_);
        const auto rough = [](int seed) {
            return [seed](V d) { return .09F * (noise(d * 6.F, seed) - .5F); };
        };
        switch (kind) {
        case 0:
            m.lathe(f, {{h * .3F, 0}, {h * .32F, h * .05F}, {h * .16F, h * .55F}, {.0F, h}}, 24);
            break;
        case 1:
            m.blob(f.moved({0, 0, h * .3F}), h * .3F, 18, rough(1)),
                m.blob(f.moved({0, 0, h * .7F}), h * .19F, 16, rough(2)),
                m.blob(f.moved({0, 0, h * .93F}), h * .1F, 12, rough(3));
            break;
        case 2: {
            m.lathe(f, {{h * .1F, 0}, {h * .02F, h * .96F}, {0, h}}, 14);
            std::vector<V> turn;
            std::vector<float> size;
            for (int i = 0; i <= 60; ++i) {
                const float x = static_cast<float>(i) / 60, a = x * 4 * 2 * pi,
                            d = h * .2F * (1 - x);
                turn.push_back(f.at({std::cos(a) * d, std::sin(a) * d, h * (.07F + .9F * x)})),
                    size.push_back(h * mix(.11F, .03F, x));
            }
            m.tube(turn, size, 9);
        } break;
        default:
            m.lathe(f,
                    {{h * .26F, 0},
                     {h * .27F, h * .3F},
                     {h * .2F, h * .34F},
                     {h * .08F, h * .36F},
                     {h * .07F, h * .5F},
                     {0, h * .5F}},
                    22),
                m.blob(f.moved({0, 0, h * .7F}), h * .24F, 18, rough(4));
            break;
        }
    };
    int turn = 0;
    for (const float u : {-6.5F, -3.5F, -.5F})
        for (float v = -2.F; v < 5.F; v += 1.35F)
            if (ground.gap(uv(u, v)) > .5F) topiary(uv(u, v), turn++ % 3, .7F);
    for (float v = -4.8F; v < 5.5F; v += 1.5F) topiary(uv(-10.F, v), turn++ % 4, .85F);
    for (const float u : {-7.F, -6.2F, -3.9F, -3.1F, -.6F, .0F})
        for (const float v : {-4.6F, -4.F})
            if (ground.gap(uv(u, v)) > .3F) topiary(uv(u, v), 3, .7F);
    for (const float u : {2.35F, 3.3F, 6.5F, 7.4F, 8.2F})
        for (const float v : {-5.F, -4.1F, -3.2F, -2.3F})
            if (ground.gap(uv(u, v)) > .35F) topiary(uv(u, v), u < 3 || u > 8 ? 0 : 1, .62F);
    for (int i = 0; i < 9; ++i) {
        const float u = -12.1F + 3.55F * static_cast<float>(i) + (i > 3 ? .75F : 0.F);
        if (std::abs(u - canal_u) > 1.1F)
            topiary(uv(u, -8.F), 2, .75F), topiary(uv(u, -9.5F), 0, .8F);
    }

    // ---- water
    const int water = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        l.color = mix(rgb(0x3f8a8c), rgb(0x1f5a6a), fbm(q.x * 1.6F, q.y * 1.6F, 4, 27)),
        l.mirror = .3F, l.shine = 1.F, l.shine_size = 120;
        bump(l, h.p, .012F, .03F, [](V p) { return fbm(p.x * 6, p.y * 6, 3, 28); });
    }),
              spray = s.add([](const Hit &h, Look &l) {
                  const P2 q = to_uv(flat(h.p));
                  l.color = mix(rgb(0x9cc4d4), rgb(0xf4faff), noise(q.x * 34, h.p.z * 5, 29)),
                  l.through = V{.4F, .42F, .44F};
              });
    m.use(water).flat(
        {lift(uv(canal_u - .82F, -10.4F), -.2F), lift(uv(canal_u + .82F, -10.4F), -.2F),
         lift(uv(canal_u + .82F, -1.6F), -.2F), lift(uv(canal_u - .82F, -1.6F), -.2F)});
    const auto jet = [&](V foot, float high, float wide, int arms) {
        for (int k = 0; k < arms; ++k) {
            const P2 d = polar(static_cast<float>(k) * 2 * pi / static_cast<float>(arms));
            std::vector<V> arc;
            std::vector<float> size;
            for (int i = 0; i <= 12; ++i) {
                const float x = static_cast<float>(i) / 12;
                arc.push_back(foot + lift(d * (wide * x), high * 4 * x * (1 - x))),
                    size.push_back(mix(.006F, .013F, x));
            }
            m.use(spray).tube(arc, size, 6);
        }
    };
    { // a cascade from the bastion into the canal
        for (int i = 0; i < 5; ++i) {
            const float z = .8F - .2F * static_cast<float>(i),
                        v = -1.74F - .13F * static_cast<float>(i);
            m.use(white_stone)
                .box(place(lift(uv(canal_u, v), z - .24F), uv_yaw),
                     {1.5F - .1F * static_cast<float>(4 - i), .2F, .2F});
            m.use(spray).flat({lift(uv(canal_u - .6F, v - .11F), z - .2F),
                               lift(uv(canal_u + .6F, v - .11F), z - .2F),
                               lift(uv(canal_u + .6F, v - .1F), z - .02F),
                               lift(uv(canal_u - .6F, v - .1F), z - .02F)});
            m.use(water).flat({lift(uv(canal_u - .6F, v - .1F), z - .035F),
                               lift(uv(canal_u + .6F, v - .1F), z - .035F),
                               lift(uv(canal_u + .6F, v + .1F), z - .035F),
                               lift(uv(canal_u - .6F, v + .1F), z - .035F)});
        }
        for (const float v : {-3.3F, -4.3F, -5.3F, -8.F})
            for (const float side : {-.5F, .5F})
                jet(lift(uv(canal_u + side, v), -.2F), .3F, side * -.5F, 1),
                    jet(lift(uv(canal_u, v - .2F), -.2F), .2F, .12F, 6);
    }
    const int swan = s.add(plain(rgb(0xfaf8f2), .04F)), beak = s.add(plain(rgb(0xf07a1e))),
              black = s.add(plain(rgb(0x17171a)));
    for (const auto &[u, v, a] : {std::tuple{4.5F, -8.6F, .4F},
                                  {5.2F, -9.1F, 2.2F},
                                  {5.3F, -3.8F, 4.F},
                                  {4.6F, -9.7F, 1.F}}) {
        const Frame f = place(lift(uv(u, v), -.2F), a, .8F);
        m.use(swan).blob(f.moved({0, 0, .05F}).sized(V{1.3F, .75F, .7F}), .12F, 14,
                         [](V d) { return .25F * std::max(0.F, -d.x) * std::max(0.F, d.z); });
        m.tube(std::vector<V>{f.at({.13F, 0, .07F}), f.at({.2F, 0, .15F}), f.at({.16F, 0, .25F}),
                              f.at({.19F, 0, .31F}), f.at({.25F, 0, .3F})},
               std::vector<float>{.035F, .025F, .02F, .025F, .026F}, 8),
            m.use(beak).rod(f.at({.26F, 0, .3F}), f.at({.32F, 0, .28F}), .012F, 6),
            m.use(black).ball(f.moved({.265F, 0, .31F}), .015F, 6);
    }
    // ---- the great fountain
    const auto statue = [&](V foot, float yaw, float size, int kind) {
        const Frame f = place(foot, yaw, size);
        m.use(white_stone).box(f, {.24F, .24F, .04F}),
            m.box(f.moved({0, 0, .04F}), {.18F, .18F, .2F}),
            m.box(f.moved({0, 0, .24F}), {.22F, .22F, .03F});
        if (kind == 0) {
            m.lathe(f.moved({0, 0, .27F}),
                    {{.05F, 0},
                     {.03F, .05F},
                     {.11F, .15F},
                     {.13F, .23F},
                     {.09F, .26F},
                     {.12F, .29F},
                     {0, .27F}},
                    18);
            return;
        }
        m.lathe(f.moved({0, 0, .27F}),
                {{.08F, 0},
                 {.075F, .14F},
                 {.05F, .24F},
                 {.07F, .33F},
                 {.075F, .4F},
                 {.03F, .43F},
                 {0, .44F}},
                14),
            m.ball(f.moved({0, 0, .75F}), .045F, 12);
        const float lifted = kind == 1 ? .85F : .5F;
        m.rod(f.at({0, .06F, .66F}), f.at({.06F, .17F, lifted}), .02F, 7),
            m.rod(f.at({0, -.06F, .66F}), f.at({.07F, -.13F, .52F}), .02F, 7);
    };
    {
        const V c = lift(uv(court_u, court_v), .98F);
        const Frame f = place(c);
        m.use(white_stone)
            .lathe(f,
                   {{1.34F, 0},
                    {1.34F, .05F},
                    {1.26F, .06F},
                    {1.27F, .16F},
                    {1.32F, .18F},
                    {1.32F, .22F},
                    {1.16F, .22F},
                    {1.16F, .05F}},
                   60),
            m.use(water).lathe(f, {{1.17F, .16F}, {0, .16F}}, 40);
        m.use(white_stone)
            .lathe(f,
                   {{.3F, .1F},
                    {.2F, .24F},
                    {.09F, .34F},
                    {.1F, .4F},
                    {.52F, .5F},
                    {.56F, .55F},
                    {.5F, .53F},
                    {.0F, .5F}},
                   40),
            m.use(water).lathe(f, {{.5F, .54F}, {0, .54F}}, 30),
            m.use(white_stone)
                .lathe(f, {{.1F, .5F}, {.05F, .7F}, {.26F, .8F}, {.28F, .83F}, {0, .81F}}, 30);
        jet(f.at({0, 0, .82F}), .3F, .16F, 9), jet(f.at({0, 0, .53F}), .12F, .42F, 14);
        for (int k = 0; k < 10; ++k) {
            const P2 d = polar(static_cast<float>(k) * 2 * pi / 10, 1.08F);
            jet(c + lift(d, .16F), .26F, .0F, 1);
            std::vector<V> arc;
            std::vector<float> size;
            for (int i = 0; i <= 12; ++i) {
                const float x = static_cast<float>(i) / 12;
                arc.push_back(c +
                              lift(d * (1 - .52F * x), .17F + 1.35F * x * (1 - x) + .36F * x * x)),
                    size.push_back(.009F);
            }
            m.use(spray).tube(arc, size, 6);
        }
        for (const auto &[u, v] :
             {std::pair{7.6F, -.05F}, {7.6F, 2.65F}, {8.9F, -.05F}, {8.9F, 2.65F}})
            statue(lift(uv(u, v), .985F), uv_yaw - pi / 2, .75F, u > 8 ? 0 : 1);
        for (const float v : {.7F, 1.9F}) topiary(uv(8.9F, v), 2, .6F);
    }

    // ---- the palace: its front carries the promenade
    {
        constexpr float west = -10.1F, east = 7.6F, face = 7.8F, roof = 2.F;
        const int stucco = s.add([](const Hit &h, Look &l) {
            l.color = mix(rgb(0xf0c25a), rgb(0xe0a83e), fbm(h.p * 1.3F, 4, 30)) *
                      (.88F + .16F * fbm(h.p * 16.F, 3, 31));
        }),
                  pane = s.add([](const Hit &h, Look &l) {
                      l.color = mix(rgb(0x5a7a96), rgb(0x22303f), fract(h.p.z * 1.3F)),
                      l.mirror = .3F, l.shine = 1.F;
                      if (std::min(to_line(h.t.x, .075F), to_line(h.t.y, .1F)) < .006F)
                          l.color = rgb(0xf4f0e4), l.mirror = 0;
                  }),
                  gold = s.add(metal(rgb(0xe0b040), .25F, .18F)),
                  copper = s.add([](const Hit &h, Look &l) {
                      l.color = mix(rgb(0x6fb8a0), rgb(0x4a8f7c), fbm(h.p * 4.F, 4, 32)) *
                                (.85F + .2F * noise(h.p * 30.F, 33));
                  });
        const Frame f =
            place(lift(uv(west, face), 0), uv_yaw); // x along the front, y into the house
        const float wide = east - west;
        const int bays = 27;
        const float bay = wide / bays;
        m.use(stucco).box(f, {0, .1F, -.05F}, {wide, .3F, roof - .02F});
        m.use(white_stone).box(f, {-.05F, .0F, -.05F}, {wide + .05F, .12F, .16F}),
            m.box(f, {0, .03F, .98F}, {wide, .12F, 1.06F}),
            m.box(f, {-.05F, -.02F, 1.84F}, {wide + .05F, .12F, 1.93F}),
            m.box(f, {-.08F, -.06F, 1.93F}, {wide + .08F, .12F, 1.985F});
        const auto window = [&](float x, float z, float a, float h, bool arch) {
            m.use(white_stone)
                .box(f, {x - a / 2 - .035F, .05F, z - .04F},
                     {x + a / 2 + .035F, .11F, z + h + .05F});
            std::vector<V> c, tex;
            const auto add_ = [&](float dx, float dz) {
                c.push_back(f.at({x + dx, .046F, z + dz})), tex.push_back({dx + .0375F, dz, 0});
            };
            add_(-a / 2, 0), add_(a / 2, 0);
            if (arch)
                for (int k = 0; k <= 10; ++k) {
                    const P2 d = polar(pi * static_cast<float>(k) / 10, a / 2);
                    add_(d.x, h - a / 2 + d.y);
                }
            else
                add_(a / 2, h), add_(-a / 2, h);
            m.use(pane).flat(c, tex);
            if (!arch)
                m.use(white_stone)
                    .prism(Frame{f.at({x, .1F, z + h + .05F}), f.x, f.z, f.y * -1.F},
                           {{-a / 2 - .06F, 0}, {a / 2 + .06F, 0}, {0, .09F}}, .07F);
        };
        const int middle = bays / 2;
        for (int i = 0; i < bays; ++i) {
            const float x = (static_cast<float>(i) + .5F) * bay;
            if (std::abs(i - middle) > 3) {
                window(x, .26F, .3F, .56F, true), window(x, 1.18F, .28F, .5F, false);
                if (i > 0)
                    m.use(white_stone)
                        .box(f, {x - bay / 2 - .045F, .04F, .16F},
                             {x - bay / 2 + .045F, .11F, 1.84F}),
                        m.use(gold).box(f, {x - bay / 2 - .06F, .02F, 1.76F},
                                        {x - bay / 2 + .06F, .11F, 1.84F});
            }
        }
        // The portico in the middle.
        const float mx = (static_cast<float>(middle) + .5F) * bay, half = 3.3F * bay;
        m.use(white_stone).box(f, {mx - half, -.62F, -.05F}, {mx + half, .1F, .1F});
        for (int k = 1; k < 5; ++k)
            m.box(f, {mx - half * .55F, -.62F - .09F * static_cast<float>(k), -.05F},
                  {mx + half * .55F, -.6F, .1F - .024F * static_cast<float>(k)});
        for (int i = middle - 2; i <= middle + 2; ++i)
            window((static_cast<float>(i) + .5F) * bay, .2F, .34F, .74F, true),
                window((static_cast<float>(i) + .5F) * bay, 1.12F, .32F, .5F, true);
        for (int k = 0; k < 8; ++k) {
            const float x = mx - half + .12F + (2 * half - .24F) * static_cast<float>(k) / 7;
            m.use(white_stone)
                .lathe(f.moved({x, -.45F, .1F}),
                       {{.09F, 0},
                        {.09F, .04F},
                        {.065F, .07F},
                        {.056F, 1.42F},
                        {.06F, 1.44F},
                        {.0F, 1.44F}},
                       20),
                m.use(gold).box(f.moved({x, -.45F, 1.52F}), {.16F, .16F, .08F}), m.use(white_stone);
        }
        m.box(f, {mx - half, -.6F, 1.6F}, {mx + half, .1F, 1.76F});
        const Frame front{f.at({mx, -.06F, 1.76F}), f.x, f.z, f.y * -1.F};
        m.use(white_stone).prism(front, {{-half - .06F, 0}, {half + .06F, 0}, {0, .34F}}, .58F),
            m.use(stucco).prism(front.moved({0, .03F, .581F}),
                                {{-half + .16F, 0}, {half - .16F, 0}, {0, .255F}}, .004F),
            m.use(gold).lathe(Frame{front.at({0, .13F, .585F}), front.x, front.y, front.z},
                              {{.1F, 0}, {.1F, .02F}, {0, .035F}}, 24);
        for (const float x : {-.32F, -.2F, .2F, .32F})
            m.use(gold).ball(front.moved({x, .09F, .59F}), .035F, 10);
        // On the roof, behind the road: attic, dormers, chimneys and the dome.
        const Frame up_ = place(lift(uv(west, 9.42F), roof - .05F), uv_yaw);
        m.use(white_stone).box(up_, {-.6F, 0, 0}, {wide + .6F, .12F, .5F}),
            m.use(stucco).box(up_, {-.5F, -.02F, .1F}, {wide + .5F, .0F, .42F}),
            m.use(white_stone).box(up_, {-.66F, -.06F, .5F}, {wide + .66F, .16F, .57F});
        m.use(copper).flat({up_.at({-.6F, .1F, .57F}), up_.at({wide + .6F, .1F, .57F}),
                            up_.at({wide + .1F, 1.1F, 1.35F}), up_.at({-.1F, 1.1F, 1.35F})}),
            m.flat({up_.at({-.1F, 1.1F, 1.35F}), up_.at({wide + .1F, 1.1F, 1.35F}),
                    up_.at({wide + .1F, 3.F, 1.35F}), up_.at({-.1F, 3.F, 1.35F})});
        for (int i = 0; i < 22; ++i) {
            const float x = wide * (static_cast<float>(i) + .5F) / 22;
            if (std::abs(x - mx) < 1.5F) continue;
            const Frame d = up_.moved({x, 0, 0});
            m.use(white_stone).box(d, {-.15F, -.035F, .06F}, {.15F, -.01F, .46F}),
                m.use(pane).flat(
                    std::vector<V>{d.at({-.11F, -.04F, .1F}), d.at({.11F, -.04F, .1F}),
                                   d.at({.11F, -.04F, .42F}), d.at({-.11F, -.04F, .42F})},
                    std::vector<V>{{0, 0, 0}, {.225F, 0, 0}, {.225F, .3F, 0}, {0, .3F, 0}});
            if (i % 2) {
                m.use(white_stone).box(d, {-.2F, .1F, .57F}, {.2F, .6F, .92F}),
                    m.use(copper).cylinder(Frame{d.at({0, .08F, .92F}), d.x, d.z, d.y * -1.F}, .2F,
                                           -.55F, 24),
                    m.use(shade).box(d, {-.11F, .08F, .64F}, {.11F, .1F, .86F});
            } else
                statue(d.at({0, .05F, .57F}), uv_yaw - pi / 2, .62F, i % 4 ? 1 : 2);
        }
        const Frame dome = place(up_.at({mx, 1.25F, .3F}));
        m.use(stucco).lathe(dome, {{1.25F, 0}, {1.25F, 1.F}}, 48),
            m.use(white_stone).lathe(dome, {{1.32F, .98F}, {1.36F, 1.06F}, {1.2F, 1.1F}}, 48);
        for (int k = 0; k < 16; ++k) {
            const Frame q = dome.turned(static_cast<float>(k) * 2 * pi / 16);
            m.use(white_stone).box(q.moved({1.25F, 0, 0}), {.1F, .1F, 1.F});
            const Frame o = dome.turned((static_cast<float>(k) + .5F) * 2 * pi / 16);
            m.use(pane).box(o.moved({1.245F, 0, .25F}), {.03F, .24F, .55F});
        }
        std::vector<P2> cup;
        for (int k = 0; k <= 12; ++k) {
            const float a = pi / 2 * static_cast<float>(k) / 12;
            cup.push_back({1.2F * std::cos(a), 1.1F + 1.2F * std::sin(a)});
        }
        m.use(copper).lathe(dome, cup, 48);
        for (int k = 0; k < 8; ++k) {
            std::vector<V> rib;
            const P2 d = polar(static_cast<float>(k) * pi / 4);
            for (const P2 c : cup) rib.push_back(dome.at({d.x * c.x, d.y * c.x, c.y}));
            m.use(gold).tube(rib, std::vector<float>(rib.size(), .022F), 6);
        }
        m.use(gold).lathe(dome, {{.2F, 2.28F}, {.16F, 2.5F}, {.03F, 2.6F}, {.0F, 2.9F}}, 16);
        // Orange trees in white tubs in front of the house.
        const int orange_leaf = s.add([speckle](const Hit &h, Look &l) {
            l.color = mix(rgb(0x3f7026) * speckle(h.p, 35), rgb(0xf08a1e),
                          smooth(.72F, .76F, noise(h.p * 17.F, 34)));
        });
        for (float u = west + .5F; u < east; u += 1.05F) {
            if (std::abs(u - (west + mx)) < 1.9F) continue;
            const Frame q = place(lift(uv(u, 7.05F), 0), uv_yaw);
            m.use(white_stone).box(q, {.24F, .24F, .2F}),
                m.use(gold).box(q.moved({0, 0, .16F}), {.25F, .25F, .02F}),
                m.use(shade).rod(q.at({0, 0, .18F}), q.at({0, 0, .42F}), .018F, 7),
                m.use(orange_leaf).blob(q.moved({0, 0, .56F}), .18F, 18, [](V d) {
                    return .16F * (noise(d * 5.F, 36) - .5F);
                });
        }
    }
    // ---- people, statues and clipped limes at the edge
    const Folk crowd = folk(w);
    const int parasol = s.add(plain(rgb(0xf4ecd8), .05F)), rose = s.add(plain(rgb(0xe88aa0), .05F));
    const auto stroll = [&](float u, float v) {
        const P2 p = uv(u, v);
        const Frame f = place(lift(p, ground.at(p)), r(0, 6.3F));
        person(m, f, crowd, r);
        if (r.chance(.4F)) {
            const Frame q = f.moved({0, .03F, .0F});
            m.use(r.chance(.5F) ? parasol : rose)
                .lathe(q, {{.11F, .27F}, {.06F, .31F}, {0, .33F}}, 12),
                m.use(shade).rod(q.at({0, 0, .16F}), q.at({0, 0, .31F}), .004F, 5);
        }
    };
    for (int i = 0; i < 46; ++i) {
        const float u = r(-10.F, 7.6F);
        if (std::abs(u + 1.2F) > 1.8F) stroll(u, r(6.2F, 6.75F));
    }
    for (int i = 0; i < 24; ++i) stroll(r(7.4F, 9.4F), r(.1F, 2.5F));
    for (int i = 0; i < 60; ++i) {
        const float u = r(-13.4F, 10.6F);
        if (std::abs(u - canal_u) > 1.F) stroll(u, r(-7.62F, -7.45F));
    }
    for (int i = 0; i < 8; ++i) {
        const float u = -11.4F + 2.9F * static_cast<float>(i);
        if (std::abs(u - canal_u) > 1.1F && ground.room(uv(u, -7.4F)) > .1F)
            statue(lift(uv(u, -7.75F), -.014F), uv_yaw - pi / 2, .55F, i % 3);
    }
    const int trunk = s.add(bark(rgb(0x7a6248)));
    for (const float u : {-13.35F, -14.3F, 10.85F, 11.8F})
        for (float v = -9.6F; v < 9.5F; v += 1.45F) {
            const P2 p = uv(u, v);
            const Frame f = place(lift(p, ground.at(p) - .01F), uv_yaw);
            m.use(trunk).rod(f.o, f.at({0, 0, .5F}), .03F, 8);
            m.use(box_).blob(f.moved({0, 0, .72F}).sized(V{1, 1, .9F}), .34F, 18, [](V d) {
                const float k = std::max({std::abs(d.x), std::abs(d.y), std::abs(d.z)});
                return std::min(.45F, .72F / k - .72F) + .07F * (noise(d * 7.F, 37) - .5F);
            });
        }
    start_gantry(w, {.post = white_stone,
                     .board = s.add(plain(rgb(0x2f5a34))),
                     .checks = checker(w),
                     .lamp = shade});
    start_marks(w, white_stone, checker(w));
    paint_records(w);
}

const Register add{
    {23, "hedgerow", "Hedgerow Royale", "Palace garden in the morning",
     "Through a clipped hedge maze, over a canal, round the great fountain and across the roof of "
     "the palace. A gap in the first hedge is the false way.",
     3, "a maze of tight lanes, a round court, a long promenade on a roof, one tempting short cut",
     layout, dress}};

} // namespace
} // namespace studio
