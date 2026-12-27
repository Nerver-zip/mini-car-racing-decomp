#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

constexpr float street = 3.09F; // between two streets of the yard
constexpr float side_ = .65F; // half the width of a street
constexpr float deck = .52F; // of the ship above the quay
constexpr float stern = 8.1F; // where the ramp comes aboard
const P2 west = uv(-4.75F, -.75F);
P2 node(int x, int y) {
    return west + P2{street * static_cast<float>(x), street * static_cast<float>(y)};
}

// A square with cut corners, the first of them at +x +y.
std::vector<P2> square(P2 middle, float half, const std::array<float, 4> &cut) {
    std::vector<P2> points;
    for (std::size_t i = 0; i < 4; ++i) {
        const float a = static_cast<float>(i) * pi / 2, c = std::cos(a), d = std::sin(a);
        for (const P2 &p : {P2{half, half - cut[i]}, P2{half - cut[i], half}})
            points.push_back(middle + P2{p.x * c - p.y * d, p.x * d + p.y * c});
    }
    return points;
}

// The yard is one paved square with four blocks of containers in it, so every
// shortest way through its streets is equally long. The way back leads up a
// ramp, over the deck of a ship and off its open bow.
void layout(Work &w) {
    Track &t = w.track;
    t.theme = 2, t.extent = 15, t.laps = 3;
    const auto corner = [](P2 p, float r) { return Knot{p.x, p.y, 0, 1.F, r}; };
    const P2 in = node(0, 0), out = node(2, 2);
    std::vector<Knot> k{at_uv(-9.F, -.75F, 0, 1.16F, 2.F),
                        at_uv(-5.3F, -.75F, 0, 1.16F, 0),
                        corner(in, 1.F),
                        corner(node(1, 0), .75F),
                        corner(node(1, 1), .75F),
                        corner(node(2, 1), .75F),
                        corner(out, 1.F),
                        at_uv(4.6F, -.75F, 0, 1.16F, 0)};
    const auto put = [&](float u, float v, float z, float r, float width = 1.16F) {
        k.push_back(at_uv(u, v, z, width, r));
    };
    put(8.4F, -.75F, 0, 1.8F), put(11.7F, 1.6F, 0, 1.9F), put(12.3F, 6.3F, 0, 1.75F),
        put(10.4F, 6.3F, 0, .2F), put(stern, 6.3F, deck, .2F);
    put(-4.9F, 6.3F, deck, 1.F), put(-5.5F, 6.3F, deck + .1F, .2F),
        put(-6.4F, 6.3F, deck - .32F, .2F, 1.2F), put(-8.2F, 6.3F, .05F, 1.8F, 1.2F),
        put(-11.F, 4.3F, 0, 1.8F), put(-11.2F, 1.4F, 0, 1.7F);
    auto &road = t.road(
        "quay",
        Path::corners(k, true, .35F)
            .graded({.floor = 0, .keep = {{uv(-5.9F, 6.3F), 1.2F}, {uv(-.4F, -.75F), 5.6F}}}));
    const auto find = [&](P2 q, float z = 0) {
        float best = 1e9F, found = 0;
        for (float a = 0; a < road.path.length(); a += .02F)
            if (const float d = length(road.path.at(a).p - lift(q, z)); d < best)
                best = d, found = a;
        return found;
    };
    road.gap.set(find(uv(-5.53F, 6.3F), deck + .1F), find(uv(-6.38F, 6.3F), deck - .3F), 1);
    const float a = find(in), b = find(out);
    t.no_lines.push_back({a - 1.F, b + 1.F, 0, 0});
    // One surface for all streets, so that no joint can open below a car.
    Area yard;
    yard.name = "yard", yard.z = [](P2) { return 0.F; }, yard.reach = .02F;
    yard.outline = square(node(1, 1), street + side_, {.84F, .4F, .84F, .4F});
    for (const auto &[x, y] : {std::pair{0, 0}, {1, 0}, {0, 1}, {1, 1}})
        yard.holes.push_back(square(node(x, y) + P2{street / 2, street / 2}, street / 2 - side_,
                                    {.2F, .2F, .2F, .2F}));
    t.areas.push_back(yard);
    const auto side = [&](std::vector<P2> points) {
        std::vector<Knot> way;
        for (const P2 &p : points) way.push_back(corner(p, .75F));
        t.road("street" + std::to_string(t.branches.size()), Path::corners(way, false, .35F))
            .no_deck = true;
        t.branches.push_back({t.branches.size() + 1, a, b, {}});
    };
    side({node(0, 0), node(0, 2), node(2, 2)});
    side({node(0, 0), node(2, 0), node(2, 2)});
    side({node(0, 0), node(0, 1), node(1, 1), node(1, 2), node(2, 2)});
    t.start = find(uv(-7.6F, -.75F));
    t.checkpoints = {find(uv(7.4F, -.75F)), find(uv(11.9F, 3.4F)), find(uv(1.F, 6.3F), deck),
                     find(uv(-11.F, 3.4F))};
    t.boosters(road, find(uv(5.F, 6.3F), deck), 0, 3);
    t.fall = [](P2) { return -.6F; };
}

