#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// A record on a turntable. The road is its groove: a spiral from the outer rim
// to the paper label, three turns, each one tighter than the last.
constexpr float rim = 10.6F, inner = 2.5F, turns = 3.F, label = 3.2F;
constexpr float total = turns * 2 * pi;

float radius_at(float a) { return rim - (rim - inner) * a / total; }
// The groove in picture coordinates (u, v) at angle `a` from the start, which lies near the viewer.
P2 groove(float a) {
    const float r = radius_at(a), t = -pi / 2 + a;
    return {r * std::cos(t), r * std::sin(t)};
}

std::vector<Knot> spiral() {
    std::vector<Knot> d;
    for (float a = 0; a <= total; a += .08F / radius_at(a)) {
        const P2 p = groove(a);
        d.push_back(at_uv(p.x, p.y, 0, 1.15F - .2F * a / total, 0));
    }
    return d;
}

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 4, t.extent = 13, w.margin_y = 400;
    auto &road = t.road("groove", Path::points(spiral(), false));
    const auto at = [&](float a) {
        const P2 p = groove(a);
        return road.path.where(uv(p.x, p.y));
    };
    t.start = at(.5F);
    t.finish = at(total - .8F);
    t.checkpoints = {at(2 * pi), at(4 * pi), at(5.4F * pi)};
    t.boosters(road, at(.7F), 0, 3), t.boosters(road, at(2.2F), 0, 3);
    t.thing(road, Thing::oil, at(5.6F * pi), 0);
    t.fall = [](P2) { return -1.6F; };
}

