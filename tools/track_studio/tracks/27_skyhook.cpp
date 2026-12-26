#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// Six islands that hang on chains from somewhere above. Ramps throw the cars
// across the gaps, rope bridges take them back.
struct Isle {
    P2 centre;
    float from, to; // part of the road that lies on it
    float margin, depth;
    float hole{};
};
std::vector<Isle> isles(const Road &road) {
    const auto at = [&](float u, float v) { return road.path.where(uv(u, v)); };
    return {
        {uv(-7.4F, -4.4F), at(-9.4F, -1.7F), at(-4.1F, -6.4F), .95F,
         2.6F}, // the farm, with the start
        {uv(6.9F, -3.6F), at(1.7F, -6.2F), at(6.9F, -.8F), .9F, 2.8F}, // the lower hill
        {uv(8.1F, 3.6F), at(5.9F, .6F), at(7.2F, 6.7F), .9F, 3.F}, // the upper hill
        {uv(1.2F, 7.1F), at(3.7F, 6.6F), at(-1.7F, 7.3F), .9F, 2.2F}, // the mill
        {uv(-8.F, 5.2F), at(-5.F, 7.3F), at(-7.0F, 2.75F), .95F, 2.6F}, // the orchard
        {uv(.0F, .1F), at(-2.2F, 2.45F), at(-2.2F, -2.45F), .85F, 2.2F,
         .95F}, // the ring with the falls
    };
}

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 4, t.extent = 15;
    auto &road = t.road(
        "route", Path::smooth({at_uv(-9.4F, -6.1F, .2F),         at_uv(-6.6F, -6.7F, .2F, 1.1F),
                               at_uv(-3.6F, -6.4F, .2F, 1.F),    at_uv(-1.2F, -6.2F, .2F, .95F),
                               at_uv(1.4F, -6.2F, .2F),          at_uv(4.4F, -6.5F, .25F, 1.1F),
                               at_uv(7.6F, -5.9F, .35F, 1.1F),   at_uv(9.5F, -4.F, .5F, 1.1F),
                               at_uv(9.1F, -1.9F, .66F),         at_uv(7.2F, -.95F, .8F),
                               at_uv(5.9F, .2F, .93F),           at_uv(6.4F, 1.7F, 1.05F, 1.1F),
                               at_uv(8.4F, 2.5F, 1.17F, 1.1F),   at_uv(9.9F, 3.9F, 1.27F, 1.1F),
                               at_uv(9.4F, 5.8F, 1.35F, 1.1F),   at_uv(7.7F, 6.6F, 1.4F, 1.15F),
                               at_uv(6.2F, 6.7F, 1.47F, 1.15F),  at_uv(5.4F, 6.7F, 1.66F, 1.15F),
                               at_uv(4.8F, 6.7F, 1.35F, 1.2F),   at_uv(4.2F, 6.7F, .99F, 1.3F),
                               at_uv(3.2F, 6.65F, .98F, 1.3F),   at_uv(1.2F, 6.5F, 1.01F, 1.1F),
                               at_uv(-.8F, 7.0F, 1.05F, 1.1F),   at_uv(-2.1F, 7.25F, 1.08F, 1.1F),
                               at_uv(-2.8F, 7.3F, 1.25F, 1.1F),  at_uv(-3.4F, 7.3F, .95F, 1.2F),
                               at_uv(-4.F, 7.3F, .61F, 1.3F),    at_uv(-5.4F, 7.3F, .57F, 1.3F),
                               at_uv(-8.4F, 7.F, .6F, 1.1F),     at_uv(-10.4F, 5.6F, .57F),
                               at_uv(-10.0F, 3.6F, .52F),        at_uv(-7.8F, 2.7F, .48F),
                               at_uv(-5.2F, 2.45F, .45F, .95F),  at_uv(-2.8F, 2.45F, .45F, .95F),
                               at_uv(-.5F, 2.6F, .45F),          at_uv(1.8F, 2.F, .44F),
                               at_uv(2.8F, .1F, .41F),           at_uv(1.9F, -1.9F, .37F),
                               at_uv(-.4F, -2.6F, .34F),         at_uv(-2.9F, -2.4F, .31F, .95F),
                               at_uv(-5.4F, -1.9F, .28F, .95F),  at_uv(-8.4F, -1.5F, .25F),
                               at_uv(-10.8F, -2.6F, .22F, 1.1F), at_uv(-11.1F, -4.7F, .2F, 1.1F)},
                              true, .4F)
                     .graded({.keep = {{uv(4.9F, 6.7F), 1.3F}, {uv(-3.4F, 7.3F), 1.2F}}}));
    const auto at = [&](float u, float v) { return road.path.where(uv(u, v)); };
    road.gap.set(at(5.38F, 6.7F), at(4.25F, 6.7F), 1),
        road.gap.set(at(-2.82F, 7.3F), at(-3.95F, 7.3F), 1);
    for (const auto &[a, b] :
         {std::pair{at(4.3F, 6.7F), at(3.6F, 6.6F)}, std::pair{at(-3.9F, 7.3F), at(-4.6F, 7.3F)}})
        road.open_left.set(a, b, 1), road.open_right.set(a, b, 1);
    t.start = at(-7.2F, -6.6F);
    t.checkpoints = {at(9.3F, -3.F),   at(9.9F, 3.9F), at(1.2F, 6.5F),
                     at(-10.4F, 5.6F), at(2.8F, .1F),  at(-10.8F, -2.6F)};
    t.no_lines = {{at(8.6F, 6.35F), at(3.6F, 6.7F), 0, 0}, {at(.6F, 6.6F), at(-4.7F, 7.3F), 0, 0}};
    // Straight over the hole in the ring, for those who dare.
    const float leaves = at(-2.3F, 2.47F), returns = at(-2.6F, -2.42F);
    auto &leap = t.road(
        "leap", Path::smooth({at_uv(-2.4F, 2.47F, .45F, .9F), at_uv(-1.3F, 2.45F, .45F, .9F),
                              at_uv(-.45F, 1.95F, .46F, .9F), at_uv(-.15F, 1.2F, .5F, .85F),
                              at_uv(-.12F, .55F, .64F, .85F), at_uv(-.12F, .2F, .34F, .95F),
                              at_uv(-.12F, -.5F, .26F, 1.F), at_uv(-.2F, -1.4F, .27F, 1.F),
                              at_uv(-.8F, -2.15F, .32F, .95F), at_uv(-1.7F, -2.42F, .32F, .9F),
                              at_uv(-2.7F, -2.42F, .31F, .9F)},
                             false, .4F)
                    .joined(road.path));
    const auto on = [&](float u, float v) { return leap.path.where(uv(u, v)); };
    leap.gap.set(on(-.12F, .6F), on(-.12F, -.27F), 1);
    leap.open_left.set(on(-.12F, -.2F), on(-.16F, -1.F), 1),
        leap.open_right.set(on(-.12F, -.2F), on(-.16F, -1.F), 1);
    t.branches.push_back({1, leaves, returns, {{0, leap.path.length(), 0, 0}}});
    t.boosters(t.route(), at(-3.4F, -6.38F), 0, 3);
    t.fall = [](P2) { return -1.6F; };
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    sun(s, 38, 44, {2.7F, 2.35F, 1.9F}, rgb(0x6fa3dc), rgb(0xc9dcea), .03F);
    const Road &road = t.route(), &leap = t.roads[1];
    const auto all = isles(road);
    const auto at = [&](float u, float v) { return road.path.where(uv(u, v)); };

    // Rolling meadows; the height of an island comes from its road.
    Land ground(t, [](P2 p) { return .3F + .35F * fbm(p.x * .5F, p.y * .5F, 3, 5); }, .16F, 1.1F);
    // Every island reaches a little further than its road.
    constexpr int around = 420;
    std::vector<std::vector<float>> rims;
    for (const auto &isle : all) {
        std::vector<P2> dots;
        const float length_ = road.path.length(),
                    to = isle.to < isle.from ? isle.to + length_ : isle.to;
        for (float a = isle.from; a <= to; a += .12F) dots.push_back(flat(road.path.at(a).p));
        std::vector<float> rim(around);
        for (int i = 0; i < around; ++i) {
            const float a = static_cast<float>(i) * 2 * pi / around;
            float reach = .6F;
            for (float d = .3F; d < 9; d += .05F) {
                const P2 p = isle.centre + polar(a, d);
                for (const P2 q : dots)
                    if (length(p - q) < isle.margin) {
                        reach = d;
                        break;
                    }
            }
            rim[static_cast<std::size_t>(i)] = reach;
        }
        std::vector<float> soft(around);
        for (int i = 0; i < around; ++i) {
            float sum = 0;
            for (int k = -7; k <= 7; ++k)
                sum += rim[static_cast<std::size_t>((i + k + around) % around)];
            const P2 d = polar(static_cast<float>(i) * 2 * pi / around, 2.4F);
            soft[static_cast<std::size_t>(i)] =
                sum / 15 + .22F * (fbm(d.x + isle.centre.x * 3, d.y, 4, 9) - .4F);
        }
        rims.push_back(soft);
    }
    const auto rim_at = [&](std::size_t i, float angle) {
        const float a = fract(angle / (2 * pi)) * around;
        const auto k = static_cast<std::size_t>(a) % around;
        return mix(rims[i][k], rims[i][(k + 1) % around], fract(a));
    };
    const auto hole_at = [&](std::size_t i, float angle) {
        return all[i].hole *
               (1 + .22F * (noise(std::cos(angle) * 2 + 7, std::sin(angle) * 2, 3) - .5F));
    };
    const auto isle_at = [&](P2 p, float inside_ = 0) { // the island below a place
        for (std::size_t i = 0; i < all.size(); ++i) {
            const P2 d = p - all[i].centre;
            const float a = std::atan2(d.y, d.x), far = length(d);
            if (far < rim_at(i, a) - inside_ && (all[i].hole <= 0 || far > hole_at(i, a) + inside_))
                return static_cast<int>(i);
        }
        return -1;
    };

    const int grass = s.add([&ground = *new Land(ground)](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float fine = fbm(p.x * 26, p.y * 26, 3, 4), patch = fbm(p.x * 1.4F, p.y * 1.4F, 3, 6);
        l.color =
            mix(rgb(0x5b8f34), rgb(0x9bb84a), clamp01(patch * 1.5F - .3F)) * (.62F + .75F * fine);
        const float near = ground.gap(p, 1.F);
        l.color = mix(l.color, rgb(0xa98a5c) * (.7F + .6F * fine),
                      .75F * smooth(.13F, .02F, near + .08F * (patch - .5F)));
        if (h.n.z < .8F) l.color = mix(l.color, rgb(0x8a7358), smooth(.8F, .6F, h.n.z));
    });
    const int cliff = s.add([](const Hit &h, Look &l) {
        const float bend = fbm(h.p.x * .8F, h.p.y * .8F, 3, 31),
                    layer = fract((h.p.z + bend * .5F) * 3.1F);
        const float fine = fbm(h.p * 7.F, 4, 5), band = noise((h.p.z + bend * .5F) * 6.F, 3.F, 8);
        l.color = mix(rgb(0xa98d6c), rgb(0x6e5a4c), clamp01(band * 1.4F - .2F)) *
                  (.55F + .85F * fine) * (layer < .1F ? .72F : 1.F);
        const float moss = smooth(.45F, .7F, fbm(h.p.x * 3, h.p.y * 3 + h.p.z * 2, 3, 12)) *
                           smooth(-.9F, .4F, h.p.z);
        l.color = mix(l.color, rgb(0x5d7f3a) * (.6F + .7F * fine), .8F * moss);
        bump(l, h.p, .02F, .035F, [](V q) { return fbm(q * 5.F, 3, 2); });
    });
    for (std::size_t i = 0; i < all.size(); ++i) {
        const auto &isle = all[i];
        const auto top = [&](float a, float d) {
            const P2 p = isle.centre + polar(a, d);
            return lift(p, ground.at(p));
        };
        const int rings =
            static_cast<int>(*std::max_element(rims[i].begin(), rims[i].end()) / .055F);
        const auto mesh_of = [&](int rows, const std::function<V(int, float)> &place_) {
            const auto base = static_cast<std::uint32_t>(m.vertices.size());
            for (int k = 0; k <= rows; ++k)
                for (int j = 0; j < around; ++j) {
                    const V p = place_(k, static_cast<float>(j) * 2 * pi / around);
                    m.vertex(p, {0, 0, 1}, p);
                }
            const auto id = [&](int k, int j) {
                return base + static_cast<std::uint32_t>(k * around + (j + around) % around);
            };
            for (int k = 0; k <= rows; ++k)
                for (int j = 0; j < around; ++j) {
                    const V a = m.vertices[id(std::max(k - 1, 0), j)].p,
                            b = m.vertices[id(std::min(k + 1, rows), j)].p,
                            c = m.vertices[id(k, j - 1)].p, d = m.vertices[id(k, j + 1)].p;
                    m.vertices[id(k, j)].n = unit(cross(b - a, d - c));
                }
            for (int k = 0; k < rows; ++k)
                for (int j = 0; j < around; ++j)
                    m.quad(id(k, j), id(k + 1, j), id(k + 1, j + 1), id(k, j + 1));
        };
        m.use(grass);
        mesh_of(rings, [&](int k, float a) {
            return top(a, mix(isle.hole > 0 ? hole_at(i, a) : .001F, rim_at(i, a),
                              static_cast<float>(k) / static_cast<float>(rings)));
        });
        const auto drop = [&](float a, float t_, bool inner) {
            const float edge = inner ? hole_at(i, a) : rim_at(i, a);
            const P2 dir = polar(a, 1.F);
            const float ridge =
                ridges(std::cos(a) * 3.2F + static_cast<float>(i) * 7, std::sin(a) * 3.2F, 4, 17);
            const float deep = isle.depth * (.45F + .75F * ridge);
            const float out =
                inner ? edge + t_ * .5F
                      : edge * (1 - .1F * smooth(0, .12F, t_) - .86F * std::pow(t_, 1.35F)) +
                            .16F * (fbm(dir.x * 5 + t_ * 5, dir.y * 5, 3, 6) - .5F) *
                                smooth(0, .08F, t_);
            const V rim = top(a, edge);
            return V{isle.centre.x + dir.x * out, isle.centre.y + dir.y * out,
                     rim.z - .015F - (inner ? 1.7F : deep) * t_};
        };
        m.use(cliff);
        mesh_of(34, [&](int k, float a) { return drop(a, static_cast<float>(k) / 34.F, false); });
        if (isle.hole > 0)
            mesh_of(20, [&](int k, float a) {
                return drop(a, 1 - static_cast<float>(k) / 20.F, true);
            });
        // Roots and grass hang over the edge.
        const int root = s.add(bark(rgb(0x6b5238))),
                  blade = s.add(leaves(rgb(0x5f8f35), rgb(0x93b04a), .2F));
        for (int k = 0; k < 90; ++k) {
            const float a = r(0, 2 * pi);
            const V p = top(a, rim_at(i, a));
            m.use(blade);
            for (int b = 0; b < 5; ++b) {
                const V q = p + V{r(-.05F, .05F), r(-.05F, .05F), .01F}, d = lift(polar(a, 1.F), 0);
                m.tube(std::array{q, q + d * .05F + V{0, 0, .01F},
                                  q + d * .09F + V{0, 0, -r(.05F, .16F)}},
                       std::array{.008F, .007F, .002F}, 4);
            }
            if (k % 6 == 0) {
                const V d = lift(polar(a, 1.F), 0);
                V q = p + V{0, 0, -.08F} - d * .02F;
                std::vector<V> way{q};
                std::vector<float> thick{.018F};
                for (int b = 0; b < 6; ++b)
                    q = q + d * r(-.03F, .05F) + V{r(-.05F, .05F), r(-.05F, .05F), -r(.06F, .13F)},
                    way.push_back(q),
                    thick.push_back(.016F * (1 - static_cast<float>(b + 1) / 6.5F));
                m.use(root).tube(way, thick, 5);
            }
        }
    }

    // Terracotta paving, planks on everything that hangs in the air.
    const int paving = s.add(
        [base = bricks(rgb(0xb9775a), rgb(0x7d6656), .16F, .08F, .09F)](const Hit &h, Look &l) {
            base(h, l);
            const float edge = h.t.z / 2 - std::abs(h.t.y);
            if (edge < .07F)
                l.color = rgb(0xd9c7a2) * (to_line(h.t.x, .22F) < .008F
                                               ? .6F
                                               : .9F + .2F * noise(h.t.x * 9, h.t.y * 9, 3));
            l.color = l.color * (.72F + .5F * fbm(h.t.x * 1.6F, h.t.y * 1.6F, 4, 9));
        });
    const int deck = s.add(planks(rgb(0xb58a55), .13F, 2.4F, .014F, 1)),
              beam = s.add(plain(rgb(0x7b5534), .25F, 5)),
              rope = s.add(plain(rgb(0xcfb27c), .2F, 20)), post = s.add(bark(rgb(0x6d4c30)));
    pave(m, road, paving), pave(m, leap, paving, {.lift = .001F});
    const float length_ = road.path.length();
    const auto on_land = [&](float a) { return isle_at(flat(road.path.at(a).p), .12F) >= 0; };
    for (float a = 0; a < length_;) { // spans over the void
        if (on_land(a)) {
            a += .05F;
            continue;
        }
        float b = a;
        while (b < length_ && !on_land(b)) b += .05F;
        // Up to a jump and from it on.
        for (float c = a - .15F; c < b + .15F;) {
            while (c < b + .15F && !road.exists(c)) c += .02F;
            float d = c;
            while (d < b + .15F && road.exists(d)) d += .02F;
            if (d - c > .05F)
                pave(m, road, deck,
                     {.from = c, .to = d - .02F, .lift = .008F, .beyond = .06F, .thick = .05F});
            c = d + .001F;
        }
        a = b;
    }
    const auto ramp = [&](const Road &way, float from, float to) {
        pave(m, way, deck, {.from = from, .to = to, .lift = .012F, .beyond = .05F, .thick = .06F});
        for (float a = from; a < to; a += .35F)
            for (const float side : {-1.F, 1.F}) {
                const V p = way.on(a, side * (way.half(a, 1) + .02F));
                const V foot = p - V{0, 0, .5F + .6F * (a - from)};
                m.use(beam).beam(p, foot + lift(way.path.at(a).way * -.25F, 0), .05F, .05F);
            }
    };
    ramp(road, at(6.6F, 6.7F), at(5.4F, 6.7F)), ramp(road, at(-1.7F, 7.2F), at(-2.8F, 7.3F));
    ramp(leap, leap.path.where(uv(-.16F, 1.3F)), leap.path.where(uv(-.12F, .62F)));

    // Dry stone on land, ropes over the void.
    const int stones = s.add(rock(rgb(0xb3a68f), rgb(0x7f7363), 5)),
              cap = s.add(plain(rgb(0xc9bda5), .2F, 14));
    for (const auto &wall : t.walls)
        for (const auto &[kind, line] : split(beside(wall, .06F), [&](P2 p) {
                 return isle_at(p, .02F) < 0 ? 0 : near_side(road, p) ? 2 : 1;
             })) {
            if (line.points.size() < 2) continue;
            if (kind) {
                // Low between road and viewer, or it would hide a car.
                const float top = kind == 2 ? .05F : .1F;
                stone_wall(m, line, stones, r, top, .1F),
                    sweep(m.use(cap), line,
                          {{.05F, top}, {.05F, top + .025F}, {-.05F, top + .025F}, {-.05F, top}},
                          false);
            } else
                rope_fence(m, line, post, rope, .17F, .34F);
        }
    // The bridges hang on ropes of their own.
    for (const auto &[a, b] : {std::pair{uv(-3.6F, -6.4F), uv(.9F, -6.2F)},
                               std::pair{uv(-6.1F, 2.55F), uv(-2.9F, 2.45F)},
                               std::pair{uv(-2.9F, -2.4F), uv(-5.6F, -1.85F)},
                               std::pair{uv(7.F, -.8F), uv(5.95F, .4F)}}) {
        const float from = road.path.where(a), to = road.path.where(b);
        for (const float side : {-1.F, 1.F}) {
            for (const float e : {from, to})
                m.use(post).rod(road.on(e, side * (road.half(e, 1) + .1F), -.2F),
                                road.on(e, side * (road.half(e, 1) + .1F), .5F), .03F, 8);
            std::vector<V> cable;
            for (int k = 0; k <= 24; ++k) {
                const float q = static_cast<float>(k) / 24, e = mix(from, to, q);
                cable.push_back(road.on(e, side * (road.half(e, 1) + .1F),
                                        .06F + .42F * (2 * q - 1) * (2 * q - 1)));
                if (k % 2 && k > 1 && k < 23)
                    m.use(rope).rod(cable.back(), road.on(e, side * (road.half(e, 1) + .06F)),
                                    .006F, 4);
            }
            m.use(rope).tube(cable, .012F, 6);
        }
    }

    // Chains to the sky.
    const int iron = s.add(metal(rgb(0x6f6a66), .18F, .3F)),
              rust = s.add(plain(rgb(0x7c5a45), .4F, 12));
    const auto chain = [&](P2 foot) {
        const float z = ground.at(foot);
        m.use(rust).lathe(place(foot, z - .05F), {{.15F, 0}, {.15F, .08F}, {.09F, .14F}, {0, .14F}},
                          20);
        m.use(iron).torus(Frame{lift(foot, z + .24F)}.turned(uv_yaw).rolled(pi / 2), .11F, .035F,
                          24, 8);
        // The hook.
        std::vector<V> hook;
        const Frame f = Frame{lift(foot, z + .42F)}.turned(uv_yaw);
        for (int k = 0; k <= 20; ++k) {
            const float a = degrees(150 + static_cast<float>(k) * 13.5F);
            hook.push_back(f.at({std::cos(a) * .12F, 0, std::sin(a) * .12F}));
        }
        hook.push_back(f.at({.06F, 0, .2F})), hook.push_back(f.at({0, 0, .3F})),
            hook.push_back(f.at({0, 0, .42F}));
        m.use(iron).tube(hook, .034F, 8);
        for (int k = 0; k < 90; ++k) {
            const Frame link = Frame{lift(foot, z + .93F + static_cast<float>(k) * .15F)}
                                   .turned(uv_yaw + (k % 2 ? pi / 2 : 0.F))
                                   .rolled(pi / 2)
                                   .sized({.72F, 1.15F, 1});
            m.torus(link, .085F, .022F, 14, 6);
        }
    };
    for (const auto &[i, turn] :
         {std::pair{0, .55F}, std::pair{0, -.75F}, std::pair{1, -.75F}, std::pair{2, -.15F},
          std::pair{3, -.9F}, std::pair{4, .75F}, std::pair{4, -.3F}, std::pair{5, -.7F}}) {
        const float a = uv_yaw + pi / 2 + turn;
        const auto k = static_cast<std::size_t>(i);
        chain(all[k].centre + polar(a, rim_at(k, a) - .17F));
    }

    // Water that nobody can explain: springs that fall off the edge.
    const int water = s.add([](const Hit &h, Look &l) {
        const float streak = noise(h.t.x * 40, h.t.y * 1.6F, 3),
                    foam = smooth(.5F, .8F, streak + .25F * noise(h.t.x * 12, h.t.y * 5, 6));
        l.color = mix(rgb(0x5fb2cf), rgb(0xd3e4e6), foam), l.mirror = .12F, l.rough = .15F;
        l.through = V{.75F, .9F, .95F} * (.5F * smooth(.3F, 2.2F, h.t.y) + .08F);
    });
    const auto fall = [&](P2 spring, P2 lip, P2 out, float width, float deep) {
        std::vector<V> middle;
        for (int k = 0; k <= 16; ++k) {
            const P2 p = mix(spring, lip, static_cast<float>(k) / 16);
            middle.push_back(lift(p, ground.at(p) + .015F));
        }
        const float z = middle.back().z;
        for (int k = 1; k <= 24; ++k) {
            const float q = static_cast<float>(k) / 24;
            middle.push_back(lift(lip + out * (.34F * std::sqrt(q)), z - deep * q * q));
        }
        const P2 side = left_of(out);
        float run = 0;
        std::uint32_t before[2]{};
        m.use(water);
        for (std::size_t k = 0; k < middle.size(); ++k) {
            if (k) run += length(middle[k] - middle[k - 1]);
            const float half = width / 2 * (k < 16 ? .75F + .25F * noise(run * 5, 2, 4) : 1.F);
            const V a = middle[k] + lift(side * half, 0), b = middle[k] - lift(side * half, 0);
            const V n = k < 16 ? V{0, 0, 1} : unit(lift(out, .25F));
            const auto x = m.vertex(a, n, {half, run, 0}), y = m.vertex(b, n, {-half, run, 0});
            if (k) m.quad(before[0], before[1], y, x);
            before[0] = x, before[1] = y;
        }
    };
    const P2 front = uv(0, -1);
    fall(uv(6.6F, -3.7F), uv(6.6F, -3.9F), front, .3F, .01F);
    const auto spill = [&](std::size_t i, float angle, float width, float back) {
        const P2 dir = polar(angle, 1.F), lip = all[i].centre + dir * (rim_at(i, angle) - .02F);
        fall(lip - dir * back, lip, dir, width, 2.6F);
    };
    spill(1, uv_yaw - pi / 2 - .75F, .34F, .5F), spill(4, uv_yaw - pi / 2 + .5F, .4F, .45F),
        spill(2, uv_yaw - pi / 2 + .35F, .3F, .35F), spill(0, uv_yaw - pi / 2 + .3F, .32F, .4F);
    for (const float a : {uv_yaw + pi / 2 - .5F, uv_yaw + pi / 2 + .75F}) { // into the ring
        const P2 dir = polar(a, 1.F), lip = all[5].centre + dir * (hole_at(5, a) + .02F);
        fall(lip + dir * .42F, lip, dir * -1.F, .28F, 1.6F);
    }

    // What lives here.
    const int trunk = s.add(bark(rgb(0x6f543a))),
              leaf = s.add(leaves(rgb(0x4d8a34), rgb(0x86ac45))),
              blossom = s.add(leaves(rgb(0xe58fae), rgb(0xf0bccb))),
              autumn = s.add(leaves(rgb(0xd98a35), rgb(0xe8b84a))),
              needle = s.add(leaves(rgb(0x2f6b45), rgb(0x5a8f55), .1F));
    const auto free = [&](P2 p, float need) {
        return isle_at(p, .22F) >= 0 && ground.gap(p) > need;
    };
    scatter(
        r, 5200, {-15, -15}, {15, 15}, .42F,
        [&](P2 p) { return free(p, .2F) && ground.room(p) > .3F; },
        [&](P2 p) {
            const int i = isle_at(p);
            const float high = std::min(r(.4F, 1.F), ground.room(p) - .06F);
            if (high < .28F) return;
            if (i == 4)
                broadleaf(m, ground.frame(p), trunk, r.chance(.75F) ? blossom : leaf,
                          std::min(high, .7F), r);
            else if (i == 1 || i == 2)
                pine(m, ground.frame(p), trunk, needle, high * 1.1F, r);
            else
                broadleaf(m, ground.frame(p), trunk, r.chance(.2F) ? autumn : leaf, high, r);
        });
    const int bush = s.add(leaves(rgb(0x4a7f34), rgb(0x7fa045))),
              flower_a = s.add(plain(rgb(0xe6c33c))), flower_b = s.add(plain(rgb(0xd9577a))),
              flower_c = s.add(plain(rgb(0x8a7be0)));
    scatter(
        r, 3000, {-15, -15}, {15, 15}, .2F,
        [&](P2 p) { return free(p, .1F) && ground.room(p) > .1F; },
        [&](P2 p) {
            const V foot = lift(p, ground.at(p));
            if (r.chance(.25F))
                m.use(bush), foliage(m, foot + V{0, 0, .04F}, {.09F, .09F, .06F}, 90, .03F, r);
            else if (r.chance(.6F)) {
                const int petal = std::array{
                    flower_a, flower_b,
                    flower_c}[static_cast<std::size_t>(noise(p.x * .7F, p.y * .7F, 3) * 2.99F)];
                for (int k = 0; k < 7; ++k)
                    m.use(petal).ball(
                        place(foot + V{r(-.09F, .09F), r(-.09F, .09F), r(.02F, .045F)}), .011F, 6);
            } else
                m.use(bush), tuft(m, foot, 14, .07F, r);
        });
    scatter(
        r, 260, {-15, -15}, {15, 15}, .8F,
        [&](P2 p) { return free(p, .2F) && ground.room(p) > .2F; },
        [&](P2 p) {
            m.use(stones), boulder(m, lift(p, ground.at(p)),
                                   V{r(.07F, .16F), r(.07F, .16F), r(.05F, .12F)}, r);
        });

    { // The mill, on the island nobody can stay on.
        const P2 p = uv(-.4F, 8.4F);
        const Frame f = place(p, ground.at(p) - .03F);
        const int wall = s.add(plain(rgb(0xd6cbb6), .15F, 6)), roof = s.add(tiles(rgb(0x9c4a38))),
                  sail = s.add(plain(rgb(0xcfc4a4), .12F)),
                  door = s.add(planks(rgb(0x6c4a30), .04F, 1.F));
        m.use(wall).lathe(f, {{.36F, 0}, {.27F, .85F}, {.25F, .85F}}, 28);
        m.use(roof).lathe(f, {{.32F, .82F}, {.2F, 1.05F}, {0, 1.2F}}, 28);
        const Frame hub = facing(f.at({0, 0, .92F}) + lift(uv(0, -.34F), 0), uv_yaw + pi / 2);
        m.use(beam).cylinder(hub.moved({0, 0, -.1F}), .04F, .16F, 10);
        for (int k = 0; k < 4; ++k) {
            const Frame b = hub.turned(.4F + static_cast<float>(k) * pi / 2);
            m.use(beam).beam(b.at({0, 0, .03F}), b.at({.86F, 0, .03F}), .022F, .022F);
            m.use(sail).flat({b.at({.16F, .01F, .035F}), b.at({.84F, .01F, .035F}),
                              b.at({.84F, .2F, .05F}), b.at({.16F, .16F, .05F})});
            for (float x = .18F; x < .86F; x += .11F)
                m.use(beam).beam(b.at({x, 0, .045F}), b.at({x, .2F, .055F}), .008F, .008F);
        }
        m.use(door).box(f.turned(uv_yaw - pi / 2).moved({.34F, 0, 0}), {-.04F, -.07F, 0},
                        {.03F, .07F, .22F});
    }
    { // The farm with its sheep.
        const int plaster = s.add(plain(rgb(0xdccfb0), .15F, 6)),
                  thatch = s.add(plain(rgb(0xb08a4d), .5F, 30)),
                  pane = s.add(gloss(rgb(0x31445a), .15F)), frame_ = s.add(plain(rgb(0x6b4a31)));
        const P2 p = uv(-8.2F, -4.2F);
        if (ground.room(p) > .3F)
            house(m, place(p, ground.at(p) - .02F, uv_yaw + .35F),
                  {.8F, .5F, std::min(.3F, ground.room(p) - .24F)}, plaster, thatch, pane, frame_,
                  .5F, .07F);
        const int wool = s.add(plain(rgb(0xd9d4c6), .25F, 30)), face = s.add(plain(rgb(0x2f2a27)));
        scatter(
            r, 500, uv(-6.8F, -8.6F), {2, 2}, .24F,
            [&](P2 q) {
                return isle_at(q, .25F) == 0 && free(q, .2F) && length(q - p) > .75F &&
                       length(q - uv(-6.6F, -4.2F)) < 1.7F;
            },
            [&](P2 q) {
                const Frame f = place(q, ground.at(q), r(0, 6.F), r(.8F, 1.1F));
                m.use(wool).blob(f.moved({0, 0, .075F}).sized({1.35F, .9F, .9F}), .055F, 10,
                                 [](V n) { return .012F * noise(n * 5.F, 3); });
                m.use(face).ball(f.moved({.085F, 0, .1F}).sized({1.2F, .8F, 1}), .024F, 8);
                for (const float x : {-.04F, .04F})
                    for (const float y : {-.025F, .025F})
                        m.rod(f.at({x, y, 0}), f.at({x, y, .05F}), .008F, 5);
            });
    }
    // Balloons that pass by, and islets too small for a road.
    const auto balloon = [&](V p, float size, V one, V two) {
        const int silk = s.add([one, two](const Hit &h, Look &l) {
            l.color = fract(h.t.x * 6 / (2 * pi)) < .5F ? one : two;
            l.shine = .15F;
        });
        m.use(silk).lathe(place(p, .3F, size),
                          {{.12F, 0},
                           {.3F, .2F},
                           {.46F, .5F},
                           {.5F, .75F},
                           {.42F, 1.F},
                           {.25F, 1.16F},
                           {0, 1.24F}},
                          40);
        m.use(beam).block(place(p - V{0, 0, .34F * size}, .3F, size), {.16F, .16F, .12F}, .02F);
        for (int k = 0; k < 4; ++k)
            m.use(rope).rod(
                p + V{(k & 1 ? .07F : -.07F) * size, (k & 2 ? .07F : -.07F) * size, -.23F * size},
                p + V{(k & 1 ? .11F : -.11F) * size, (k & 2 ? .05F : -.05F) * size, .02F * size},
                .006F, 4);
    };
    balloon(lift(uv(-4.F, -10.6F), -.4F), 1.F, rgb(0xd34b3c), rgb(0xe9c65a)),
        balloon(lift(uv(4.6F, 12.F), .9F), 1.2F, rgb(0x3c74c0), rgb(0xd8d5c8)),
        balloon(lift(uv(-13.6F, .6F), .5F), 1.1F, rgb(0x3c9a78), rgb(0xe2b34c)),
        balloon(lift(uv(3.8F, -1.6F), -1.5F), .8F, rgb(0x8a55b5), rgb(0xe58fae));
    for (const auto &[u, v, z, size] :
         {std::array{-1.4F, -9.4F, -.6F, .55F}, std::array{12.8F, .9F, .1F, .7F},
          std::array{4.6F, 4.F, -.3F, .5F}, std::array{-13.F, -7.8F, -.3F, .6F},
          std::array{-3.6F, 4.9F, -.6F, .55F}, std::array{12.4F, -7.6F, -.5F, .6F},
          std::array{-6.4F, 11.F, .7F, .7F}, std::array{10.F, 10.6F, 1.2F, .7F}}) {
        const V c = lift(uv(u, v), z);
        m.use(cliff).blob(
            Frame{c - V{0, 0, size * .55F}}.sized({1, 1, 1.25F}), size * .6F, 18, [&](V n) {
                return size * (.3F * (fbm(n * 2.3F + c, 3, 8) - .5F) -
                               .28F * smooth(.0F, -1.F, n.z) * (n.x * n.x + n.y * n.y));
            });
        m.use(grass).blob(Frame{c + V{0, 0, size * .02F}}.sized({1, 1, .32F}), size * .62F, 16,
                          [&](V n) { return size * .2F * (fbm(n * 2.3F + c, 3, 8) - .5F); });
        pine(m, place(c + V{0, 0, size * .16F}), trunk, needle, size * r(.8F, 1.2F), r),
            broadleaf(m, place(c + V{size * .25F, -size * .2F, size * .13F}), trunk, leaf,
                      size * .6F, r);
    }

    // The sea of clouds, far below.
    s.backdrop = [](P2 pixel, const Camera &) {
        const float x = pixel.x / 900.F, y = pixel.y / 380.F;
        const auto cloud = [](float a, float b) {
            return fbm(a + .35F * noise(a * 2, b * 2, 7), b, 6, 40);
        };
        const float here = cloud(x, y), light = cloud(x + .035F, y - .05F);
        const V deep = mix(rgb(0x3f7fbe), rgb(0x86b4d8), clamp01(.5F + .5F * std::sin(y * .6F)));
        const V lit = mix(rgb(0x9fb3cb), rgb(0xe4ddd2), clamp01(.5F + (here - light) * 5.5F));
        return mix(deep, lit * .92F, smooth(.4F, .58F, here));
    };
    s.air = [](V p, V color) { return mix(color, rgb(0xa9c4dc), .8F * smooth(-.35F, -3.2F, p.z)); };

    const int board = s.add(planks(rgb(0x8a5f3a), .06F, 2.F));
    start_gantry(
        w,
        {.post = post, .board = board, .checks = checker(w), .lamp = s.add(plain(rgb(0x2c2c30)))});
    mark(w, road, s.add(plain(rgb(0x5a4632))),
         {.paint = rgb(0xf4ecdc), .edges = true, .rise = .0165F});
    start_marks(w, s.add(plain(rgb(0xe4ddcc))), checker(w));
    paint_records(w);
}

const Register add{{27, "skyhook", "Skyhook Isles", "Islands in the sky",
                    "Six islands hang on chains above the clouds. Two leaps, four rope bridges, "
                    "and a hole in the ring that the brave cut straight across.",
                    4, "two long jumps, rope bridges, a climb, a short cut over a hole", layout,
                    dress}};

} // namespace
} // namespace studio
