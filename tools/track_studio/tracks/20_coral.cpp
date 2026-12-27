#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// A sunken road. It goes right round a blue hole where an octopus lives,
// crosses itself on an arch of rock, runs over the deck of a wreck and jumps
// off its broken end.
constexpr P2 hole{-5.2F, -.2F}; // the middle, in u and v
constexpr float round_ = 3.75F;

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 4, t.extent = 15;
    std::vector<Knot> k;
    const auto put = [&](float u, float v, float z, float width = 1.12F) {
        k.push_back(at_uv(u, v, z, width));
    };
    put(7.6F, 6.6F, .55F), put(5.2F, 6.F, .45F), put(3.F, 4.4F, .32F), put(1.2F, 2.F, .2F),
        put(-.6F, -.9F, .12F), put(-2.1F, -2.95F, .12F);
    for (int i = 0; i <= 9; ++i) { // clockwise round the hole
        const float f = static_cast<float>(i) / 9, a = mix(-78.F, -372.F, f) * pi / 180;
        put(hole.x + round_ * std::cos(a), hole.y + round_ * std::sin(a),
            mix(.14F, 1.F, smooth(.05F, .95F, f)));
    }
    put(-.35F, -2.9F, 1.02F), put(1.6F, -4.6F, .86F, 1.1F);
    put(4.F, -5.4F, .74F, 1.1F), put(6.4F, -5.6F, .74F, 1.1F), put(7.9F, -5.6F, .9F, 1.1F),
        put(8.3F, -5.6F, .24F, 1.15F), put(9.7F, -5.5F, .27F, 1.15F);
    for (int i = 0; i <= 4; ++i) {
        const float a = mix(-75.F, 60.F, static_cast<float>(i) / 4) * pi / 180;
        put(10.9F + 1.7F * std::cos(a), -3.4F + 2.1F * std::sin(a),
            .34F + .03F * static_cast<float>(i));
    }
    put(10.7F, .6F, .5F), put(9.7F, 2.6F, .56F), put(10.F, 4.7F, .58F), put(9.4F, 6.2F, .58F);
    auto &road = t.road("way", Path::smooth(k, true).graded({.keep = {{uv(8.3F, -5.6F), 1.2F}}}));
    const auto at = [&](float u, float v) { return road.path.where(uv(u, v)); };
    const float over = at(-.75F, -2.45F);
    road.level.set(over - 1.5F, over + 1.6F, 1);
    road.gap.set(at(7.95F, -5.6F), at(8.85F, -5.6F), 1);
    // Far from the arch, so that nothing hides the cars when they set off.
    t.start = at(10.15F, 1.65F);
    t.checkpoints = {at(5.2F, 6.F), at(-7.2F, -3.5F), at(-6.F, 3.5F), at(5.6F, -5.6F),
                     at(12.4F, -3.2F)};
    t.no_lines = {{at(3.6F, -5.3F), at(10.F, -5.4F), 1, 0}, {over - 1.4F, over + 1.4F, 0, 0}};
    t.boosters(road, at(2.3F, 3.5F), 0, 3);
    t.fall = [](P2) { return -1.F; };
}

