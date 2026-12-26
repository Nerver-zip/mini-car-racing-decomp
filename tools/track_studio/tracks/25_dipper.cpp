#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// A racing coaster like the old wooden ones that have only one track: two run
// side by side round the park, change sides once, and so are one road that goes
// round twice. Where one has a hill the other has a dip.
constexpr float mean = .74F, wave = .29F; // height of the deck and of its hills
constexpr int hills = 15; // in both rounds; odd, so the rounds alternate

Path round_the_park() {
    std::vector<Knot> k;
    for (const auto &[u, v] : {std::pair{0.F, 1.9F},
                               {-2.8F, 2.6F},
                               {-5.8F, 3.9F},
                               {-8.8F, 3.7F},
                               {-10.8F, 1.7F},
                               {-10.9F, -1.1F},
                               {-9.F, -3.5F},
                               {-6.4F, -4.4F},
                               {-3.2F, -4.5F},
                               {0, -4.5F},
                               {3.2F, -4.5F},
                               {6.4F, -4.4F},
                               {9.F, -3.5F},
                               {10.9F, -1.1F},
                               {10.8F, 1.7F},
                               {8.8F, 3.7F},
                               {5.8F, 3.9F},
                               {2.8F, 2.6F}})
        k.push_back(at_uv(u, v, 0, 1));
    return Path::smooth(k, true);
}

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 2, t.extent = 15;
    const Path base = round_the_park();
    const float once = base.length();
    std::vector<Knot> dense;
    for (float s = 0; s < 2 * once; s += .08F) {
        const auto p = base.at(std::fmod(s, once));
        float apart =
            0; // wide where it runs across the picture, so that no hill hides the dip behind it
        for (int i = -20; i <= 20; ++i)
            apart +=
                mix(1.F, 1.52F,
                    smooth(
                        .4F, 1.F,
                        std::abs(dot(
                            polar(base.at(std::fmod(s + once + .16F * static_cast<float>(i), once))
                                      .yaw()),
                            polar(uv_yaw))))) /
                41;
        const float d1 = s - once / 2, d2 = s - once * 1.5F,
                    turn = d1 < once / 2 ? 1 - 2 * smooth(-2.6F, 2.6F, d1)
                                         : -1 + 2 * smooth(-2.6F, 2.6F, d2);
        const V q = p.beside(apart * turn);
        dense.push_back({q.x, q.y,
                         mean + wave * std::sin(pi * static_cast<float>(hills) * s / once) *
                                    (hills % 4 == 1 ? 1.F : -1.F),
                         1.04F});
    }
    auto &road = t.road("coaster", Path::points(dense, true));
    const auto find = [&](float u, float v, float z) {
        float best = 1e9F, found = 0;
        for (float a = 0; a < road.path.length(); a += .02F)
            if (const float d = length(road.path.at(a).p - lift(uv(u, v), z)); d < best)
                best = d, found = a;
        return found;
    };
    const float over = find(0, -4.5F, mean + wave), under = find(0, -4.5F, mean - wave),
                whole = road.path.length();
    road.level.set(over - 2.6F, over + 2.6F, 1);
    t.no_lines = {{over - 2.F, over + 2.F, 0, 0}, {under - 2.F, under + 2.F, 0, 0}};
    t.start = find(5.6F, -6.F, mean);
    for (int i = 1; i < 9; ++i)
        t.checkpoints.push_back(std::fmod(t.start + whole * static_cast<float>(i) / 9.F, whole));
    t.fall = [](P2) { return .1F; };
}

