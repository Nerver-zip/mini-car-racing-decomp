#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// A ring of boardwalks between six islands. Every island can be passed on both
// sides: one way has rails, the other is quicker and has none, or has holes.
struct Island {
    float s; // place on the ring
    float side; // of the way with rails, positive to the left
};
constexpr float eye = 5.7F,
                apart = 1.34F; // length of an island with its forks, and how far the ways part
constexpr float deck = .16F;

Path ring() {
    std::vector<Knot> k;
    for (const auto &[u, v] : {std::pair{-10.2F, -3.6F},
                               {-6.4F, -5.6F},
                               {-1.6F, -5.6F},
                               {2.6F, -4.2F},
                               {6.6F, -4.8F},
                               {10.2F, -3.9F},
                               {12.F, -.8F},
                               {11.2F, 2.4F},
                               {7.F, 4.3F},
                               {3.F, 2.8F},
                               {.2F, .7F},
                               {-2.8F, 1.5F},
                               {-5.F, 4.2F},
                               {-8.6F, 5.4F},
                               {-11.6F, 3.8F},
                               {-12.2F, -.2F}})
        k.push_back(at_uv(u, v, deck, 1));
    return Path::smooth(k, true);
}
std::vector<Island> islands(const Path &base) {
    const auto at = [&](float u, float v) { return base.where(uv(u, v)); };
    return {{at(-4.F, -5.8F), -1}, {at(6.9F, -4.8F), 1}, {at(11.7F, .6F), 1},
            {at(4.6F, 3.8F), -1},  {at(-1.5F, .8F), 1},  {at(-8.F, 5.3F), -1}};
}
// Both ways round island `i`, or the whole ring with the ways that have rails.
std::vector<Knot> way(const Path &base, const std::vector<Island> &all, int branch) {
    std::vector<Knot> dense;
    const float length = base.length();
    const float from = branch < 0 ? 0 : all[static_cast<std::size_t>(branch)].s - eye / 2 - .7F,
                to = branch < 0 ? length - .05F : from + eye + 1.4F;
    for (float s = from; s < to; s += .08F) {
        const auto p = base.at(s - std::floor(s / length) * length);
        float off = 0, on_land = 0;
        for (const auto &one : all) {
            const float d = std::remainder(s - one.s, length);
            if (std::abs(d) > eye / 2) continue;
            const float x = d / eye + .5F, wave = std::sin(pi * x);
            off = one.side * (branch < 0 ? 1.F : -1.F) * apart * wave * wave,
            on_land = std::max(on_land, smooth(0, .16F, x) * smooth(1, .84F, x));
        }
        float hump = 1e9F;
        for (const auto &one : all)
            hump = std::min(hump,
                            std::max(0.F, std::abs(std::remainder(s - one.s, length)) - eye / 2));
        const V q = p.beside(off);
        dense.push_back({q.x, q.y, deck + .2F * smooth(.0F, 2.F, hump) * (1 - on_land),
                         mix(1.08F, .96F, on_land)});
    }
    return dense;
}

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 2, t.extent = 15, t.laps = 2;
    const Path base = ring();
    const auto all = islands(base);
    auto &road = t.road("walk", Path::points(way(base, all, -1), true));
    const auto at = [&](float s, float side = 0) {
        return road.path.where(
            flat(base.at(s - std::floor(s / base.length()) * base.length()).beside(side)));
    };
    for (std::size_t i = 0; i < all.size(); ++i) {
        auto &branch = t.road("way" + std::to_string(i),
                              Path::points(way(base, all, static_cast<int>(i)), false));
        const float whole = branch.path.length();
        t.branches.push_back(
            {i + 1, at(all[i].s - eye / 2 - .65F), at(all[i].s + eye / 2 + .65F), {}});
        if (i % 2 == 0) {
            if (i != 2)
                branch.open_left.set(1.9F, whole - 1.9F, 1),
                    branch.open_right.set(1.9F, whole - 1.9F, 1);
            t.boosters(branch, whole * .62F, 0, 1);
        } else
            t.branches.back().no_lines.push_back({whole / 2 - 1.3F, whole / 2 + .9F, 0, 0}),
                branch.gap.set(whole / 2 - .28F, whole / 2 + .28F, 1);
        if (i % 3 == 1)
            road.surface.set(at(all[i].s, all[i].side * apart) - .9F,
                             at(all[i].s, all[i].side * apart) + .9F,
                             static_cast<float>(surface_mud));
    }
    const auto between = [&](std::size_t i) {
        const float a = all[i].s, b = all[(i + 1) % all.size()].s;
        const float gap = std::fmod(b - a + base.length(), base.length());
        return at(a + gap / 2);
    };
    t.start = between(5) + .5F;
    for (std::size_t i = 0; i < 5; ++i) t.checkpoints.push_back(between(i));
    t.fall = [](P2) { return -.12F; };
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Path base = ring();
    const auto all = islands(base);
    sun(s, 30, 27, {3.0F, 2.05F, 1.05F}, rgb(0x4f7f8a), rgb(0xb0a880),
        .03F); // the first sun through the mist
    s.saturation = 1.05F, s.bloom = .3F, s.bloom_from = .85F;
    w.shadow_color = 0x18241c;

    // Where one stands on an island: along the ring, to the left, and how far in.
    struct Spot {
        int island{-1};
        float along{}, side{}, in{-1};
    };
    const auto spot = [&](P2 p) {
        const auto n = base.nearest(p, 3.F);
        Spot best;
        if (n.distance > 2.5F) return best;
        for (std::size_t i = 0; i < all.size(); ++i) {
            const float d = std::remainder(n.s - all[i].s, base.length()),
                        wave = std::abs(d) < eye / 2 ? std::sin(pi * (d / eye + .5F)) : 0.F,
                        in = apart * wave * wave - .53F - std::abs(n.side);
            if (in > best.in) best = {static_cast<int>(i), d, n.side, in};
        }
        return best;
    };
    const auto spot_at = [&](std::size_t i, float along, float side) {
        const float a = all[i].s + along, l = base.length();
        return flat(base.at(a - std::floor(a / l) * l).beside(side));
    };

    // ---- water, islands, mud banks
    Land air(t, [](P2) { return -3.F; }, 0, .01F);
    air.open_view(false);
    const auto top = [&](P2 p) { return air.at(p) + air.room(p); };
    Land ground(
        t,
        [=, &air](P2 p) {
            const auto o = spot(p);
            const float n = fbm(p.x * .75F, p.y * .75F, 4, 3), gap = air.gap(p),
                        rough = .05F * (fbm(p.x * 4, p.y * 4, 3, 4) - .5F);
            const float isle = o.in > -1 ? .42F * smooth(-.12F, .14F, o.in + rough * 2) : 0.F,
                        bank = .3F * smooth(.56F, .66F, n) * smooth(.3F, .7F, gap);
            return -.3F + std::max(isle, bank) + rough;
        },
        0, .01F);
    ground.skip("walk");
    for (std::size_t i = 0; i < all.size(); ++i) ground.skip("way" + std::to_string(i));
    const int soil = s.add([](const Hit &h, Look &l) {
        const float n = fbm(h.p.x * 1.6F, h.p.y * 1.6F, 4, 5),
                    fine = fbm(h.p.x * 22, h.p.y * 22, 4, 6);
        l.color = mix(mix(rgb(0x6f7a3c), rgb(0x4f6a35), n), rgb(0x54432e),
                      smooth(-.02F, -.1F, h.p.z + .04F * (fine - .5F))) *
                  (.55F + .8F * fine);
        bump(l, h.p, .03F, .05F, [](V v) { return fbm(v.x * 9, v.y * 9, 3, 7); });
    });
    ground.lay(m, soil, {-18, -18}, {18, 18}, .07F, [&](P2 p) {
        const P2 q = to_uv(p);
        return std::abs(q.x) < 16 && std::abs(q.y) < 11.5F &&
               (air.gap(p) > .2F || spot(p).in > -.4F);
    });
    const int water = s.add([air](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float n = fbm(p.x * .55F + 7, p.y * .55F, 5, 8), fine = noise(p.x * 34, p.y * 34, 9),
                    clear = smooth(.05F, .5F, air.gap(p));
        const float weed =
            smooth(.5F, .55F,
                   n * mix(.88F, 1.F, clear) + .05F * (fbm(p.x * 6, p.y * 6, 3, 10) - .5F) +
                       .03F * (fine - .5F));
        const V deep = mix(rgb(0x20382c), rgb(0x3f5a3a), fbm(p.x * 1.1F, p.y * 1.1F, 3, 11)),
                duck = mix(rgb(0x8fb03a), rgb(0x5f8f35), fbm(p.x * 2, p.y * 2, 3, 12)) *
                       (.6F + .55F * fine);
        l.color = mix(deep, duck, weed), l.mirror = .42F * (1 - weed), l.shine = 1.6F * (1 - weed),
        l.shine_size = 90;
        if (weed < .5F)
            bump(l, h.p, .02F, .012F, [](V v) { return fbm(v.x * 5, v.y * 9, 3, 13); });
        else
            bump(l, h.p, .012F, .03F, [](V v) { return noise(v.x * 40, v.y * 40, 14); });
    });
    constexpr float sea = -.13F;
    m.use(water).flat({{-24, -24, sea}, {24, -24, sea}, {24, 24, sea}, {-24, 24, sea}});

    // ---- the boardwalks
    const int boards = s.add([](const Hit &h, Look &l) {
        const float row = std::floor(h.t.x / .105F), gap = to_line(h.t.x, .105F),
                    fine = noise(h.t.x * 90, h.t.y * 7 + row * 3, 21), half = h.t.z / 2;
        const int a = static_cast<int>(row);
        V c = mix(rgb(0x9a8a72), rgb(0x7f6c56), hash(a, 1, 22)) * (.66F + .5F * fine) *
              (hash(a, 2, 23) > .93F ? 1.25F : 1.F);
        c = c * (gap < .008F ? .28F : 1.F);
        if (std::abs(std::abs(h.t.y) - half + .1F) < .012F &&
            std::abs(fract(h.t.x / .105F) - .5F) < .12F)
            c = c * .4F; // nails
        c = mix(c, rgb(0x5f7a3a) * (.6F + .6F * fine),
                .6F * smooth(.56F, .68F,
                             fbm(h.p.x * 1.4F, h.p.y * 1.4F, 4, 24) +
                                 .16F * smooth(half - .2F, half, std::abs(h.t.y))));
        l.color = c * (.86F + .2F * fbm(h.p.x * 1.1F, h.p.y * 1.1F, 3, 25)), l.shine = .12F;
    });
    const int mud = s.add([](const Hit &h, Look &l) {
        const float n = fbm(h.p.x * 2.3F, h.p.y * 2.3F, 5, 26);
        l.color = mix(rgb(0x4a3826), rgb(0x6b5236), n) *
                  (.75F + .4F * fbm(h.p.x * 18, h.p.y * 18, 3, 27)),
        l.shine = .8F, l.shine_size = 50, l.mirror = .08F * smooth(.5F, .7F, n);
        bump(l, h.p, .03F, .05F, [](V v) { return fbm(v.x * 7, v.y * 7, 3, 28); });
    });
    s.material(mud).hole = [](V p, V q) {
        return std::abs(q.y) > q.z / 2 - .07F - .16F * fbm(p.x * 3, p.y * 3, 3, 29) ||
               fbm(p.x * 1.8F, p.y * 1.8F, 3, 30) < .3F;
    };
    const int post = s.add(bark(rgb(0x6b553f))), beam_ = s.add(planks(rgb(0x6f5a42), .08F, 1.4F)),
              rope = s.add(plain(rgb(0xb09a6a), .2F)), iron = s.add(plain(rgb(0x2f2c28), .2F)),
              lamp = s.add(glowing(V{1.F, .62F, .22F}, 2.4F));
    for (const auto &road : t.roads) {
        const bool main = &road == &t.route();
        for (float a = 0; a < road.path.length(); a += .25F)
            if (road.exists(a + .12F))
                pave(m, road, boards,
                     {.from = a,
                      .to = std::min(a + .25F, road.path.length()),
                      .lift = main ? 0.F : -.004F,
                      .beyond = .03F,
                      .thick = .035F});
        for (const auto &span : road.surface.spans())
            pave(m, road, mud, {.from = span.from - .1F, .to = span.to + .1F, .lift = .006F});
        for (float a = .2F; a < road.path.length(); a += .66F) {
            if (!road.exists(a)) continue;
            const float half = road.path.at(a).width / 2;
            for (const float side : {-1.F, 1.F}) {
                const V p = road.on(a, side * (half - .03F), -.02F);
                if (air.gap(flat(road.on(a, side * (half + .06F), 0))) > .01F)
                    m.use(post).rod({p.x, p.y, -.6F}, p, .04F, 8);
            }
            m.use(beam_).beam(road.on(a, -half, -.07F), road.on(a, half, -.07F), .05F, .06F);
        }
    }
    for (const auto &wall : t.walls) {
        const auto line = beside(wall, .02F);
        if (length(line) < .5F) continue;
        rope_fence(m, line, post, rope, .15F, .42F);
        if (length(line) > 1.6F)
            every(
                line, 1.75F,
                [&](const Frame &f, int) {
                    m.use(post).rod(f.at({0, -.02F, -.1F}), f.at({0, -.02F, .37F}), .022F, 7),
                        m.use(iron).rod(f.at({0, -.02F, .35F}), f.at({0, .1F, .37F}), .009F, 5),
                        m.box(f, {-.034F, .066F, .335F}, {.034F, .134F, .35F}),
                        m.use(lamp).box(f, {-.026F, .074F, .265F}, {.026F, .126F, .335F}),
                        m.use(iron).box(f, {-.034F, .066F, .255F}, {.034F, .134F, .266F});
                    s.lights.push_back({f.at({0, .1F, .24F}), V{1, .6F, .22F} * .42F, 1.35F, .06F});
                },
                .4F);
    }

    // ---- cypresses with their knees and beards of moss
    const int trunk = s.add([](const Hit &h, Look &l) {
        const float a = std::abs(fbm(h.t.x * 7, h.p.z * 1.6F, 4, 31) - .5F);
        l.color = mix(rgb(0x5a4a3c), rgb(0x9a8a76), smooth(.0F, .16F, a)) *
                  (.7F + .5F * fbm(h.p * 9.F, 3, 32)),
        l.color = mix(l.color, rgb(0x6f8a4a), .6F * smooth(.56F, .7F, fbm(h.p * 2.6F, 4, 33))),
        l.color = l.color * (.5F + .5F * smooth(-.15F, .05F, h.p.z));
    });
    const int needle = s.add(leaves(rgb(0x7f9a45), rgb(0x5f8038), .35F)),
              beard = s.add([](const Hit &h, Look &l) {
                  l.color = mix(rgb(0x9aa088), rgb(0x747f64),
                                noise(h.p.x * 30, h.p.y * 30 + h.p.z * 9, 34)),
                  l.through = V{.12F, .12F, .07F};
              });
    const auto hang = [&](V p, float long_) {
        for (int i = 0; i < 4; ++i) {
            const V o = p + V{r(-.05F, .05F), r(-.05F, .05F), r(-.02F, .02F)},
                    side = lift(uv(.016F, 0)) * r(.7F, 1.4F),
                    end = o + V{r(-.03F, .03F), r(-.03F, .03F), -long_ * r(.5F, 1.F)},
                    half = mix(o, end, .5F);
            m.use(beard).flat({o - side, half - side * .9F, half + side * .9F, o + side}),
                m.flat({half - side * .9F, end, half + side * .9F});
        }
    };
    const auto cypress = [&](P2 p, float high) {
        const float thick = high * r(.055F, .075F), z0 = sea - .1F, turn = r(0, 6.3F);
        constexpr int around = 28, rows = 14;
        std::vector<std::uint32_t> grid;
        for (int j = 0; j <= rows; ++j)
            for (int i = 0; i <= around; ++i) {
                const float a = static_cast<float>(i) / around * 2 * pi,
                            z = std::pow(static_cast<float>(j) / rows, 1.7F) * high,
                            flare = std::exp(-z / (high * .085F + .05F));
                const auto radius = [&](float b, float f) {
                    return thick * (.55F + .45F * (1 - z / high) +
                                    1.9F * f * (1 + .5F * std::cos(7 * b + turn)));
                };
                const float k = radius(a, flare), e = .1F, k1 = radius(a + e, flare),
                            k0 = radius(a - e, flare);
                const P2 d = polar(a), d1 = polar(a + e) * k1 - polar(a - e) * k0;
                grid.push_back(m.use(trunk).vertex(lift(p + d * k, z0 + z),
                                                   unit(V{d1.y, -d1.x, flare * .25F}), {a, z, 0}));
            }
        for (int j = 0; j < rows; ++j)
            for (int i = 0; i < around; ++i) {
                const auto k = static_cast<std::size_t>(j * (around + 1) + i);
                m.quad(grid[k], grid[k + 1], grid[k + around + 2], grid[k + around + 1]);
            }
        for (int i = 0; i < 7; ++i) {
            const P2 q = p + polar(r(0, 6.3F), thick * r(3.6F, 6.F));
            if (air.gap(q) < .08F) continue;
            const float k = r(.02F, .035F), h = r(.12F, .26F);
            m.lathe(place(q, z0), {{k * 1.8F, 0}, {k * 1.1F, h * .5F}, {k * .8F, h * .9F}, {0, h}},
                    9);
        }
        const int n = static_cast<int>(8 + high * 5);
        if (z0 + high * 1.02F < top(p))
            foliage(m, lift(p, z0 + high * .97F), V{.24F, .24F, .14F} * std::max(.7F, high * .6F),
                    needle, .036F, r);
        for (int i = 0; i < n; ++i) {
            const float x = static_cast<float>(i) / static_cast<float>(n),
                        a = turn + static_cast<float>(i) * 2.4F, z = z0 + high * mix(.5F, .98F, x),
                        reach = high * mix(.42F, .13F, x) * r(.8F, 1.1F);
            const V o = lift(p, z), e = lift(p + polar(a, reach), z + high * .05F);
            if (e.z > top(flat(e)) || z > top(p)) continue;
            m.use(trunk).rod(o, e, thick * .28F, 6, thick * .1F);
            for (const float k : {.5F, .78F, 1.F}) {
                const V c = mix(o, e, k);
                foliage(m, c + V{0, 0, .03F}, V{.27F, .27F, .1F} * std::max(.75F, high * .6F),
                        needle, .036F, r);
                if (r.chance(.8F)) hang(c - V{0, 0, .03F}, high * r(.12F, .24F));
            }
        }
    };
    std::vector<V> used; // place and size of what stands there
    const auto free = [&](P2 p, float need) {
        if (air.gap(p) < need) return false;
        for (const V &o : used)
            if (length(p - P2{o.x, o.y}) < o.z + need) return false;
        return true;
    };

    // ---- the steamer behind the last way
    const int white = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0xd6cdb8) * (.8F + .25F * fbm(h.p * 5.F, 4, 41)) *
                  (to_line(h.p.z, .05F) < .004F ? .7F : 1.F);
    }),
              red = s.add(gloss(rgb(0xa8301f), .05F, .6F)),
              glass_ = s.add(glowing(V{1.F, .7F, .32F}, 1.1F)),
              black = s.add(gloss(rgb(0x1f1f21), .05F, .5F)),
              gold = s.add(metal(rgb(0xc9973a), .3F, .25F)),
              roof = s.add(corrugated(rgb(0x7a6a5a), .04F, .7F));
    {
        const P2 c = uv(-.75F, 3.75F);
        for (float x = -2; x <= 2; x += .5F)
            used.push_back({(c + uv(x, 0)).x, (c + uv(x, 0)).y, .75F});
        const Frame f = place(lift(c, sea), uv_yaw + .06F);
        m.use(white).prism(
            f.moved({0, 0, -.05F}),
            {{-1.6F, -.42F}, {1.35F, -.42F}, {1.95F, 0}, {1.35F, .42F}, {-1.6F, .42F}}, .27F),
            m.use(red).prism(
                f.moved({0, 0, -.05F}),
                {{-1.62F, -.44F}, {1.36F, -.44F}, {1.99F, 0}, {1.36F, .44F}, {-1.62F, .44F}}, .1F);
        for (int d = 0; d < 3; ++d) {
            const float z = .22F + .36F * static_cast<float>(d),
                        x0 = -1.5F + .15F * static_cast<float>(d),
                        x1 = 1.35F - .42F * static_cast<float>(d);
            m.use(white).box(f, {x0 - .08F, -.42F, z + .32F}, {x1 + .12F, .42F, z + .35F}),
                m.use(red).box(f, {x0 - .09F, -.435F, z + .325F}, {x1 + .13F, -.42F, z + .345F});
            m.use(white).box(f, {x0 + .1F, -.26F, z}, {x1 - .15F, .28F, z + .32F});
            for (float x = x0 + .22F; x < x1 - .25F; x += .2F)
                m.use(glass_).box(f, {x, -.266F, z + .1F}, {x + .1F, -.255F, z + .25F}),
                    m.use(red).box(f, {x - .03F, -.267F, z + .09F}, {x - .005F, -.256F, z + .26F});
            for (float x = x0; x <= x1 + .05F; x += .235F) {
                m.use(white).rod(f.at({x, -.4F, z}), f.at({x, -.4F, z + .33F}), .012F, 6);
                m.use(gold).rod(f.at({x + .05F, -.4F, z + .315F}),
                                f.at({x + .185F, -.4F, z + .315F}), .008F, 4);
            }
            m.use(white).rod(f.at({x0, -.41F, z + .11F}), f.at({x1, -.41F, z + .11F}), .009F, 5),
                m.rod(f.at({x0, -.41F, z + .06F}), f.at({x1, -.41F, z + .06F}), .006F, 4);
            s.lights.push_back({f.at({-.6F, -.7F, z + .2F}), V{1, .66F, .3F} * .5F, 1.6F, .1F}),
                s.lights.push_back({f.at({.6F, -.7F, z + .2F}), V{1, .66F, .3F} * .5F, 1.6F, .1F});
        }
        m.use(white).box(f, {-.2F, -.17F, 1.3F}, {.25F, .17F, 1.58F}),
            m.use(glass_).box(f, {-.16F, -.176F, 1.4F}, {.21F, -.165F, 1.53F}),
            m.use(red).box(f, {-.25F, -.22F, 1.58F}, {.3F, .22F, 1.61F});
        for (const float y : {-.2F, .2F})
            m.use(black).lathe(f.moved({.62F, y, .9F}),
                               {{.055F, 0}, {.055F, 1.1F}, {.09F, 1.2F}, {.075F, 1.22F}}, 14),
                m.use(gold).lathe(f.moved({.62F, y, 1.75F}), {{.06F, 0}, {.06F, .05F}}, 14);
        const Frame wheel{f.at({-2.0F, -.44F, .34F}), f.x, f.z, f.y * -1.F};
        for (const float z : {-.86F, -.43F, .0F}) {
            std::vector<V> rim;
            for (int i = 0; i < 30; ++i) {
                const P2 d = polar(static_cast<float>(i) * 2 * pi / 30, .5F);
                rim.push_back(wheel.at({d.x, d.y, z}));
            }
            m.use(red).tube(rim, .02F, 6, true);
            for (int i = 0; i < 12; ++i) {
                const P2 d = polar(static_cast<float>(i) * pi / 6, .5F);
                m.rod(wheel.at({0, 0, z}), wheel.at({d.x, d.y, z}), .013F, 5);
            }
        }
        for (int i = 0; i < 12; ++i) {
            const P2 d = polar(static_cast<float>(i) * pi / 6 + .1F, .46F);
            m.use(red).beam(wheel.at({d.x, d.y, -.88F}), wheel.at({d.x, d.y, .02F}), .13F, .02F);
        }
        m.use(red).box(f, {-.62F, -.445F, .57F}, {.72F, -.43F, .7F}),
            letters(m, facing(f.at({.05F, -.455F, .59F}), uv_yaw + .06F + pi / 2), "BAYOU QUEEN",
                    .09F, gold);
    }

    // ---- six islands, six places
    const Folk people = folk(w);
    const auto shack = [&](const Frame &f, V size, int walls) {
        m.use(beam_).box(f, {-size.x / 2 - .06F, -size.y / 2 - .2F, .05F},
                         {size.x / 2 + .06F, size.y / 2 + .04F, .075F});
        for (const float x : {-size.x / 2, size.x / 2})
            for (const float y : {-size.y / 2 - .17F, size.y / 2})
                m.use(post).rod(f.at({x, y, -.3F}), f.at({x, y, .06F}), .025F, 6);
        m.use(walls).box(f, {-size.x / 2, -size.y / 2, .07F},
                         {size.x / 2, size.y / 2, .07F + size.z});
        const float e = .07F + size.z, y0 = -size.y / 2 - .22F, y1 = size.y / 2 + .06F;
        m.use(roof).beam(f.at({0, y0, e - .02F}), f.at({0, size.y * .1F, e + .13F}), size.x + .14F,
                         .018F),
            m.beam(f.at({0, size.y * .1F, e + .13F}), f.at({0, y1, e + .03F}), size.x + .14F,
                   .018F);
        for (const float x : {-size.x / 2 - .02F, size.x / 2 + .02F})
            m.use(post).rod(f.at({x, y0 + .04F, .07F}), f.at({x, y0 + .04F, e}), .012F, 5);
        m.use(glass_).box(f, {-size.x * .32F, -size.y / 2 - .006F, .07F + size.z * .4F},
                          {-size.x * .1F, -size.y / 2 + .01F, .07F + size.z * .8F}),
            m.use(post).box(f, {size.x * .08F, -size.y / 2 - .007F, .075F},
                            {size.x * .26F, -size.y / 2 + .01F, .07F + size.z * .82F});
        s.lights.push_back(
            {f.at({-size.x * .2F, -size.y / 2 - .2F, .2F}), V{1, .62F, .25F} * .5F, 1.2F, .08F});
    };
    const auto on_isle = [&](std::size_t i, float along, float side) {
        const P2 p = spot_at(i, along, side);
        return lift(p, ground.at(p));
    };
    const int planks_blue = s.add(planks(rgb(0x5f8a90), .05F, .5F)),
              planks_red = s.add(planks(rgb(0x9a5540), .05F, .5F)),
              planks_grey = s.add(planks(rgb(0x8a8272), .05F, .5F)),
              neon_ = s.add(glowing(V{1.F, .22F, .5F}, 2.2F));
    for (std::size_t i = 0; i < all.size(); ++i)
        used.push_back({spot_at(i, 0, 0).x, spot_at(i, 0, 0).y, .8F});
    { // the blues house
        const Frame f = place(on_isle(0, .1F, .12F), uv_yaw, .9F);
        shack(f, {.95F, .42F, .27F}, planks_blue);
        letters(m, facing(f.at({0, -.42F, .3F}), uv_yaw + pi / 2), "BLUES", .15F, neon_, .5F,
                .015F);
        s.lights.push_back({f.at({0, -.55F, .4F}), V{1, .2F, .5F} * .5F, 1.4F, .1F});
        for (int k = 0; k < 7; ++k) {
            const V q = on_isle(0, r(-1.1F, 1.2F), r(-.55F, -.3F));
            person(m, place(q, r(0, 6)), people, r, k % 2 == 0, .85F);
        }
        m.use(gold).tube(std::vector<V>{f.at({-.3F, -.3F, .2F}), f.at({-.38F, -.42F, .22F}),
                                        f.at({-.44F, -.5F, .24F})},
                         std::vector<float>{.008F, .014F, .04F}, 10);
    }
    { // the crab fisher
        shack(place(on_isle(1, -.2F, .1F), uv_yaw + .2F, .9F), {.7F, .4F, .25F}, planks_red);
        for (int k = 0; k < 8; ++k) {
            const V q = on_isle(1, .5F + .13F * static_cast<float>(k % 4),
                                -.18F + .2F * static_cast<float>(k / 4));
            const Frame g = place(q + V{0, 0, k % 3 == 0 ? .1F : 0.F}, r(0, 1));
            m.use(k % 2 ? rope : iron);
            for (const float x : {-.055F, .055F})
                for (const float y : {-.055F, .055F})
                    m.rod(g.at({x, y, 0}), g.at({x, y, .09F}), .005F, 4);
            for (const float z : {.0F, .045F, .09F})
                for (const float y : {-.055F, .055F})
                    m.rod(g.at({-.055F, y, z}), g.at({.055F, y, z}), .005F, 4),
                        m.rod(g.at({y, -.055F, z}), g.at({y, .055F, z}), .005F, 4);
        }
        person(m, place(on_isle(1, -.9F, -.25F), 2.F), people, r);
    }
    { // old graves above the ground, with candles
        const int tomb = s.add([](const Hit &h, Look &l) {
            l.color = mix(rgb(0xb0aa98), rgb(0x7a8270), fbm(h.p * 4.F, 4, 42)) *
                      (.75F + .35F * fbm(h.p * 16.F, 3, 43));
        });
        for (int k = 0; k < 9; ++k) {
            const float along = -1.15F + .29F * static_cast<float>(k), side = k % 2 ? .22F : -.2F;
            const Frame g = place(on_isle(2, along, side) - V{0, 0, .02F}, uv_yaw + r(-.15F, .15F));
            const float high = r(.14F, .24F);
            m.use(tomb).box(g, {-.09F, -.15F, 0}, {.09F, .15F, high}),
                m.prism(Frame{g.at({0, .16F, high}), g.x, g.z, g.y * -1.F},
                        {{-.11F, 0}, {.11F, 0}, {0, .07F}}, .32F);
            if (k % 3 == 0)
                m.box(g, {-.012F, -.15F, high + .05F}, {.012F, -.126F, high + .19F}),
                    m.box(g, {-.045F, -.15F, high + .11F}, {.045F, -.126F, high + .135F});
            m.use(lamp).cylinder(g.moved({.05F, -.19F, .0F}), .012F, .045F, 6),
                s.lights.push_back({g.at({.05F, -.26F, .08F}), V{1, .55F, .2F} * .16F, .6F, .03F});
        }
    }
    { // the wise woman's stump
        const V o = on_isle(3, 0, 0);
        m.use(trunk).lathe(
            place(o),
            {{.42F, -.05F}, {.3F, .08F}, {.25F, .24F}, {.27F, .3F}, {.22F, .29F}, {0, .27F}}, 22);
        const int potion = s.add(glowing(V{.35F, 1.F, .3F}, 1.6F));
        m.use(iron).lathe(place(o + V{0, 0, .3F}),
                          {{.05F, 0}, {.12F, .04F}, {.13F, .1F}, {.1F, .15F}, {.115F, .16F}}, 18),
            m.use(potion).cylinder(place(o + V{0, 0, .43F}), .1F, .012F, 18),
            s.lights.push_back({o + V{0, 0, .62F}, V{.35F, 1, .3F} * .5F, 1.5F, .08F});
        for (int k = 0; k < 11; ++k) {
            const P2 q = flat(o) + polar(static_cast<float>(k) * .57F, .48F);
            m.use(white).cylinder(place(lift(q, ground.at(q))), .016F, r(.04F, .1F), 7),
                m.use(lamp).ball(place(lift(q, ground.at(q) + .11F)), .011F, 6);
        }
        const P2 q = flat(o) + uv(.55F, -.18F);
        person(m, place(lift(q, ground.at(q)), 3.F), people, r, true, 1.F);
    }
    const int hide = s.add([](const Hit &h, Look &l) {
        const Cells c = cells(h.p.x * 30, h.p.y * 30, 44);
        l.color = mix(rgb(0x2f3a26), rgb(0x55603a), hash(c.id, 1, 45)) *
                  (.55F + .6F * smooth(.02F, .12F, c.edge())),
        l.shine = .5F;
    }),
              eye_ = s.add(glowing(V{.95F, .8F, .15F}, .9F));
    const auto gator = [&](V o, float yaw, float k) {
        const Frame f = place(o, yaw, k);
        std::vector<V> line;
        for (int i = 0; i <= 9; ++i) {
            const float a = static_cast<float>(i) / 9;
            line.push_back(f.at({-.52F + .82F * a, .07F * std::sin(a * 5), .035F}));
        }
        m.use(hide).tube(
            line,
            std::vector<float>{.008F, .02F, .032F, .045F, .062F, .07F, .068F, .058F, .05F, .045F},
            10);
        m.box(f, {.28F, .035F, .015F}, {.5F, .1F, .05F}),
            m.box(f, {.3F, .04F, .05F}, {.49F, .095F, .068F});
        for (int i = 1; i < 14; ++i) {
            const float a = static_cast<float>(i) / 14;
            m.lathe(place(f.at({-.5F + .72F * a, .07F * std::sin(a * .88F * 5),
                                .06F + .04F * std::sin(a * 2.6F)}),
                          yaw),
                    {{.014F * k, 0}, {0, .03F * k}}, 5);
        }
        for (const float y : {.04F, .095F})
            m.use(eye_).ball(place(f.at({.31F, y, .078F})), .011F * k, 7), m.use(hide);
        for (const float x : {-.02F, .2F})
            for (const float y : {-1.F, 1.F})
                m.rod(f.at({x, .03F + y * .05F, .03F}), f.at({x + .04F, .03F + y * .12F, .005F}),
                      .016F * k, 6);
    };
    { // a farm for alligators
        for (int k = 0; k < 7; ++k)
            gator(on_isle(4, -1.F + .33F * static_cast<float>(k), k % 2 ? .2F : -.22F) +
                      V{0, 0, .012F},
                  r(0, 6.3F), r(.8F, 1.05F));
        const Frame g = place(on_isle(4, 1.3F, 0), uv_yaw);
        m.use(post).rod(g.o, g.at({0, 0, .34F}), .014F, 6),
            m.use(planks_grey).box(g, {-.26F, -.02F, .2F}, {.26F, .0F, .36F}),
            letters(m, facing(g.at({0, -.025F, .24F}), uv_yaw + pi / 2), "NO SWIM", .075F, red);
    }
    const auto boat = [&](V o, float yaw, int c, bool fan) {
        const Frame f = place(o, yaw);
        std::vector<P2> hull{{-.34F, -.1F}, {.2F, -.11F}, {.44F, 0}, {.2F, .11F}, {-.34F, .1F}};
        m.use(c).prism(f.moved({0, 0, -.03F}), hull, .09F),
            m.use(iron).prism(
                f.moved({.01F, 0, .055F}),
                {{-.31F, -.075F}, {.19F, -.08F}, {.37F, 0}, {.19F, .08F}, {-.31F, .075F}}, .008F),
            m.use(beam_).box(f, {-.05F, -.1F, .055F}, {.03F, .1F, .075F});
        if (fan) {
            const Frame g{f.at({-.27F, 0, .22F}), f.y, f.z, f.x};
            std::vector<V> rim;
            for (int i = 0; i < 24; ++i) {
                const P2 d = polar(static_cast<float>(i) * 2 * pi / 24, .14F);
                rim.push_back(g.at({d.x, d.y, 0}));
            }
            m.use(iron).tube(rim, .008F, 5, true);
            for (int i = 0; i < 6; ++i) {
                const P2 d = polar(static_cast<float>(i) * pi / 3 + .3F, .13F);
                m.use(i % 3 ? iron : red)
                    .rod(g.at({0, 0, 0}), g.at({d.x, d.y, 0}), i % 3 ? .004F : .012F, 5);
            }
            m.use(red).box(f, {-.22F, -.045F, .06F}, {-.12F, .045F, .17F}),
                person(m, f.moved({-.06F, 0, .07F}), people, r, false, .8F);
        } else
            m.use(beam_).rod(f.at({-.25F, .05F, .09F}), f.at({.3F, -.14F, .1F}), .008F, 5);
    };
    { // the boat shed
        shack(place(on_isle(5, .15F, .1F), uv_yaw - .1F, .9F), {.8F, .42F, .26F}, planks_grey);
        for (int k = 0; k < 3; ++k)
            boat(on_isle(5, -1.0F + .22F * static_cast<float>(k),
                         -.1F + .13F * static_cast<float>(k)) +
                     V{0, 0, .03F},
                 uv_yaw + .4F, k == 1 ? red : planks_blue, false);
    }
    { // a chapel that sinks
        const P2 c = uv(6.3F, -1.1F);
        used.push_back({c.x, c.y, .9F});
        const Frame a = place(lift(c, sea - .16F), uv_yaw - .3F),
                    f{a.o, unit(a.x + a.z * -.06F), a.y, unit(a.z + a.x * .06F)};
        house(m, f, {1.05F, .6F, .5F}, white, roof, glass_, planks_grey, .8F);
        m.use(white).box(f, {.52F, -.17F, 0}, {.86F, .17F, .85F}),
            m.use(roof).lathe(f.moved({.69F, 0, .85F}), {{.27F, 0}, {.04F, .42F}, {0, .44F}}, 4,
                              false),
            m.use(iron).box(f, {.68F, -.012F, 1.27F}, {.7F, .012F, 1.45F}),
            m.box(f, {.64F, -.012F, 1.36F}, {.74F, .012F, 1.38F});
        m.use(glass_).box(f, {.62F, -.177F, .5F}, {.76F, -.165F, .7F}),
            s.lights.push_back({f.at({.3F, -.6F, .4F}), V{1, .66F, .3F} * .4F, 1.6F, .1F});
    }

    // ---- everything between
    scatter(
        r, 20000, {-15, -15}, {15, 15}, 1.3F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 15 && std::abs(q.y) < 9.8F && free(p, .42F) &&
                   top(p) - sea > .8F;
        },
        [&](P2 p) {
            used.push_back({p.x, p.y, .25F}),
                cypress(p, std::min({top(p) - sea - .04F, r(1.F, 2.7F), 3.F}));
        });
    int craft = 0;
    scatter(
        r, 9000, {-14, -14}, {14, 14}, 2.4F,
        [&](P2 p) {
            return free(p, .45F) && ground.at(p) < sea - .05F &&
                   ground.at(p + polar(1, .4F)) < sea && ground.at(p + polar(4, .4F)) < sea &&
                   top(p) - sea > .35F && std::abs(to_uv(p).y) < 9;
        },
        [&](P2 p) {
            used.push_back({p.x, p.y, .4F});
            ++craft % 3 == 0 ? boat(lift(p, sea), r(0, 6), white, true)
            : craft % 3 == 1
                ? gator(lift(p, sea - .035F), r(0, 6), 1.15F)
                : boat(lift(p, sea), r(0, 6), r.chance(.5F) ? planks_blue : planks_red, false);
        });
    const int feather = s.add(plain(rgb(0xd8d6ca), .06F)), beak = s.add(plain(rgb(0xd98a2a), .1F)),
              reed = s.add(leaves(rgb(0x8a9a4a), rgb(0x6a8040), .3F)),
              cat = s.add(plain(rgb(0x6a4428), .2F)), pad = s.add(plain(rgb(0x6f9a45), .2F)),
              petal = s.add(plain(rgb(0xe0c4d0), .1F));
    scatter(
        r, 5000, {-14, -14}, {14, 14}, 1.5F,
        [&](P2 p) {
            return free(p, .2F) && ground.at(p) > sea - .12F && top(p) - ground.at(p) > .42F;
        },
        [&](P2 p) { // herons in the shallows
            const Frame f = place(lift(p, std::max(sea, ground.at(p))), r(0, 6.3F));
            for (const float y : {-.012F, .012F})
                m.use(beak).rod(f.at({0, y, -.02F}), f.at({0, y, .14F}), .004F, 4);
            m.use(feather).blob(Frame{f.at({0, 0, .175F}), f.x, f.y, f.z}.sized(V{1.7F, .8F, .9F}),
                                .05F, 10, [](V) { return 0.F; }),
                m.tube(std::vector<V>{f.at({.06F, 0, .19F}), f.at({.1F, 0, .24F}),
                                      f.at({.075F, 0, .29F}), f.at({.11F, 0, .335F})},
                       std::vector<float>{.02F, .013F, .011F, .017F}, 8),
                m.use(beak).rod(f.at({.12F, 0, .335F}), f.at({.2F, 0, .315F}), .007F, 5, .002F);
        });
    scatter(
        r, 60000, {-16, -16}, {16, 16}, .14F,
        [&](P2 p) {
            const float z = ground.at(p);
            return air.gap(p) > .1F && spot(p).in < .02F && z > sea - .1F && z < sea + .1F &&
                   top(p) - sea > .18F && fbm(p.x * 1.2F, p.y * 1.2F, 3, 51) > .44F;
        },
        [&](P2 p) {
            const float high = std::min(top(p) - sea, r(.18F, .42F));
            m.use(reed), tuft(m, lift(p, sea - .02F), 9, high, r, .05F);
            if (r.chance(.4F)) {
                const P2 q = p + polar(r(0, 6), .03F);
                m.use(reed).rod(lift(q, sea), lift(q, sea + high * .8F), .005F, 4),
                    m.use(cat).rod(lift(q, sea + high * .7F), lift(q, sea + high * .95F), .013F, 7);
            }
        });
    scatter(
        r, 40000, {-16, -16}, {16, 16}, .13F,
        [&](P2 p) {
            return ground.at(p) > sea + .03F && (air.gap(p) > .06F) && top(p) - ground.at(p) > .07F;
        },
        [&](P2 p) {
            m.use(reed), tuft(m, lift(p, ground.at(p)), 7,
                              std::min(top(p) - ground.at(p), r(.05F, .13F)), r, .05F);
        });
    scatter(
        r, 14000, {-15, -15}, {15, 15}, .2F,
        [&](P2 p) {
            return ground.at(p) < sea - .06F && free(p, .12F) &&
                   fbm(p.x * .9F + 3, p.y * .9F, 3, 52) > .55F;
        },
        [&](P2 p) {
            const float k = r(.05F, .11F), turn = r(0, 6);
            std::vector<P2> leaf{{0, 0}};
            for (int i = 0; i <= 12; ++i)
                leaf.push_back(polar(turn + .25F + static_cast<float>(i) * .48F, k));
            m.use(pad).prism(place(lift(p, sea + .002F)), leaf, .006F);
            if (r.chance(.18F))
                for (int i = 0; i < 8; ++i) {
                    const P2 d = polar(static_cast<float>(i) * .785F, .045F),
                             n{-d.y * .4F, d.x * .4F};
                    m.use(petal).flat({lift(p, sea + .01F), lift(p + d * .6F + n, sea + .035F),
                                       lift(p + d, sea + .06F),
                                       lift(p + d * .6F - n, sea + .035F)});
                }
        });
    scatter(
        r, 2500, {-14, -14}, {14, 14}, 1.6F,
        [&](P2 p) { return free(p, .4F) && ground.at(p) < sea - .05F && top(p) > .05F; },
        [&](P2 p) {
            const P2 d = polar(r(0, 6.3F), r(.25F, .45F));
            m.use(trunk).rod(lift(p - d, sea + .01F), lift(p + d, sea + r(-.03F, .06F)),
                             r(.045F, .07F), 10, .035F);
        });

    s.air = [](V p, V c) { // mist that lies on the water and glows where the sun comes in
        const P2 q = to_uv(flat(p));
        const float y = (q.y * Camera::down * std::sqrt(2.F) + p.z * Camera::up) / 281.6F,
                    roll = smooth(.4F, .66F, fbm(q.x * .4F, q.y * .55F, 4, 61));
        c = mix(c, V{.62F, .56F, .38F},
                (.04F + .26F * roll) * smooth(.35F, -.13F, p.z) + .24F * smooth(4.5F, 10.F, q.y));
        return c +
               V{.13F, .1F, .045F} * (smooth(.52F, .7F, fbm((q.x - .6F * y) * 1.1F, 5.F, 4, 62)) *
                                      smooth(-2.4F, 3.F, y));
    };
    start_gantry(w, {.post = post, .board = planks_grey, .checks = checker(w), .lamp = iron});
    start_marks(w, feather, checker(w));
    paint_records(w);
}

const Register add{{19, "bayou", "Bayou Boards", "Boardwalks over a swamp",
                    "Six islands on one ring of boardwalks, each with a safe side and a quick "
                    "side. You choose, twelve times a race.",
                    3,
                    "a free choice of side at every island, humped bridges, ways without rails, "
                    "holes to jump, mud",
                    layout, dress}};

} // namespace
} // namespace studio