// Light that the waves far above draw on everything.
float caustic(P2 p) {
    const float bend = fbm(p.x * .9F, p.y * .9F, 3, 3) * 1.6F;
    const Cells a = cells(p.x * 1.5F + bend, p.y * 1.5F, 4),
                b = cells(p.x * 2.3F, p.y * 2.3F + bend, 5);
    return .75F + .7F * smooth(.26F, .0F, a.edge()) + .4F * smooth(.2F, .0F, b.edge());
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    const auto at = [&](float u, float v) { return path.where(uv(u, v)); };
    sun(s, 38, 58, {1.45F, 1.95F, 1.75F}, rgb(0x2f7f96), rgb(0x3f8f96), .05F);
    s.saturation = 1.15F, s.bloom = .15F;
    const float over = at(-.75F, -2.45F), deck_from = at(2.5F, -5.F), deck_to = at(7.95F, -5.6F),
                lands = at(8.85F, -5.6F), arch_from = over - 1.1F, arch_to = over + 1.3F;

    // ---- the reef and the hole
    const auto depth_in = [](P2 p) {
        const P2 q = to_uv(p) - hole;
        return length(q) + .5F * (fbm(p.x * 1.3F, p.y * 1.3F, 4, 11) - .5F);
    };
    Land ground(
        t,
        [=](P2 p) {
            const P2 q = to_uv(p);
            const float in = depth_in(p), rough = fbm(p.x * .7F, p.y * .7F, 5, 12) - .5F;
            float z = .22F + rough * .5F + .035F * std::sin(p.x * 9 + p.y * 3 + rough * 14);
            z += .75F * smooth(8.F, 11.F, q.y) +
                 .3F * smooth(2.5F, -1.5F, q.x) * smooth(1.5F, 5.F, q.y); // the reef climbs behind
            z = mix(z, -.55F,
                    smooth(-7.F, -9.4F, q.y + .3F * q.x * .3F + rough)); // and falls away in front
            return mix(-3.4F, z, smooth(2.35F, 2.85F, in));
        },
        .14F, .7F);
    ground.skip("way", arch_from, arch_to).skip("way", deck_from, lands - .05F);
    const int soil = s.add([](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float n = fbm(p.x * 1.4F, p.y * 1.4F, 5, 13), fine = fbm(p.x * 19, p.y * 19, 4, 14),
                    steep = smooth(.86F, .62F, h.n.z + .1F * (fine - .5F));
        const V sand = mix(rgb(0xc6b58a), rgb(0xa89670), n) * (.8F + .3F * fine),
                stone =
                    mix(rgb(0x6f6a72), rgb(0x3f4650), fbm(h.p * 2.6F, 4, 15)) * (.6F + .7F * fine);
        V c =
            mix(sand, stone, std::max(steep, smooth(.56F, .64F, fbm(p.x * .9F, p.y * .9F, 4, 16))));
        // Crusts of weed, sponge and lime.
        const float crust = fbm(h.p * 3.1F, 4, 17);
        c = mix(c, rgb(0x8a3f6a) * (.7F + .6F * fine),
                .7F * smooth(.58F, .68F, crust) *
                    smooth(.3F, .8F, steep + .5F * smooth(.5F, .6F, n)));
        c = mix(c, rgb(0x5f8a4a) * (.7F + .6F * fine),
                .6F * smooth(.58F, .66F, fbm(h.p * 2.3F, 4, 18)));
        l.color = c * mix(1.F, caustic(p), smooth(.3F, .8F, h.n.z));
    });
    ground.lay(m, soil, {-19, -19}, {19, 19}, .055F, [](P2 p) {
        const P2 q = to_uv(p);
        return std::abs(q.x) < 16 && q.y > -12.5F && q.y < 14.5F;
    });

    // ---- the road: slabs of a sunken city, planks on the wreck
    const int slabs = s.add([](const Hit &h, Look &l) {
        const float row = std::floor(h.t.x / .34F), shift = fract(row * .5F) * .3F,
                    column = std::floor((h.t.y + shift) / .3F),
                    fine = fbm(h.p.x * 22, h.p.y * 22, 4, 21),
                    wear = fbm(h.p.x * 1.4F, h.p.y * 1.4F, 4, 22);
        const int a = static_cast<int>(row), b = static_cast<int>(column);
        l.color = mix(rgb(0x7f8f92), rgb(0x9a9a88), hash(a, b, 23)) *
                  (.62F + .22F * hash(a, b, 24) + .3F * fine);
        const float joint = std::min(to_line(h.t.x, .34F), to_line(h.t.y + shift, .3F)),
                    edge = h.t.z / 2 - std::abs(h.t.y);
        l.color = l.color * (.45F + .55F * smooth(.004F, .02F, joint));
        // A band of mosaic on both sides.
        if (edge < .13F && edge > .03F) {
            const int x = static_cast<int>(std::floor(h.t.x / .045F)),
                      y = static_cast<int>(std::floor(edge / .045F));
            l.color = (x + y) % 3 == 0      ? rgb(0xb98a3a)
                      : (x + 2 * y) % 5 < 2 ? rgb(0x1f6a80)
                                            : rgb(0xa9b0a4);
            l.color = l.color * (.7F + .4F * hash(x, y, 25));
        }
        const float drift =
            smooth(.55F, .7F, wear + .25F * smooth(.25F, .0F, edge) + .12F * (fine - .5F));
        l.color = mix(l.color, rgb(0xbba97f) * (.8F + .3F * fine), .85F * drift);
        l.color = l.color * (.35F + .65F * caustic(flat(h.p)));
    });
    pave(m, road, slabs, {.from = 0, .to = deck_from}), pave(m, road, slabs, {.from = lands});
    const int wood = s.add([](const Hit &h, Look &l) {
        const float row = std::floor(h.t.y / .11F), fine = noise(h.t.x * 6, h.t.y * 90, 26),
                    gap = to_line(h.t.y, .11F);
        const int a = static_cast<int>(row),
                  b = static_cast<int>(std::floor(h.t.x / 1.3F + row * .37F));
        l.color = mix(rgb(0x6a5138), rgb(0x8a7450), hash(a, b, 27)) * (.6F + .5F * fine) *
                  (gap < .008F ? .35F : 1.F);
        if (to_line(h.t.x + row * .48F, 1.3F) < .012F) l.color = l.color * .4F;
        l.color = mix(l.color, rgb(0x4f7a4a) * (.6F + .6F * fine),
                      .55F * smooth(.56F, .68F, fbm(h.p * 2.2F, 4, 28)));
        l.color = l.color * (.35F + .65F * caustic(flat(h.p)));
    });
    pave(m, road, wood, {.from = deck_from, .to = deck_to});
    const int rock_ = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x7a7470), rgb(0x3f4650), fbm(h.p * 3.F, 4, 29)) *
                  (.6F + .7F * fbm(h.p * 17.F, 3, 30));
        l.color = mix(l.color, rgb(0x9a4a70), .6F * smooth(.58F, .66F, fbm(h.p * 2.6F, 4, 31)));
    });
    // The arch of rock.
    pave(m, road, rock_,
         {.from = arch_from - .1F,
          .to = arch_to + .1F,
          .lift = -.012F,
          .beyond = .16F,
          .thick = .16F});
    for (float a = arch_from - .1F; a < arch_to + .1F; a += .16F)
        for (const float side : {-1.F, 1.F}) {
            const auto p = path.at(a);
            const V q = p.beside(side * (p.width / 2 + .14F), -.13F);
            if (std::abs(a - over) > .85F) { // its legs, but none on the road below
                V foot = q - V{0, 0, .3F}, size{r(.16F, .24F), r(.16F, .24F), r(.3F, .55F)};
                for (float o = 0; o < path.length(); o += .1F)
                    if (const auto low = path.at(o);
                        low.p.z < p.p.z - .3F && length(flat(low.p - q)) < low.width / 2 + .22F)
                        foot = q, size = {.15F, .13F, .11F};
                boulder(m.use(rock_), foot, size, r, 8);
            } else
                boulder(m.use(rock_), q, {.14F, .12F, r(.08F, .13F)}, r, 7);
        }

    // ---- the wreck below and around the deck
    const int hull = s.add([](const Hit &h, Look &l) {
        const float row = std::floor(h.t.y / .1F), fine = noise(h.t.x * 5, h.t.y * 80, 32);
        l.color = mix(rgb(0x4a3626), rgb(0x6d5236),
                      hash(static_cast<int>(row),
                           static_cast<int>(std::floor(h.t.x / .9F + row * .4F)), 33)) *
                  (.6F + .6F * fine) * (to_line(h.t.y, .1F) < .008F ? .3F : 1.F);
        l.color = mix(l.color, rgb(0xb7b3a0), .6F * smooth(.62F, .7F, fbm(h.p * 6.F, 4, 34))),
        l.color = mix(l.color, rgb(0x3f6a45), .6F * smooth(.55F, .66F, fbm(h.p * 2.F, 4, 35)));
    });
    const int gold = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0xb98a2e) * (.7F + .5F * noise(h.p * 30.F, 36)), l.shine = .9F,
        l.mirror = .1F;
    }),
              rope = s.add(plain(rgb(0x7a6a4a), .2F)), black = s.add(plain(rgb(0x14181a), .2F));
    for (const float side : {-1.F, 1.F}) {
        const auto rim = beside(road, deck_from - .1F, deck_to + .15F, side * .62F);
        const float o = side > 0 ? -1.F : 1.F; // out, seen along the line
        Line3 line = rim;
        sweep(m.use(hull), line,
              {{0, .0F},
               {o * .1F, .0F},
               {o * .2F, -.18F},
               {o * .19F, -.42F},
               {o * .06F, -.7F},
               {-o * .25F, -.95F}},
              true);
        sweep(m.use(wood), line, {{0, -.02F}, {0, .12F}, {o * .06F, .12F}, {o * .06F, -.02F}},
              false);
        sweep(m.use(gold), line,
              {{o * .1F, .0F}, {o * .13F, .0F}, {o * .15F, -.05F}, {o * .12F, -.05F}}, false);
        every(line, .42F, [&](const Frame &f, int i) {
            m.use(hull).box(f, {-.03F, o * .06F - .03F, -.3F}, {.03F, o * .06F + .03F, .15F});
            if (i % 2 && side < 0)
                m.use(black).box(f, {-.07F, o * .2F - .02F, -.38F}, {.07F, o * .2F + .012F, -.25F}),
                    m.use(gold).box(f, {-.085F, o * .2F - .02F, -.25F},
                                    {.085F, o * .2F + .016F, -.232F});
        });
        // The end is torn: ribs and loose planks.
        for (int i = 0; i < 6; ++i) {
            const V p = road.on(deck_to + .02F, side * (.1F + .1F * static_cast<float>(i)), -.03F);
            m.use(wood).beam(p - V{0, 0, .01F},
                             p + path.at(deck_to).frame().x * r(.12F, .34F) +
                                 V{0, 0, r(-.12F, .02F)},
                             .08F, .02F);
        }
    }
    const int sail = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0x9a9a7e) * (.7F + .4F * fbm(h.p * 4.F, 4, 37)) *
                  (to_line(h.t.x, .3F) < .01F ? .6F : 1.F),
        l.through = V{.12F, .16F, .14F};
    });
    s.material(sail).hole = [](V, V q) {
        return fbm(q.x * 3.3F, q.y * 3.3F, 4, 38) > .56F + .2F * q.y;
    };
    for (const auto &[u, high] : {std::pair{3.7F, 1.75F}, std::pair{6.3F, 1.5F}}) {
        const float a = at(u, -5.4F);
        const V foot = road.on(a, .74F, -.3F), top = foot + V{.1F, .05F, high};
        m.use(wood).rod(foot, top, .055F, 10, .035F);
        const Frame f = place(mix(foot, top, .62F), uv_yaw + .35F);
        m.rod(f.at({-.75F, 0, .1F}), f.at({.75F, 0, -.08F}), .026F, 7);
        std::array<std::uint32_t, 9> last{};
        for (int j = 0; j <= 6; ++j) {
            std::array<std::uint32_t, 9> now{};
            for (int i = 0; i <= 8; ++i) {
                const float x = static_cast<float>(i) / 8, y = static_cast<float>(j) / 6;
                now[static_cast<std::size_t>(i)] = m.use(sail).vertex(
                    f.at({-.68F + 1.36F * x, -.16F * std::sin(y * 2.6F) * std::sin(x * pi),
                          .09F - .17F * x - .62F * y}),
                    unit(f.y * -1.F + V{0, 0, .3F}), {x * 1.3F, 1 - y, 0});
            }
            if (j)
                for (std::size_t i = 0; i < 8; ++i)
                    m.quad(last[i], now[i], now[i + 1], last[i + 1]);
            last = now;
        }
        for (const float x : {-1.1F, -.55F, .55F, 1.1F})
            m.use(rope).rod(top - V{0, 0, .12F}, road.on(a + x * .7F, .68F, .1F), .007F, 4);
        m.use(wood).lathe(place(mix(foot, top, .82F)),
                          {{.06F, 0}, {.12F, .08F}, {.12F, .13F}, {.1F, .13F}, {.09F, .08F}}, 12);
    }
    // The lost bow lies further on, with its figure of gold; chests and guns have rolled out.
    {
        const P2 p = uv(10.6F, -8.1F);
        const Frame f = place(lift(p, ground.at(p) - .05F), uv_yaw - .35F);
        for (int i = 0; i < 9; ++i) {
            const float x = static_cast<float>(i) * .2F,
                        wide = .62F * std::sqrt(std::max(0.F, 1 - x / 1.75F)),
                        high = .55F + .16F * x;
            for (const float side : {-1.F, 1.F}) {
                const std::array<V, 4> bow{f.at({x, 0, 0}), f.at({x, side * wide * .75F, .1F}),
                                           f.at({x + .05F, side * wide, high * .55F}),
                                           f.at({x + .1F, side * wide * .9F, high})};
                m.use(hull).tube(bow, .03F, 6);
            }
        }
        for (const float side : {-1.F, 1.F})
            for (int j = 0; j < 6; ++j) {
                std::vector<V> plank;
                for (int i = 0; i <= 8; ++i) {
                    const float x = static_cast<float>(i) * .2F,
                                wide = .64F * std::sqrt(std::max(0.F, 1 - x / 1.75F)),
                                h = (.55F + .16F * x) * (.1F + .15F * static_cast<float>(j));
                    plank.push_back(
                        f.at({x + .05F, side * wide * (.75F + .25F * smooth(0, .5F, h)), h}));
                }
                if (r.chance(.8F)) m.use(hull).tube(plank, .045F, 5);
            }
        m.use(wood).rod(f.at({1.5F, 0, .72F}), f.at({2.5F, 0, 1.0F}), .05F, 8, .03F);
        m.use(gold).lathe(f.moved({1.86F, 0, .42F}),
                          {{.03F, 0}, {.08F, .08F}, {.06F, .18F}, {.085F, .28F}, {.03F, .34F}}, 12),
            m.ball(f.moved({1.88F, 0, .82F}), .06F, 14);
    }
    const auto chest = [&](P2 p, float yaw) {
        if (ground.gap(p) < .16F || ground.room(p) < .4F) return;
        const Frame f = ground.frame(p, yaw, 1.1F, .02F);
        m.use(wood).box(f, {-.16F, -.1F, 0}, {.16F, .1F, .13F}), m.use(gold);
        for (const float x : {-.12F, .12F})
            m.box(f, {x - .015F, -.105F, 0}, {x + .015F, .105F, .135F});
        for (int i = 0; i < 40; ++i)
            m.cylinder(place(f.at({r(-.13F, .13F), r(-.08F, .08F), .13F + r(0, .035F)}), r(0, 3)),
                       .02F, .006F, 8);
        for (int i = 0; i < 16; ++i) {
            const P2 q = p + polar(r(0, 6.3F), r(.14F, .34F));
            m.cylinder(place(lift(q, ground.at(q))), .02F, .008F, 8);
        }
        m.use(wood).box(
            Frame{f.at({0, .1F, .13F}), f.x, unit(f.y * .3F + f.z), unit(f.z * .3F - f.y)},
            {-.16F, 0, 0}, {.16F, .2F, .06F});
        s.lights.push_back({f.at({0, -.1F, .4F}), V{1, .75F, .3F} * .3F, 1.3F, .1F});
    };
    chest(uv(8.4F, -7.2F), .3F), chest(uv(6.2F, -7.4F), 1.4F), chest(uv(9.9F, -4.1F), .8F),
        chest(uv(-8.4F, -5.4F), .5F);
    for (const V &g : {V{7.2F, -7.3F, .4F}, {9.4F, -7.F, 2.F}, {5.F, -7.1F, 1.F}})
        if (ground.gap(uv(g.x, g.y)) > .16F)
            m.use(s.add(plain(rgb(0x3f4a45), .3F)))
                .lathe(Frame{lift(uv(g.x, g.y), ground.at(uv(g.x, g.y)) + .06F),
                             {0, 0, 1},
                             {std::sin(g.z), -std::cos(g.z), 0},
                             {std::cos(g.z), std::sin(g.z), 0}},
                       {{.0F, -.3F},
                        {.06F, -.28F},
                        {.075F, -.2F},
                        {.06F, .1F},
                        {.05F, .28F},
                        {.065F, .32F},
                        {.035F, .32F},
                        {.035F, .1F}},
                       14);

    // ---- the octopus
    {
        const V c = lift(uv(hole.x, hole.y), -.12F);
        const int skin = s.add([](const Hit &h, Look &l) {
            const Cells spot = cells(h.p.x * 9 + h.p.z * 5, h.p.y * 9, 41);
            l.color = mix(rgb(0xb8482f), rgb(0xd88a4a), fbm(h.p * 3.F, 3, 42)) * .8F,
            l.color = mix(l.color, rgb(0x5a1a3a),
                          .7F * smooth(.34F, .22F, spot.near) *
                              smooth(.5F, .62F, fbm(h.p * 1.7F, 3, 43)));
            l.shine = .5F, l.shine_size = 30, l.glow = rgb(0x5a1a10) * .12F;
        }),
                  pale = s.add(plain(rgb(0xc9a58a), .1F)),
                  eye = s.add(gloss(rgb(0xc9b04a), .1F, 1.F));
        m.use(skin).blob(place(c + V{0, 0, .52F}, 0, 1), .62F, 22, [](V n) {
            return .16F * std::max(0.F, n.z) + .05F * (fbm(n * 3.F, 3, 44) - .5F) -
                   .1F * smooth(-.2F, -.9F, n.z);
        });
        const Frame f = place(c, uv_yaw);
        for (const float side : {-1.F, 1.F}) {
            const V p = f.at({side * .3F, -.47F, .62F});
            m.use(skin).ball(place(p), .15F, 16),
                m.use(eye).ball(place(p + f.y * -.075F + V{0, 0, .02F}), .1F, 16),
                m.use(black).box(Frame{p + f.y * -.165F + V{0, 0, .025F}, f.x, f.y, f.z},
                                 {-.06F, -.012F, -.018F}, {.06F, .012F, .018F});
        }
        for (int i = 0; i < 8; ++i) {
            const float turn = uv_yaw + (static_cast<float>(i) + .5F) * pi / 4 + r(-.15F, .15F),
                        curl = i % 2 ? 1.F : -1.F, reach = r(2.F, 2.45F), high = r(.35F, .75F);
            std::vector<V> line;
            std::vector<float> size;
            V p = c + V{std::cos(turn) * .35F, std::sin(turn) * .35F, .12F};
            float way = turn;
            for (int k = 0; k <= 54; ++k) {
                const float a = static_cast<float>(k) / 54;
                line.push_back(p), size.push_back(mix(.19F, .022F, std::pow(a, .8F)));
                way += curl * (a < .55F ? .012F : mix(.03F, .42F, (a - .55F) / .45F));
                const float step = reach / 40 * (a < .55F ? 1.F : 1.1F - .75F * a);
                p = p +
                    V{std::cos(way) * step, std::sin(way) * step,
                      step * mix(-.75F, high * 1.7F, smooth(.05F, .5F, a)) * smooth(1.25F, .6F, a)};
            }
            m.use(skin).tube(line, size, 12);
            m.use(pale);
            for (std::size_t k = 6; k + 2 < line.size(); k += 1)
                for (const float side : {-1.F, 1.F}) {
                    const V d = unit(line[k + 1] - line[k]), n = unit(cross(d, V{0, 0, 1}));
                    m.ball(place(line[k] + n * (side * size[k] * .55F) - V{0, 0, size[k] * .72F}),
                           size[k] * .26F, 7);
                }
        }
    }

    // ---- corals of all kinds
    const std::array<int, 6> tints{
        s.add(plain(rgb(0xc2566a), .2F)), s.add(plain(rgb(0xc98a3a), .2F)),
        s.add(plain(rgb(0x7a56a8), .2F)), s.add(plain(rgb(0xb7a24a), .2F)),
        s.add(plain(rgb(0x3f9a8a), .2F)), s.add(plain(rgb(0xb9683a), .2F))};
    const int brain = s.add([](const Hit &h, Look &l) {
        const float line = fbm(h.p * 7.F + V{fbm(h.p * 5.F, 2, 51), 0, 0}, 2, 52);
        l.color =
            mix(rgb(0x8a9a4a), rgb(0xbdb56a), smooth(.02F, .09F, std::abs(line - .5F))) * .85F,
        l.color = l.color * (.6F + .4F * caustic(flat(h.p)));
    });
    const int net = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x9a3f7a), rgb(0xc26a9a), noise(h.t.x * 9, h.t.y * 9, 53));
    });
    s.material(net).hole = [](V, V q) {
        const float turn = std::atan2(q.y, q.x), far = std::hypot(q.x, q.y);
        return to_line(turn * 14 + noise(far * 14, turn * 5, 54), 1.F) > .23F &&
               to_line(far * 26 + noise(turn * 8, far * 5, 55), 1.F) > .2F;
    };
    const int weed = s.add(leaves(rgb(0x3f7a3a), rgb(0x7f8f35), .4F)),
              tip = s.add([](const Hit &, Look &l) {
                  l.color = rgb(0xc9b0c0), l.glow = rgb(0x8a5a9a) * .3F;
              });
    const auto shelf = [&](V color) { // table coral: rings of growth and a pale border
        return s.add([color](const Hit &h, Look &l) {
            const float far = std::hypot(h.t.x, h.t.y), turn = std::atan2(h.t.y, h.t.x),
                        rings = fract(far * 13 + .5F * noise(turn * 3, far * 5, 62)),
                        dots = noise(h.t.x * 60, h.t.y * 60, 63);
            l.color =
                color * (.55F + .3F * rings + .4F * dots) * (.55F + .45F * caustic(flat(h.p)));
            if (h.n.z < -.1F) l.color = color * .4F;
        });
    };
    const std::array<int, 4> shelves{shelf(rgb(0xb8566a)), shelf(rgb(0xb0803f)),
                                     shelf(rgb(0x6f5698)), shelf(rgb(0x5f8f7a))};
    const auto tint = [&] { return tints[static_cast<std::size_t>(r.pick(6))]; };
    const auto staghorn = [&](V foot, float size) {
        m.use(tint());
        const std::function<void(V, V, float, int)> grow = [&](V p, V d, float long_, int left) {
            const V end = p + d * long_;
            m.rod(p, end, size * .05F * (1 + static_cast<float>(left) * .35F), 6,
                  size * .05F * (1 + static_cast<float>(left - 1) * .35F));
            if (left == 0) return m.ball(place(end), size * .05F, 6);
            for (int i = 0; i < 2 + (left == 3); ++i)
                grow(end, unit(d + V{r(-.8F, .8F), r(-.8F, .8F), r(.1F, .6F)}),
                     long_ * r(.65F, .9F), left - 1);
        };
        for (int i = 0; i < 3; ++i)
            grow(foot, unit({r(-.7F, .7F), r(-.7F, .7F), 1}), size * .3F, 3);
    };
    const auto plate = [&](V foot, float size) {
        const int c = shelves[static_cast<std::size_t>(r.pick(4))];
        m.use(c).lathe(place(foot - V{0, 0, .05F}),
                       {{size * .16F, 0},
                        {size * .1F, size * .4F},
                        {size * .5F, size * .62F},
                        {size * .78F, size * .7F},
                        {size * .8F, size * .74F},
                        {size * .2F, size * .68F},
                        {0, size * .67F}},
                       18);
    };
    const auto tubes = [&](V foot, float size) {
        const int c = tint();
        for (int i = 0; i < 5; ++i) {
            const float k = size * r(.08F, .13F), high = size * r(.4F, 1.F);
            m.use(c).lathe(place(foot + V{r(-.2F, .2F) * size, r(-.2F, .2F) * size, -.03F}),
                           {{k * .7F, 0},
                            {k, high * .8F},
                            {k * 1.15F, high},
                            {k * .7F, high},
                            {k * .6F, high * .7F}},
                           11);
        }
    };
    const auto fan = [&](V foot, float size) {
        const Frame f = place(foot, uv_yaw + r(-.5F, .5F));
        m.use(net);
        const auto first = m.vertex(f.o, f.y * -1.F, {});
        for (int i = 0; i <= 14; ++i) {
            const float a = mix(.25F, pi - .25F, static_cast<float>(i) / 14),
                        k = size * (.85F + .15F * std::sin(a * 9));
            m.vertex(f.at({k * std::cos(a), .06F * std::sin(a * 3), k * std::sin(a)}), f.y * -1.F,
                     {std::cos(a), std::sin(a), 0});
            if (i)
                m.face(first, first + static_cast<std::uint32_t>(i),
                       first + 1 + static_cast<std::uint32_t>(i));
        }
    };
    const auto anemone = [&](V foot, float size) {
        const int c = tint();
        for (int i = 0; i < 26; ++i) {
            const float turn = r(0, 6.3F), out = r(.05F, .3F) * size;
            const V p = foot + V{std::cos(turn) * out, std::sin(turn) * out, 0},
                    q = p + V{std::cos(turn) * out * r(.2F, 1.F),
                              std::sin(turn) * out * r(.2F, 1.F), size * r(.3F, .5F)};
            m.use(c).rod(p, q, size * .03F, 5), m.use(tip).ball(place(q), size * .042F, 6);
        }
    };
    const auto kelp = [&](V foot, float high) {
        const float bend = r(-.15F, .15F);
        std::vector<V> stem;
        for (int i = 0; i <= 12; ++i) {
            const float a = static_cast<float>(i) / 12;
            stem.push_back(foot + V{bend * a + .05F * std::sin(a * 7),
                                    bend * a * .5F + .05F * std::cos(a * 6), high * a});
        }
        m.use(weed).tube(stem, .009F, 4);
        for (std::size_t i = 1; i < stem.size(); ++i)
            for (const float side : {-1.F, 1.F}) {
                const V o = lift(uv(side, r(-.6F, .6F))),
                        q = stem[i] + unit(o) * r(.1F, .17F) + V{0, 0, .06F};
                m.flat({stem[i] - V{0, 0, .02F}, q, stem[i] + V{0, 0, .025F}}),
                    m.flat({stem[i] + V{0, 0, .025F}, q, stem[i] - V{0, 0, .02F}});
            }
    };
    const auto free = [&](P2 p, float need) {
        return ground.gap(p) > need && depth_in(p) > 2.75F && ground.at(p) > -.75F &&
               !(ground.gap(p) < .75F && to_uv(p).x > 2.4F && to_uv(p).x < 9.F &&
                 to_uv(p).y < -4.F && to_uv(p).y > -7.F);
    };
    scatter(
        r, 26000, {-16, -16}, {16, 16}, .3F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 14.5F && q.y > -12 && q.y < 13.5F && free(p, .24F) &&
                   ground.room(p) > .2F && fbm(p.x * .7F, p.y * .7F, 3, 56) > .4F;
        },
        [&](P2 p) {
            const V foot = lift(p, ground.at(p));
            const float room = ground.room(p), size = std::min(room * .85F, r(.22F, .52F));
            switch (r.pick(room > .7F ? 9 : 7)) {
            case 0:
            case 1: staghorn(foot, size); break;
            case 2: plate(foot, size * 1.1F); break;
            case 3: tubes(foot, size); break;
            case 4:
                m.use(brain).blob(place(foot), size * .5F, 14,
                                  [](V n) { return .03F * std::sin(n.x * 9); });
                break;
            case 5: fan(foot, size); break;
            case 6: anemone(foot, size); break;
            default:
                for (int i = 0; i < 4; ++i)
                    kelp(foot + V{r(-.12F, .12F), r(-.12F, .12F), 0},
                         std::min(room - .05F, r(.6F, 1.3F)));
            }
        });
    scatter(
        r, 6000, {-16, -16}, {16, 16}, .22F,
        [&](P2 p) { return free(p, .16F) && ground.room(p) > .12F && fbm(p.x, p.y, 3, 57) > .5F; },
        [&](P2 p) {
            const float k = std::min(ground.room(p) * .7F, r(.05F, .18F));
            boulder(m.use(rock_), lift(p, ground.at(p)), {k * 1.3F, k, k * .8F}, r, 7);
        });
    const int star = s.add(plain(rgb(0xc25a35), .15F)), shell = s.add(plain(rgb(0xbfae9a), .15F));
    scatter(
        r, 1500, {-14, -14}, {14, 14}, .5F,
        [&](P2 p) { return free(p, .12F) && ground.normal(p).z > .93F; },
        [&](P2 p) {
            const Frame f = ground.frame(p, r(0, 6));
            if (r.chance(.6F)) {
                std::vector<P2> five;
                for (int i = 0; i < 10; ++i)
                    five.push_back(polar(static_cast<float>(i) * pi / 5, i % 2 ? .035F : .1F));
                m.use(star).prism(f, five, .02F, .008F);
            } else
                m.use(shell).lathe(f.sized(1),
                                   {{.0F, 0}, {.06F, .01F}, {.05F, .04F}, {.015F, .08F}, {0, .09F}},
                                   9);
        });

    // ---- the sunken city: columns, an arch, statues, balusters along the road
    const int marble = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x9fa79c), rgb(0x7f8f8a), fbm(h.p * 2.F, 4, 58)) *
                  (.75F + .35F * fbm(h.p * 14.F, 3, 59)),
        l.color = mix(l.color, rgb(0x4a7a55), .6F * smooth(.58F, .68F, fbm(h.p * 3.3F, 4, 60))),
        l.color = l.color * (.5F + .5F * caustic(flat(h.p)));
    });
    const auto column = [&](const Frame &f, float high, bool broken) {
        m.use(marble).box(f, {-.13F, -.13F, -.1F}, {.13F, .13F, .05F});
        m.lathe(f,
                {{.11F, .05F},
                 {.115F, .08F},
                 {.085F, .11F},
                 {.075F, high - .08F},
                 {.1F, high - .03F},
                 {.11F, high},
                 {0, high}},
                12, false);
        if (!broken) m.box(f, {-.13F, -.13F, high}, {.13F, .13F, high + .05F});
    };
    for (int i = 0; i < 7; ++i) { // a temple above the reef, behind the last road
        const P2 p = uv(-1.2F + .72F * static_cast<float>(i), 9.2F - .12F * static_cast<float>(i));
        column(ground.frame(p, uv_yaw), i == 3 ? .7F : 1.35F, i == 3);
    }
    {
        m.use(marble).box(ground.frame(uv(-.12F, 9.1F), uv_yaw - .16F), {-1.25F, -.15F, 1.4F},
                          {.5F, .15F, 1.55F});
    }
    for (const V &c : {V{4.9F, 2.6F, .75F},
                       {6.2F, 1.2F, .5F},
                       {3.2F, -.6F, .65F},
                       {5.8F, -1.8F, .8F},
                       {-11.6F, 1.F, .9F},
                       {-10.9F, -4.3F, .6F},
                       {13.6F, 1.5F, 1.F}}) {
        const P2 p = uv(c.x, c.y);
        if (ground.gap(p) > .25F)
            column(ground.frame(p, uv_yaw + r(-.2F, .2F)), std::min(c.z, ground.room(p) - .1F),
                   true);
    }
    for (const V &c : {V{4.F, 1.4F, .4F}, {7.2F, 3.1F, 1.7F}}) {
        const P2 p = uv(c.x, c.y);
        if (ground.gap(p) > .4F)
            m.use(marble).rod(lift(p, ground.at(p) + .07F),
                              lift(p + polar(c.z, .8F), ground.at(p + polar(c.z, .8F)) + .06F),
                              .08F, 12);
    }
    for (const auto &wall : t.walls)
        for (const auto &[kind, line] : split(beside(wall, .06F), [&](P2 p) {
                 const float a = path.where(p);
                 return a > deck_from - .1F && a < deck_to + .2F            ? 1
                        : std::abs(a - over) < 1.2F && ground.gap(p) > .02F ? 2
                                                                            : 0;
             })) {
            if (kind == 1 || line.points.size() < 3) continue;
            sweep(m.use(marble), line,
                  {{-.02F, -.03F}, {-.02F, .025F}, {.06F, .025F}, {.06F, -.03F}}, false);
            for (const auto &[sound, piece] :
                 split(line, [](P2 p) { return noise(p.x * .9F, p.y * .9F, 61) > .33F ? 1 : 0; })) {
                if (!sound || piece.points.size() < 4) continue;
                sweep(m, piece, {{-.02F, .105F}, {-.02F, .14F}, {.06F, .14F}, {.06F, .105F}},
                      false);
                every(piece, .15F, [&](const Frame &f, int) {
                    m.lathe(f.moved({0, -.02F, .02F}),
                            {{.016F, 0}, {.03F, .03F}, {.013F, .06F}, {.02F, .09F}}, 7);
                });
            }
        }

    // ---- fish, jellyfish, a turtle; bubbles
    const std::array<int, 4> scales{
        s.add(gloss(rgb(0xd0761f), .1F)), s.add(gloss(rgb(0xc9b02e), .1F)),
        s.add(gloss(rgb(0x2f62b0), .12F)), s.add(gloss(rgb(0x9fb4ba), .2F))};
    const auto fish = [&](V p, float yaw, float size, int c) {
        const Frame f = place(p, yaw, size);
        m.use(c).lathe(
            Frame{f.o, f.z, f.y * .5F, f.x},
            {{.0F, -.5F}, {.09F, -.38F}, {.2F, -.1F}, {.2F, .1F}, {.12F, .32F}, {0, .5F}}, 9);
        for (const bool back : {false, true}) {
            const std::array<V, 3> tail{f.at({-.42F, 0, 0}), f.at({-.78F, 0, .22F}),
                                        f.at({-.78F, 0, -.22F})};
            back ? m.flat({tail[0], tail[2], tail[1]}) : m.flat({tail[0], tail[1], tail[2]});
        }
        m.use(black).ball(f.moved({.3F, -.07F, .05F}), .035F, 6),
            m.ball(f.moved({.3F, .07F, .05F}), .035F, 6);
    };
    for (int i = 0; i < 400; ++i) {
        const P2 p = uv(r(-13, 13), r(-10, 11));
        const float room = depth_in(p) < 2.6F ? .9F : std::min(1.5F, ground.room(p) - .15F),
                    base = depth_in(p) < 2.6F ? .3F : ground.at(p);
        if (ground.gap(p) < .3F || room < .45F || i % 7) continue;
        const float yaw = r(0, 6.3F), high = base + r(.35F, room);
        const int c = scales[static_cast<std::size_t>(r.pick(4))], n = 8 + r.pick(16);
        for (int k = 0; k < n; ++k) {
            const P2 q = p + P2{r(-.55F, .55F), r(-.55F, .55F)};
            const float z = high + r(-.15F, .12F);
            if (z < ground.at(q) + ground.room(q) - .05F || depth_in(q) < 2.6F)
                fish(lift(q, z), yaw + r(-.3F, .3F), r(.1F, .16F), c);
        }
    }
    const int jelly = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0x9a7ab0) * .7F,
        l.glow = rgb(0xb06ac0) * (.25F + .4F * std::pow(1 - clamp01(dot(h.view, l.n)), 2.F)),
        l.through = V{.35F, .3F, .4F};
    });
    for (const V &j : {V{-9.8F, 6.8F, 1.9F},
                       {-3.4F, 7.4F, 1.8F},
                       {6.9F, 8.9F, 1.8F},
                       {1.8F, 6.6F, 1.35F},
                       {12.F, 6.F, 1.7F},
                       {4.6F, .3F, .9F}}) {
        const P2 p = uv(j.x, j.y);
        if (ground.gap(p) < .3F) continue;
        const Frame f = place(p, std::min(j.z, ground.at(p) + ground.room(p) - .25F));
        m.use(jelly).lathe(f, {{.17F, 0}, {.2F, .04F}, {.17F, .13F}, {.09F, .2F}, {0, .22F}}, 18);
        for (int i = 0; i < 9; ++i) {
            std::vector<V> arm;
            const P2 d = polar(static_cast<float>(i) * .7F, .13F);
            for (int k = 0; k <= 8; ++k)
                arm.push_back(f.at({d.x + .03F * std::sin(static_cast<float>(k + i)),
                                    d.y + .03F * std::cos(static_cast<float>(k * 2 + i)),
                                    -.07F * static_cast<float>(k)}));
            m.tube(arm, .008F, 4);
        }
        s.lights.push_back({f.at({0, 0, -.1F}), V{.7F, .4F, .9F} * .35F, 1.8F, .1F});
    }
    const int bubble = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0x2f6a7a), l.through = V{.7F, .75F, .75F},
        l.mirror = .15F + .4F * std::pow(1 - clamp01(dot(h.view, l.n)), 3.F), l.shine = 1,
        l.shine_size = 60;
    });
    s.material(bubble).glass = true;
    for (const V &c : {V{-5.8F, 1.1F, .5F},
                       {5.F, -3.9F, .8F},
                       {-9.9F, -4.9F, .2F},
                       {8.9F, -3.9F, .4F},
                       {2.F, 7.F, .7F}})
        for (int i = 0; i < 26; ++i) {
            const float a = r();
            const P2 p = uv(c.x + .1F * std::sin(a * 12) + r(-.06F, .06F), c.y + r(-.06F, .06F));
            const float z = c.z + a * 1.1F;
            if (ground.gap(p) > .1F && (depth_in(p) < 2.6F || z < ground.at(p) + ground.room(p)))
                m.use(bubble).ball(place(p, z), r(.012F, .035F) * (.6F + a), 9);
        }

    // ---- the water itself: blue with distance, shafts of light
    s.air = [](V p, V c) {
        const P2 q = to_uv(flat(p));
        const float x = q.x, y = (q.y * Camera::down * std::sqrt(2.F) + p.z * Camera::up) / 281.6F;
        c = mix(c, V{.012F, .07F, .15F}, .93F * smooth(.05F, -2.2F, p.z));
        c = mix(c, V{.04F, .2F, .27F},
                .26F + .4F * smooth(5.F, 12.F, q.y) + .25F * smooth(-8.5F, -10.5F, q.y));
        const float beam = fbm((x + .62F * y) * 1.5F, 3.F, 4, 71),
                    wide = smooth(.5F, .7F, beam) * smooth(-3.4F, 3.2F, y);
        return c + V{.09F, .15F, .14F} * wide;
    };
    start_gantry(w, {.post = marble, .board = gold, .checks = checker(w), .lamp = black});
    mark(w, road, black, {.paint = rgb(0xfdfbea), .edges = true, .wear = .1F});
    start_marks(w, shell, checker(w));
    paint_records(w);
}

const Register add{{20, "coral", "Coral Deep", "Sunken road on a reef",
                    "Follow a sunken road round the blue hole of the octopus, over a rock arch, "
                    "along the deck of a wreck and off its broken end.",
                    3, "full circle that crosses itself, wreck deck, jump, flowing bends", layout,
                    dress}};

} // namespace
} // namespace studio