constexpr float quay_edge = 5.05F; // the basin lies beyond, between two moles
bool wet(P2 p) {
    const P2 q = to_uv(p);
    return (q.y > quay_edge && q.x > -6.1F && q.x < stern + .1F) || q.y > 8.3F;
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    sun(s, 24, 40, {3.F, 2.65F, 2.15F}, rgb(0x5f8fd0), rgb(0xb8c4cc), .03F);
    s.saturation = 1.08F;

    Land quay(t, [](P2) { return 0.F; }, .05F, .06F);
    quay.open_view(false);

    // ---- ground and water
    const int ground = s.add([](const Hit &h, Look &l) {
        const P2 p = flat(h.p), q = p - west;
        const float n = fbm(p.x * .7F, p.y * .7F, 5, 2), fine = fbm(p.x * 24, p.y * 24, 4, 3);
        const int a = static_cast<int>(std::floor(q.x / .92F)),
                  b = static_cast<int>(std::floor(q.y / .92F));
        V c = mix(rgb(0xb3ada2), rgb(0x969289), n) * (.93F + .09F * hash(a, b, 4)) *
              (.84F + .24F * fine);
        if (std::min(to_line(q.x, .92F), to_line(q.y, .92F)) < .01F) c = c * .68F;
        c = mix(c, rgb(0x55504c), .5F * smooth(.6F, .74F, fbm(p.x * 1.6F, p.y * 1.6F, 5, 5)));
        if (const P2 g = to_uv(p);
            g.y > quay_edge - .28F && g.y < quay_edge - .1F && g.x > -6.4F && g.x < stern + .4F)
            c = fract((g.x + g.y) * 3) < .5F ? rgb(0xe0aa20)
                                             : rgb(0x2a2a2c); // the edge of the quay
        l.color = c, l.shine = .15F;
    });
    s.material(ground).hole = [](V p, V) { return wet(flat(p)); };
    m.use(ground).flat(
        {{-26, -26, -.008F}, {26, -26, -.008F}, {26, 26, -.008F}, {-26, 26, -.008F}});
    const int sea = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const float n = fbm(q.x * .5F, q.y * 1.3F, 4, 6);
        l.color = mix(rgb(0x1c7c86), rgb(0x0f5a72), n), l.mirror = .2F, l.shine = .9F,
        l.shine_size = 60;
        l.color =
            mix(l.color, rgb(0xd8eeee), .75F * smooth(.67F, .72F, fbm(q.x * 2.F, q.y * 6.F, 5, 7)));
        bump(l, h.p, .02F, .05F, [](V p) { return fbm(p.x * 4, p.y * 4, 4, 8); });
    });
    m.use(sea).flat({{-40, -40, -.36F}, {40, -40, -.36F}, {40, 40, -.36F}, {-40, 40, -.36F}});
    const int wall_ = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x8c8478), rgb(0x3f5a48),
                      smooth(-.12F, -.34F, h.p.z + .1F * (fbm(h.p * 5.F, 3, 9) - .5F))) *
                  (.75F + .4F * fbm(h.p * 11.F, 3, 10));
    }),
              tyre = s.add(plain(rgb(0x2a2a2c), .15F)), iron = s.add(plain(rgb(0x3a3f47), .15F));
    const auto side = [&](P2 a, P2 b) {
        const V p = lift(uv(a.x, a.y), -.008F), q = lift(uv(b.x, b.y), -.008F), d{0, 0, .4F};
        m.use(wall_).flat({p, q, q - d, p - d}), m.flat({q, p, p - d, q - d});
    };
    side({-6.1F, quay_edge}, {stern + .1F, quay_edge}), side({-6.1F, 8.3F}, {-6.1F, quay_edge}),
        side({stern + .1F, quay_edge}, {stern + .1F, 8.3F}), side({-24, 8.3F}, {-6.1F, 8.3F}),
        side({stern + .1F, 8.3F}, {24, 8.3F});
    for (float u = -5.5F; u < stern; u += 1.25F) {
        const V p = lift(uv(u, quay_edge - .17F));
        m.use(iron).lathe(
            place(p),
            {{.05F, 0}, {.04F, .02F}, {.035F, .07F}, {.06F, .085F}, {.06F, .105F}, {0, .115F}}, 14);
    }

    // ---- roads: the same asphalt everywhere, lines only at the outer edges
    const int tar = s.add([](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float n = fbm(p.x * .9F, p.y * .9F, 5, 12), fine = noise(p.x * 55, p.y * 55, 13),
                    crack = std::abs(fbm(p.x * 1.4F, p.y * 1.4F, 5, 14) - .5F);
        V c = mix(rgb(0x5e6066), rgb(0x4d4f56), n) * (.84F + .3F * fine);
        if (crack < .004F) c = c * .7F;
        l.color = c, l.shine = .15F;
    });
    const int planks_ = s.add([](const Hit &h, Look &l) {
        const float fine = fbm(h.p.x * 20, h.p.y * 20, 4, 15);
        l.color = mix(rgb(0x4f7a5a), rgb(0x7a5a40),
                      .7F * smooth(.56F, .72F, fbm(h.p.x * 1.8F, h.p.y * 1.8F, 5, 16))) *
                  (.76F + .35F * fine);
        if (to_line(h.t.x, 1.1F) < .012F) l.color = l.color * .55F;
        if (std::abs(h.t.y) < .02F && fract(h.t.x / .5F) < .5F)
            l.color = rgb(0xe8e4d6) * (.8F + .2F * fine);
        l.shine = .3F;
    }); // the green deck of the ship
    const auto find = [&](P2 q, float z = 0) {
        float best = 1e9F, found = 0;
        for (float a = 0; a < path.length(); a += .02F)
            if (const float d = length(path.at(a).p - lift(q, z)); d < best) best = d, found = a;
        return found;
    };
    const float foot = find(uv(10.6F, 6.3F)), aboard = find(uv(stern, 6.3F), deck),
                leap = find(uv(-5.53F, 6.3F), deck + .1F),
                landed = find(uv(-6.38F, 6.3F), deck - .3F), down = find(uv(-8.4F, 6.2F), .04F);
    const int ramp = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x9a9fa6), rgb(0x8a5a3c),
                      .6F * smooth(.52F, .7F, fbm(h.p.x * 2, h.p.y * 2, 5, 17))) *
                  (.8F + .3F * noise(h.p.x * 50, h.p.y * 50, 18));
        const P2 q{fract((h.t.x + h.t.y) * 13) - .5F, fract((h.t.x - h.t.y) * 13) - .5F};
        l.color = l.color * (1 + .14F * smooth(.3F, .12F, std::hypot(q.x, q.y * 2.4F)));
        if (to_line(h.t.x, .6F) < .01F) l.color = l.color * .5F;
        l.shine = .5F, l.mirror = .04F;
    });
    pave(m, road, tar, {.from = 0, .to = foot}),
        pave(m, road, ramp, {.from = foot, .to = aboard, .thick = .06F}),
        pave(m, road, planks_, {.from = aboard, .to = leap, .lift = .004F, .thick = .04F}),
        pave(m, road, ramp, {.from = landed, .to = down, .thick = .05F}),
        pave(m, road, tar, {.from = down, .to = path.length()});
    pave(m, t.areas[0], tar);
    for (const auto &block : t.areas[0].holes) { // islands of concrete below the containers
        std::vector<V> corners;
        for (const P2 &p : block) corners.push_back(lift(p, .004F));
        m.use(ground).flat(corners);
    }
    const int paint = road_paint(s, rgb(0xe8b92e), .35F), white = road_paint(s, rgb(0xe6e2d8), .3F),
              white_ = s.add(gloss(rgb(0xe4e2da), .04F, .5F)),
              red = s.add(gloss(rgb(0xc8382a), .04F, .5F)),
              yellow = s.add(gloss(rgb(0xe0a51c), .04F, .5F)),
              blue = s.add(gloss(rgb(0x2a62b0), .04F, .5F)),
              rail = s.add(metal(rgb(0xb4bac2), .15F, .25F)),
              kerb_ = s.add([](const Hit &h, Look &l) {
                  l.color = (fract(h.t.x * 2.4F) < .5F ? rgb(0xe0a51c) : rgb(0x2b2c30)) *
                            (.82F + .3F * noise(h.p * 40.F, 19));
              }),
              jersey = s.add([](const Hit &h, Look &l) {
                  l.color = (fract(h.t.x * 1.25F) < .5F ? rgb(0xcf3f30) : rgb(0xe2ddd2)) *
                            (.8F + .3F * noise(h.p * 30.F, 20));
                  if (to_line(h.t.x, .4F) < .008F) l.color = l.color * .4F;
              });
    const P2 middle = (node(0, 0) + node(2, 2)) * .5F;
    for (const auto &wall : t.walls) {
        for (const auto &[kind, line] : split(beside(wall, .045F), [&](P2 p) {
                 const P2 d = p - middle;
                 if (std::max(std::abs(d.x), std::abs(d.y)) < street + .75F) return 2;
                 float z = 0;
                 for (const auto &q : wall.points)
                     if (std::hypot(q.x - p.x, q.y - p.y) < .12F) {
                         z = q.z;
                         break;
                     }
                 return z > .03F ? 1 : 0;
             })) {
            if (line.points.size() < 2) continue;
            if (kind == 1) {
                guard_rail(m, line, white_, rail, .13F);
                continue;
            }
            if (kind == 2)
                sweep(
                    m.use(kerb_), line,
                    {{-.035F, -.02F}, {-.035F, .05F}, {-.02F, .06F}, {.035F, .06F}, {.035F, -.02F}},
                    false);
            else
                sweep(m.use(jersey), line,
                      {{-.05F, -.02F},
                       {-.05F, .035F},
                       {-.02F, .07F},
                       {-.016F, .13F},
                       {.016F, .13F},
                       {.02F, .07F},
                       {.05F, .035F},
                       {.05F, -.02F}},
                      false);
        }
        Line3 inner = beside(wall, -.075F, .009F);
        for (const auto &[kind, line] : split(inner, [&](P2 p) {
                 const P2 d = p - middle;
                 return std::max(std::abs(d.x), std::abs(d.y)) < street + .75F ? 1 : 0;
             }))
            if (!kind && line.points.size() > 1)
                sweep(m.use(paint), line, {{-.017F, 0}, {.017F, 0}}, false);
    }
    // Arrows at every crossing show both ways on.
    const auto arrow = [&](P2 p, float yaw) {
        const Frame f = place(lift(p, .008F), yaw);
        m.use(white).flat({f.at({-.2F, -.022F, 0}), f.at({.06F, -.022F, 0}), f.at({.06F, .022F, 0}),
                           f.at({-.2F, .022F, 0})}),
            m.flat({f.at({.05F, -.075F, 0}), f.at({.2F, 0, 0}), f.at({.05F, .075F, 0}),
                    f.at({.05F, 0, 0})});
    };
    for (int x = 0; x < 3; ++x)
        for (int y = 0; y < 3; ++y) {
            if (x < 2) arrow(node(x, y) + P2{street / 2, 0}, 0);
            if (y < 2) arrow(node(x, y) + P2{0, street / 2}, pi / 2);
        }

    // ---- containers
    std::vector<int> colors;
    for (const auto c : {0xc23b2cU, 0x2560a8U, 0xe07a1eU, 0x2f8a55U, 0xe3dfd4U, 0xe2b32aU,
                         0x7a2f3cU, 0x2b9aa0U, 0x56616eU, 0xd9688aU})
        colors.push_back(s.add(corrugated(rgb(c), .035F, .22F)));
    const int edge = s.add(plain(rgb(0x55585e), .15F));
    constexpr float k = 1.25F, long_ = .775F, wide = .302F, high = .3125F;
    const auto box = [&](const Frame &f, int color) {
        container(m, f, colors[static_cast<std::size_t>(color)],
                  color == 4 ? edge : colors[static_cast<std::size_t>(color)], k);
        static const std::array<const char *, 6> names{"NORDIC", "MARU",    "ATLAS",
                                                       "DELTA",  "OCEAN 7", "PICO"};
        if (color % 3 != 1)
            letters(m, facing(f.at({0, -.1205F * k, .075F * k}), std::atan2(f.y.y, f.y.x)),
                    names[static_cast<std::size_t>(color % 6)], .1F, color == 4 ? blue : white_);
    };
    const auto stack = [&](P2 p, int most, float yaw = 0, float base = 0, bool mixed = true) {
        int color = r.pick(static_cast<int>(colors.size()));
        for (int i = 0; i < most; ++i)
            box(place(lift(p, base + high * static_cast<float>(i)), yaw + r(-.008F, .008F)), color),
                color = mixed && r.chance(.75F) ? r.pick(static_cast<int>(colors.size())) : color;
    };
    std::vector<P2> kept; // places that must stay free: cranes, buildings
    const std::array<float, 2> crane_at{-3.7F, 5.F};
    for (const float u : crane_at)
        for (const float v : {2.95F, 4.45F})
            for (const float x : {-.75F, .75F}) kept.push_back(uv(u + x, v));
    const auto clear = [&](P2 p, float need) {
        if (quay.gap(p) < need || wet(p)) return false;
        for (const P2 &q : kept)
            if (length(p - q) < need + .3F) return false;
        return true;
    };
    const auto slot = [&](P2 p, bool yard) { // how many containers may stand here
        for (const float x : {-.5F, .5F})
            for (const float y : {-.5F, .5F})
                if (const P2 q = p + P2{long_ * x, wide * y};
                    quay.gap(q) < (yard ? .07F : .16F) || wet(q) || to_uv(q).y > quay_edge - .35F)
                    return 0;
        for (const P2 &q : kept)
            if (std::abs(q.x - p.x) < long_ / 2 + .12F && std::abs(q.y - p.y) < wide / 2 + .12F)
                return 0;
        const float room = std::min(
            {quay.room(p), quay.room(p + P2{long_ * .45F, 0}), quay.room(p - P2{long_ * .45F, 0})});
        return static_cast<int>(std::clamp((room + (yard ? .2F : .13F)) / high, 0.F, 4.F));
    };
    for (int x = -8; x < 10; ++x)
        for (int y = -8; y < 10; ++y) {
            const P2 low = node(x, y) + P2{.58F, .58F};
            const bool yard = x >= 0 && x < 2 && y >= 0 && y < 2;
            if (const P2 q = to_uv(low + P2{.8F, .8F}); std::abs(q.x) > 14.5F || std::abs(q.y) > 9)
                continue;
            const int all = yard ? 4 : 1 + r.pick(4);
            bool any = false;
            for (int i = 0; i < 2; ++i)
                for (int j = 0; j < 5; ++j) {
                    const P2 p =
                        low + P2{.02F + long_ / 2 + (long_ + .02F) * static_cast<float>(i),
                                 .035F + wide / 2 + (wide + .005F) * static_cast<float>(j)};
                    const int n = std::min(slot(p, yard), std::max(yard ? 1 : 0, all - r.pick(3)));
                    if (n > 0) stack(p, n), any = true;
                }
            if (any && quay.gap(low + P2{-.16F, .3F}) > .1F && !wet(low + P2{-.16F, .3F}))
                letters(m, place(lift(low + P2{-.12F, .3F}, .002F), -pi / 2),
                        std::string(1, static_cast<char>('A' + (x + 8) % 26)) +
                            std::to_string(y + 9),
                        .2F, white, .5F);
        }

    for (const auto &[x, y] : {std::pair{0, 0}, {1, 0}, {0, 1}, {1, 1}}) // one for each block
        box(place(lift(node(x, y) + P2{street / 2, street / 2}), x == y ? 0 : pi / 2),
            std::array{5, 0, 3, 1}[static_cast<std::size_t>(x + 2 * y)]);

    // ---- the ship
    const int hull = s.add([](const Hit &h, Look &l) {
        const float z = h.p.z, n = fbm(h.p * 3.F, 4, 31);
        V c = z > .3F ? rgb(0x1f3f78) : z > .25F ? rgb(0xe8e4da) : rgb(0xa8322a);
        c = mix(c, rgb(0x7a4a30), .5F * smooth(.6F, .75F, n));
        l.color = c * (.86F + .2F * fbm(h.p * 14.F, 3, 32)), l.shine = .5F, l.mirror = .04F;
        if (to_line(h.p.x + h.p.y, 1.F) < .006F) l.color = l.color * .75F;
    });
    const int floor_ = s.add([](const Hit &h, Look &l) {
        l.color =
            mix(rgb(0x3f8a64), rgb(0x7a5a40), .6F * smooth(.58F, .72F, fbm(h.p * 2.F, 5, 33))) *
            (.8F + .3F * fbm(h.p * 16.F, 3, 34)),
        l.shine = .2F;
    });
    {
        const Frame f = place(lift(uv(0, 0)), uv_yaw);
        // Both ends are open for cars: a stern as low as the ramp that leads aboard, and
        // the bow. The deck rises and falls with the road, so that it never covers it.
        constexpr float bow = -5.62F, near_ = 5.5F, far_ = 8.4F;
        constexpr int parts = 96;
        std::array<P2, parts + 1> top; // along the ship, and up
        for (int i = 0; i <= parts; ++i) {
            const float u = mix(bow, stern, static_cast<float>(i) / parts);
            const float on = std::clamp(u, -5.5F, stern);
            top[static_cast<std::size_t>(i)] = {u, path.at(find(uv(on, 6.3F), deck)).p.z - .012F};
        }
        const auto deck_at = [&](float u) {
            const auto i = static_cast<std::size_t>(
                std::clamp((u - bow) / (stern - bow), 0.F, 1.F) * parts + .5F);
            return top[i].y;
        };
        for (std::size_t i = 0; i < parts; ++i) {
            const P2 a = top[i], b = top[i + 1];
            m.use(hull).flat({f.at({a.x, near_, -.4F}), f.at({b.x, near_, -.4F}),
                              f.at({b.x, near_, b.y}), f.at({a.x, near_, a.y})}),
                m.flat({f.at({b.x, far_, -.4F}), f.at({a.x, far_, -.4F}), f.at({a.x, far_, a.y}),
                        f.at({b.x, far_, b.y})});
            m.use(floor_).flat({f.at({a.x, near_, a.y}), f.at({b.x, near_, b.y}),
                                f.at({b.x, far_, b.y}), f.at({a.x, far_, a.y})});
        }
        for (const auto &[from, to, end] :
             {std::tuple{near_, far_, top.back()}, std::tuple{far_, near_, top.front()}})
            m.use(hull).flat({f.at({end.x, from, -.4F}), f.at({end.x, to, -.4F}),
                              f.at({end.x, to, end.y}), f.at({end.x, from, end.y})});
        Line3 rim;
        rim.points.push_back(f.at({stern - .02F, 7.05F, deck_at(stern)}));
        for (std::size_t i = parts; i > 0; i -= 4)
            rim.points.push_back(f.at({top[i].x - .02F, far_ - .02F, top[i].y}));
        rim.points.push_back(f.at({bow + .02F, far_ - .02F, top[0].y}));
        sweep(m.use(white_), rim, {{-.02F, 0}, {-.02F, .13F}, {.02F, .13F}, {.02F, 0}}, false);
        letters(m, facing(f.at({-2.9F, 5.49F, .31F}), uv_yaw + pi / 2), "LITTLE GIANT", .14F,
                white_);
        for (float u = -5.2F; u < stern; u += 1.45F)
            m.use(tyre).lathe(Frame{f.at({u, 5.47F, .02F}), f.x, {0, 0, 1}, f.y * -1.F},
                              {{.06F, 0}, {.12F, 0}, {.13F, .03F}, {.12F, .06F}, {.06F, .06F}}, 18);
        // Cargo on the far side of the road, where nothing is hidden by it.
        for (int i = 0; i < 12; ++i)
            for (int j = 0; j < 4; ++j) {
                const float u = -4.9F + (long_ + .03F) * static_cast<float>(i) +
                                (i > 3 ? .28F : 0) + (i > 7 ? .28F : 0),
                            v = 7.16F + wide * static_cast<float>(j) * 1.02F;
                stack(uv(u, v),
                      1 + j / 2 + (hash(i / 2, j, 35) > .4F ? 1 : 0) +
                          (hash(i / 2, j, 36) > .6F ? 1 : 0),
                      uv_yaw, std::min(deck_at(u - long_ / 2), deck_at(u + long_ / 2)));
            }
        // The bridge.
        const Frame g = f.moved({7.F, 7.65F, deck_at(6.F)});
        m.use(white_).box(g, {-.95F, -.62F, -.3F}, {.95F, .62F, .5F}),
            m.box(g, {-.85F, -.6F, .5F}, {.85F, .56F, .86F}),
            m.box(g, {-1.1F, -.66F, .86F}, {1.1F, .5F, 1.2F}),
            m.use(blue).box(g, {-1.12F, -.68F, 1.2F}, {1.12F, .52F, 1.25F});
        const int pane = s.add([](const Hit &h, Look &l) {
            l.color =
                mix(rgb(0x23465c), rgb(0x6fa0b4), smooth(.2F, .9F, fract(h.p.z * 2 + h.p.x * .4F))),
            l.mirror = .2F, l.shine = .8F;
        });
        m.use(pane).box(g, {-1.06F, -.67F, .97F}, {1.06F, -.655F, 1.13F});
        for (float x = -.8F; x < .85F; x += .2F) {
            m.use(pane).cylinder(Frame{g.at({x, -.612F, .34F}), g.x, {0, 0, 1}, g.y * -1.F}, .045F,
                                 .008F, 14);
            m.cylinder(Frame{g.at({x, -.592F, .7F}), g.x, {0, 0, 1}, g.y * -1.F}, .045F, .018F, 14);
        }
        for (float x = -1.06F; x < 1.1F; x += .265F)
            m.use(white_).box(g, {x - .008F, -.675F, .95F}, {x + .008F, -.65F, 1.15F});
        m.use(red).box(g, {-.35F, .0F, 1.25F}, {.25F, .4F, 1.7F}),
            m.use(white_).box(g, {-.36F, -.01F, 1.45F}, {.26F, .41F, 1.55F});
    }

    // ---- cranes over the ship
    for (std::size_t i = 0; i < crane_at.size(); ++i) {
        const Frame f = place(lift(uv(crane_at[i], 0)), uv_yaw);
        const int c = i ? red : blue;
        constexpr float beam = 2.12F;
        for (const float x : {-.75F, .75F}) {
            for (const float v : {2.95F, 4.45F})
                m.use(c).box(f.moved({x, v, 0}), {-.037F, -.037F, .1F}, {.037F, .037F, beam}),
                    m.use(iron).box(f.moved({x, v, 0}), {-.2F, -.06F, 0}, {.2F, .06F, .1F});
            m.use(c).beam(f.at({x, 2.95F, .5F}), f.at({x, 4.45F, .5F}), .05F, .06F),
                m.beam(f.at({x, 2.95F, .5F}), f.at({x, 4.45F, beam}), .035F, .035F),
                m.beam(f.at({x * .3F, 2.6F, beam + .05F}), f.at({x * .3F, 8.6F, beam + .05F}), .06F,
                       .09F),
                m.beam(f.at({x, 2.95F, beam}), f.at({x * .3F, 3.9F, beam + .75F}), .05F, .05F),
                m.beam(f.at({x, 4.45F, beam}), f.at({x * .3F, 3.9F, beam + .75F}), .05F, .05F),
                m.use(iron).rod(f.at({x * .3F, 3.9F, beam + .75F}),
                                f.at({x * .3F, 7.8F, beam + .1F}), .012F, 6),
                m.rod(f.at({x * .3F, 3.9F, beam + .75F}), f.at({x * .3F, 2.7F, beam + .1F}), .012F,
                      6);
        }
        for (const float v : {2.95F, 4.45F})
            m.use(c).beam(f.at({-.75F, v, beam}), f.at({.75F, v, beam}), .07F, .08F);
        for (float v = 2.8F; v < 8.6F; v += .5F)
            m.use(c).beam(f.at({-.225F, v, beam + .05F}), f.at({.225F, v, beam + .05F}), .03F,
                          .03F);
        m.use(yellow).box(f, {-.2F, 3.5F, beam - .1F}, {.2F, 3.85F, beam});
        for (const float x : {-.25F, .25F})
            for (const float y : {3.55F, 3.8F})
                m.use(iron).rod(f.at({x, y, beam - .1F}), f.at({x, y, .92F}), .006F, 5);
        m.use(yellow).box(f, {-.4F, 3.54F, .88F}, {.4F, 3.81F, .93F});
        box(place(f.at({0, 3.675F, .88F - high}), uv_yaw), static_cast<int>(i) * 2);
        for (const float v : {2.95F, 4.45F})
            m.use(iron).box(f, {-3.1F, v - .012F, -.004F}, {3.1F, v + .012F, .004F});
    }

    // ---- lorries, workers, small things
    const CarParts parts = car_parts(w);
    const auto lorry = [&](P2 p, float yaw, int color) { // a tractor with a container behind it
        if (!clear(p, .5F) || quay.gap(p + polar(yaw, .6F)) < .25F ||
            quay.gap(p - polar(yaw, .6F)) < .25F)
            return;
        kept.push_back(p), kept.push_back(p + polar(yaw, .5F)), kept.push_back(p - polar(yaw, .4F));
        const Frame f = place(lift(p), yaw);
        m.use(iron).box(f, {-.62F, -.1F, .07F}, {.4F, .1F, .1F}),
            box(f.moved({-.19F, 0, .1F}), color);
        m.use(colors[static_cast<std::size_t>((color + 3) % 10)])
            .box(f, {.24F, -.13F, .07F}, {.5F, .13F, .36F}),
            m.box(f, {.5F, -.12F, .07F}, {.56F, .12F, .2F}),
            m.use(parts.glass).box(f, {.495F, -.115F, .22F}, {.505F, .115F, .33F});
        for (const float x : {-.5F, -.36F, .1F, .42F})
            for (const float y : {-1.F, 1.F})
                m.use(tyre).rod(f.at({x, y * .09F, .055F}), f.at({x, y * .14F, .055F}), .055F, 12);
    };
    lorry(uv(-.2F, 3.7F), uv_yaw, 5), lorry(uv(1.9F, 3.3F), uv_yaw + pi, 0),
        lorry(uv(6.9F, 3.8F), uv_yaw, 3), lorry(uv(-4.8F, 3.6F), uv_yaw + pi, 2),
        lorry(uv(-7.6F, 2.7F), uv_yaw, 7), lorry(uv(7.6F, 1.6F), uv_yaw + pi, 8),
        lorry(uv(-7.F, -3.F), uv_yaw, 0), lorry(uv(7.4F, -3.2F), uv_yaw + pi, 5);
    { // the light at the end of the pier
        const Frame f = place(lift(uv(-8.8F, 7.75F)), uv_yaw);
        kept.push_back(flat(f.o));
        const int bands = s.add([](const Hit &h, Look &l) {
            l.color = (fract(h.p.z / .56F) < .5F ? rgb(0xc8382a) : rgb(0xe8e4da)) *
                      (.86F + .2F * noise(h.p * 20.F, 41)),
            l.shine = .3F;
        });
        m.use(white_).cylinder(f, .42F, .08F, 24),
            m.use(bands).lathe(
                f, {{.3F, .08F}, {.2F, 1.4F}, {.28F, 1.42F}, {.28F, 1.47F}, {.15F, 1.47F}}, 28),
            m.use(s.add(glowing(V{1.F, .85F, .5F}, 1.6F)))
                .cylinder(f.moved({0, 0, 1.47F}), .13F, .2F, 16),
            m.use(red).lathe(f.moved({0, 0, 1.67F}), {{.2F, 0}, {0, .16F}}, 20);
    }
    const auto boat = [&](P2 c, float yaw, int body, bool tug) {
        const Frame f = place(lift(c, -.36F), yaw);
        std::vector<P2> plan{{-.6F, -.22F}, {.3F, -.24F}, {.62F, -.1F}, {.72F, 0},
                             {.62F, .1F},   {.3F, .24F},  {-.6F, .22F}};
        for (std::size_t i = 0; i < plan.size(); ++i) {
            const P2 a = plan[i], b = plan[(i + 1) % plan.size()];
            m.use(body).flat({f.at({a.x * .9F, a.y * .8F, 0}), f.at({b.x * .9F, b.y * .8F, 0}),
                              f.at({b.x, b.y, .2F}), f.at({a.x, a.y, .2F})});
        }
        std::vector<V> lid;
        for (const P2 &p : plan) lid.push_back(f.at({p.x, p.y, .18F}));
        for (std::size_t i = 1; i + 1 < lid.size(); ++i)
            m.use(floor_).flat({lid[0], lid[i], lid[i + 1]});
        m.use(white_).box(f, {-.12F, -.14F, .18F}, {.3F, .14F, .42F}),
            m.use(parts.glass).box(f, {.0F, -.145F, .3F}, {.31F, .145F, .38F});
        if (tug)
            m.use(red).cylinder(f.moved({-.26F, 0, .18F}), .07F, .34F, 14),
                m.use(iron).cylinder(f.moved({-.26F, 0, .5F}), .075F, .06F, 14);
    };
    boat(uv(.2F, 9.6F), uv_yaw + .3F, red, true),
        boat(uv(-4.F, 9.3F), uv_yaw + pi - .2F, blue, false),
        boat(uv(5.6F, 9.7F), uv_yaw + .1F, yellow, true);
    const Folk people = folk(w);
    const int orange = s.add(plain(rgb(0xe0641c), .1F));
    scatter(
        r, 5000, {-15, -15}, {15, 15}, .8F,
        [&](P2 p) {
            if (!clear(p, .2F) || std::abs(to_uv(p).x) > 14 || to_uv(p).y > quay_edge - .4F)
                return false;
            const P2 q = p - west, c{q.x - street * std::floor(q.x / street),
                                     q.y - street * std::floor(q.y / street)};
            return c.x < .5F || c.y < .5F || c.x > 2.25F || c.y > 2.25F;
        },
        [&](P2 p) {
            const Frame f = place(lift(p), r(0, 6.3F));
            switch (r.pick(5)) {
            case 0:
                for (int i = 0; i < 2; ++i) {
                    const Frame g =
                        place(lift(p + polar(static_cast<float>(i) * 3, .07F)), r(0, 6.3F));
                    person(m, g, people, r, false),
                        m.use(yellow).ball(place(g.at({0, 0, .173F})), .026F, 8);
                }
                break;
            case 1:
                for (int i = 0; i < 3; ++i)
                    cone(m, place(lift(p + uv(.16F * static_cast<float>(i), 0))), orange, white_,
                         .1F);
                break;
            case 2:
                for (int i = 0; i < 4; ++i)
                    barrel(m, place(lift(p + polar(static_cast<float>(i) * pi / 2, .08F))), .15F,
                           i % 2 ? blue : red, iron);
                break;
            case 3:
                vehicle(m, place(lift(p), r.pick(2) ? 0 : pi / 2),
                        r.chance(.5F) ? Vehicle::pickup : Vehicle::van, r.pick(2) ? white_ : yellow,
                        parts);
                break;
            default:
                for (int i = 0; i < 3; ++i)
                    m.use(iron).lathe(
                        f.moved({0, 0, .03F * static_cast<float>(i)}),
                        {{.06F, 0}, {.12F, 0}, {.125F, .015F}, {.12F, .03F}, {.06F, .03F}}, 16);
            }
        });
    // Gulls above the quay and the sea, but none between the viewer and a road.
    for (int i = 0; i < 70; ++i) {
        const V p = lift(uv(r(-12, 12), r(1, 9.5F)), r(.8F, 1.7F));
        const float yaw = r(0, 6.3F);
        bool clear = true;
        for (const float side_ : {-.15F, 0.F, .15F})
            clear = clear && quay.room(flat(p) + P2{side_, side_}) > p.z + .1F &&
                    quay.room(flat(p) + P2{side_, -side_}) > p.z + .1F;
        if (!clear) continue;
        const Frame f = place(p, yaw);
        for (const float y : {-1.F, 1.F})
            m.use(white_).flat({f.at({.02F, 0, 0}), f.at({.01F, y * .07F, .03F}),
                                f.at({-.02F, y * .13F, .01F}), f.at({-.025F, y * .06F, .02F}),
                                f.at({-.03F, 0, 0})}),
                m.flat({f.at({-.03F, 0, 0}), f.at({-.025F, y * .06F, .02F}),
                        f.at({-.02F, y * .13F, .01F}), f.at({.01F, y * .07F, .03F}),
                        f.at({.02F, 0, 0})});
        m.box(f, {-.05F, -.011F, -.012F}, {.04F, .011F, .01F});
    }

    s.air = [](V p, V c) {
        return mix(c, V{.62F, .74F, .82F}, .28F * smooth(7.F, 13.F, to_uv(flat(p)).y));
    };
    start_gantry(w, {.post = yellow, .board = blue, .checks = checker(w), .lamp = iron});
    const Span grid{find(node(0, 0)) - .5F, find(node(2, 2)) + .5F}, hop{leap - .1F, landed + .1F};
    lane(w, road, {.centre = white, .skip = {grid, hop, {foot, landed}}});
    guide(w, road,
          {.arrow = white,
           .board = chevron_board(w, rgb(0xe0a51c), rgb(0x2b2c30)),
           .post = iron,
           .skip = {grid}});
    start_marks(w, white, checker(w));
    paint_records(w);
}

const Register add{{11, "dockside", "Dockside Shuffle", "Container port",
                    "Pick your own way through the streets of a container yard: all are equally "
                    "long. Then up the ramp and over the deck of a ship.",
                    2,
                    "a street grid with six ways through, square corners, a drive over a ship and "
                    "a jump off its bow",
                    layout, dress}};

} // namespace
} // namespace studio
