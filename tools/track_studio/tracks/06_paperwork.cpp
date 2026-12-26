#include "../catalogue.hpp"

namespace studio {
namespace {

// A road of black tape across a desk. A ruler leads up to a dictionary, and
// from there it is a jump back down to the blotter.
constexpr float book_top = .5F;

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 4, t.extent = 14;
    auto &road = t.road("tape", Path::smooth({at_uv(-7, -6),
                                              at_uv(-2, -6.35F, 0, 1.1F),
                                              at_uv(3, -6.1F, 0, 1.1F),
                                              at_uv(7.6F, -6.3F),
                                              at_uv(10.4F, -4.9F),
                                              at_uv(10.7F, -2.F, 0, 1.05F),
                                              at_uv(9.1F, -.1F),
                                              at_uv(6.8F, -.7F),
                                              at_uv(5.4F, -2.7F),
                                              at_uv(3.F, -3.7F),
                                              at_uv(0, -3.3F),
                                              at_uv(-2.5F, -1.9F),
                                              at_uv(-3.9F, .3F),
                                              at_uv(-3.4F, 2.2F, 0),
                                              at_uv(-1.6F, 3.05F, .04F, .95F),
                                              at_uv(.2F, 3.3F, .28F, .95F),
                                              at_uv(2.0F, 3.4F, book_top, 1.F),
                                              at_uv(4.F, 3.4F, book_top, 1.1F),
                                              at_uv(5.1F, 3.4F, book_top + .02F, 1.1F),
                                              at_uv(6.F, 3.4F, book_top + .16F, 1.1F),
                                              at_uv(6.5F, 3.42F, .33F, 1.2F),
                                              at_uv(6.95F, 3.46F, .02F, 1.3F),
                                              at_uv(7.7F, 3.55F, 0, 1.3F),
                                              at_uv(9.4F, 3.9F, 0, 1.2F),
                                              at_uv(10.7F, 5.4F),
                                              at_uv(9.5F, 7.F),
                                              at_uv(7.F, 7.3F),
                                              at_uv(3.6F, 7.0F, 0, 1.1F),
                                              at_uv(0, 6.7F),
                                              at_uv(-3.8F, 7.0F),
                                              at_uv(-7.4F, 6.8F),
                                              at_uv(-10.1F, 5.4F),
                                              at_uv(-10.3F, 3.F),
                                              at_uv(-8.5F, 1.7F),
                                              at_uv(-7.0F, .4F),
                                              at_uv(-7.6F, -1.3F),
                                              at_uv(-9.6F, -2.1F),
                                              at_uv(-10.7F, -3.8F),
                                              at_uv(-9.4F, -5.5F)},
                                             true, .3F));
    const auto at = [&](float u, float v) { return road.path.where(uv(u, v)); };
    road.gap.set(at(6.05F, 3.4F), at(7.F, 3.47F), 1);
    road.open_left.set(at(6.9F, 3.5F), at(7.7F, 3.6F), 1),
        road.open_right.set(at(6.9F, 3.5F), at(7.7F, 3.6F), 1);
    t.start = at(-1.2F, -6.35F);
    t.checkpoints = {at(9.1F, -.1F), at(-3.9F, .3F), at(9.4F, 3.9F), at(-3.8F, 7.F), at(-7.F, .4F)};
    t.no_lines = {{at(-2.6F, 2.7F), at(7.9F, 3.6F), 0, 0}};
    t.boosters(road, at(6.2F, 7.25F), 0, 3);
    t.fall = [](P2) { return -.12F; };
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    sun(s, 36, 50, {2.55F, 2.3F, 1.95F}, rgb(0x8fa9c6), rgb(0xd8d2c4), .06F);
    s.saturation = 1.0F;
    const Road &road = t.route();
    const auto at = [&](float u, float v) { return road.path.where(uv(u, v)); };

    Land desk(t, [](P2) { return 0.F; }, 0, .01F);
    desk.skip("tape", at(-2.6F, 2.7F), at(7.6F, 3.5F));

