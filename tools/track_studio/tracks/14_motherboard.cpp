#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

constexpr float card = .82F; // height of the graphics card

// A trace of gold: only bends of 45 degrees, as on any board. It climbs a
// ribbon cable, runs along the top of a card, crosses above itself and leaps off.
void layout(Work &w) {
    Track &t = w.track;
    t.theme = 1, t.extent = 15;
    std::vector<Knot> k;
    const auto put = [&](float u, float v, float z = .03F, float width = 1.08F,
                         float round = 1.1F) { k.push_back(at_uv(u, v, z, width, round)); };
    put(-9.F, -4.8F), put(-3.4F, -4.8F, .03F, 1.08F, .4F), put(-2.5F, -4.8F, .2F, 1.08F, .2F),
        put(-1.75F, -4.8F, .0F, 1.12F, .2F), put(-.6F, -4.8F, .03F, 1.08F, .4F); // the via
    put(5.2F, -4.8F), put(7.4F, -2.6F), put(8.5F, -2.6F), put(10.4F, -.7F), put(10.4F, 1.6F),
        put(8.4F, 3.6F, .03F, 1.08F, 1.F), put(7.6F, 3.6F, .06F, 1.05F, .5F),
        put(5.F, 3.6F, card, 1.05F, .6F); // the cable
    put(1.4F, 3.6F, card, 1.05F), put(-2.6F, -.4F, card, 1.05F), put(-4.F, -.4F, card, 1.05F, .3F),
        put(-4.6F, -.4F, card + .12F, 1.05F, .2F), put(-5.4F, -.4F, card - .32F, 1.12F, .2F),
        put(-6.9F, -.4F, .05F, 1.1F, 1.F); // the leap
    put(-9.F, 1.7F), put(-9.F, 3.F), put(-7.F, 5.F), put(-2.F, 5.F), put(2.5F, .5F), put(4.7F, .5F),
        put(5.95F, -.7F, .03F, 1.08F, 1.F), put(4.7F, -1.9F), put(-9.F, -1.9F),
        put(-10.45F, -3.35F, .03F, 1.08F, 1.05F);
    auto &road = t.road(
        "trace",
        Path::corners(k, true, .35F)
            .graded({.floor = .03F, .keep = {{uv(-2.1F, -4.8F), 1.1F}, {uv(-5.F, -.4F), 1.2F}}}));
    const auto find = [&](float u, float v, float z = .03F) {
        float best = 1e9F, found = 0;
        for (float a = 0; a < road.path.length(); a += .02F)
            if (const float d = length(road.path.at(a).p - lift(uv(u, v), z)); d < best)
                best = d, found = a;
        return found;
    };
    road.gap.set(find(-2.47F, -4.8F, .2F), find(-1.78F, -4.8F, 0), 1),
        road.gap.set(find(-4.63F, -.4F, card + .12F), find(-5.38F, -.4F, card - .3F), 1);
    const float over = find(.4F, 2.6F, card), under = find(.4F, 2.6F);
    road.level.set(over - 1.5F, over + 1.5F, 1);
    t.no_lines = {{find(-4.6F, -4.8F), find(-.7F, -4.8F), 0, 0},
                  {find(-2.4F, -.4F, card), find(-7.4F, -.2F), 0, 0},
                  {over - 1.4F, over + 1.4F, 0, 0},
                  {under - 1.4F, under + 1.4F, 0, 0}};
    t.start = find(-6.6F, -4.8F);
    t.checkpoints = {find(4.F, -4.8F), find(10.4F, .4F), find(3.4F, 3.6F, card), find(-9.F, 2.3F),
                     find(-3.F, 5.F),  find(4.F, .5F),   find(-3.F, -1.9F)};
    t.boosters(road, find(1.2F, -4.8F), 0, 3), t.boosters(road, find(1.4F, -1.9F), 0, 2);
    t.fall = [](P2) { return -.6F; };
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
    sun(s, 40, 48, {2.2F, 2.1F, 2.0F}, rgb(0x6f8ac0), rgb(0x8f9ab0), .03F);
    s.bloom = .3F, s.bloom_from = .9F;
    const float cable = find(7.5F, 3.6F, .06F), top = find(5.F, 3.6F, card),
                edge = find(-4.63F, -.4F, card + .12F), lands = find(-5.38F, -.4F, card - .3F),
                floor_ = find(-6.4F, -.4F, .1F);

    Land board(t, [](P2) { return 0.F; }, .05F, .06F);
    board.skip("trace", cable, floor_)
        .open_view(false)
        .skip("trace", find(-2.9F, -4.8F, .15F), find(-1.6F, -4.8F, .02F));
    // What stands where, on a fine grid, so that nothing overlaps.
    constexpr float cell = .06F;
    constexpr int cells_ = 640;
    std::vector<char> taken(static_cast<std::size_t>(cells_ * cells_));
    const auto place_at = [](P2 p) {
        return std::pair{static_cast<int>(std::floor(p.x / cell)) + cells_ / 2,
                         static_cast<int>(std::floor(p.y / cell)) + cells_ / 2};
    };
    const auto claim = [&](P2 c, P2 half, float yaw, bool mark,
                           char kind) { // whether a turned rectangle is free
        const P2 dx = polar(yaw), dy = left_of(dx);
        for (float x = -half.x; x <= half.x + .001F; x += cell * .7F)
            for (float y = -half.y; y <= half.y + .001F; y += cell * .7F) {
                const auto [i, j] = place_at(c + dx * x + dy * y);
                if (i < 0 || j < 0 || i >= cells_ || j >= cells_) return false;
                auto &one = taken[static_cast<std::size_t>(j * cells_ + i)];
                if (mark)
                    one = std::max(one, kind);
                else if (one >= kind)
                    return false;
            }
        return true;
    };
    for (int j = 0; j < cells_; ++j)
        for (int i = 0; i < cells_; ++i) {
            const P2 p{(static_cast<float>(i - cells_ / 2) + .5F) * cell,
                       (static_cast<float>(j - cells_ / 2) + .5F) * cell};
            if (board.gap(p, .5F) < .13F) taken[static_cast<std::size_t>(j * cells_ + i)] = 3;
        }

    // ---- the board
    const int laminate = s.add([](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float weave = std::sin(p.x * 150) * std::sin(p.y * 150),
                    n = fbm(p.x * .5F, p.y * .5F, 3, 2);
        l.color = mix(rgb(0x1d6b48), rgb(0x17583f), n) * (.92F + .07F * weave), l.shine = .5F,
        l.shine_size = 50, l.mirror = .035F;
        const P2 q{fract(p.x * 1.6667F) - .5F,
                   fract(p.y * 1.6667F) - .5F}; // plated holes on a coarse grid
        const float d = std::hypot(q.x, q.y) * .6F;
        if (hash(static_cast<int>(std::floor(p.x * 1.6667F)),
                 static_cast<int>(std::floor(p.y * 1.6667F)), 3) > .55F) {
            if (d < .028F) l.color = rgb(0xc9a24a), l.mirror = .2F;
            if (d < .013F) l.color = rgb(0x0c1a14);
        }
    });
    {
        // The board has a hole under the via.
        const float a = find(-2.45F, -4.8F, .2F), b = find(-1.78F, -4.8F, 0);
        const V c = mix(path.at(a).p, path.at(b).p, .5F);
        s.material(laminate).hole = [c](V p, V) { return std::hypot(p.x - c.x, p.y - c.y) < .46F; };
        const int plated = s.add(metal(rgb(0xc99a3f), .3F, .2F)),
                  dark = s.add(glowing(V{.1F, .45F, .9F}, .5F));
        m.use(plated).lathe(place({c.x, c.y, 0}), {{.6F, .004F}, {.46F, .006F}, {.46F, -1.2F}}, 40,
                            false),
            m.use(dark).cylinder(place({c.x, c.y, -1.25F}), .5F, .02F, 30);
        s.lights.push_back({{c.x, c.y, -.7F}, V{.2F, .6F, 1.F} * .7F, 1.4F, .1F});
    }
    m.use(laminate).flat({{-24, -24, 0}, {24, -24, 0}, {24, 24, 0}, {-24, 24, 0}});

    // ---- the road
    const int trace = s.add([](const Hit &h, Look &l) {
        const float fine = noise(h.t.x * 5, h.t.y * 120, 11),
                    n = fbm(h.p.x * 1.5F, h.p.y * 1.5F, 4, 12), side = std::abs(h.t.y),
                    half = h.t.z / 2;
        V c = mix(rgb(0xc4934a), rgb(0xa87838), n) * (.82F + .22F * fine);
        const float scratch = std::abs(fbm(h.p.x * 2.6F + 3, h.p.y * 2.6F, 5, 13) - .5F);
        if (scratch < .004F) c = c * 1.25F;
        c = mix(c, rgb(0x6f5030), .45F * smooth(.6F, .74F, fbm(h.p.x * 2.4F, h.p.y * 2.4F, 5, 14)));
        if (side > half - .1F && side < half - .06F) c = rgb(0xdedbd0);
        if (side < .016F && fract(h.t.x / .5F) < .5F) c = rgb(0xdedbd0);
        l.color = c, l.mirror = .1F, l.rough = .12F, l.shine = .8F, l.shine_size = 26;
    });
    const int strip = s.add([](const Hit &h, Look &l) { // the ribbon cable, one red wire
        const float wire = fract(h.t.y / .085F), side = h.t.y / h.t.z;
        l.color = (side < -.43F ? rgb(0xb8322c)
                                : mix(rgb(0x8f959c), rgb(0x767c84),
                                      hash(static_cast<int>(std::floor(h.t.y / .085F)), 1, 15))) *
                  (.55F + .55F * std::sin(wire * pi)),
        l.shine = .4F;
        bump(l, h.p, .012F, .01F, [](V) { return 0.F; });
    });
    const int cover = s.add([](const Hit &h, Look &l) { // the back plate of the card
        const float side = std::abs(h.t.y), half = h.t.z / 2,
                    fine = noise(h.t.x * 8, h.t.y * 110, 16);
        l.color =
            mix(rgb(0x4a4f58), rgb(0x3b4048), fbm(h.p.x, h.p.y, 3, 17)) * (.85F + .25F * fine),
        l.mirror = .07F, l.rough = .15F, l.shine = .8F;
        const float x = fract(h.t.x / .8F);
        if (side > .15F && side < .32F && x > .2F && x < .8F && fract((h.t.x + side) / .09F) < .45F)
            l.color = rgb(0x14161a); // vents
        if (side > half - .1F && side < half - .055F) l.color = rgb(0xd2d6da);
        if (side < .016F && fract(h.t.x / .5F) < .5F) l.color = rgb(0x35c4d8);
    });
    pave(m, road, trace, {.from = 0, .to = cable}),
        pave(m, road, strip, {.from = cable, .to = top, .thick = .02F}),
        pave(m, road, cover, {.from = top, .to = edge, .thick = .05F}),
        pave(m, road, trace, {.from = lands, .thick = .03F}),
        pave(m, road, trace, {.from = lands, .to = floor_, .thick = .05F});

    // ---- materials for parts
    const int black = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0x2b2d31) * (.8F + .35F * noise(h.p * 60.F, 21)), l.shine = .5F,
        l.shine_size = 30;
    }),
              silver = s.add(metal(rgb(0xb9bec4), .25F, .2F)),
              tin = s.add(metal(rgb(0x9aa0a8), .18F, .3F)),
              gold = s.add(metal(rgb(0xd0a040), .25F, .2F)),
              white = s.add(plain(rgb(0xd9d8cf), .06F)), tan_ = s.add(plain(rgb(0xb08a60), .12F)),
              green = s.add(gloss(rgb(0x1f7a50), .04F, .5F)),
              copper = s.add(metal(rgb(0xc0703a), .25F, .25F)),
              grey = s.add(gloss(rgb(0x6d737c), .04F, .5F));
    const std::array<int, 4> sleeves{
        s.add(gloss(rgb(0x2a4f9a), .06F, .8F)), s.add(gloss(rgb(0x5a2f7a), .06F, .8F)),
        s.add(gloss(rgb(0x2a2a30), .06F, .8F)), s.add(gloss(rgb(0xb8461f), .06F, .8F))};
    struct Lamp_ {
        int look;
        V color;
    };
    const std::array<Lamp_, 4> leds{{{s.add(glowing(V{1.F, .18F, .12F}, 2.6F)), {1, .2F, .1F}},
                                     {s.add(glowing(V{.2F, 1.F, .35F}, 2.2F)), {.2F, 1, .35F}},
                                     {s.add(glowing(V{.15F, .75F, 1.F}, 2.6F)), {.15F, .7F, 1}},
                                     {s.add(glowing(V{1.F, .7F, .1F}, 2.4F)), {1, .7F, .1F}}}};
    const auto room = [&](P2 p) { return board.room(p); };
    const auto label = [&](P2 p, float yaw, const std::string &text, float size, int look) {
        letters(m, place(lift(p, .004F), yaw), text, size, look);
    };

    // Pins along the road, in black strips; on the card a line of light.
    for (const auto &wall : t.walls)
        for (const auto &[kind, line] : split(beside(wall, .045F), [&](P2 p) {
                 float z = 0;
                 for (const auto &q : wall.points)
                     if (std::hypot(q.x - p.x, q.y - p.y) < .12F) {
                         z = q.z;
                         break;
                     }
                 const auto n = path.nearest(p, 3.F, &z);
                 return n.s > cable - .05F && n.s < edge + .1F ? 1 : 0;
             })) {
            if (line.points.size() < 3) continue;
            if (kind) {
                sweep(m.use(black), line,
                      {{-.03F, -.03F}, {-.03F, .05F}, {.03F, .05F}, {.03F, -.03F}}, false, true),
                    neon(
                        w,
                        [&] {
                            Line3 up = line;
                            for (auto &q : up.points) q.z += .062F;
                            return up;
                        }(),
                        V{.15F, .75F, 1.F}, .22F, .014F, 1.1F, 1.F);
                continue;
            }
            sweep(m.use(black), line,
                  {{-.045F, -.03F},
                   {-.045F, .05F},
                   {-.035F, .06F},
                   {.035F, .06F},
                   {.045F, .05F},
                   {.045F, -.03F}},
                  false);
            every(line, .11F, [&](const Frame &f, int) {
                m.use(gold).box(f, {-.012F, -.012F, .05F}, {.012F, .012F, .15F});
            });
        }

    // ---- the card below the high road: shroud, fans, its slot
    {
        const int shroud = s.add([](const Hit &h, Look &l) {
            l.color = mix(rgb(0x30343b), rgb(0x454b55),
                          smooth(.45F, .55F, fract((h.t.x + h.p.z * .8F) * .9F))) *
                      (.85F + .2F * noise(h.p * 40.F, 22)),
            l.shine = .6F, l.mirror = .05F;
        });
        const float over = find(.4F, 2.6F, card);
        for (const float side : {-1.F, 1.F})
            for (const auto &[a, b] :
                 {std::pair{top - .05F, over - .72F}, std::pair{over + .72F, edge + .03F}})
                sweep(m.use(shroud), beside(road, a, b, side * .5F),
                      {{0, -.05F}, {side < 0 ? .03F : -.03F, -.15F}, {0, -.75F}}, false);
        for (float a = top + .1F; a < edge; a += .02F) {
            if (std::abs(a - over) < .75F) continue;
            const V p = path.at(a).p;
            claim(flat(p), {.05F, .62F}, path.at(a).yaw(), true, 3);
        }
        // Fans on the side that is seen: the near side of the slanting part.
        const float s0 = over + .95F, s1 = edge - .1F;
        for (const float side : {-1.F, 1.F})
            for (float a = s0 + .45F; a < s1 - .3F; a += .98F) {
                const V p = road.on(a, side * .5F, -.42F),
                        n = unit(road.on(a, side, 0) - road.on(a, 0, 0));
                if (dot(n, Camera::direction()) > 0) continue;
                const V x = path.at(a).frame().x;
                const Frame f{p + n * .02F, x, cross(n, x), n};
                std::vector<V> rim;
                for (int i = 0; i < 30; ++i) {
                    const P2 d = polar(static_cast<float>(i) * 2 * pi / 30, .31F);
                    rim.push_back(f.at({d.x, d.y, .02F}));
                }
                m.use(grey).tube(rim, .025F, 7, true), m.use(black).cylinder(f, .3F, .01F, 28),
                    m.use(leds[2].look).cylinder(f.moved({0, 0, .02F}), .07F, .03F, 16);
                for (int i = 0; i < 9; ++i) {
                    const float b = static_cast<float>(i) * 2 * pi / 9;
                    const P2 d = polar(b), e = polar(b + .5F);
                    m.use(grey).flat({f.at({d.x * .08F, d.y * .08F, .045F}),
                                      f.at({d.x * .28F, d.y * .28F, .02F}),
                                      f.at({e.x * .28F, e.y * .28F, .05F}),
                                      f.at({e.x * .08F, e.y * .08F, .05F})}),
                        m.flat({f.at({e.x * .08F, e.y * .08F, .05F}),
                                f.at({e.x * .28F, e.y * .28F, .05F}),
                                f.at({d.x * .28F, d.y * .28F, .02F}),
                                f.at({d.x * .08F, d.y * .08F, .045F})});
                }
                s.lights.push_back({f.at({0, 0, .3F}), V{.15F, .7F, 1.F} * .3F, 1.F, .1F});
            }
        const float word = find(3.2F, 3.6F, card);
        const V p = road.on(word, .54F, -.52F);
        letters(m, facing(p, uv_yaw + pi / 2), "TURBO 9000", .17F, leds[2].look, .5F, .012F);
        const float cable_mid = (cable + top) / 2;
        for (const float x : {cable + .1F, cable_mid})
            m.use(black).box(place(path.at(x).p, path.at(x).yaw()),
                             {-.09F, -.6F, x > cable + .2F ? -.0F : -.05F},
                             {.09F, .6F, x > cable + .2F ? .0F : -.01F});
    }

    // ---- the processor under its cooler, the heart of the board
    const auto cooler = [&](P2 c, float yaw, float size, float tall) {
        const Frame f = place(lift(c), yaw);
        const float h = size / 2;
        claim(c, {h + .28F, h + .28F}, yaw, true, 3);
        m.use(black).box(f, {-h - .2F, -h - .2F, 0}, {h + .2F, h + .2F, .07F}),
            m.use(silver).box(f, {-h, -h, .07F}, {h, h, .15F});
        const int fins = static_cast<int>(size / .055F);
        for (int i = 0; i <= fins; ++i) {
            const float y = -h + size * static_cast<float>(i) / static_cast<float>(fins);
            m.use(silver).box(f, {-h, y - .009F, .15F}, {h, y + .009F, tall * .66F});
        }
        for (const float x : {-h * .6F, -h * .2F, h * .2F, h * .6F})
            m.use(copper).tube(std::vector<V>{f.at({x, -h - .07F, .12F}),
                                              f.at({x, -h - .1F, tall * .3F}),
                                              f.at({x, -h - .03F, tall * .5F})},
                               .03F, 9);
        m.use(black).box(f, {-h - .03F, -h - .03F, tall * .66F}, {h + .03F, h + .03F, tall * .7F});
        const float z = tall * .7F;
        for (const float x : {-1.F, 1.F})
            for (const float y : {-1.F, 1.F})
                m.use(black).cylinder(f.moved({x * h * .88F, y * h * .88F, z}), .07F, tall * .26F,
                                      12),
                    m.use(silver).cylinder(f.moved({x * h * .88F, y * h * .88F, z + tall * .26F}),
                                           .035F, .012F, 10);
        std::vector<V> rim;
        for (int i = 0; i < 48; ++i) {
            const P2 d = polar(static_cast<float>(i) * 2 * pi / 48, h * .97F);
            rim.push_back(f.at({d.x, d.y, tall * .95F}));
        }
        m.use(leds[2].look).tube(rim, .022F, 8, true);
        for (int k = 0; k < 6; ++k) {
            std::vector<V> ring;
            for (int i = 0; i < 48; ++i) {
                const P2 d = polar(static_cast<float>(i) * 2 * pi / 48, h * .985F);
                ring.push_back(f.at({d.x, d.y, z + tall * .22F * static_cast<float>(k) / 5}));
            }
            m.use(black).tube(ring, .03F, 6, true);
        }
        m.use(grey).lathe(
            f.moved({0, 0, z}),
            {{h * .3F, 0}, {h * .3F, tall * .2F}, {h * .26F, tall * .25F}, {0, tall * .26F}}, 30),
            m.use(leds[2].look).cylinder(f.moved({0, 0, z + tall * .262F}), h * .12F, .01F, 20);
        for (int i = 0; i < 9; ++i) { // swept blades
            const float b = static_cast<float>(i) * 2 * pi / 9;
            std::vector<std::uint32_t> last;
            for (int j = 0; j <= 7; ++j) {
                const float x = static_cast<float>(j) / 7, d = mix(h * .28F, h * .9F, x),
                            turn = b + .5F * x * x, wide = mix(.42F, .36F, x);
                const P2 p = polar(turn) * d, q = polar(turn + wide) * d;
                std::vector<std::uint32_t> now{
                    m.use(grey).vertex(f.at({p.x, p.y, z + tall * .2F}), f.z, {}),
                    m.vertex(f.at({q.x, q.y, z + tall * .06F}), f.z, {})};
                if (j) m.quad(last[0], now[0], now[1], last[1]);
                last = now;
            }
        }
        for (int i = 0; i < 4; ++i) {
            const P2 d = polar(static_cast<float>(i) * pi / 2 + pi / 4, h * .8F);
            s.lights.push_back(
                {f.at({d.x, d.y, tall + .15F}), V{.15F, .7F, 1.F} * .35F, 1.5F, .1F});
        }
    };
    cooler(uv(-5.2F, 2.35F), uv_yaw + pi / 4, 1.55F, 1.02F);

    const std::array<float, 4> turns{uv_yaw, uv_yaw + pi / 2, 0, pi / 2};
    // Memory in its sockets, a slot, a battery, ports: the large parts by hand.
    const auto memory = [&](P2 c, float yaw, float long_, float up) {
        const Frame f = place(lift(c), yaw);
        claim(c, {long_ / 2 + .14F, .09F}, yaw, true, 3);
        m.use(black).box(f, {-long_ / 2 - .1F, -.065F, 0}, {long_ / 2 + .1F, .065F, .1F}),
            m.use(white).box(f, {-long_ / 2 - .13F, -.055F, 0}, {-long_ / 2 - .03F, .055F, .2F}),
            m.box(f, {long_ / 2 + .03F, -.055F, 0}, {long_ / 2 + .13F, .055F, .2F});
        m.use(green).box(f, {-long_ / 2, -.014F, .08F}, {long_ / 2, .014F, up});
        for (float x = -long_ / 2 + .12F; x < long_ / 2 - .1F; x += .2F)
            for (const float y : {-1.F, 1.F})
                m.use(black).box(f, {x, y > 0 ? .014F : -.034F, up * .42F},
                                 {x + .14F, y > 0 ? .034F : -.014F, up * .88F});
        m.use(gold).box(f, {-long_ / 2 + .03F, -.016F, .1F}, {long_ / 2 - .03F, .016F, .13F});
        m.use(leds[static_cast<std::size_t>(r.pick(4))].look)
            .box(f, {-long_ / 2, -.016F, up}, {long_ / 2, .016F, up + .03F});
    };
    const auto try_put = [&](P2 half, float need, const std::function<void(P2, float)> &put, P2 low,
                             P2 up, int tries, int most, char kind = 2) {
        int made = 0;
        for (int i = 0; i < tries && made < most; ++i) {
            const P2 p = uv(r(low.x, up.x), r(low.y, up.y));
            const float yaw = turns[static_cast<std::size_t>(r.pick(4))];
            if (room(p) < need || room(p + polar(yaw, half.x)) < need ||
                room(p - polar(yaw, half.x)) < need || !claim(p, half, yaw, false, 1))
                continue;
            claim(p, half, yaw, true, kind), put(p, yaw), ++made;
        }
    };
    const P2 low{-14.5F, -8.8F}, up{14.5F, 8.8F};
    try_put(
        {1.25F, .75F}, .75F,
        [&](P2 p, float yaw) {
            for (int i = 0; i < 4; ++i)
                memory(p + left_of(polar(yaw)) * (-.45F + .3F * static_cast<float>(i)), yaw, 2.F,
                       std::min(.62F, room(p) - .08F));
        },
        low, up, 5000, 7);
    try_put(
        {1.F, .16F}, .3F,
        [&](P2 p, float yaw) {
            const Frame f = place(lift(p), yaw);
            const int c = r.chance(.5F) ? black : white;
            m.use(c).box(f, {-.95F, -.1F, 0}, {.95F, -.03F, .15F}),
                m.box(f, {-.95F, .03F, 0}, {.95F, .1F, .15F}),
                m.box(f, {-.95F, -.1F, 0}, {-.9F, .1F, .15F}),
                m.box(f, {.9F, -.1F, 0}, {.95F, .1F, .15F});
            for (float x = -.86F; x < .88F; x += .05F)
                m.use(gold).box(f, {x, -.034F, .02F}, {x + .02F, .034F, .11F});
        },
        low, up, 4000, 12);
    try_put(
        {.42F, .42F}, .24F,
        [&](P2 p, float) {
            const Frame f = place(lift(p));
            m.use(black).lathe(f, {{.4F, 0}, {.4F, .09F}, {.36F, .09F}, {.36F, .05F}, {0, .05F}},
                               30, false),
                m.use(silver).cylinder(f.moved({0, 0, .05F}), .34F, .09F, 36),
                letters(m, place(f.at({0, -.02F, .143F}), uv_yaw), "+ 3V", .15F, grey),
                m.box(f, {.28F, -.05F, .05F}, {.42F, .05F, .16F});
        },
        low, up, 3000, 4);
    try_put(
        {.36F, .36F}, .42F,
        [&](P2 p, float yaw) { // a coil on a ring
            const Frame f = place(lift(p), yaw);
            std::vector<V> ring;
            for (int i = 0; i < 40; ++i) {
                const P2 d = polar(static_cast<float>(i) * 2 * pi / 40, .21F);
                ring.push_back(f.at({d.x, d.y, .13F}));
            }
            m.use(green).tube(ring, .085F, 10, true);
            for (int i = 0; i < 24; ++i) {
                const P2 d = polar(static_cast<float>(i) * 2 * pi / 27, .21F);
                const Frame g{f.at({d.x, d.y, .13F}), f.x * d.x + f.y * d.y, f.z, {}};
                std::vector<V> turn;
                for (int k = 0; k < 12; ++k) {
                    const P2 e = polar(static_cast<float>(k) * pi / 6, .1F);
                    turn.push_back(g.o + g.x * e.x + g.y * e.y);
                }
                m.use(copper).tube(turn, .019F, 6, true);
            }
        },
        low, up, 4000, 10);
    try_put(
        {.6F, .6F}, .16F,
        [&](P2 p, float yaw) { // large chips with legs on all sides
            const Frame f = place(lift(p), yaw);
            const float h = .44F;
            m.use(black).box(f, {-h, -h, .03F}, {h, h, .12F});
            for (float x = -h + .05F; x < h - .02F; x += .062F)
                for (int k = 0; k < 4; ++k) {
                    const P2 d = polar(static_cast<float>(k) * pi / 2), e = left_of(d);
                    const V a = f.at({d.x * h + e.x * x, d.y * h + e.y * x, .075F}),
                            b = f.at(
                                {d.x * (h + .05F) + e.x * x, d.y * (h + .05F) + e.y * x, .07F}),
                            c = f.at({d.x * (h + .1F) + e.x * x, d.y * (h + .1F) + e.y * x, .008F});
                    m.use(tin).beam(a, b, .026F, .012F), m.beam(b, c, .026F, .012F);
                }
            static const std::array<const char *, 6> names{"BIOS",  "SOUND",  "NET 1",
                                                           "CLOCK", "BRIDGE", "TRACK 30"};
            const std::string name = names[static_cast<std::size_t>(r.pick(6))];
            letters(m, place(f.at({0, .0F, .123F}), yaw), name, .15F, white),
                letters(m, place(f.at({0, -.2F, .123F}), yaw),
                        std::to_string(1000 + r.pick(9000)) + "-" + std::to_string(r.pick(99)),
                        .085F, grey),
                m.use(grey).cylinder(f.moved({-h + .08F, h - .08F, .12F}), .025F, .003F, 12);
        },
        low, up, 6000, 16);
    try_put(
        {.17F, .17F}, .4F,
        [&](P2 p, float) { // electrolytic capacitors
            const Frame f = place(lift(p), r(0, 6.3F));
            const float k = r(.1F, .15F), tall = std::min(room(p) - .05F, r(.28F, .48F));
            const int c = sleeves[static_cast<std::size_t>(
                std::clamp(static_cast<int>(noise(p.x * .5F, p.y * .5F, 23) * 6 - 1), 0, 3))];
            m.use(c).lathe(f, {{k * .94F, 0}, {k, .02F}, {k, tall - .03F}, {k * .93F, tall}}, 20),
                m.use(silver).cylinder(f.moved({0, 0, tall - .005F}), k * .93F, .006F, 20),
                m.use(black).box(f, {-k * .7F, -.006F, tall}, {k * .7F, .006F, tall + .003F}),
                m.box(f, {-.006F, -k * .7F, tall}, {.006F, k * .7F, tall + .003F});
            m.use(white);
            for (float z = .06F; z < tall - .08F; z += .075F)
                m.box(f, {k - .004F, -.022F, z}, {k + .003F, .022F, z + .045F});
        },
        low, up, 12000, 130);
    try_put(
        {.2F, .2F}, .24F,
        [&](P2 p, float yaw) {
            const Frame f = place(lift(p), yaw);
            m.use(grey).box(f, {-.16F, -.16F, .01F}, {.16F, .16F, .18F}),
                m.use(tin).box(f, {-.17F, -.05F, 0}, {.17F, .05F, .05F}),
                letters(m, place(f.at({0, -.03F, .181F}), yaw),
                        "R" + std::to_string(10 + r.pick(80)), .08F, white);
        },
        low, up, 5000, 46); // power coils
    try_put(
        {.32F, .24F}, .12F,
        [&](P2 p, float yaw) { // small chips with two rows of legs
            const Frame f = place(lift(p), yaw);
            m.use(black).box(f, {-.24F, -.11F, .02F}, {.24F, .11F, .09F}),
                m.use(grey).cylinder(f.moved({-.19F, -.06F, .09F}), .014F, .002F, 8);
            for (float x = -.21F; x < .22F; x += .06F)
                for (const float y : {-1.F, 1.F})
                    m.use(tin).beam(f.at({x, y * .11F, .055F}), f.at({x, y * .17F, .006F}), .024F,
                                    .01F);
            letters(m, place(f.at({.02F, -.03F, .0915F}), yaw),
                    "U" + std::to_string(1 + r.pick(60)), .07F, white);
        },
        low, up, 9000, 90);
    try_put(
        {.16F, .1F}, .16F,
        [&](P2 p, float yaw) {
            const Frame f = place(lift(p), yaw);
            m.use(silver).lathe(Frame{f.o, f.x, f.y, f.z}.sized(V{1.6F, 1, 1}),
                                {{.075F, 0}, {.075F, .11F}, {.06F, .125F}, {0, .125F}}, 18);
        },
        low, up, 3000, 16); // crystals
    try_put(
        {.08F, .08F}, .12F,
        [&](P2 p, float) {
            const auto &led = leds[static_cast<std::size_t>(r.pick(4))];
            const Frame f = place(lift(p));
            m.use(white).box(f, {-.045F, -.045F, 0}, {.045F, .045F, .02F}),
                m.use(led.look).lathe(f.moved({0, 0, .02F}),
                                      {{.036F, 0}, {.036F, .04F}, {.022F, .062F}, {0, .068F}}, 12),
                s.lights.push_back({lift(p, .16F), led.color * .22F, .8F, .05F});
        },
        low, up, 4000, 60);

    // Bundles of traces wander between them and end in small rings.
    const int masked = s.add([](const Hit &, Look &l) {
        l.color = rgb(0x3f9a68), l.shine = .5F, l.shine_size = 50, l.mirror = .03F;
    }),
              ring_ = s.add(metal(rgb(0xcaa04a), .2F, .2F)), pit = s.add(plain(rgb(0x0c1712)));
    for (int k = 0; k < 1500; ++k) {
        P2 p = uv(r(low.x, up.x), r(low.y, up.y));
        int way = r.pick(8);
        const int lanes = 2 + r.pick(6);
        const float gap = .085F, wide = gap * static_cast<float>(lanes) / 2;
        std::vector<P2> mid{p};
        std::vector<std::pair<P2, std::pair<P2, float>>> marks;
        bool good = true;
        float whole = 0;
        for (int leg = 0; leg < 4 && good; ++leg) {
            const float yaw = static_cast<float>(way) * pi / 4, want = r(.5F, 2.6F);
            float got = 0;
            while (got < want &&
                   claim(p + polar(yaw, got + .12F), {.12F, wide + .03F}, yaw, false, 1))
                got += .12F;
            if (got < wide * 1.2F + .1F) {
                good = leg > 0;
                break;
            }
            marks.push_back({p + polar(yaw, got / 2), {{got / 2, wide}, yaw}});
            p = p + polar(yaw, got), whole += got, mid.push_back(p),
            way = (way + (r.chance(.5F) ? 1 : 7)) % 8;
        }
        if (mid.size() < 2 || whole < .8F) continue;
        for (const auto &[c, what] : marks) claim(c, what.first, what.second, true, 1);
        for (int lane = 0; lane < lanes; ++lane) {
            const float off = (static_cast<float>(lane) - static_cast<float>(lanes - 1) / 2) * gap;
            Line3 line;
            for (std::size_t i = 0; i < mid.size(); ++i) {
                const P2 a = i ? unit(mid[i] - mid[i - 1]) : unit(mid[1] - mid[0]),
                         b = i + 1 < mid.size() ? unit(mid[i + 1] - mid[i]) : a,
                         n = left_of(unit(a + b));
                line.points.push_back(
                    lift(mid[i] + n * (off / std::max(.5F, dot(n, left_of(a)))), .0025F));
            }
            sweep(m.use(masked), line, {{-.02F, 0}, {.02F, 0}}, false);
            for (const V &e : {line.points.front(), line.points.back()})
                m.use(ring_).cylinder(place(e), .034F, .003F, 12),
                    m.use(pit).cylinder(place(e + V{0, 0, .003F}), .016F, .001F, 8);
        }
    }

    // Rows of small parts: resistors, ceramic capacitors, each with its number.
    const auto rows = [&](P2 p, float yaw) {
        const int n = 3 + r.pick(6), kind = r.pick(3);
        for (int i = 0; i < n; ++i) {
            const P2 q =
                p + polar(yaw, (static_cast<float>(i) - static_cast<float>(n - 1) / 2) * .13F);
            const Frame f = place(lift(q), yaw + pi / 2);
            if (board.gap(q) < .1F) continue;
            m.use(kind == 0   ? black
                  : kind == 1 ? tan_
                              : grey)
                .box(f, {-.055F, -.036F, .004F}, {.055F, .036F, kind == 0 ? .03F : .055F}),
                m.use(tin).box(f, {-.075F, -.038F, .002F},
                               {-.05F, .038F, kind == 0 ? .032F : .058F}),
                m.box(f, {.05F, -.038F, .002F}, {.075F, .038F, kind == 0 ? .032F : .058F});
        }
        label(p + left_of(polar(yaw)) * -.17F, yaw,
              (kind ? "C" : "R") + std::to_string(100 + r.pick(800)), .065F, white);
    };
    try_put({.55F, .22F}, .06F, rows, low, up, 24000, 300);

    label(uv(-6.3F, -7.F), uv_yaw, "SPEEDWAY MK 2", .42F, white),
        label(uv(8.F, -5.6F), uv_yaw, "MADE FOR SMALL CARS", .17F, white);

    // Screws hold the board.
    try_put(
        {.26F, .26F}, .1F,
        [&](P2 p, float) {
            const Frame f = place(lift(p), r(0, 3));
            m.use(ring_).cylinder(f, .24F, .005F, 26),
                m.use(silver).lathe(f, {{.17F, .005F}, {.17F, .05F}, {.12F, .1F}, {0, .115F}}, 24),
                m.use(pit).box(f, {-.12F, -.018F, .095F}, {.12F, .018F, .12F}),
                m.box(f, {-.018F, -.12F, .095F}, {.018F, .12F, .12F});
        },
        low, up, 4000, 9);

    s.air = [](V p, V c) {
        const P2 q = to_uv(flat(p));
        return mix(c, V{.09F, .2F, .3F}, .3F * smooth(5.8F, 11.F, q.y));
    };
    start_gantry(w, {.post = silver, .board = black, .checks = checker(w), .lamp = grey});
    mark(w, road, grey, {.board = rgb(0x1b1d22), .stripes = rgb(0x39c8e0), .centre = false});
    start_marks(w, white, checker(w));
    paint_records(w);
}

const Register add{{14, "motherboard", "Motherboard", "Inside a computer",
                    "Follow the gold trace: over a via, up the ribbon cable, along the graphics "
                    "card and back under it.",
                    3,
                    "only 45-degree bends, two jumps, a high road that crosses above the low one",
                    layout, dress}};

} // namespace
} // namespace studio