// Stripes round an upright axis, for tents and roofs.
Paint striped(P2 c, V a, V b, int count) {
    return [=](const Hit &h, Look &l) {
        const float turn =
            std::atan2(h.p.y - c.y, h.p.x - c.x) / (2 * pi) * static_cast<float>(count);
        l.color = (fract(turn) < .5F ? a : b) * (.9F + .14F * noise(h.p * 24.F, 3)),
        l.through = l.color * .12F, l.shine = .2F;
    };
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    sun(s, 30, 44, {2.9F, 2.6F, 2.15F}, rgb(0x5f90d8), rgb(0xb4c8d8), .03F);
    s.saturation = 1.08F;
    Land park(t, [](P2) { return 0.F; }, .05F, .06F);
    park.skip("coaster").open_view(false);
    const float whole = path.length();
    const auto near_road = [&](P2 p) {
        float best = 1e9F;
        for (const float z : {mean - wave, mean + wave}) {
            const auto n = path.nearest(p, 5.F, &z);
            best = std::min(best, n.distance - n.width / 2);
        }
        return best;
    };
    const auto outside = [&](P2 p) {
        const P2 q = to_uv(p);
        return std::abs(q.x) > 12.2F || q.y < -6.6F || q.y > 5.9F ||
               (std::abs(q.x) < 3.F && q.y > 4.1F);
    };

    // ---- lawn, sand paths, a pond
    const auto pond = [](P2 p) {
        const P2 q = to_uv(p) - P2{6.7F, -.35F};
        return std::hypot(q.x / 2.3F, q.y / 1.2F) - 1 + .08F * std::sin(q.x * 3 + q.y * 2);
    };
    const auto walk = [](P2 p) { // distance to the middle of the nearest footpath
        const P2 q = to_uv(p);
        const float ring = std::abs(std::pow(std::pow(std::abs(q.x) / 13.4F, 3.F) +
                                                 std::pow(std::abs(q.y + .3F) / 7.35F, 3.F),
                                             1 / 3.F) -
                                    1) *
                           8.F;
        return std::min({ring, std::abs(q.x + 6.4F + .3F * std::sin(q.y)) + (q.y > -6.5F ? 9.F : 0),
                         std::hypot((q.x + 6.4F) / 1.25F, q.y + .55F) - 1.F});
    };
    const int lawn = s.add([=](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float n = fbm(p.x * .7F, p.y * .7F, 5, 2), fine = noise(p.x * 55, p.y * 55, 3),
                    k = walk(p) + .16F * (fbm(p.x * 3, p.y * 3, 4, 4) - .5F);
        V c = mix(rgb(0x7fae45), rgb(0x568f38), n) * (.74F + .46F * fine);
        const float sand = smooth(.62F, .55F, k);
        c = mix(
            c, mix(rgb(0xd9bd8c), rgb(0xc4a273), n) * (.86F + .22F * fbm(p.x * 22, p.y * 22, 3, 5)),
            sand);
        c = mix(c, rgb(0xcdbb93) * (.8F + .2F * fine), smooth(.16F, .1F, pond(p)));
        l.color = c;
    });
    s.material(lawn).hole = [pond](V p, V) { return pond(flat(p)) < 0; };
    m.use(lawn).flat({{-27, -27, 0}, {27, -27, 0}, {27, 27, 0}, {-27, 27, 0}});
    m.use(s.add([](const Hit &h, Look &l) {
         l.color = mix(rgb(0x3f9aa8), rgb(0x2a7a94), fbm(h.p.x, h.p.y, 3, 6)), l.mirror = .22F,
         l.shine = .9F, l.shine_size = 60;
         bump(l, h.p, .02F, .03F, [](V q) { return fbm(q.x * 5, q.y * 5, 3, 7); });
     }))
        .flat({lift(uv(3.5F, -3), -.07F), lift(uv(10, -3), -.07F), lift(uv(10, 2), -.07F),
               lift(uv(3.5F, 2), -.07F)});

    // ---- the coaster
    const int planks_ = s.add([](const Hit &h, Look &l) {
        const float along = h.t.x / .075F, side = std::abs(h.t.y);
        const int i = static_cast<int>(std::floor(along));
        V c = mix(rgb(0xc08a54), rgb(0x9a6838), hash(i, 1, 11)) *
              (.82F + .3F * noise(h.t.x * 30, h.t.y * 5, 12));
        if (to_line(along, 1.F) < .07F) c = c * .42F;
        if (side > .12F && side < .19F) c = mix(c, rgb(0x6a4a30), .5F); // worn by wheels
        if (side > .4F && side < .455F) c = rgb(0xd8362c) * (.85F + .2F * noise(h.p * 20.F, 13));
        l.color = c, l.shine = .25F;
    }),
              timber = s.add([](const Hit &h, Look &l) {
                  l.color = rgb(0xf1ede2) * (.88F + .14F * noise(h.p * 14.F, 14));
              }),
              red = s.add(gloss(rgb(0xd8362c), .05F, .6F)),
              gold = s.add(metal(rgb(0xe0b04a), .2F, .25F)),
              white_ = s.add(gloss(rgb(0xf0ede4), .04F, .5F)),
              dark = s.add(plain(rgb(0x3a3a42), .12F)),
              blue = s.add(gloss(rgb(0x2f6fc0), .05F, .6F)),
              yellow = s.add(gloss(rgb(0xf0b828), .05F, .6F)),
              bulb = s.add(glowing(V{1.F, .82F, .45F}, 1.8F));
    pave(m, road, planks_, {.thick = .045F});
    for (const auto &wall : t.walls) {
        const Line3 line = beside(wall, .035F);
        sweep(m.use(timber), line, {{-.03F, -.09F}, {-.03F, .03F}, {.03F, .03F}, {.03F, -.09F}},
              false, true);
        Line3 rail = line;
        for (auto &p : rail.points) p.z += .125F;
        m.use(red).tube(rail.points, std::vector<float>(rail.points.size(), .013F), 7);
        every(line, .28F, [&](const Frame &f, int i) {
            m.use(timber).box(f, {-.011F, -.011F, .02F}, {.011F, .011F, .125F});
            if (i % 3 == 0) m.use(bulb).ball(f.moved({0, 0, .15F}), .017F, 7);
        });
    }
    const auto free_below = [&](P2 p, float z) {
        const float want = z - .65F;
        const auto n = path.nearest(p, 3.F, &want);
        return !(n.distance < n.width / 2 + .1F && path.at(n.s).p.z < z - .3F);
    };
    std::array<Line3, 4> stringers;
    const auto close_strings = [&] {
        for (auto &one : stringers) {
            if (one.points.size() > 1)
                for (std::size_t i = 1; i < one.points.size(); ++i)
                    m.use(timber).beam(one.points[i - 1], one.points[i], .02F, .028F);
            one.points.clear();
        }
    };
    for (float a = 0; a < whole; a += .43F) { // the frames that carry it
        const auto p = path.at(a);
        const float top = p.p.z - .06F, half = p.width / 2;
        const auto at = [&](float side, float z) {
            const float x = side * (half + .13F * (1 - z / top));
            return V{p.beside(x).x, p.beside(x).y, z};
        };
        if (!free_below(flat(at(-1, 0)), p.p.z) || !free_below(flat(at(1, 0)), p.p.z) ||
            !free_below(flat(p.p), p.p.z)) {
            close_strings();
            continue;
        }
        m.use(timber);
        for (const float side : {-1.F, 1.F}) m.beam(at(side, 0), at(side, top), .036F, .036F);
        m.beam(at(-1, top - .02F), at(1, top - .02F), .03F, .04F),
            m.beam(at(-1, top * .5F), at(1, top * .5F), .022F, .028F);
        m.beam(at(-1, .04F), at(1, top * .5F), .018F, .022F),
            m.beam(at(1, .04F), at(-1, top * .5F), .018F, .022F),
            m.beam(at(-1, top * .5F), at(1, top - .04F), .018F, .022F),
            m.beam(at(1, top * .5F), at(-1, top - .04F), .018F, .022F);
        stringers[0].points.push_back(at(-1, top * .5F)),
            stringers[1].points.push_back(at(1, top * .5F)),
            stringers[2].points.push_back(at(-1, .05F)), stringers[3].points.push_back(at(1, .05F));
    }
    close_strings();

    // ---- the rides
    std::vector<std::pair<P2, float>> kept;
    const auto keep = [&](P2 p, float size) { kept.push_back({p, size}); };
    const Folk people = folk(w);
    const std::array<V, 6> gay{rgb(0xe0402e), rgb(0x2f80d0), rgb(0xf2bc2a),
                               rgb(0x35a860), rgb(0xe8609a), rgb(0x8a50c0)};
    std::vector<int> colors;
    for (const V &c : gay) colors.push_back(s.add(gloss(c, .05F, .6F)));
    const V cream = rgb(0xf4efe2);
    const auto flag_on = [&](V p, int c) {
        m.use(dark).cylinder(place(p), .008F, .2F, 6),
            m.use(c).flat({p + V{0, 0, .2F}, p + V{0, 0, .12F}, p + lift(uv(.15F, .02F), .16F)}),
            m.flat({p + lift(uv(.15F, .02F), .16F), p + V{0, 0, .12F}, p + V{0, 0, .2F}});
    };
    { // the big wheel
        const P2 c = uv(0, 4.75F);
        keep(c, 1.5F);
        const Frame f{lift(c, 1.28F), lift(uv(1, 0)), {0, 0, 1}, lift(uv(0, -1))};
        constexpr float R = 1.08F;
        for (const float y : {-.13F, .13F}) {
            for (const float radius : {R, R * .86F}) {
                std::vector<V> rim;
                for (int i = 0; i < 60; ++i) {
                    const P2 d = polar(static_cast<float>(i) * 2 * pi / 60, radius);
                    rim.push_back(f.at({d.x, d.y, y}));
                }
                m.use(radius > 1 ? red : white_).tube(rim, .016F, 7, true);
            }
            for (int i = 0; i < 16; ++i) {
                const P2 d = polar(static_cast<float>(i) * pi / 8, R),
                         e = polar(static_cast<float>(i) * pi / 8 + pi / 16, R * .86F);
                m.use(white_).rod(f.at({0, 0, y}), f.at({d.x, d.y, y}), .009F, 6),
                    m.rod(f.at({d.x, d.y, y}), f.at({e.x, e.y, y}), .006F, 5),
                    m.use(bulb).ball(place(f.at({d.x, d.y, y * 1.2F})), .022F, 8);
            }
            for (const float x : {-.62F, .62F})
                m.use(blue).rod(f.at({x, -1.28F, y * 2.1F}), f.at({0, 0, y * 1.5F}), .036F, 10);
        }
        m.use(gold).rod(f.at({0, 0, -.26F}), f.at({0, 0, .26F}), .06F, 14);
        for (int i = 0; i < 16; ++i) {
            const P2 d = polar(static_cast<float>(i) * pi / 8, R);
            const Frame g = place(f.at({d.x, d.y, 0}) - V{0, 0, .17F}, uv_yaw);
            m.use(colors[static_cast<std::size_t>(i % 6)])
                .lathe(g, {{.0F, -.02F}, {.07F, 0}, {.09F, .07F}, {.08F, .075F}, {.06F, .01F}}, 14),
                m.lathe(g, {{.1F, .15F}, {0, .2F}}, 12),
                m.use(dark).rod(g.at({0, 0, .02F}), g.at({0, 0, .17F}), .005F, 5);
        }
        m.use(white_).box(place(lift(c), uv_yaw), {-.8F, -.4F, 0}, {.8F, .4F, .06F});
    }
    const auto tent = [&](P2 c, float R, float high, std::size_t color) {
        keep(c, R);
        const Frame f = place(lift(c));
        const int cloth = s.add(striped(c, gay[color], cream, 16));
        m.use(cloth).lathe(f,
                           {{R * .94F, 0},
                            {R * .94F, high * .45F},
                            {R * 1.04F, high * .43F},
                            {R * 1.04F, high * .5F},
                            {R * .5F, high * .72F},
                            {R * .08F, high},
                            {0, high}},
                           40),
            flag_on(lift(c, high), colors[(color + 1) % 6]);
        for (int i = 0; i < 16; ++i) {
            const P2 d = polar(static_cast<float>(i) * pi / 8, R * 1.05F);
            m.use(bulb).ball(place(f.at({d.x, d.y, high * .42F})), .02F, 7);
        }
    };
    tent(uv(-6.6F, 6.6F), 1.35F, 1.25F, 0), tent(uv(6.7F, 6.5F), 1.15F, 1.1F, 1),
        tent(uv(-11.4F, 5.9F), .8F, .85F, 2), tent(uv(11.6F, 5.7F), .85F, .9F, 4),
        tent(uv(9.4F, -7.F), .7F, .75F, 3), tent(uv(-12.F, -6.4F), .75F, .8F, 5);
    { // the carousel inside the bend
        const P2 c = uv(-6.4F, -.55F);
        keep(c, 1.1F);
        const Frame f = place(lift(c));
        m.use(red).cylinder(f, .86F, .07F, 44),
            m.use(gold).cylinder(f.moved({0, 0, .07F}), .84F, .012F, 44),
            m.use(white_).cylinder(f, .2F, .62F, 16),
            m.use(s.add(striped(c, gay[3], cream, 8))).cylinder(f, .22F, .6F, 24);
        for (int i = 0; i < 12; ++i) {
            const float a = static_cast<float>(i) * pi / 6;
            const P2 d = polar(a, i % 2 ? .52F : .7F);
            const Frame g = place(
                f.at({d.x, d.y, .2F + .05F * std::sin(static_cast<float>(i) * 2.2F)}), a + pi / 2);
            m.use(gold).rod(V{g.o.x, g.o.y, .08F}, V{g.o.x, g.o.y, .62F}, .008F, 6);
            m.use(colors[static_cast<std::size_t>(i % 6)])
                .ball(g.sized(V{1.7F, .8F, .9F}), .05F, 12),
                m.rod(g.at({.06F, 0, .02F}), g.at({.11F, 0, .1F}), .02F, 8),
                m.rod(g.at({.1F, 0, .1F}), g.at({.15F, 0, .08F}), .017F, 8);
            for (const float x : {-.055F, .055F})
                for (const float y : {-.02F, .02F})
                    m.rod(g.at({x, y, -.02F}), g.at({x * 1.5F, y, -.1F}), .009F, 5);
            const P2 e = polar(a, .82F);
            m.use(bulb).ball(place(f.at({e.x, e.y, .585F})), .02F, 7);
        }
        m.use(s.add(striped(c, gay[0], cream, 12)))
            .lathe(f,
                   {{.84F, .56F}, {.9F, .56F}, {.9F, .64F}, {.45F, .78F}, {.1F, .92F}, {0, .93F}},
                   44),
            m.use(gold).ball(f.moved({0, 0, .96F}), .04F, 10);
    }
    { // the helter-skelter on the left
        const P2 c = uv(-13.35F, .6F);
        keep(c, .75F);
        const Frame f = place(lift(c));
        const int stripe_ = s.add([](const Hit &h, Look &l) {
            l.color = (fract(h.p.z * 2.6F) < .5F ? rgb(0xe0402e) : rgb(0xf4efe2)) *
                      (.9F + .12F * noise(h.p * 20.F, 31)),
            l.shine = .4F;
        });
        m.use(stripe_).lathe(
            f, {{.42F, 0}, {.26F, 1.5F}, {.34F, 1.52F}, {.34F, 1.6F}, {.24F, 1.6F}, {.24F, 1.85F}},
            32),
            m.use(blue).lathe(f, {{.36F, 1.85F}, {.12F, 2.1F}, {0, 2.3F}}, 28),
            flag_on(lift(c, 2.28F), yellow);
        Line3 slide;
        for (int i = 0; i <= 110; ++i) {
            const float x = static_cast<float>(i) / 110;
            const P2 d = polar(-x * 6.5F * pi + 1.F, mix(.42F, .62F, x));
            slide.points.push_back(f.at({d.x, d.y, mix(1.5F, .05F, x)}));
        }
        sweep(m.use(yellow), slide,
              {{-.08F, .05F},
               {-.075F, 0},
               {.075F, 0},
               {.08F, .05F},
               {.09F, .05F},
               {.085F, -.015F},
               {-.085F, -.015F},
               {-.09F, .05F}},
              false, true);
    }
    { // the chair swing on the right
        const P2 c = uv(13.3F, .5F);
        keep(c, 1.1F);
        const Frame f = place(lift(c));
        m.use(s.add(striped(c, gay[1], cream, 8)))
            .lathe(f,
                   {{.3F, 0},
                    {.3F, .3F},
                    {.12F, .4F},
                    {.09F, 1.45F},
                    {.5F, 1.62F},
                    {.52F, 1.72F},
                    {.1F, 1.86F},
                    {0, 1.95F}},
                   32),
            flag_on(lift(c, 1.93F), red);
        for (int i = 0; i < 14; ++i) {
            const float a = static_cast<float>(i) * pi / 7;
            const P2 d = polar(a, .5F), e = polar(a + .12F, .98F);
            const V p = f.at({d.x, d.y, 1.62F}), q = f.at({e.x, e.y, .82F});
            m.use(dark).rod(p, q + V{0, 0, .1F}, .004F, 4),
                m.use(colors[static_cast<std::size_t>(i % 6)])
                    .box(place(q, a), {-.03F, -.035F, 0}, {.03F, .035F, .012F}),
                m.box(place(q, a), {.02F, -.035F, 0}, {.03F, .035F, .08F});
            person(m, place(q + V{0, 0, -.03F}, a + pi / 2), people, r, i % 2 == 0);
            m.use(bulb).ball(place(f.at({d.x * 1.05F, d.y * 1.05F, 1.67F})), .02F, 7);
        }
    }
    { // swans on the pond
        for (const auto &[u, v, a] : {std::tuple{5.6F, -.6F, .4F}, std::tuple{6.9F, .1F, 2.6F},
                                      std::tuple{7.8F, -.7F, 1.1F}, std::tuple{6.5F, -1.1F, 5.F}}) {
            const Frame f = place(lift(uv(u, v), -.06F), uv_yaw + a);
            m.use(white_).ball(f.moved({0, 0, .05F}).sized(V{1.8F, 1.F, .75F}), .09F, 16);
            std::vector<V> neck;
            for (int i = 0; i <= 10; ++i) {
                const float x = static_cast<float>(i) / 10;
                neck.push_back(f.at({.13F + .05F * std::sin(x * 5), 0, .08F + .2F * x}));
            }
            m.tube(neck, .02F, 8);
            m.ball(place(f.at({.1F, 0, .29F})), .03F, 10),
                m.use(yellow).rod(f.at({.12F, 0, .285F}), f.at({.17F, 0, .275F}), .012F, 6);
            person(m, f.moved({-.03F, 0, .07F}), people, r, false);
        }
        keep(uv(6.7F, -.35F), 2.F), keep(uv(5.3F, -.35F), 1.F), keep(uv(8.1F, -.35F), 1.F);
    }
    { // the platform beside the start and the gate of the park
        const Frame f = place(lift(uv(5.F, -4.98F)), uv_yaw);
        m.use(timber).box(f, {-1.6F, -.3F, .5F}, {1.6F, .3F, .56F});
        for (float x = -1.5F; x < 1.6F; x += .5F)
            for (const float y : {-.25F, .25F})
                m.box(f, {x - .02F, y - .02F, 0}, {x + .02F, y + .02F, .5F});
        for (float x = -1.45F; x < 1.5F; x += .13F)
            person(m, f.moved({x, r(-.2F, .15F), .56F}).turned(-pi / 2 + r(-.4F, .4F)), people, r,
                   r.chance(.5F));
        const Frame g = place(lift(uv(-3.2F, -7.25F)), uv_yaw);
        keep(flat(g.o), 1.3F);
        for (const float x : {-1.1F, 1.1F})
            m.use(s.add(striped(flat(g.at({x, 0, 0})), gay[0], cream, 6)))
                .cylinder(g.moved({x, 0, 0}), .11F, .85F, 18),
                m.use(gold).ball(g.moved({x, 0, .92F}), .09F, 14);
        m.use(blue).box(g, {-1.F, -.04F, .56F}, {1.F, .04F, .84F}),
            letters(m, facing(g.at({0, -.045F, .62F}), uv_yaw + pi / 2), "DIPPER PARK", .17F,
                    yellow);
        for (float x = -.95F; x < 1.F; x += .1F)
            m.use(bulb).ball(place(g.at({x, -.045F, .83F})), .013F, 6);
    }
    // Stalls, balloons, trees and a great many people.
    const auto clear = [&](P2 p, float need) {
        if (near_road(p) < need || pond(p) < .2F) return false;
        for (const auto &[q, size] : kept)
            if (length(p - q) < need + size) return false;
        return true;
    };
    scatter(
        r, 9000, {-16, -16}, {16, 16}, 1.15F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return outside(p) && std::abs(q.x) < 14.6F && std::abs(q.y) < 8.6F && clear(p, .34F) &&
                   walk(p) > .75F && walk(p) < 1.5F && park.room(p) > .5F;
        },
        [&](P2 p) {
            keep(p, .3F);
            const Frame f = place(lift(p), uv_yaw + r(-.08F, .08F));
            const std::size_t c = static_cast<std::size_t>(r.pick(6));
            m.use(white_).box(f, {-.3F, -.12F, 0}, {.3F, .2F, .16F}),
                m.use(colors[c]).box(f, {-.32F, -.15F, .16F}, {.32F, -.05F, .175F}),
                m.use(timber).box(f, {-.3F, .15F, .16F}, {.3F, .2F, .42F});
            for (const float x : {-.29F, .29F})
                m.use(timber).box(f, {x - .012F, -.14F, .16F}, {x + .012F, -.115F, .42F});
            const int awning = s.add([c = gay[c], x = f.x, o = f.o, cream](const Hit &h, Look &l) {
                l.color = (fract(dot(h.p - o, x) * 7) < .5F ? c : cream), l.through = l.color * .1F;
            });
            m.use(awning).prism(Frame{f.at({0, .24F, 0}), f.x, f.z, f.y * -1.F},
                                {{-.34F, .43F}, {.34F, .43F}, {.34F, .45F}, {-.34F, .45F}}, .2F);
            const V a = f.at({-.34F, .06F, .5F}), b = f.at({.34F, .06F, .5F}),
                    d = f.at({.34F, -.24F, .38F}), e = f.at({-.34F, -.24F, .38F});
            m.flat({e, d, b, a}), m.flat({a, b, d, e});
            static const std::array<const char *, 6> names{"POPCORN", "ICE",   "DUCKS",
                                                           "RINGS",   "CANDY", "LUCKY 7"};
            letters(m, facing(f.at({0, .145F, .25F}), uv_yaw + pi / 2), names[c], .09F, colors[c]);
            person(m, f.moved({.05F, .05F, .0F}).turned(-pi / 2), people, r, true);
        });
    const int bark_ = s.add(bark(rgb(0x6a4a34))),
              leaf = s.add(leaves(rgb(0x5f9c36), rgb(0x3f7a2c))),
              blossom = s.add(leaves(rgb(0x8fb83e), rgb(0x5f8f30)));
    scatter(
        r, 16000, {-17, -17}, {17, 17}, .8F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 15.4F && std::abs(q.y) < 10 && clear(p, .42F) && walk(p) > 1.F &&
                   park.room(p) > .45F && noise(p.x * .8F, p.y * .8F, 51) > .3F;
        },
        [&](P2 p) {
            keep(p, .1F);
            broadleaf(m, place(lift(p), r(0, 6)), bark_, r.chance(.7F) ? leaf : blossom,
                      std::min(park.room(p), r(.55F, .95F)), r);
        });
    scatter(
        r, 40000, {-16, -16}, {16, 16}, .15F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 14.8F && std::abs(q.y) < 9 && clear(p, .07F) && walk(p) < .55F &&
                   park.room(p) > .16F && r.chance(.62F);
        },
        [&](P2 p) {
            const Frame f = place(lift(p), r(0, 6.3F));
            person(m, f, people, r, r.chance(.12F));
            if (r.chance(.09F)) {
                const V hand = f.at({0, .05F, .1F});
                for (int i = 0; i < 4; ++i) {
                    const V q = hand + V{r(-.06F, .06F), r(-.06F, .06F), r(.2F, .3F)};
                    m.use(dark).rod(hand, q, .002F, 3),
                        m.use(colors[static_cast<std::size_t>(r.pick(6))])
                            .ball(place(q), .036F, 10);
                }
            }
        });
    // Flower beds below the frames, where the lawn would be empty.
    std::vector<int> petals;
    for (const V &c : gay) petals.push_back(s.add(plain(c, .1F)));
    const int blade = s.add(leaves(rgb(0x6fae40), rgb(0x4a8a30)));
    scatter(
        r, 5000, {-15, -15}, {15, 15}, .75F,
        [&](P2 p) { return clear(p, .2F) && walk(p) > .75F && !outside(p) && park.room(p) > .12F; },
        [&](P2 p) {
            const std::size_t c = static_cast<std::size_t>(r.pick(6));
            for (int i = 0; i < 26; ++i) {
                const P2 q = p + polar(r(0, 6.3F), .24F * std::sqrt(r(0, 1)));
                if (near_road(q) < .1F) continue;
                const float h = r(.04F, .08F);
                m.use(blade).rod(lift(q), lift(q, h), .005F, 4),
                    m.use(petals[c]).ball(place(lift(q, h)), .019F, 7);
            }
        });
    s.air = [](V p, V c) {
        return mix(c, V{.68F, .8F, .9F}, .26F * smooth(5.F, 11.F, to_uv(flat(p)).y));
    };
    start_gantry(w, {.post = red, .board = blue, .checks = checker(w), .lamp = dark});
    start_marks(w, white_, checker(w));
    paint_records(w);
}

const Register add{{25, "dipper", "Double Dipper", "Amusement park",
                    "Two wooden coasters race round the park in opposite waves. But are there two? "
                    "One lap brings you over both.",
                    3, "fifteen hills and dips, one road that goes round twice and swaps sides",
                    layout, dress}};

} // namespace
} // namespace studio
