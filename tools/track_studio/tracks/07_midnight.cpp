#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// One long noodle in a dish of sauce. It crosses itself five times, over and
// under in turn, so it is truly knotted; somebody has bitten a piece out of it.
constexpr float low = .1F, high = .74F;
struct Height {
    float s, z; // along the noodle, of 96.3
};
constexpr std::array<Height, 16> heights{{{0, high},
                                          {5.06F, low},
                                          {13.4F, high},
                                          {18.61F, low},
                                          {23.2F, .44F},
                                          {25.4F, .46F},
                                          {26.15F, .54F},
                                          {26.95F, .15F},
                                          {29.F, .1F},
                                          {38.F, .1F},
                                          {45.F, .34F},
                                          {52.97F, high},
                                          {58.09F, low},
                                          {62.38F, high},
                                          {71.32F, low},
                                          {76.25F, high}}};

P2 noodle(float x) {
    constexpr std::array<std::array<float, 4>, 4> c{{{-3.552F, 2.819F, .973F, -1.304F},
                                                     {2.104F, -7.686F, -.520F, .781F},
                                                     {1.097F, 1.878F, -3.559F, .670F},
                                                     {-1.135F, .550F, 1.808F, .985F}}};
    P2 p{-2.11F, .584F};
    for (std::size_t k = 0; k < 4; ++k) {
        const float a = 2 * pi * x * static_cast<float>(k + 1);
        p.x += c[0][k] * std::cos(a) + c[1][k] * std::sin(a),
            p.y += c[2][k] * std::cos(a) + c[3][k] * std::sin(a);
    }
    return p;
}

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 2, t.extent = 15;
    std::vector<P2> fine;
    std::vector<float> along{0};
    for (int i = 0; i <= 6000; ++i) {
        fine.push_back(noodle(static_cast<float>(i) / 6000));
        if (i)
            along.push_back(along.back() + length(fine[static_cast<std::size_t>(i)] -
                                                  fine[static_cast<std::size_t>(i) - 1]));
    }
    const float whole = along.back(), scale = 96.3F / whole;
    std::vector<Height> all(heights.begin(), heights.end());
    all.push_back({83.42F, low}), all.push_back({96.3F, high});
    std::vector<Knot> dense;
    for (std::size_t i = 0; i + 1 < fine.size(); i += 5) {
        const float s = along[i] * scale;
        std::size_t k = 0;
        while (all[k + 1].s < s) ++k;
        const P2 p = uv(fine[i].x, fine[i].y);
        dense.push_back(
            {p.x, p.y, mix(all[k].z, all[k + 1].z, smooth(all[k].s, all[k + 1].s, s)), 1.06F});
    }
    const P2 bite = noodle(.2752F); // the middle of the gap
    auto &road =
        t.road("noodle", Path::points(dense, true).graded({.keep = {{uv(bite.x, bite.y), .9F}}}));
    const float unit_ = road.path.length() / 96.3F;
    const auto at = [&](float s) { return s * unit_; };
    road.gap.set(at(26.17F), at(26.82F), 1);
    for (const float s : {0.F, 13.4F, 52.97F, 62.38F, 76.25F})
        road.level.set(at(s) - 1.5F, at(s) + 1.5F, 1),
            t.no_lines.push_back({at(s) - 1.6F, at(s) + 1.6F, 0, 0});
    for (const float s : {5.06F, 18.61F, 58.09F, 71.32F, 83.42F})
        t.no_lines.push_back({at(s) - 1.6F, at(s) + 1.6F, 0, 0});
    t.no_lines.push_back({at(24.9F), at(28.4F), 0, 0});
    t.start = at(34.F);
    for (const float s : {42.F, 49.F, 55.6F, 67.F, 80.F, 90.F, 9.4F, 22.F, 30.F})
        t.checkpoints.push_back(at(s));
    t.boosters(road, at(43.F), 0, 3);
    t.fall = [](P2) { return -.6F; };
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    const float whole = path.length();
    sun(s, 24, 36, {2.45F, 1.85F, 1.2F}, rgb(0x59668c), rgb(0xa88a74), .05F);
    s.saturation = 1.06F, s.bloom = .25F, s.bloom_from = 1.05F;
    Land dish(t, [](P2) { return 0.F; }, .05F, .06F);
    dish.skip("noodle").open_view(false);
    const auto in_dish = [](P2 p) {
        const P2 q = to_uv(p);
        return std::hypot(q.x / 13.5F, q.y / 7.7F);
    };
    const auto near_road = [&](P2 p) {
        float best = 1e9F;
        for (const float z : {low, .45F, high}) {
            const auto n = path.nearest(p, 4.F, &z);
            best = std::min(best, n.distance - n.width / 2);
        }
        return best;
    };

    // ---- dish, sauce, cloth
    const int china = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const float d = std::hypot(q.x / 13.5F, q.y / 7.7F),
                    turn = std::atan2(q.y / 7.7F, q.x / 13.5F) / (2 * pi) * 72;
        l.color = rgb(0xf1ece2) * (.95F + .06F * noise(h.p * 3.F, 2)), l.mirror = .07F,
        l.shine = 1.F, l.shine_size = 80;
        if (d > 1.1F && d < 1.107F) l.color = rgb(0x2a56a8);
        if (d > 1.03F && d < 1.085F && h.n.z > .1F) {
            const float x = fract(turn) - .5F, y = (d - 1.0575F) / .0275F;
            if (std::abs(x) * 2 + std::abs(y) < .72F && std::abs(x) * 2 + std::abs(y) > .4F)
                l.color = rgb(0x2a56a8);
            if (std::abs(x) * 2 + std::abs(y) < .2F) l.color = rgb(0xd08a2a);
        }
    });
    const Frame oval = place({0, 0, 0}, uv_yaw).sized(V{13.5F, 7.7F, 1});
    m.use(china).lathe(oval,
                       {{.9F, -.1F},
                        {.98F, -.04F},
                        {1.02F, .08F},
                        {1.05F, .15F},
                        {1.12F, .25F},
                        {1.125F, .235F},
                        {1.06F, .06F},
                        {.98F, -.3F}},
                       160);
    const int sauce = s.add([](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float n = fbm(p.x * .8F, p.y * .8F, 5, 3), fine = fbm(p.x * 7, p.y * 7, 4, 4);
        V c = mix(rgb(0xc23c14), rgb(0x92200c), n) * (.8F + .4F * fine);
        const Cells drop = cells(p.x * 2.1F, p.y * 2.1F, 5); // drops of oil
        if (const float d = drop.near; d < .3F && noise(p.x * .7F, p.y * .7F, 6) > .5F)
            c = mix(c, rgb(0xe8842a), .75F * smooth(.3F, .24F, d)), c = c * (d > .25F ? .8F : 1.F);
        const Cells herb = cells(p.x * 5.5F, p.y * 5.5F, 7);
        if (herb.near < .13F && noise(p.x * 1.3F, p.y * 1.3F, 8) > .45F) c = rgb(0x4d7a26);
        l.color = c, l.shine = 1.F, l.shine_size = 45, l.mirror = .05F;
        bump(l, h.p, .02F, .09F, [](V q) { return fbm(q.x * 2.2F, q.y * 2.2F, 5, 9); });
    });
    m.use(sauce).lathe(oval, {{.99F, -.012F}, {0, -.012F}}, 160);
    const int cloth = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const int a = static_cast<int>(std::floor(q.x / .8F)) & 1,
                  b = static_cast<int>(std::floor(q.y / .8F)) & 1;
        l.color = (a + b == 0   ? rgb(0xf0e8da)
                   : a + b == 1 ? rgb(0xd07a70)
                                : rgb(0xb83428)) *
                  (.88F + .12F * std::sin(q.x * 160) * std::sin(q.y * 160)) *
                  (.9F + .14F * fbm(q.x, q.y, 4, 10));
        bump(l, h.p, .03F, .04F, [](V p) { return fbm(p.x * .9F, p.y * .9F, 3, 11); });
    });
    m.use(cloth).flat({{-30, -30, -.31F}, {30, -30, -.31F}, {30, 30, -.31F}, {-30, 30, -.31F}});

    // ---- the noodle and its ruffles
    const auto dough = [](float glow) {
        return [=](const Hit &h, Look &l) {
            const float n = fbm(h.p.x * 1.6F, h.p.y * 1.6F, 4, 21), fine = noise(h.p * 60.F, 22),
                        along = noise(h.t.x * 1.2F, h.t.y * 26, 23);
            V c = mix(rgb(0xf0c662), rgb(0xdca544), n) * (.88F + .1F * fine + .07F * along);
            const float splash = smooth(.61F, .66F, fbm(h.p.x * 1.4F + 7, h.p.y * 1.4F, 5, 24));
            c = mix(c, rgb(0xcf5a22), .75F * splash);
            if (cells(h.p.x * 6, h.p.y * 6, 25).near < .09F && noise(h.p.x, h.p.y, 26) > .55F)
                c = rgb(0x4d7a26);
            l.color = c, l.shine = .5F + .4F * splash, l.shine_size = 30,
            l.through = V{.12F, .08F, .02F} * glow;
        };
    };
    const int pasta = s.add([base = dough(0)](const Hit &h, Look &l) {
        base(h, l);
        const float side = std::abs(h.t.y);
        l.color =
            l.color * (1 - .14F * smooth(.09F, .02F, std::abs(side - .16F))); // where cars drive
        if (side < .02F && fract(h.t.x / .5F) < .5F) l.color = rgb(0xb83a18);
    }),
              frill = s.add(dough(1));
    pave(m, road, pasta, {.thick = .05F});
    for (const auto &wall : t.walls) {
        const Line3 a = beside(wall, -.01F), b = beside(wall, .16F);
        if (a.points.size() != b.points.size()) continue;
        float along = 0;
        std::array<V, 3> last{};
        bool first = true;
        for (std::size_t i = 0; i + 1 < a.points.size(); ++i) {
            const float l = length(a.points[i + 1] - a.points[i]);
            const int parts = std::max(1, static_cast<int>(l / .035F));
            for (int j = 0; j <= parts; ++j) {
                if (j == 0 && !first) continue;
                const float x = static_cast<float>(j) / static_cast<float>(parts),
                            wave = std::sin((along + l * x) * 2 * pi / .46F),
                            up = .085F + .05F * wave;
                const V p = mix(a.points[i], a.points[i + 1], x),
                        q = mix(b.points[i], b.points[i + 1], x);
                const std::array<V, 3> now{p + V{0, 0, -.03F},
                                           mix(p, q, .45F + .1F * wave) + V{0, 0, up * .62F},
                                           mix(p, q, .72F + .34F * wave) + V{0, 0, up + .02F}};
                if (!first)
                    for (std::size_t e = 0; e < 2; ++e)
                        m.use(frill).flat({last[e], now[e], now[e + 1], last[e + 1]}),
                            m.flat({last[e + 1], now[e + 1], now[e], last[e]});
                last = now, first = false;
            }
            along += l;
        }
    }

    // ---- what else is in the dish
    const int meat = s.add([](const Hit &h, Look &l) {
        const float n = fbm(h.p * 5.F, 5, 31),
                    coat = smooth(.35F, .8F, h.n.z + .7F * (fbm(h.p * 3.F, 4, 32) - .5F));
        l.color = mix(mix(rgb(0x8a5030), rgb(0x4c2818), n), rgb(0xb83814), .8F * coat),
        l.shine = .3F + .6F * coat, l.shine_size = 30;
        bump(l, h.p, .02F, .06F, [](V p) { return fbm(p * 8.F, 4, 33); });
    });
    std::vector<std::pair<P2, float>> kept;
    const auto ball = [&](P2 c, float k) {
        const int seed = r.pick(999);
        kept.push_back({c, k});
        m.use(meat).blob(place(lift(c, k * .72F), r(0, 6.3F)), k, 26,
                         [seed](V d) { return .16F * (fbm(d * 2.4F, 4, seed) - .5F); });
    };
    // Meatballs carry the noodle where it is high.
    for (float a = 0; a < whole; a += .5F) {
        const auto p = path.at(a);
        if (p.p.z < .4F) continue;
        const float k = (p.p.z - .06F) / 1.74F, under = low;
        const P2 c = flat(p.p);
        if (const auto n = path.nearest(c, 3.F, &under);
            std::abs(n.z) < .16F && n.distance < n.width / 2 + k + .06F)
            continue;
        bool clear = true;
        for (const auto &[q, size] : kept)
            if (length(c - q) < size + k + .55F) clear = false;
        if (clear) ball(c, k);
    }
    // A fork of the right size for a dish like this.
    {
        const int silver = s.add(metal(rgb(0xc8ccd4), .3F, .1F));
        const P2 from = uv(9.2F, -.2F), to = uv(4.2F, -2.1F);
        const Frame f = place(lift(from, .1F), std::atan2(to.y - from.y, to.x - from.x));
        const float l = length(to - from);
        m.use(silver);
        std::vector<std::array<V, 4>> rows;
        const auto shape = [&](float x) {
            return std::pair{x < .5F ? mix(.17F, .07F, smooth(0, .3F, x))
                                     : mix(.07F, .36F, smooth(.55F, .74F, x)),
                             .05F + .14F * std::sin(x * pi) + .1F * smooth(.7F, .85F, x) -
                                 .16F * smooth(.85F, 1.F, x)};
        };
        for (int i = 0; i <= 40; ++i) {
            const float x = .76F * static_cast<float>(i) / 40;
            const auto [wide, z] = shape(x);
            const float c = x * l;
            rows.push_back({f.at({c, -wide, z - .02F}), f.at({c, -wide * .8F, z + .035F}),
                            f.at({c, wide * .8F, z + .035F}), f.at({c, wide, z - .02F})});
        }
        for (std::size_t i = 1; i < rows.size(); ++i)
            for (std::size_t e = 0; e < 3; ++e)
                m.flat({rows[i - 1][e], rows[i][e], rows[i][e + 1], rows[i - 1][e + 1]});
        for (const float y : {-.3F, -.1F, .1F, .3F}) {
            std::vector<V> tine;
            std::vector<float> size;
            for (int i = 0; i <= 12; ++i) {
                const float x = mix(.74F, 1.F, static_cast<float>(i) / 12);
                tine.push_back(f.at({x * l, y, shape(x).second})),
                    size.push_back(mix(.055F, .02F, static_cast<float>(i) / 12));
            }
            m.tube(tine, size, 10);
        }
        for (float x = -.03F; x < 1.F; x += .1F) kept.push_back({mix(from, to, x), .36F});
    }
    const auto clear = [&](P2 p, float need) {
        if (near_road(p) < need || in_dish(p) > .93F) return false;
        for (const auto &[q, size] : kept)
            if (length(p - q) < need + size) return false;
        return true;
    };
    scatter(
        r, 5000, {-13, -13}, {13, 13}, 1.35F,
        [&](P2 p) { return clear(p, .4F) && dish.room(p) > .5F; },
        [&](P2 p) {
            ball(p, std::min({.52F, dish.room(p) / 1.75F, near_road(p) - .04F, r(.3F, .55F)}));
        });
    // Thin noodles everywhere between, laid in layers.
    const std::array<int, 3> thin{s.add(dough(1)), s.add([base = dough(1)](const Hit &h, Look &l) {
                                      base(h, l), l.color = l.color * V{1.F, .86F, .66F};
                                  }),
                                  s.add([base = dough(1)](const Hit &h, Look &l) {
                                      base(h, l), l.color = l.color * V{.96F, .74F, .5F};
                                  })};
    for (int i = 0; i < 560; ++i) {
        const P2 at = uv(r(-12.4F, 12.4F), r(-7, 7));
        if (in_dish(at) > .92F) continue;
        Line3 line;
        P2 p = at;
        float yaw = r(0, 6.3F), turn = r(-1.2F, 1.2F);
        const float wide = r(.06F, .1F), layer = static_cast<float>(i % 5) * .02F, sway = r(0, 99);
        for (int j = 0; j < 90; ++j) {
            const float gap = near_road(p);
            if (in_dish(p) > .95F || (gap < .05F && gap > -.9F && path.nearest(p).z < .0F)) break;
            const float rise = std::min(.3F, std::max(0.F, gap - .1F) * .35F) *
                               (.5F + .5F * std::sin(static_cast<float>(j) * .16F + sway));
            line.points.push_back(lift(p, .004F + (gap < .12F ? .3F * layer : layer) +
                                              std::min(rise, std::max(0.F, dish.room(p) - .1F))));
            turn += r(-.5F, .5F), turn = std::clamp(turn, -2.4F, 2.4F), yaw += turn * .07F,
                                  p = p + polar(yaw, .07F);
        }
        if (line.points.size() < 14) continue;
        sweep(m.use(thin[static_cast<std::size_t>(i % 3)]), line,
              {{-wide, 0},
               {-wide, .02F},
               {-wide * .7F, .03F},
               {wide * .7F, .03F},
               {wide, .02F},
               {wide, 0}},
              true);
    }
    // Basil, tomatoes, olives, cheese.
    const int basil = s.add([](const Hit &h, Look &l) {
        const float vein = std::min(
            std::abs(h.t.y), .02F + std::abs(fract(h.t.x * 7 - std::abs(h.t.y) * 4) - .5F) * .2F);
        l.color =
            mix(rgb(0x4f9a2e), rgb(0x2d6c20), noise(h.p * 7.F, 41)) * (vein < .012F ? 1.35F : 1.F),
        l.shine = .7F, l.shine_size = 30, l.through = V{.05F, .12F, .02F};
    }),
              tomato = s.add([](const Hit &h, Look &l) {
                  l.color = mix(rgb(0xd8281a), rgb(0xb01810), noise(h.p * 5.F, 42)),
                  l.mirror = .07F, l.shine = 1.F, l.shine_size = 70;
              }),
              olive = s.add(gloss(rgb(0x2c2430), .07F, .9F)),
              cheese = s.add(plain(rgb(0xf6e2a4), .08F)), stalk = s.add(plain(rgb(0x4c7a2a), .1F));
    const auto leaf_at = [&](P2 p, float z, float yaw, float size) {
        const Frame f = place(lift(p, z), yaw);
        constexpr int n = 12, k = 6;
        std::vector<std::vector<std::uint32_t>> grid;
        for (int i = 0; i <= n; ++i) {
            const float x = static_cast<float>(i) / n,
                        wide = .5F * std::pow(std::max(0.F, std::sin(pi * std::pow(x, .8F))), .75F);
            grid.emplace_back();
            for (int j = -k; j <= k; ++j) {
                const float y = wide * static_cast<float>(j) / k;
                const V q{
                    (x - .5F) * size, y * size * .72F,
                    size * (.1F + .16F * std::sin(x * pi) + .3F * y * y - .02F * std::cos(y * 30))};
                grid.back().push_back(m.use(basil).vertex(
                    f.at(q), unit(f.x * (-.35F * std::cos(x * pi)) + f.y * (-.9F * y) + f.z),
                    {x, y * .72F, 0}));
            }
        }
        for (std::size_t i = 1; i < grid.size(); ++i)
            for (std::size_t j = 1; j < grid[i].size(); ++j)
                m.quad(grid[i - 1][j - 1], grid[i][j - 1], grid[i][j], grid[i - 1][j]);
    };
    scatter(
        r, 6000, {-13, -13}, {13, 13}, 1.5F,
        [&](P2 p) { return clear(p, .34F) && dish.room(p) > .3F; },
        [&](P2 p) {
            kept.push_back({p, .22F});
            const float a = r(0, 6.3F);
            leaf_at(p + polar(a, .22F), .1F, a, .62F),
                leaf_at(p + polar(a + 2.3F, .2F), .1F, a + 2.3F, .5F);
            if (r.chance(.5F)) leaf_at(p + polar(a - 2.F, .16F), .12F, a - 2.F, .4F);
        });
    scatter(
        r, 14000, {-13, -13}, {13, 13}, .72F,
        [&](P2 p) { return clear(p, .2F) && dish.room(p) > .26F; },
        [&](P2 p) {
            kept.push_back({p, .13F});
            const Frame f = place(lift(p, .09F), r(0, 6.3F));
            switch (r.pick(4)) {
            case 0:
            case 1: {
                const float k = std::min(.2F, dish.room(p) * .5F);
                m.use(tomato).ball(place(lift(p, .06F + k * .7F)).sized(V{1, 1, .92F}), k, 24);
                for (int i = 0; i < 5; ++i) {
                    const P2 d = polar(static_cast<float>(i) * 1.257F, k * .55F);
                    m.use(stalk).rod(lift(p, .06F + k * 1.62F), lift(p + d, .06F + k * 1.5F), .012F,
                                     5);
                }
            } break;
            case 2:
                for (int i = 0; i < 2; ++i) {
                    const Frame g = place(f.at({.17F * static_cast<float>(i), 0,
                                                .02F + .02F * static_cast<float>(i)}),
                                          0);
                    std::vector<V> ring;
                    for (int j = 0; j < 20; ++j) {
                        const P2 d = polar(static_cast<float>(j) * 2 * pi / 20, .075F);
                        ring.push_back(g.at({d.x, d.y, .03F}));
                    }
                    m.use(olive).tube(ring, .036F, 10, true);
                }
                break;
            default:
                for (int i = 0; i < 5; ++i) {
                    const V o = f.at({r(-.16F, .16F), r(-.16F, .16F), r(.02F, .08F)});
                    const Frame g = place(o, r(0, 6.3F));
                    std::vector<V> curl;
                    for (int j = 0; j <= 6; ++j) {
                        const float x = static_cast<float>(j) / 6;
                        curl.push_back(g.at({(x - .5F) * .2F, 0, .05F * std::sin(x * pi)}));
                    }
                    for (std::size_t j = 1; j < curl.size(); ++j) {
                        const V y = g.y * .05F;
                        m.use(cheese).flat(
                            {curl[j - 1] - y, curl[j] - y, curl[j] + y, curl[j - 1] + y});
                        m.flat({curl[j - 1] + y, curl[j] + y, curl[j] - y, curl[j - 1] - y});
                    }
                }
            }
        });

    // ---- the table around it
    {
        const int wax = s.add([](const Hit &h, Look &l) {
            l.color = rgb(0xf2e4c4), l.glow = V{.9F, .5F, .16F} * (.75F * smooth(.5F, 1.2F, h.p.z));
        }),
                  flame = s.add(glowing(V{1.F, .66F, .2F}, 4.F)),
                  brass = s.add(metal(rgb(0xd0a040), .25F, .15F));
        for (const auto &[u, v, tall] :
             {std::tuple{-13.2F, 6.F, 1.15F}, std::tuple{-14.7F, 5.F, .8F},
              std::tuple{13.9F, -5.4F, .95F}}) {
            const Frame f = place(lift(uv(u, v), -.31F));
            m.use(brass).lathe(
                f, {{.52F, 0}, {.54F, .04F}, {.3F, .08F}, {.22F, .2F}, {.26F, .24F}, {.0F, .24F}},
                30),
                m.use(wax).lathe(
                    f, {{.2F, .22F}, {.19F, tall}, {.15F, tall + .02F}, {0, tall - .03F}}, 24),
                m.use(flame).lathe(
                    f, {{0, tall + .03F}, {.05F, tall + .1F}, {.04F, tall + .2F}, {0, tall + .34F}},
                    12);
            s.lights.push_back({f.at({0, 0, tall + .3F}), V{1.F, .58F, .2F} * 1.3F, 5.F, .2F});
        }
        const int crust = s.add([](const Hit &h, Look &l) {
            l.color = mix(rgb(0xd89a4c), rgb(0x9a5a24), fbm(h.p * 3.F, 5, 51)) *
                      (.85F + .25F * noise(h.p * 30.F, 52));
        });
        for (int i = 0; i < 3; ++i) {
            const Frame f = place(
                lift(uv(-12.7F + .75F * static_cast<float>(i), -6.5F - .3F * static_cast<float>(i)),
                     -.13F),
                uv_yaw + 1.2F);
            m.use(crust).lathe(
                Frame{f.o, f.y, f.z, f.x},
                {{0, -.8F}, {.13F, -.72F}, {.18F, -.3F}, {.19F, .2F}, {.14F, .7F}, {0, .8F}}, 20);
        }
        const int glass_ = s.add(glass(rgb(0xe8eef4), .16F));
        s.material(glass_).glass = true;
        const Frame g = place(lift(uv(12.9F, 5.9F), -.31F));
        m.use(glass_).lathe(g,
                            {{.6F, 0},
                             {.58F, .02F},
                             {.06F, .06F},
                             {.05F, .7F},
                             {.3F, .85F},
                             {.55F, 1.3F},
                             {.5F, 2.F}},
                            40),
            m.use(s.add(gloss(rgb(0x7a1024), .12F, 1.F)))
                .lathe(g, {{.04F, .74F}, {.28F, .87F}, {.5F, 1.25F}, {0, 1.25F}}, 36);
        const int steel = s.add(metal(rgb(0xc8ccd4), .3F, .1F));
        const Frame k = place(lift(uv(.6F, -9.F), -.28F), uv_yaw + .06F);
        m.use(steel).prism(
            k, {{-2.6F, -.14F}, {.6F, -.17F}, {.7F, .06F}, {-2.2F, .12F}, {-2.7F, .02F}}, .035F,
            .01F),
            m.use(china).lathe(Frame{k.at({.65F, -.05F, .06F}), k.y, k.z, k.x},
                               {{.06F, 0}, {.12F, .2F}, {.13F, 1.4F}, {.1F, 1.8F}, {0, 1.86F}}, 18);
        const Frame c = place(lift(uv(9.4F, -8.2F), -.31F));
        m.use(china).lathe(
            c, {{.3F, 0}, {.6F, .22F}, {.74F, .42F}, {.71F, .42F}, {.55F, .24F}, {0, .2F}}, 36);
        for (int i = 0; i < 260; ++i) {
            const float a = r(0, 6.3F), d = .56F * std::sqrt(r(0, 1));
            const V p = c.at({std::cos(a) * d, std::sin(a) * d, .24F + .26F * (1 - d / .6F)});
            m.use(cheese).rod(p, p + V{r(-.07F, .07F), r(-.07F, .07F), r(-.02F, .03F)}, .012F, 5);
        }
        const int mill = s.add([](const Hit &h, Look &l) {
            l.color =
                mix(rgb(0x7a4424), rgb(0x54290f), noise(h.p.x * 5, h.p.z * 2 + h.p.y * 6, 53)),
            l.shine = .8F, l.mirror = .05F;
        });
        const Frame q = place(lift(uv(-4.4F, 9.1F), -.31F));
        m.use(mill).lathe(q,
                          {{.36F, 0},
                           {.38F, .1F},
                           {.24F, .3F},
                           {.22F, .8F},
                           {.3F, 1.05F},
                           {.2F, 1.12F},
                           {.3F, 1.3F},
                           {.26F, 1.6F},
                           {0, 1.7F}},
                          30);
        for (int i = 0; i < 160; ++i) {
            const P2 p = uv(r(-15, 15), r(-10, 10));
            if (in_dish(p) > 1.16F)
                m.use(r.chance(.6F) ? crust : olive)
                    .ball(place(lift(p, -.295F)), r(.012F, .035F), 6);
        }
    }
    s.air = [](V p, V c) {
        const P2 q = to_uv(flat(p));
        const float steam = smooth(.5F, .78F, fbm(q.x * .7F, q.y * .5F + p.z, 5, 61)) *
                            smooth(1.F, .6F, std::hypot(q.x / 13.F, q.y / 7.F));
        return mix(c, V{.95F, .86F, .76F}, .13F * steam);
    };
    start_gantry(w, {.post = s.add(metal(rgb(0xc8ccd4), .25F, .15F)),
                     .board = tomato,
                     .checks = checker(w),
                     .lamp = olive});
    mark(w, road, s.add(plain(rgb(0x7a5a34))),
         {.paint = rgb(0x9c2416),
          .board = rgb(0xf4efe2),
          .stripes = rgb(0x2f7d3a),
          .edges = true,
          .wear = .1F});
    start_marks(w, china, checker(w));
    paint_records(w);
}

const Register add{{7, "midnight", "Midnight Snack", "A dish of pasta by candlelight",
                    "The road is one endless noodle. It winds over and under itself through sauce "
                    "and meatballs, and somebody has already had a bite.",
                    3, "a woven road with five crossings, wide sweeping bends, one jump", layout,
                    dress}};

} // namespace
} // namespace studio