    // The desk: long walnut boards under varnish, with rings from mugs.
    const int wood = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const float board = std::floor(q.y / 2.6F),
                    along = q.x + hash(static_cast<int>(board), 3) * 9;
        const float grain = fbm(along * .35F, q.y * 7.F + board * 5, 4, 21),
                    fine = fbm(along * 2.F, q.y * 46.F, 3, 22);
        V c = mix(rgb(0x6d4526), rgb(0x9a6a3e), clamp01(grain * 1.3F - .15F)) * (.72F + .5F * fine);
        const float ring = std::sin((grain * 5.F + q.y * 1.1F) * 11.F);
        c = c * (.93F + .07F * ring) * (.9F + .2F * hash(static_cast<int>(board), 8));
        c = c * mix(1.F, .35F, smooth(.012F, .003F, to_line(q.y, 2.6F)));
        for (const auto [u, v, radius] : {std::array{-.7F, .9F, .62F}, std::array{2.6F, -8.1F, .6F},
                                          std::array{-6.1F, 4.3F, .58F}}) {
            const float d = std::abs(std::hypot(q.x - u, q.y - v) - radius);
            c = c *
                mix(1.F, .55F, smooth(.05F, .01F, d) * (.4F + .6F * noise(q.x * 5, q.y * 5, 4)));
        }
        l.color = c, l.mirror = .06F, l.rough = .12F, l.shine = .35F, l.shine_size = 30;
    });
    m.use(wood), m.flat({{-30, -30, 0}, {30, -30, 0}, {30, 30, 0}, {-30, 30, 0}});

    const auto sheet = [&](P2 at_, float yaw, P2 half, int material, float z) {
        const Frame f = place(at_, z, uv_yaw + yaw);
        const std::array<V, 4> c{f.at({-half.x, -half.y, 0}), f.at({half.x, -half.y, 0}),
                                 f.at({half.x, half.y, 0}), f.at({-half.x, half.y, 0})};
        const std::array<V, 4> x{V{-half.x, -half.y, 0}, V{half.x, -half.y, 0},
                                 V{half.x, half.y, 0}, V{-half.x, half.y, 0}};
        m.use(material), m.flat(c, x);
    };
    const int mat = s.add([](const Hit &h, Look &l) { // cutting mat
        const float d = std::min(to_line(h.t.x, .5F), to_line(h.t.y, .5F)),
                    dd = std::min(to_line(h.t.x, .1F), to_line(h.t.y, .1F));
        l.color = rgb(0x1f6a55) * (.85F + .25F * fbm(h.t.x * 3, h.t.y * 3, 3, 5));
        if (std::abs(h.t.x) < 3.5F && std::abs(h.t.y) < 2.5F)
            l.color = mix(l.color, rgb(0xcfe3b4),
                          .75F * smooth(.012F, .005F, d) + .16F * smooth(.007F, .002F, dd));
        l.shine = .1F;
    });
    sheet(uv(-7.6F, -.9F), .06F, {3.8F, 2.8F}, mat, .002F);
    sheet(uv(8.F, -3.F), -.1F, {2.9F, 2.3F}, mat, .002F);
    const int lined = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0xd6d0bc) * (.93F + .07F * fbm(h.t.x * 4, h.t.y * 4, 3, 8));
        l.color = mix(l.color, rgb(0x7f9fd0), .7F * smooth(.012F, .004F, to_line(h.t.y, .19F)));
        l.color = mix(l.color, rgb(0xd06a6a), .8F * smooth(.014F, .005F, std::abs(h.t.x + 1.05F)));
    });
    const int squared = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0xd3d3c8) * (.94F + .06F * fbm(h.t.x * 4, h.t.y * 4, 3, 9));
        l.color =
            mix(l.color, rgb(0x9fc4cf),
                .7F * smooth(.01F, .003F, std::min(to_line(h.t.x, .14F), to_line(h.t.y, .14F))));
    });
    const int writing = s.add([](const Hit &h, Look &l) { // a printed page
        l.color = rgb(0xd4cfc0);
        const float line = std::floor(h.t.y / .11F), in = fract(h.t.y / .11F);
        const float word = noise(h.t.x * 9.F, line * 7.F, 12),
                    end = .85F - .7F * (hash(static_cast<int>(line), 5) < .22F ? 1.F : 0.F);
        if (std::abs(h.t.y) < 1.45F && h.t.x > -1.F && h.t.x < end && in > .3F && in < .68F &&
            word > .34F)
            l.color = mix(l.color, rgb(0x2b2b30), .55F + .3F * noise(h.t.x * 40, h.t.y * 60, 2));
    });
    sheet(uv(1.4F, -1.F), .25F, {1.5F, 2.F}, lined, .003F),
        sheet(uv(2.4F, -.6F), -.12F, {1.5F, 2.F}, writing, .005F);
    sheet(uv(-4.6F, 4.7F), -.2F, {2.F, 1.45F}, squared, .003F),
        sheet(uv(-6.8F, 4.F), .3F, {1.45F, 2.F}, writing, .005F);
    sheet(uv(8.6F, 5.4F), .5F, {1.2F, 1.6F}, lined, .003F),
        sheet(uv(-11.5F, -8.4F), -.35F, {1.8F, 2.4F}, squared, .003F);
    sheet(uv(6.F, -9.F), .15F, {1.7F, 2.2F}, writing, .003F),
        sheet(uv(12.6F, .6F), -.3F, {1.7F, 2.2F}, writing, .004F),
        sheet(uv(3.6F, 9.6F), .1F, {2.F, 1.5F}, lined, .003F);

    // The road itself.
    Asphalt tape;
    tape.color = rgb(0x3f4147), tape.patches = .1F, tape.cracks = 0, tape.grain = .35F,
    tape.shine = .3F;
    tape.marks.paint = rgb(0xf2efe2), tape.marks.centre_paint = rgb(0xf0c53a),
    tape.marks.wear = .12F, tape.marks.edge = .035F, tape.marks.edge_in = .05F,
    tape.marks.centre = .024F;
    const int tar = s.add(asphalt(tape));
    pave(m, road, tar, {.lift = .006F});

    // Ruler ramp, dictionary and the wedge at its end.
    const int ruler = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0xe3bd6c) * (.85F + .3F * fbm(h.t.x * 2, h.t.y * 24, 3, 6));
        const float edge = std::abs(h.t.y), tick = to_line(h.t.x, .08F), big = to_line(h.t.x, .8F),
                    half = to_line(h.t.x, .4F);
        const float reach = big < .01F ? .2F : half < .01F ? .15F : .09F;
        if (h.n.z > .5F && edge > .62F - reach && tick < .008F) l.color = rgb(0x3a2a1a);
        l.shine = .4F, l.shine_size = 40;
    });
    {
        const V low = lift(uv(-2.3F, 2.95F), .0F), high = lift(uv(2.15F, 3.42F), book_top + .015F);
        const V way = unit(high - low);
        const Frame f = place((low + high) * .5F, std::atan2(way.y, way.x))
                            .pitched(std::asin(way.z))
                            .moved({0, 0, -.045F});
        m.use(ruler), m.block(f, {length(high - low) + .3F, 1.3F, .045F}, .008F);
    }
    const auto book = [&](const Frame &f, V size, V cover, const std::string &title,
                          V ink_) { // x along the spine
        const int cloth = s.add([cover](const Hit &h, Look &l) {
            l.color = cover * (.85F + .25F * noise(h.t.x * 60, h.t.y * 60, 3)), l.shine = .15F;
        });
        const int pages = s.add([](const Hit &h, Look &l) {
            l.color =
                rgb(0xeee5cd) * (.8F + .25F * hash(static_cast<int>(std::floor(h.t.z / .009F))));
        });
        const int gold = s.add(gloss(ink_, .1F));
        m.use(cloth), m.box(f, {-size.x / 2, -size.y / 2, 0}, {size.x / 2, size.y / 2, .035F}),
            m.box(f, {-size.x / 2, -size.y / 2, size.z - .035F}, {size.x / 2, size.y / 2, size.z});
        m.box(f, {-size.x / 2, -size.y / 2, 0}, {size.x / 2, -size.y / 2 + .05F, size.z});
        m.use(pages), m.box(f, {-size.x / 2 + .06F, -size.y / 2 + .05F, .035F},
                            {size.x / 2 - .06F, size.y / 2 - .06F, size.z - .035F});
        const Frame spine{f.at({0, -size.y / 2 - .001F, size.z * .5F - size.z * .22F}), f.x, f.z,
                          -f.y};
        letters(m, spine, title, std::min(size.z * .44F, size.x * .84F / text_width(title, 1)),
                gold);
        m.box({f.at({0, -size.y / 2 - .002F, 0}), f.x, f.y, f.z}, {-size.x * .44F, 0, size.z * .1F},
              {size.x * .44F, .004F, size.z * .14F});
        m.box({f.at({0, -size.y / 2 - .002F, 0}), f.x, f.y, f.z},
              {-size.x * .44F, 0, size.z * .86F}, {size.x * .44F, .004F, size.z * .9F});
    };
    book(place(uv(3.9F, 3.42F), 0, uv_yaw), {4.3F, 2.5F, book_top}, rgb(0x8d2430),
         "DICTIONARY OF SHORTCUTS", rgb(0xe9c777));
    const int rubber = s.add(plain(rgb(0xe8e4dc), .1F)), sleeve = s.add([](const Hit &h, Look &l) {
        l.color = std::abs(h.t.y) > .28F ? rgb(0xe9e7e0)
                  : h.t.x > 0            ? rgb(0x2556a4)
                                         : rgb(0xd8352c);
    });
    {
        const Frame f = place(uv(5.52F, 3.4F), book_top, uv_yaw);
        m.use(rubber);
        const std::array<P2, 3> side{P2{-.55F, 0}, P2{.55F, 0}, P2{.55F, .155F}};
        m.prism({f.at({0, .56F, 0}), f.x, f.z, -f.y}, side, 1.12F);
    }

    // Pencils, erasers and rulers along straight parts, dominoes in the bends.
    const std::array<int, 6> paint{s.add(gloss(rgb(0xe7b32a))), s.add(gloss(rgb(0xc7352d))),
                                   s.add(gloss(rgb(0x2a6fb5))), s.add(gloss(rgb(0x2f8f52))),
                                   s.add(gloss(rgb(0x7a4aa0))), s.add(gloss(rgb(0xe8772c)))};
    const int bare = s.add(plain(rgb(0xd9ac74))), lead = s.add(gloss(rgb(0x2b2b2e))),
              tin = s.add(metal(rgb(0xb9bcc0), .3F)), pink = s.add(plain(rgb(0xe08d8d)));
    const auto pencil = [&](const Frame &f, float length_, int color,
                            float radius = .055F) { // lies along x
        const Frame g =
            Frame{f.at({-length_ / 2, 0, radius * .9F}), f.y, f.z, f.x}; // z along the pencil
        m.use(pink), m.cylinder(g, radius * .85F, .1F, 12);
        m.use(tin), m.cylinder(g.moved({0, 0, .08F}), radius * .95F, .1F, 12);
        m.use(color), m.prism(g.moved({0, 0, .18F}), regular(6, radius), length_ - .42F);
        m.use(bare),
            m.cylinder(g.moved({0, 0, length_ - .24F}), radius * .95F, .18F, 12, radius * .3F);
        m.use(lead), m.cylinder(g.moved({0, 0, length_ - .06F}), radius * .3F, .06F, 8, 0.004F);
    };
    const int domino = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0xf0e8d2), l.shine = .5F;
        if (std::abs(h.t.z - .11F) < .005F && std::abs(h.t.y) < .045F) l.color = rgb(0x4a3a2a);
        for (const float z : {.055F, .165F})
            for (const P2 p : {P2{-.027F, -.027F}, P2{.027F, .027F}, P2{0, 0}, P2{-.027F, .027F},
                               P2{.027F, -.027F}})
                if (std::hypot(h.t.y - p.x, h.t.z - z - p.y) < .011F) l.color = rgb(0x1c1c20);
    });
    for (const auto &wall : t.walls) {
        line_up(
            beside(wall, .085F, .0F), 1.32F, .05F,
            [&](const Frame &f, float length_) {
                const float dice = r();
                if (dice < .72F) {
                    pencil(f, length_ - .04F, paint[static_cast<std::size_t>(r.pick(6))]);
                } else if (dice < .88F) {
                    m.use(ruler),
                        m.box(f, {-length_ / 2 + .02F, -.02F, 0}, {length_ / 2 - .02F, .02F, .13F});
                } else {
                    for (int i = 0; i < 2; ++i)
                        m.use(sleeve),
                            m.block(
                                f.moved({(static_cast<float>(i) - .5F) * length_ * .5F, .01F, 0})
                                    .turned(r(-.05F, .05F)),
                                {length_ * .46F, .13F, .11F}, .015F);
                }
            },
            .15F,
            [&](const Frame &f, int) {
                m.use(domino), m.block(f.turned(r(-.08F, .08F)), {.045F, .115F, .22F}, .008F);
            });
    }

    // Things that lie about. Low ones may stand in front of a road.
    const auto fits = [&](P2 p, float room, float gap) {
        return desk.gap(p) > gap && desk.room(p) > room;
    };
    const int steel = s.add(metal(rgb(0xc4c8cc), .35F, .08F));
    const auto clip = [&](const Frame &f, int material) {
        std::vector<V> p;
        const auto arc = [&](float x, float y, float radius, float a, float b) {
            for (int i = 0; i <= 8; ++i)
                p.push_back(
                    f.at({x + radius * std::cos(mix(a, b, static_cast<float>(i) / 8)),
                          y + radius * std::sin(mix(a, b, static_cast<float>(i) / 8)), .012F}));
        };
        p.push_back(f.at({-.08F, .055F, .012F})), arc(.13F, 0, .055F, pi / 2, -pi / 2),
            arc(-.14F, .012F, .067F, -pi / 2, -3 * pi / 2),
            arc(.09F, .038F, .041F, pi / 2, -pi / 2), p.push_back(f.at({-.06F, -.003F, .012F}));
        m.use(material), m.tube(p, .011F, 6);
    };
    scatter(
        r, 500, uv(-13, -10), uv(13, 11), .35F,
        [&](P2 p) { return fits(p, .05F, .3F) && noise(p.x * .8F, p.y * .8F, 41) > .57F; },
        [&](P2 p) {
            clip(place(p, .004F, r(0, 6.2F)),
                 r.chance(.6F) ? steel : paint[static_cast<std::size_t>(r.pick(6))]);
        });
    const auto pin = [&](const Frame &f, int color) {
        m.use(color), m.lathe(f,
                              {{0, 0},
                               {.055F, 0},
                               {.055F, .02F},
                               {.028F, .035F},
                               {.024F, .1F},
                               {.045F, .125F},
                               {.045F, .145F},
                               {0, .15F}},
                              16);
    };
    scatter(
        r, 160, uv(-12, -9), uv(12, 9), .6F, [&](P2 p) { return fits(p, .18F, .3F); },
        [&](P2 p) { pin(place(p, .004F), paint[static_cast<std::size_t>(r.pick(6))]); });
    const int crumple = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0xf1eee4) * (.8F + .25F * noise(h.p * 9.F, 3));
    });
    const auto ball = [&](P2 p, float size) {
        const auto seed = static_cast<std::uint32_t>(r.pick(9999));
        m.use(crumple), m.blob(place(p, size * .85F, r(0, 6)), size, 26, [size, seed](V d) {
            return size * (.42F * std::abs(noise(d * 2.6F + V{9, 9, 9}, seed) - .5F) +
                           .3F * std::abs(noise(d * 6.F + V{9, 9, 9}, seed + 5) - .5F));
        });
    };
    for (const P2 p : {uv(-5.6F, 2.6F), uv(12.4F, 6.6F), uv(-12.6F, 1.F), uv(.6F, -8.6F),
                       uv(-1.3F, 4.9F), uv(12.8F, -6.F)})
        if (fits(p, .2F, .3F)) ball(p, r(.24F, .36F));

    // Sticky notes with a hand-drawn arrow or a word.
    const auto note = [&](P2 p, float yaw, V color, const std::string &text) {
        const int paper = s.add([color](const Hit &h, Look &l) {
            l.color = color * (.9F + .1F * noise(h.t.x * 20, h.t.y * 20, 1));
        });
        const Frame f = place(p, .008F, uv_yaw + yaw);
        m.use(paper), m.sheet({0, 0}, {.01F, .01F}, 1, 1, [](float, float) { return -1.F; });
        for (int i = 0; i < 6; ++i) {
            const float y0 = -.55F + static_cast<float>(i) * 1.1F / 6, y1 = y0 + 1.1F / 6;
            const auto curl = [](float y) { return y > 0 ? 0.F : .12F * y * y / .3F; };
            m.flat({f.at({-.55F, y0, curl(y0)}), f.at({.55F, y0, curl(y0)}),
                    f.at({.55F, y1, curl(y1)}), f.at({-.55F, y1, curl(y1)})});
        }
        if (!text.empty())
            letters(m, f.moved({0, .05F, .002F}), text,
                    .8F / std::max(2.4F, static_cast<float>(text.size()) * .75F) * .95F, lead);
    };
    note(uv(-11.9F, 7.8F), .15F, rgb(0xf7e463), "TURN^"),
        note(uv(12.5F, 3.2F), -.2F, rgb(0xff9fb8), "WEEE!"),
        note(uv(-4.6F, -7.9F), .1F, rgb(0xa6e37c), "GO!"),
        note(uv(9.8F, -8.2F), -.12F, rgb(0xf7e463), "BRAKE?"),
        note(uv(5.9F, 5.3F), .2F, rgb(0x8fd3f2), "FLY"),
        note(uv(-12.8F, -5.6F), -.1F, rgb(0xff9fb8), "TAX");

    // Tape roll inside the first bend, stapler, calculator and sharpener.
    const int card = s.add(plain(rgb(0xb98f5d))), film = s.add([](const Hit &, Look &l) {
        l.color = rgb(0xd9c98f), l.mirror = .12F, l.shine = .8F;
    });
    const Frame roll = place(uv(8.4F, -3.2F), 0, .3F);
    m.use(film),
        m.lathe(roll,
                {{.62F, 0}, {1.02F, 0}, {1.03F, .02F}, {1.03F, .38F}, {1.02F, .4F}, {.62F, .4F}},
                48);
    m.use(card), m.lathe(roll, {{.62F, .42F}, {.55F, .42F}, {.55F, 0}, {.62F, 0}}, 48);
    const int grey = s.add(gloss(rgb(0x3a3d44), .05F)), key = s.add(gloss(rgb(0xe8e6df), .02F)),
              lcd = s.add([](const Hit &h, Look &l) {
                  l.color = rgb(0x9fb39a) * .8F, l.mirror = .08F;
                  (void)h;
              });
    const Frame calc = place(uv(-1.2F, .75F), .004F, uv_yaw + .18F);
    m.use(grey), m.block(calc, {1.35F, 1.7F, .14F}, .03F);
    m.use(lcd), m.box(calc, {-.55F, .42F, .14F}, {.55F, .72F, .143F}),
        letters(m, calc.moved({.5F, .47F, .143F}), "3.14159", .18F, lead, 1);
    for (int y = 0; y < 5; ++y)
        for (int x = 0; x < 4; ++x) {
            const Frame k = calc.moved({-.43F + static_cast<float>(x) * .285F,
                                        -.68F + static_cast<float>(y) * .215F, .14F});
            m.use(x == 3 ? paint[5] : key), m.block(k, {.22F, .15F, .045F}, .015F);
            const std::string sign = x == 3   ? std::string(1, "=+-/*"[y])
                                     : y == 0 ? std::string(1, "0.%"[x])
                                     : y < 4  ? std::to_string((y - 1) * 3 + x + 1)
                                              : std::string(1, "C()"[x]);
            letters(m, k.moved({0, -.045F, .046F}), sign, .09F, lead);
        }
    const Frame stapler = place(uv(-6.2F, 5.2F), .004F, uv_yaw + .5F);
    m.use(lead), m.block(stapler, {1.5F, .3F, .07F}, .02F);
    m.use(paint[1]),
        m.block(stapler.moved({.05F, 0, .15F}).pitched(-.09F), {1.42F, .24F, .14F}, .05F);
    m.use(steel),
        m.box(stapler.moved({.05F, 0, .1F}).pitched(-.09F), {-.7F, -.08F, 0}, {.7F, .08F, .05F});

    // The keyboard at the front edge and a laptop with mug and lamp at the back.
    const Frame board = place(uv(-3.2F, -9.2F), 0, uv_yaw - .03F);
    m.use(grey), m.block(board, {8.2F, 2.7F, .12F}, .03F);
    const std::array<std::string, 4> rows{"ZXCVBNM,.?", "ASDFGHJKL:", "QWERTYUIOP", "1234567890"};
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 14; ++x) {
            const float off = static_cast<float>(3 - y) * .12F - .1F;
            const Frame k = board.moved({-3.72F + static_cast<float>(x) * .56F + off * .6F,
                                         -.75F + static_cast<float>(y) * .58F, .12F});
            m.use(x == 0 || x > 11 ? paint[x == 0 && y == 3 ? 1 : 2] : key),
                m.block(k, {.48F, .48F, .1F}, .035F);
            if (x > 0 && x < 11)
                letters(m, k.moved({-.08F, -.02F, .101F}),
                        std::string(
                            1, rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x - 1)]),
                        .17F, lead);
        }
    const int screen = s.add([](const Hit &h, Look &l) {
        l.color = {.01F, .01F, .015F};
        const float line = std::floor(h.t.y / .13F), in = fract(h.t.y / .13F),
                    indent = std::floor(3 * hash(static_cast<int>(line), 1)) * .3F;
        const float x = h.t.x + 2.5F - indent;
        if (in > .25F && in < .7F && x > 0 && x < .6F + 2.6F * hash(static_cast<int>(line), 2) &&
            noise(x * 7, line * 5, 3) > .3F)
            l.glow = std::array{rgb(0x7fd7ff), rgb(0xffb86c), rgb(0x9dffa0),
                                rgb(0xe8e8f0)}[static_cast<std::size_t>(
                         hash(static_cast<int>(x * 2.2F), static_cast<int>(line)) * 3.99F)] *
                     .9F;
        else
            l.glow = rgb(0x1d2436) * .8F;
        l.mirror = .04F;
    });
    const Frame laptop = place(uv(-6.4F, 9.6F), 0, uv_yaw + .04F);
    m.use(steel), m.block(laptop, {5.8F, 1.6F, .12F}, .03F);
    const Frame lid = Frame{laptop.at({0, .75F, .1F}), laptop.x, laptop.y, laptop.z}.rolled(-.18F);
    m.use(steel), m.box(lid, {-2.9F, 0, 0}, {2.9F, .08F, 3.3F});
    const Frame face{lid.at({0, -.004F, 1.65F}), lid.x, lid.z, -lid.y};
    {
        const std::array<V, 4> c{face.at({-2.7F, -1.5F, 0}), face.at({2.7F, -1.5F, 0}),
                                 face.at({2.7F, 1.5F, 0}), face.at({-2.7F, 1.5F, 0})},
            x{V{-2.7F, -1.5F, 0}, V{2.7F, -1.5F, 0}, V{2.7F, 1.5F, 0}, V{-2.7F, 1.5F, 0}};
        m.use(screen), m.flat(c, x);
    }
    const int china = s.add(gloss(rgb(0x2f7f8c), .1F)), coffee = s.add(gloss(rgb(0x2a1409), .15F));
    const Frame mug = place(uv(1.8F, 9.3F), 0, uv_yaw + .4F);
    m.use(china), m.lathe(mug,
                          {{0, .02F},
                           {.68F, .02F},
                           {.72F, .08F},
                           {.74F, 1.6F},
                           {.7F, 1.63F},
                           {.66F, 1.6F},
                           {.64F, 1.3F},
                           {0, 1.3F}},
                          48);
    m.torus(Frame{mug.at({.78F, 0, .85F}), mug.x, mug.z, -mug.y}, .38F, .07F, 28, 12, -pi / 2,
            pi / 2);
    m.use(coffee), m.cylinder(mug.moved({0, 0, 1.36F}), .66F, .01F, 40);
    book(place(uv(7.9F, 9.9F), 0, uv_yaw - .1F), {4.2F, 1.9F, .42F}, rgb(0x24507a),
         "ATLAS OF SMALL ROADS", rgb(0xe8e2c8)),
        book(place(uv(8.1F, 9.9F), .42F, uv_yaw + .06F), {3.7F, 1.7F, .34F}, rgb(0x3f7a4a),
             "PHYSICS OF TOYS", rgb(0xf0d47a));
    book(place(uv(12.9F, -9.1F), 0, uv_yaw + .5F), {3.4F, 2.1F, .3F}, rgb(0x5a3b78),
         "LATE HOMEWORK", rgb(0xe9d9a0));
    for (int i = 0; i < 7; ++i)
        pencil(place(uv(r(-13, -10), r(8.2F, 10.4F)), .004F, r(0, 6.2F)), r(1.8F, 2.6F),
               paint[static_cast<std::size_t>(r.pick(6))], .07F);

    // The countdown hangs from a paper banner between two pencils stuck in erasers.
    const auto start = road.path.at(t.start);
    for (const float side : {-.76F, .76F}) {
        const Frame f = start.frame(side);
        m.use(sleeve), m.block(f, {.24F, .24F, .12F}, .02F);
        m.use(paint[side < 0 ? 0 : 1]), m.prism(f.moved({0, 0, .1F}), regular(6, .035F), .78F);
        m.use(bare), m.cylinder(f.moved({0, 0, .88F}), .033F, .09F, 10, .004F);
    }
    const int white = s.add(plain(rgb(0xf4f1e7), .05F));
    m.use(white), m.box(start.frame(), {-.012F, -.78F, .62F}, {.012F, .78F, .82F});
    letters(m,
            {start.beside(0, .655F) - lift(start.way) * .014F,
             lift(start.left()) * -1.F,
             {0, 0, 1},
             lift(start.way) * -1.F},
            "START", .13F, paint[1]);
    lamp_row(w, start.beside(.27F, .9F), lift(start.left()) * -.18F, lead);
    start_marks(w, white, checker(w));
    paint_records(w);
}

const Register add{{6, "paperwork", "Paperwork", "A desk after hours",
                    "Black tape between pencils and dominoes. A ruler climbs to the dictionary; "
                    "from its cover you fly back to the desk.",
                    2, "ramp and jump, dominoes, tight bends round office things", layout, dress}};

} // namespace

} // namespace studio