// How loud the record is at a distance along its groove, 0..1.
float loud(float x) {
    return clamp01(.12F + .95F * std::pow(fbm(x * .35F, 2.F, 4, 5), 1.4F) *
                              (.45F + .75F * std::abs(std::sin(x * 1.9F))));
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    sun(s, 16, 44, {2.5F, 2.1F, 1.55F}, rgb(0x5a6a8c), rgb(0xb89a80), .03F);
    s.saturation = 1.08F, s.bloom = .2F, s.bloom_from = 1.F;
    constexpr float edge = 11.38F, platter = 12.05F;
    Land ground(t, [](P2) { return 0.F; }, .02F, .2F);
    const std::array<V, 6> ink{rgb(0xf2e2bc), rgb(0xf0a830), rgb(0xe8702a),
                               rgb(0xc83c28), rgb(0x2f8f86), rgb(0x5a3424)};

    // ---- the record: fine grooves, a bow of light across them, and the window it mirrors
    const int vinyl = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const float d = length(q), a = std::atan2(q.y, q.x);
        const float song =
            smooth(.02F, .05F,
                   std::abs(fract(d / 1.35F + .3F) - .5F) * 1.35F); // smooth gaps between the songs
        const float fine = .7F + .6F * noise(d * 95.F, 2) * song;
        V c = rgb(0x111217) * fine;
        const auto bow = [&](float at, float wide) {
            const float x = std::abs(std::remainder(a - at, pi));
            return std::exp(-x * x / (wide * wide));
        };
        const float shine = (bow(1.05F, .17F) + .55F * bow(2.5F, .1F)) *
                            (.55F + .75F * noise(d * 60.F, 3)) * (.35F + .65F * song);
        c = c + mix(V{.62F, .58F, .52F}, hsv(fract(d * .22F + a * .9F), .75F, .9F), .55F) *
                    (.42F * shine);
        const P2 pane{(q.x + 4.7F) * .5F + .1F * q.y, (q.y - 5.7F) * .36F}; // a window
        const float in = smooth(1.F, .93F, std::abs(pane.x)) * smooth(1.F, .93F, std::abs(pane.y)) *
                         smooth(.04F, .08F, std::abs(pane.x)) *
                         smooth(.04F, .08F, std::abs(pane.y));
        l.color = c + V{.17F, .2F, .24F} * (in * (.7F + .4F * fine)), l.shine = .5F,
        l.shine_size = 40, l.mirror = .03F;
    });
    const auto disc = [&](int paint, float z, float r0, float r1) {
        constexpr int n = 180;
        for (int i = 0; i < n; ++i) {
            const auto at = [&](int k, float d) {
                const P2 e = polar(2 * pi * static_cast<float>(k) / n, d);
                return lift(uv(e.x, e.y), z);
            };
            m.use(paint).flat({at(i, r0), at(i, r1), at(i + 1, r1), at(i + 1, r0)});
        }
    };
    disc(vinyl, -.012F, label - .05F, edge);
    const int label_paint = s.add([ink](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const float d = length(q), ray = fract(std::atan2(q.y, q.x) / (2 * pi) * 22),
                    fine = fbm(q.x * 9, q.y * 9, 4, 6);
        V c = ray < .5F ? ink[1] : ink[2];
        if (d > 2.62F) c = ink[0];
        if (std::abs(d - 2.8F) < .06F) c = ink[4];
        if (std::abs(d - 3.02F) < .05F) c = ink[3];
        const float sun_ = d;
        if (sun_ < 1.38F) c = ink[3];
        if (sun_ < 1.2F) c = ink[0];
        l.color = c * (.86F + .18F * fine);
    });
    disc(label_paint, 0, 0, label);
    const auto flat_text = [&](float u, float v, const std::string &text, float size, int paint,
                               float stretch) {
        const Frame f = place(lift(uv(u, v), .006F), uv_yaw);
        letters(m, Frame{f.o, f.x, f.y * stretch, f.z}, text, size, paint, .5F, .004F);
    };
    const int brown = s.add(plain(ink[5], .08F)), cream = s.add(plain(ink[0], .08F)),
              orange = s.add(gloss(ink[2], .05F, .5F)), teal = s.add(gloss(ink[4], .05F, .5F)),
              black = s.add(gloss(rgb(0x1c1a1a), .05F, .5F));
    flat_text(-.62F, -.35F, "33", .42F, brown, 2.F),
        flat_text(.66F, -.25F, "RPM", .24F, brown, 2.F),
        flat_text(0, 2.F, "ROUND AND ROUND", .19F, brown, 2.F),
        flat_text(0, 1.5F, "SIDE ONE", .14F, brown, 2.F);
    const int chrome = s.add(metal(rgb(0xc8ccd2), .35F, .16F)),
              brushed = s.add([](const Hit &h, Look &l) {
                  const P2 q = to_uv(flat(h.p));
                  l.color = rgb(0xb0aca4) * (.8F + .28F * noise(q.x * 2.5F, q.y * 85.F, 7)) *
                            (.93F + .12F * fbm(q.x * .5F, q.y * .5F, 3, 8)),
                  l.shine = .6F, l.shine_size = 30;
              });
    m.use(chrome).lathe(place(lift(uv(0, 0), 0)), {{.09F, 0}, {.09F, .2F}, {.06F, .27F}, {0, .29F}},
                        24);

    // ---- the groove, marked with the sound that is cut into it
    const int groove_ = s.add([ink](const Hit &h, Look &l) {
        const float side = h.t.y, x = h.t.x, rim_ = h.t.z / 2 - std::abs(side),
                    fine = noise(x * 1.5F, side * 90, 9);
        V c = rgb(0x4a4a55) * (.76F + .32F * fine) * (.88F + .2F * fbm(x * .7F, side * 2, 4, 10));
        const float beat = std::floor(x / .05F) * .05F,
                    wave = .03F + .3F * loud(beat) *
                                      (.35F + .65F * hash(static_cast<int>(std::round(beat / .05F)),
                                                          3, 11));
        if (std::abs(side) < wave && std::abs(fract(x / .05F) - .5F) < .3F)
            c = mix(c, mix(ink[1], ink[2], std::abs(side) / .33F), .62F);
        if (std::abs(rim_ - .05F) < .014F) c = ink[0] * .9F;
        l.color = c, l.shine = .45F, l.shine_size = 25;
    });
    pave(m, road, groove_, {.lift = .003F, .thick = .02F});
    // Walls: equaliser bars that dance with the music, as tall as the view of the road allows.
    const int bars = s.add([ink](const Hit &h, Look &l) {
        const float z = h.p.z, step = fract(z / .05F);
        V c = z < .1F ? ink[4] : z < .15F ? ink[0] : z < .25F ? ink[1] : z < .35F ? ink[2] : ink[3];
        l.color = c * (step < .2F ? .22F : 1.F), l.glow = step < .2F ? V{} : c * .18F,
        l.shine = .4F;
    });
    for (const auto &wall : t.walls)
        every(beside(wall, .06F), .125F, [&](const Frame &f, int) {
            const P2 p = flat(f.o);
            const float x = path.nearest(p).s,
                        want = .12F + .62F * loud(x) *
                                          (.45F + .55F * hash(static_cast<int>(x * 8), 5, 12)),
                        room = ground.room(p);
            m.use(bars).box(place(lift(p, -.01F), std::atan2(f.x.y, f.x.x)),
                            {.1F, .075F, .01F + std::max(.1F, std::min(want, room))});
        });

    // ---- the platter's rim with its strobe dots, and the deck
    const int rim_paint = s.add([ink](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const float a = std::atan2(q.y, q.x) / (2 * pi) * 260, d = length(q), x = fract(a) - .5F,
                    y = (d - .5F * (edge + platter)) * 260 / (2 * pi * platter);
        l.color = rgb(0xc4c2bc) * (.8F + .25F * noise(a * .2F, d * 60, 13)), l.shine = .8F,
        l.shine_size = 50, l.mirror = .08F;
        if (std::hypot(x, y * .8F) < .27F) l.color = rgb(0x26242a);
        if (h.p.z < -.02F) l.color = l.color * .75F;
    });
    {
        constexpr int n = 200;
        const std::array<P2, 5> bend{{{edge - .1F, -.05F},
                                      {edge + .06F, .02F},
                                      {platter - .08F, .02F},
                                      {platter, -.03F},
                                      {platter, -.34F}}};
        for (int i = 0; i < n; ++i)
            for (std::size_t j = 0; j + 1 < bend.size(); ++j) {
                const auto at = [&](int k, P2 e) {
                    const P2 d = polar(2 * pi * static_cast<float>(k) / n, e.x);
                    return lift(uv(d.x, d.y), e.y);
                };
                m.use(rim_paint).flat({at(i, bend[j]), at(i, bend[j + 1]), at(i + 1, bend[j + 1]),
                                       at(i + 1, bend[j])});
            }
    }
    constexpr float deck = -.34F;
    m.use(brushed).flat({lift(uv(-15.5F, -14.3F), deck), lift(uv(15.5F, -14.3F), deck),
                         lift(uv(15.5F, 12.9F), deck), lift(uv(-15.5F, 12.9F), deck)});
    const int walnut = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const float ring = fbm(q.x * .5F, q.y * 3.2F, 5, 14);
        l.color = mix(rgb(0x8a5230), rgb(0x4a2816), smooth(.3F, .7F, fract(ring * 5))) *
                  (.8F + .3F * noise(q.x * 8, q.y * 90, 15)),
        l.shine = .5F, l.shine_size = 40;
    });
    m.use(walnut).box(place(lift(uv(0, -14.9F), deck - .4F), uv_yaw), {34, 1.2F, .5F}),
        m.box(place(lift(uv(0, -20), deck - 1.2F), uv_yaw), {40, 14, .2F});

    // Controls near the viewer.
    const int amber = s.add(glowing({1.F, .55F, .12F}, 2.2F)),
              cap = s.add(metal(rgb(0xd8d4cc), .3F, .25F));
    const auto button = [&](float u, float v, float k, const std::string &text, int paint) {
        const Frame f = place(lift(uv(u, v), deck), uv_yaw);
        m.use(black).cylinder(f, k * 1.12F, .03F, 36),
            m.use(paint).lathe(f, {{k, 0}, {k, .13F}, {k * .93F, .16F}, {0, .16F}}, 40);
        const Frame g = f.moved({0, -k * .25F, .164F});
        letters(m, Frame{g.o, g.x, g.y * 1.9F, g.z}, text, k * .34F, brown, .5F, .004F);
    };
    button(.6F, -13.3F, .8F, "START", cap), button(2.5F, -13.2F, .42F, "33", orange),
        button(3.7F, -13.2F, .42F, "45", cap),
        m.use(amber).ball(place(lift(uv(1.7F, -12.7F), deck + .04F)), .06F, 10);
    { // the pitch slider, and a lamp that lights the strobe dots
        const Frame f = place(lift(uv(7.9F, -11.5F), deck), uv_yaw);
        m.use(black).box(f, {4.2F, .32F, .012F}),
            m.use(cap).block(f.moved({.5F, 0, .01F}), {.34F, .5F, .14F}, .03F),
            m.use(orange).box(f.moved({.5F, 0, .15F}), {.03F, .5F, .004F});
        for (int i = -8; i <= 8; ++i)
            m.use(brown).box(f.moved({.24F * static_cast<float>(i), .55F, 0}),
                             {.02F, i % 4 ? .16F : .34F, .004F});
        for (const auto &[x, text] : {std::pair{-1.92F, "-8"}, {0.F, "0"}, {1.92F, "+8"}})
            letters(m, Frame{f.at({x, .85F, .004F}), f.x, f.y * 2.F, f.z}, text, .16F, brown, .5F,
                    .003F);
        const P2 c = uv(-10.7F, -7.4F);
        m.use(black).lathe(place(lift(c, deck)), {{.42F, 0}, {.42F, .42F}, {.34F, .5F}, {0, .52F}},
                           30),
            m.use(amber).box(place(lift(c, deck + .3F), std::atan2(-c.y, -c.x)).moved({.4F, 0, 0}),
                             {.06F, .3F, .1F});
        s.lights.push_back({lift(c * .93F, .35F), V{1.F, .5F, .14F} * 1.5F, 2.6F, .1F});
    }
    { // the tone arm: from its bearing at the back right to the band between the first two turns
        const V pivot = lift(uv(11.75F, 5.3F), .62F), head = lift(uv(8.42F, -1.35F), .2F);
        const Frame base_ = place(lift(flat(pivot), deck));
        m.use(chrome).lathe(base_,
                            {{1.15F, 0},
                             {1.15F, .1F},
                             {1.05F, .15F},
                             {.55F, .17F},
                             {.5F, .5F},
                             {.34F, .56F},
                             {.3F, .8F}},
                            48),
            m.use(black).lathe(base_.moved({0, 0, .8F}),
                               {{.3F, 0}, {.3F, .24F}, {.24F, .28F}, {0, .3F}}, 32);
        std::vector<V> bend;
        for (int i = 0; i <= 24; ++i) {
            const float x = static_cast<float>(i) / 24;
            V p = mix(pivot, head + V{0, 0, .12F}, x);
            p.z += .16F * std::sin(pi * x);
            const P2 out = unit(P2{-(head - pivot).y, (head - pivot).x});
            bend.push_back(p + lift(out * (.4F * std::sin(2 * pi * x) * smooth(0, .3F, x)), 0));
        }
        m.use(chrome).tube(bend, std::vector<float>(bend.size(), .062F), 16);
        const V back_ = unit(pivot - bend[2]);
        m.use(chrome).rod(pivot, pivot + back_ * .8F, .06F, 12),
            m.use(black).rod(pivot + back_ * .42F, pivot + back_ * .95F, .24F, 26),
            m.use(orange).rod(pivot + back_ * .5F, pivot + back_ * .54F, .245F, 26);
        const V way = bend[24] - bend[22];
        const Frame h = place(head, std::atan2(way.y, way.x));
        m.use(black).block(h.moved({.1F, 0, .07F}), {.62F, .3F, .07F}, .02F),
            m.use(orange).block(h.moved({.16F, 0, -.12F}), {.34F, .2F, .19F}, .02F),
            m.use(chrome).rod(h.at({.34F, .14F, .1F}), h.at({.5F, .32F, .16F}), .02F, 8);
        s.lights.push_back({h.at({.3F, 0, .5F}), V{1.F, .8F, .5F} * .7F, 1.8F, .1F});
    }

    // ---- behind the deck: two meters and a row of album covers
    {
        const int meter = s.add([ink](const Hit &h, Look &l) {
            const float x = h.t.x, y = h.t.y,
                        needle = h.t.z; // face 2 wide, .8 high, needle at its foot
            const P2 q{x, y + .5F};
            const float d = length(q), a = std::atan2(q.x, q.y);
            V c = mix(rgb(0xffdf9a), rgb(0xf0b050), smooth(.2F, 1.1F, std::hypot(x, y - .3F)));
            if (std::abs(d - 1.04F) < (a > .28F ? .03F : .01F) && std::abs(a) < .75F)
                c = a > .28F ? ink[3] : ink[5];
            if (d > 1.04F && d < 1.13F && std::abs(a) < .76F &&
                std::abs(std::remainder(a, .1F)) < .008F)
                c = a > .28F ? ink[3] : ink[5];
            if (d < 1.12F && std::abs(a - needle) * d < .012F) c = rgb(0x1a1210);
            l.color = c * .3F, l.glow = c * .62F;
        });
        for (const auto &[u, needle, text] :
             {std::tuple{-2.75F, -.25F, "LEFT"}, {2.75F, .42F, "RIGHT"}}) {
            const Frame f = place(lift(uv(u, 12.75F), deck), uv_yaw);
            m.use(walnut).block(f.moved({0, .3F, 0}), {2.5F, .6F, 1.16F}, .05F),
                m.use(black).box(f.moved({0, -.012F, .12F}), {2.16F, .03F, .96F});
            m.use(meter).flat(std::array{f.at({-1, -.03F, .2F}), f.at({1, -.03F, .2F}),
                                         f.at({1, -.03F, 1}), f.at({-1, -.03F, 1})},
                              std::array{V{-1, 0, needle}, V{1, 0, needle}, V{1, .8F, needle},
                                         V{-1, .8F, needle}});
            letters(m, facing(f.at({0, -.035F, .3F}), uv_yaw + pi / 2), text, .1F, brown, .5F,
                    .003F);
            s.lights.push_back({f.at({0, -.7F, .7F}), V{1.F, .7F, .35F} * .9F, 2.6F, .3F});
        }
        const int cover = s.add([ink](const Hit &h, Look &l) {
            const float x = h.t.x, y = h.t.y;
            const int kind = static_cast<int>(h.t.z);
            const auto pick = [&](int i) { return ink[static_cast<std::size_t>((i + kind) % 6)]; };
            V c = pick(0);
            switch (kind % 6) {
            case 0: c = pick(static_cast<int>(length(P2{x - .5F, y - .2F}) * 9) % 5); break;
            case 1:
                c = pick(static_cast<int>(std::floor((y + .12F * std::sin(x * 7)) * 8)) % 4 + 1);
                break;
            case 2:
                c = fract(std::atan2(y - .1F, x - .5F) / (2 * pi) * 24) < .5F ? pick(1) : pick(3);
                if (length(P2{x - .5F, y - .1F}) < .3F) c = pick(5);
                break;
            case 3:
                c = length(P2{fract(x * 4) - .5F, fract(y * 4) - .5F}) < .36F
                        ? pick(static_cast<int>(x * 4) + static_cast<int>(y * 4) * 2 + 1)
                        : pick(0);
                break;
            case 4:
                c = x + .5F * std::floor(y * 3) * .33F - .2F > .5F ? pick(2) : pick(4);
                if (std::abs(length(P2{x - .5F, y - .5F}) - .3F) < .05F) c = pick(1);
                break;
            default:
                c = pick((static_cast<int>(x * 6) + static_cast<int>(y * 6)) % 3);
                if (std::abs(x - y) < .14F) c = pick(4);
            }
            l.color = c * (.85F + .18F * fbm(x * 12, y * 12, 4, 16)), l.shine = .25F;
        });
        int number = 0;
        for (float u = -13.4F; u < 13.6F; u += 1.62F) {
            if (std::abs(u) < 4.8F) continue;
            const Frame f =
                place(lift(uv(u, 13.15F + .12F * static_cast<float>(number % 2)), deck - .1F),
                      uv_yaw + r(-.06F, .06F));
            const V top{0, .4F, 1.62F};
            const float kind = static_cast<float>(number) + .5F;
            m.use(cover).flat(
                std::array{f.at({-.8F, 0, 0}), f.at({.8F, 0, 0}), f.at(V{.8F, 0, 0} + top),
                           f.at(V{-.8F, 0, 0} + top)},
                std::array{V{0, 0, kind}, V{1, 0, kind}, V{1, 1, kind}, V{0, 1, kind}});
            ++number;
        }
        m.use(walnut).box(place(lift(uv(0, 15.4F), deck - .6F), uv_yaw), {34, 4.2F, .5F}),
            m.use(s.add(plain(rgb(0x6a3a26), .1F)))
                .box(place(lift(uv(0, 17), deck - .6F), uv_yaw), {40, .2F, 5});
    }

    // ---- a party on the vinyl: dancers between the turns, and coloured spots from a mirror ball
    const Folk crowd = folk(w);
    scatter(
        r, 9000, {-12, -12}, {12, 12}, .3F,
        [&](P2 p) {
            const float d = length(p);
            return d < edge - .2F && d > label + .2F && ground.gap(p) > .22F &&
                   ground.room(p) > .27F &&
                   std::abs(std::sin(3 * std::atan2(to_uv(p).y, to_uv(p).x))) > .25F &&
                   length(p - uv(8.42F, -1.35F)) > .8F;
        },
        [&](P2 p) { person(m, place(lift(p, -.01F), r(0, 6.3F)), crowd, r, r.chance(.6F)); });
    const auto note = [&](P2 p, float k, int paint,
                          bool pair) { // music notes that float up from the groove
        const Frame f = facing(lift(p, k * .3F), uv_yaw + pi / 2 + r(-.2F, .2F));
        const auto one = [&](float x) {
            m.use(paint).ball(Frame{f.at({x, 0, 0}), f.x * 1.25F, f.y * .85F, f.z}, k * .2F, 14),
                m.rod(f.at({x + k * .2F, k * .05F, 0}), f.at({x + k * .2F, k, 0}), k * .045F, 7);
        };
        one(0);
        if (pair)
            one(k * .62F), m.beam(f.at({k * .2F, k * .95F, 0}), f.at({k * .82F, k * .95F, 0}),
                                  k * .13F, k * .06F);
        else
            m.rod(f.at({k * .2F, k, 0}), f.at({k * .45F, k * .66F, 0}), k * .05F, 7);
    };
    scatter(
        r, 3000, {-12, -12}, {12, 12}, 2.1F,
        [&](P2 p) {
            const float d = length(p);
            return d < edge - .4F && d > label + .4F && ground.gap(p) > .3F &&
                   ground.room(p) > .5F && length(p - uv(8.42F, -1.35F)) > 1.3F;
        },
        [&](P2 p) {
            note(p, std::min(.42F, ground.room(p) * .7F),
                 r.chance(.5F)   ? orange
                 : r.chance(.5F) ? teal
                                 : cream,
                 r.chance(.5F));
        });
    for (const auto &[a, d, c] : {std::tuple{.5F, 8.7F, V{1.F, .35F, .2F}},
                                  {2.2F, 7.8F, V{.2F, .8F, .75F}},
                                  {3.7F, 8.9F, V{1.F, .6F, .15F}},
                                  {5.2F, 6.4F, V{1.F, .3F, .45F}},
                                  {1.3F, 5.F, V{.3F, .7F, 1.F}}}) {
        const P2 p = polar(a, d);
        s.lights.push_back({lift(uv(p.x, p.y), .9F), c * 1.1F, 2.2F, .1F});
    }

    start_gantry(w, {.post = chrome, .board = orange, .checks = checker(w), .lamp = black});
    start_marks(w, cream, checker(w));
    finish_line(w, cream, checker(w));
    paint_records(w);
}

const Register add{
    {9, "vinyl", "33 RPM", "A record on a turntable",
     "The road is the groove of a record, a spiral from the rim to the paper label. Each turn is "
     "tighter than the last, and the tone arm passes over the outer turn.",
     3, "spiral groove, tightening bends, boosters, oil on the last turn", layout, dress}};

} // namespace
} // namespace studio
