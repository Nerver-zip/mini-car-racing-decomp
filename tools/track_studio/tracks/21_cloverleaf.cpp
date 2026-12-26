#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// The whole four-leaf interchange in one lap: over the bridge, round a leaf,
// under the bridge, round the next. Every leaf has a size and a colour of its own.
constexpr float lane = 1.F, deck = .44F;
constexpr std::array<float, 4> leaf{2.5F, 3.2F, 2.75F, 3.4F}; // front, right, back, left

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 6, t.extent = 15;
    std::vector<Knot> dense;
    const auto add = [&](float x, float y, float z, float width) {
        dense.push_back({x, y, z, width, 0});
    };
    // Turned by a quarter for every leaf.
    float height = deck;
    for (int i = 0; i < 4; ++i) {
        const float turn = static_cast<float>(i) * pi / 2, c = std::cos(turn), s = std::sin(turn);
        const float r = leaf[static_cast<std::size_t>(i)],
                    before = lane + leaf[static_cast<std::size_t>((i + 3) % 4)], out = lane + r;
        const float next = height > 0 ? 0.F : deck;
        const auto put = [&](float x, float y, float z, float width) {
            add(x * c - y * s, x * s + y * c, z, width);
        };
        for (float x = -before; x < out; x += .1F) put(x, -lane, height, 1.12F);
        const int steps = static_cast<int>(1.5F * pi * r / .1F);
        for (int k = 0; k < steps; ++k) {
            const float along_ = static_cast<float>(k) / static_cast<float>(steps),
                        a = pi / 2 - along_ * 1.5F * pi;
            put(out + r * std::cos(a), -out + r * std::sin(a),
                mix(height, next, smooth(.08F, .92F, along_)),
                1.12F + .22F * smooth(0, .2F, along_) * smooth(1, .8F, along_));
        }
        height = next;
    }
    auto &road = t.road("route", Path::points(dense, true));
    const auto at = [&](float x, float y) { return road.path.where({x, y}); };
    // The bridge decks are a layer of their own.
    road.level.set(at(-3.F, -lane), at(3.F, -lane), 1),
        road.level.set(at(3.F, lane), at(-3.F, lane), 1);
    t.start = at(lane + .1F, 3.9F);
    t.checkpoints = {
        at(lane + 2 * leaf[1], lane + leaf[1]), at(-lane - leaf[2], lane + 2 * leaf[2]),
        at(-lane - 2 * leaf[3], -lane - leaf[3]), at(lane + leaf[0], -lane - 2 * leaf[0])};
    t.boosters(road, at(-lane, 2.6F), 0, 3), t.boosters(road, at(1.9F, lane), 0, 3);
    t.fall = [](P2) { return -.15F; };
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    // A clear night with a big moon.
    sun(s, 38, 50, {.16F, .2F, .34F}, rgb(0x141c3a), rgb(0x3a2a55), .03F);
    s.exposure = 1.25F, s.saturation = 1.05F, s.bloom = .35F, s.bloom_from = .9F;
    w.shadow_color = 0x202028;
    const Road &road = t.route();
    const auto at = [&](float x, float y) { return road.path.where({x, y}); };
    const V pink = rgb(0xff2f92), cyan = rgb(0x18d5ff), amber = rgb(0xffa026),
            green = rgb(0x35ff7a);
    const std::array<V, 4> tint{pink, cyan, green, amber};

    Land ground(t, [](P2 p) { return -.02F + .02F * fbm(p.x, p.y, 2, 3); }, .3F, 1.3F);
    ground.skip("route", at(-2.5F, -lane), at(2.5F, -lane)),
        ground.skip("route", at(2.5F, lane), at(-2.5F, lane));
    // City floor: grass within the leaves, streets and yards outside.
    const auto in_leaf = [](P2 p, float grow) {
        for (int i = 0; i < 4; ++i) {
            const float a = static_cast<float>(i) * pi / 2,
                        radius = leaf[static_cast<std::size_t>(i)], c = lane + radius;
            const P2 centre{c * std::cos(a) + c * std::sin(a), c * std::sin(a) - c * std::cos(a)};
            if (length(p - centre) < radius + grow) return i;
        }
        return -1;
    };
    const int soil = s.add([in_leaf](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float fine = fbm(p.x * 20.F, p.y * 20.F, 3, 4);
        if (in_leaf(p, .1F) >= 0) {
            l.color =
                mix(rgb(0x31502f), rgb(0x4c7040), fbm(p.x * 2, p.y * 2, 3, 6)) * (.6F + .8F * fine);
            return;
        }
        const float block = std::min(to_line(p.x + .4F, 2.4F), to_line(p.y + .4F, 2.4F));
        l.color = rgb(0x4a4b52) * (.8F + .35F * fine);
        if (block > .28F && block < .34F) l.color = l.color * 1.35F; // kerb
        if (block > .34F)
            l.color = rgb(0x6b6a6e) * (.75F + .3F * fine) *
                      (std::min(to_line(p.x, .2F), to_line(p.y, .2F)) < .006F ? .7F : 1.F);
        else if (block < .012F && fract((p.x + p.y) / .3F) < .5F)
            l.color = rgb(0xb7b49f);
        const float wet = smooth(.45F, .62F, fbm(p.x * 1.3F, p.y * 1.3F, 3, 40));
        l.mirror = .16F * wet, l.rough = .05F;
    });
    ground.lay(m, soil, {-19, -19}, {19, 19}, .08F);

    Asphalt look;
    look.color = rgb(0x3b3c42), look.mirror = .2F, look.shine = .3F, look.patches = .3F,
    look.cracks = .2F, look.marks.wear = .15F, look.marks.edge = .032F;
    const int tar = s.add(asphalt(look));
    pave(m, road, tar);
    const int slab = s.add(concrete(rgb(0x77757c), .5F)), dark = s.add(plain(rgb(0x25262b))),
              steel = s.add(metal(rgb(0x7d828c), .3F));

    // Two bridges on pillars.
    for (const float side : {-1.F, 1.F}) {
        const float from = at(-side * -2.7F, side * lane), to = at(side * -2.7F, side * lane);
        pave(m, road, slab, {.from = from, .to = to, .lift = -.01F, .beyond = .1F, .thick = .07F});
        for (const float x : {-2.2F, -.02F, 2.2F})
            m.use(slab), m.block(place(P2{x, side * lane}, -.1F), {.14F, .9F, deck}, .03F);
    }
    // The old motorway goes on behind barriers, where the city waits for the race to end.
    Asphalt old = look;
    old.color = rgb(0x46474d), old.marks.centre = .02F, old.mirror = .12F;
    const int worn = s.add(asphalt(old));
    const CarParts parts = car_parts(w, true);
    const std::array<int, 6> bodies{
        s.add(gloss(rgb(0x8f1f25), .12F)), s.add(gloss(rgb(0x2a4d80), .12F)),
        s.add(gloss(rgb(0xd7d7d2), .12F)), s.add(gloss(rgb(0x2c2e33), .15F)),
        s.add(gloss(rgb(0xcf9f2d), .12F)), s.add(gloss(rgb(0x3d6f58), .12F))};
    for (int i = 0; i < 4; ++i) {
        const Frame f = Frame{}.turned(static_cast<float>(i) * pi / 2);
        const bool high = i % 2 == 0;
        for (const float side : {-lane, lane}) {
            const float start =
                lane + leaf[static_cast<std::size_t>(side < 0 ? i : (i + 1) % 4)] + 1.1F;
            for (float x = start; x < 17; x += .5F) {
                const auto h = [&](float a) {
                    return high ? deck * smooth(9.5F, start, a) + .012F : .012F;
                };
                const std::array<V, 4> c{
                    f.at({x, side - .55F, h(x)}), f.at({x + .5F, side - .55F, h(x + .5F)}),
                    f.at({x + .5F, side + .55F, h(x + .5F)}), f.at({x, side + .55F, h(x)})};
                const std::array<V, 4> place_{V{x, -.55F, 1.1F}, V{x + .5F, -.55F, 1.1F},
                                              V{x + .5F, .55F, 1.1F}, V{x, .55F, 1.1F}};
                m.use(worn), m.flat(c, place_);
                if (high && h(x) > .03F)
                    m.use(slab),
                        m.flat({f.at({x, side - .57F, -.1F}), f.at({x + .5F, side - .57F, -.1F}),
                                f.at({x + .5F, side - .57F, h(x + .5F)}),
                                f.at({x, side - .57F, h(x)})}),
                        m.flat({f.at({x + .5F, side + .57F, -.1F}), f.at({x, side + .57F, -.1F}),
                                f.at({x, side + .57F, h(x)}),
                                f.at({x + .5F, side + .57F, h(x + .5F)})});
                if (x > start + .7F && x < start + 5.5F)
                    for (const float row : {-.25F, .25F})
                        if (r.chance(.8F)) {
                            const Vehicle kind = std::array{
                                Vehicle::saloon, Vehicle::sports, Vehicle::van, Vehicle::pickup,
                                Vehicle::saloon}[static_cast<std::size_t>(r.pick(5))];
                            const Frame c_ = f.moved({x + .25F, side + row, h(x + .25F)})
                                                 .turned(side > 0 ? pi : 0.F);
                            vehicle(m, side < 0 ? c_.turned(pi) : c_, kind,
                                    bodies[static_cast<std::size_t>(r.pick(6))], parts);
                        }
            }
            // Barrier with arrows.
            const Frame b = f.moved({start + .1F, side, high ? deck : .0F});
            m.use(slab), m.block(b, {.1F, 1.2F, .12F}, .02F);
            const int arrow = s.add(glowing(tint[static_cast<std::size_t>(i)], 2.5F));
            for (float y = -.4F; y < .45F; y += .27F)
                letters(m, facing(b.at({-.055F, y, .02F}), std::atan2(f.x.y, f.x.x)),
                        side < 0 ? "<" : ">", .09F, arrow);
            Light glow;
            glow.p = b.at({-.25F, 0, .15F}), glow.color = tint[static_cast<std::size_t>(i)] * .5F,
            glow.reach = 1.6F, s.lights.push_back(glow);
        }
    }

    // Concrete barriers with a tube of light: the colour tells which leaf you are in.
    for (const auto &wall : t.walls) {
        // Low between road and viewer, or it would hide a car.
        const auto low = [&](P2 p) { return near_side(road, wall, p) ? 1 : 0; };
        for (const auto &[near, part] : split(beside(wall, .06F), low)) {
            if (part.points.size() < 2) continue;
            const float top = near ? .05F : .1F, foot = near ? .02F : .04F;
            sweep(
                m.use(slab), part,
                {{.045F, 0}, {.03F, foot}, {.016F, top}, {-.016F, top}, {-.03F, foot}, {-.045F, 0}},
                false);
        }
        const auto colour = [&](P2 q) {
            const bool middle = (std::abs(q.x) < lane + 1.5F && std::abs(q.y) < lane + .8F) ||
                                (std::abs(q.y) < lane + 1.5F && std::abs(q.x) < lane + .8F);
            const int kind = in_leaf(q, .75F);
            return middle || kind < 0 ? 4 : kind;
        };
        for (auto &[kind, line] :
             split(beside(wall, .06F, .112F), [&](P2 q) { return colour(q) + (low(q) ? 8 : 0); })) {
            if (line.points.size() < 2) continue;
            if (kind >= 8)
                for (V &p : line.points) p.z -= .05F;
            neon(w, line, kind % 8 == 4 ? rgb(0xb58cff) : tint[static_cast<std::size_t>(kind % 8)],
                 .3F, .011F, .8F, 1.7F);
        }
    }

    // What stands in the four leaves. Nothing may hide the road behind it.
    const auto heart = [&](int i) {
        const float a = static_cast<float>(i) * pi / 2,
                    c = lane + leaf[static_cast<std::size_t>(i)];
        return P2{c * std::cos(a) + c * std::sin(a), c * std::sin(a) - c * std::cos(a)};
    };
    const int trunk = s.add(bark(rgb(0x6f5a45))),
              frond = s.add(leaves(rgb(0x3f7a3c), rgb(0x6aa04a), .15F));
    const auto lamp_at = [&](V p, V color, float strength, float reach) {
        Light l;
        l.p = p, l.color = color * strength, l.reach = reach, l.size = .08F, s.lights.push_back(l);
    };
    { // Front: a palm garden round a pool.
        const P2 c = heart(0);
        const int water = s.add([](const Hit &h, Look &l) {
            l.color = rgb(0x0c5c7a),
            l.glow = rgb(0x1fb7d8) * (.5F + .4F * noise(h.p.x * 9, h.p.y * 9, 4)), l.mirror = .25F,
            bump(l, h.p, .02F, .02F, [](V q) { return noise(q.x * 14, q.y * 14, 6); });
        });
        const int rim = s.add(plain(rgb(0xcfc7bb)));
        m.use(rim), m.lathe(place(c, 0), {{.95F, 0}, {.95F, .05F}, {.85F, .05F}, {.85F, .02F}}, 40);
        m.use(water), m.cylinder(place(c, .01F), .86F, .015F, 40);
        for (int i = 0; i < 9; ++i) {
            const P2 p = c + polar(static_cast<float>(i) * 2 * pi / 9 + .2F, r(1.2F, 1.6F));
            const float high = std::min(r(.5F, .75F), ground.room(p) - .1F);
            if (high > .25F)
                palm(m, ground.frame(p), trunk, frond, high, r),
                    lamp_at(lift(p, .06F) + V{.1F, -.1F, 0}, pink, .22F, 1.3F);
        }
    }
    { // Right: a filling station with a flat roof.
        const Frame f = place(heart(1), 0, .3F);
        const int white = s.add(plain(rgb(0xe9e9ec), .03F)),
                  under = s.add(glowing({.9F, .97F, 1}, 1.6F)), pump = s.add(gloss(rgb(0xd8302a)));
        m.use(white), m.box(f, {-.95F, -.65F, .42F}, {.95F, .65F, .5F});
        m.use(under), m.box(f, {-.85F, -.55F, .412F}, {.85F, .55F, .419F});
        neon(w,
             {{f.at({-.96F, -.66F, .46F}), f.at({.96F, -.66F, .46F}), f.at({.96F, .66F, .46F}),
               f.at({-.96F, .66F, .46F})},
              true},
             cyan, .3F);
        for (const float x : {-.6F, .6F}) {
            m.use(steel), m.cylinder(f.moved({x, 0, 0}), .03F, .42F, 10);
            for (const float y : {-.2F, .2F})
                m.use(pump), m.block(f.moved({x, y, 0}), {.12F, .08F, .17F}, .01F);
        }
        lamp_at(f.at({0, 0, .36F}), {.9F, .97F, 1}, 1.1F, 2.2F);
        vehicle(m, f.moved({-.3F, .15F, .0F}), Vehicle::saloon, bodies[2], parts),
            vehicle(m, f.moved({.35F, -.3F, 0}), Vehicle::pickup, bodies[4], parts);
        const Windows shop{.wall = rgb(0x9aa0a8),
                           .lit = rgb(0xdff2ff),
                           .share = 1,
                           .strength = 1.2F,
                           .width = .3F,
                           .height = .3F,
                           .fill_x = .85F,
                           .fill_y = .7F};
        m.use(s.add(windows(shop))),
            m.box(f.moved({-.2F, 1.35F, 0}), {-.7F, -.25F, 0}, {.7F, .25F, .3F});
        letters(m, facing(f.at({.0F, 1.08F, .32F}), pi / 2 + .3F), "24H DINER", .16F,
                s.add(glowing(cyan, 3)), .5F, .01F);
    }
    { // Back: the sign everybody knows. Low, so that it does not hide the road behind it.
        const V foot = lift(heart(2), 0);
        m.use(steel), m.rod(foot, foot + V{0, 0, .4F}, .035F, 10);
        const Frame f = facing(foot + V{0, 0, .62F}, uv_yaw + pi / 2);
        m.use(dark), m.prism(f.moved({0, 0, -.03F}), rounded_box({1.0F, .3F}, .08F), .03F);
        letters(m, f.moved({.22F, -.11F, 0}), "CLOVER", .22F, s.add(glowing(green, 3.2F)), .5F,
                .01F);
        const int lucky = s.add(glowing(green, 3.2F));
        for (int i = 0; i < 4; ++i)
            m.use(lucky), m.torus(f.moved({-.76F, 0, .012F})
                                      .turned(static_cast<float>(i) * pi / 2 + pi / 4)
                                      .moved({.085F, 0, 0}),
                                  .06F, .012F, 18, 6);
        lamp_at(foot + V{.25F, -.25F, .6F}, green, .9F, 2.6F);
        for (int i = 0; i < 10; ++i) {
            const P2 p = heart(2) + polar(r(0, 6.2F), r(.8F, 1.9F));
            const float high = std::min(r(.4F, .7F), ground.room(p) - .1F);
            if (high > .3F) broadleaf(m, ground.frame(p), trunk, frond, high, r, .8F);
        }
    }
    { // Left: a car park.
        const Frame f = place(heart(3), 0, .1F);
        const int bay = s.add([](const Hit &h, Look &l) {
            l.color = rgb(0x47484e) * (.85F + .3F * noise(h.t.x * 20, h.t.y * 20));
            if (to_line(h.t.x + .18F, .36F) < .01F && std::abs(h.t.y) > .35F)
                l.color = rgb(0xd8d6cb);
            l.mirror = .1F, l.rough = .05F;
        });
        m.use(bay), m.box(f, {-1.98F, -1.05F, -.05F}, {1.98F, 1.05F, .02F});
        for (int x = -5; x <= 4; ++x)
            for (const float y : {-.72F, .72F})
                if (r.chance(.75F))
                    vehicle(m,
                            f.moved({static_cast<float>(x) * .36F + .18F, y, .02F})
                                .turned(pi / 2 * (r.chance(.5F) ? 1.F : -1.F)),
                            r.chance(.3F)   ? Vehicle::van
                            : r.chance(.5F) ? Vehicle::saloon
                                            : Vehicle::sports,
                            bodies[static_cast<std::size_t>(r.pick(6))], car_parts(w), .86F);
        for (const float x : {-1.F, 1.F})
            lamp_post(w, f.at({x, 0, 0}), .1F + pi / 2, steel, s.add(glowing({1, .75F, .4F}, 4)),
                      {1, .7F, .36F}, 1.5F, .62F, 2.6F);
        neon(w,
             {{f.at({-1.98F, -1.05F, .03F}), f.at({1.98F, -1.05F, .03F}),
               f.at({1.98F, 1.05F, .03F}), f.at({-1.98F, 1.05F, .03F})},
              true},
             amber, .2F, .008F, 1.F);
    }

    // The city around. Towers rise where they hide nothing, roofs lie elsewhere.
    std::vector<int> walls;
    for (int i = 0; i < 7; ++i) {
        const std::array<V, 4> coat{rgb(0x4a4652), rgb(0x5b4a48), rgb(0x3d4658), rgb(0x57525e)};
        const std::array<V, 5> light{rgb(0xffcf86), rgb(0xffe3b0), rgb(0x9fd8ff), rgb(0xff9ac8),
                                     rgb(0xffb45c)};
        walls.push_back(s.add(windows({.wall = coat[static_cast<std::size_t>(i % 4)],
                                       .lit = light[static_cast<std::size_t>(i % 5)],
                                       .share = r(.25F, .55F),
                                       .strength = 1.5F,
                                       .width = r(.1F, .16F),
                                       .height = r(.13F, .18F),
                                       .fill_x = r(.5F, .8F),
                                       .seed = i + 3})));
    }
    const int roof = s.add(plain(rgb(0x3a3940), .2F)), machine = s.add(plain(rgb(0x6a6a72), .1F));
    const std::array<std::string, 8> words{"HOTEL", "JAZZ",   "NOODLES", "RADIO",
                                           "BOWL",  "ARCADE", "LOANS",   "TAXI"};
    int named = 0;
    for (int gx = -8; gx <= 7; ++gx)
        for (int gy = -8; gy <= 7; ++gy) {
            const P2 c{(static_cast<float>(gx) + .5F) * 2.4F - .4F,
                       (static_cast<float>(gy) + .5F) * 2.4F - .4F};
            if (std::abs(to_uv(c).y) > 16) continue;
            for (const float ox : {-.44F, .44F})
                for (const float oy : {-.44F, .44F}) {
                    const P2 p = c + P2{ox, oy};
                    float gap = 9, room = 9;
                    for (const float ax : {-.44F, 0.F, .44F})
                        for (const float ay : {-.44F, 0.F, .44F})
                            gap = std::min(gap, ground.gap(p + P2{ax, ay})),
                            room = std::min(room, ground.room(p + P2{ax, ay}));
                    if (gap < .3F || in_leaf(p, .6F) >= 0 ||
                        std::min(std::abs(p.x), std::abs(p.y)) < lane + 1.F)
                        continue;
                    const float far = std::max(0.F, length(p) - 6);
                    const float high = std::min(room - .12F, r(.4F, 1.1F) + far * r(.1F, .42F));
                    if (high < .16F) continue;
                    const V size{r(.62F, .84F), r(.62F, .84F), high};
                    tower(m, place(p, 0), size,
                          {walls[static_cast<std::size_t>(r.pick(7))], roof, machine, .03F,
                           r.pick(3) + 1},
                          r);
                    if (high > .5F && room - high > .4F && ground.gap(p) < 3.2F && named < 16 &&
                        r.chance(.6F)) {
                        // A sign on the roof, towards the viewer.
                        const V color =
                            std::array{pink, cyan, amber, green,
                                       rgb(0xff4a3a)}[static_cast<std::size_t>(named % 5)];
                        const std::string word = words[static_cast<std::size_t>(named++ % 8)];
                        const Frame sign = facing(lift(p, high + .1F), uv_yaw + pi / 2);
                        const float tall = std::min(.24F, .95F / text_width(word, 1));
                        m.use(steel);
                        for (const float x : {-.3F, .3F})
                            m.rod(sign.at({x, -.1F, -.02F}), sign.at({x, tall, -.02F}), .008F);
                        letters(m, sign, word, tall, s.add(glowing(color, 3)), .5F, .012F);
                        lamp_at(sign.at({0, .1F, .3F}), color, .5F, 1.8F);
                    }
                }
            // Street lamps at the crossings.
            const P2 corner = c + P2{-1.F, -1.F};
            if (ground.gap(corner) > .35F && in_leaf(corner, .5F) < 0 && ground.room(corner) > .65F)
                lamp_post(w, lift(corner, 0), r(0, 6.F), steel, s.add(glowing({1, .8F, .5F}, 4)),
                          {1, .74F, .42F}, 1.3F, .55F, 2.6F);
        }

    start_gantry(w, {.post = steel, .board = dark, .checks = checker(w), .lamp = dark});
    start_marks(w, s.add(plain(rgb(0xe8e6de))), checker(w));
    const auto line = road.path.at(t.start);
    for (const float side : {-.5F, .5F})
        lamp_at(line.beside(side, .56F), {1, .95F, .85F}, .7F, 1.8F);
    paint_records(w);
}

const Register add{{21, "cloverleaf", "Neon Cloverleaf", "Motorway at midnight",
                    "One lap takes in all four leaves of the interchange, twice over the bridge "
                    "and twice below it. The light tells you which leaf you are in.",
                    3,
                    "four long turns to the right, two bridges crossed over and under, wet asphalt",
                    layout, dress}};

} // namespace

} // namespace studio
