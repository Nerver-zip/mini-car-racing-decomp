#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// A plan that comes true. The road winds inwards in a square spiral: the outer
// ring is only drawn on blue paper, the second is a model made of white card,
// the court in the middle is built and alive. A bridge leads out over it all.
constexpr float k = .9F, wide = 1.1F, turn_ = 1.35F;

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 4, t.extent = 14;
    const auto knot = [&](float x, float y, float z, float width = wide, float round = turn_) {
        return Knot{x * k, y * k, z, width, round};
    };
    auto &road = t.road("line", Path::corners(
                                    {
                                        knot(-8.2F, -3.4F, .06F, wide, .5F),
                                        knot(-8.2F, -8.2F, .05F),
                                        knot(-4.4F, -8.2F, .05F, wide, .5F),
                                        knot(-1.4F, -8.2F, .06F, wide, .5F),
                                        knot(.1F, -8.2F, .4F, wide, .1F),
                                        knot(.35F, -8.2F, .04F, wide, .1F),
                                        knot(8.2F, -8.2F, .05F),
                                        knot(8.2F, 0, .5F, wide, 1.F),
                                        knot(8.2F, 7.8F, .05F),
                                        knot(-4.6F, 7.8F, .05F),
                                        knot(-4.6F, -4.7F, .08F),
                                        knot(0, -4.7F, .62F, wide, .8F),
                                        knot(4.7F, -4.7F, .42F),
                                        knot(4.7F, 4.3F, .05F),
                                        knot(-1.1F, 4.3F, .05F),
                                        knot(-1.1F, -1.3F, .05F, wide, 1.15F),
                                        knot(1.75F, -1.3F, .4F, wide, 1.15F),
                                        knot(1.75F, 1.5F, .74F, wide, 1.15F),
                                        knot(-1.2F, 1.5F, .95F, 1.05F, .5F),
                                        knot(-4.6F, 1.5F, .95F, 1.05F, .5F),
                                        knot(-8.2F, 1.5F, .5F),
                                    },
                                    true));
    const auto at = [&](float x, float y) { return road.path.where(P2{x * k, y * k}); };
    road.gap.set(at(.0F, -8.2F), at(.92F, -8.2F), 1);
    road.level.set(at(.9F, 1.5F), at(-6.4F, 1.5F), 1);
    road.surface.set(at(3.4F, 4.3F), at(.8F, 4.3F), surface_mud);
    t.no_lines = {{at(-5.F, -8.2F), at(2.F, -8.2F), 1, 0}};
    t.start = at(-8.2F, -5.2F);
    t.checkpoints = {at(5.F, -8.2F), at(8.2F, 4.F),  at(1.F, 7.8F),  at(-4.6F, -2.F),
                     at(3.F, -4.7F), at(4.7F, 1.5F), at(-1.1F, 2.9F)};
    t.boosters(road, at(4.6F, 7.8F), 0, 3);
    t.fall = [](P2) { return -.7F; };
}

// How far the plan has come true at a place: 0 drawn, 1 a model, 2 real. The
// borders are ragged, tile by tile.
int stage(P2 p, bool ragged = false) {
    P2 q = p * (1 / k);
    if (ragged) {
        const float tile = .3F;
        const int ix = static_cast<int>(std::floor(q.x / tile)),
                  iy = static_cast<int>(std::floor(q.y / tile));
        q.x += (hash(ix, iy, 1, 29) - .5F) * 1.3F, q.y += (hash(ix, iy, 2, 29) - .5F) * 1.3F;
    }
    const auto in = [&](float x0, float x1, float y0, float y1) {
        return q.x > x0 && q.x < x1 && q.y > y0 && q.y < y1;
    };
    if (in(-2.85F, 3.1F, -2.95F, 6.05F) || in(3.F, 6.45F, 2.F, 6.05F)) return 2;
    return in(-6.4F, 6.45F, -6.45F, 6.05F) ? 1 : 0;
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    const auto at = [&](float x, float y) { return path.where(P2{x * k, y * k}); };
    sun(s, 38, 44, {2.35F, 2.2F, 1.95F}, rgb(0x6d8fc0), rgb(0xa9b7c6), .015F);
    s.bloom = .1F;
    const float to_model = at(-4.6F, 6.05F), to_real = at(4.7F, 2.F), bridge_from = at(1.2F, 1.5F),
                bridge_to = at(-6.6F, 1.5F), to_plan = at(-8.2F, .6F), jump = at(0, -8.2F),
                land_ = at(.92F, -8.2F);
    const auto stage_on = [=](float a) {
        return a < to_model || a > to_plan ? 0 : a < to_real ? 1 : 2;
    };

    // ---- the ground
    const auto hump = [](P2 p, P2 c, float high, float wide_) {
        const P2 d = p - c;
        return high * std::exp(-dot(d, d) / (wide_ * wide_));
    };
    Land ground(
        t,
        [=](P2 p) {
            const int kind = stage(p);
            if (kind == 1)
                return hump(p, P2{1.6F, -4.9F} * k, .8F, 2.5F) +
                       hump(p, P2{4.9F, -4.7F} * k, .3F, 1.6F);
            if (kind == 0)
                return hump(p, P2{8.6F, .2F} * k, .72F, 2.7F) +
                       hump(p, P2{-9.4F, 3.6F} * k, .3F, 2.2F);
            return .05F;
        },
        .16F, .8F);
    ground.skip("line", bridge_from, bridge_to).skip("line", jump - .1F, land_ + .1F);
    // The model's hill is made of layers of card.
    const auto level = [&ground](P2 p) {
        const float z = ground.at(p);
        const float layer = z / .08F + .3F;
        return stage(p) == 1 && ground.gap(p, .5F) > .1F
                   ? (std::floor(layer) + smooth(.72F, 1.F, fract(layer))) * .08F
                   : z;
    };
    const auto torn = [](P2 p) { // the hole below the jump, less than nought inside
        const P2 q = p * (1 / k) - P2{.47F, -8.2F};
        return std::max(std::abs(q.x) - .5F, std::abs(q.y) - 1.25F) +
               .5F * (fbm(p.x * 2.2F, p.y * 2.2F, 4, 41) - .5F);
    };
    // White lines on blue paper.
    const auto drawn = [](P2 p, float z, float slope) {
        const auto grid = [&](float step, float width) {
            return std::max(smooth(width, width * .4F, to_line(p.x, step)),
                            smooth(width, width * .4F, to_line(p.y, step)));
        };
        float line = std::max(.16F * grid(.225F, .008F), .34F * grid(1.8F, .011F));
        if (slope > .02F)
            line = std::max(line,
                            .8F * smooth(.016F, .007F, to_line(z, .08F) / slope)); // contour lines
        return line;
    };
    const V blue = rgb(0x15396f), ink = rgb(0xc6dcf0);
    const auto paper = [=](P2 p) {
        const float cloud = fbm(p.x * .5F, p.y * .5F, 5, 42), fibre = noise(p.x * 60, p.y * 22, 43),
                    stain = fbm(p.x * 1.7F, p.y * 1.7F, 4, 44);
        V c = blue * (.72F + .5F * cloud + .1F * fibre);
        c = mix(c, rgb(0x2f62a4), .5F * smooth(.55F, .75F, stain));
        const float fold = std::min(to_line(p.x + 2.1F, 7.F), to_line(p.y + 1.2F, 7.F));
        return mix(c, rgb(0x5f8cc4), .4F * smooth(.03F, .0F, fold)) *
               (1 - .16F * smooth(.3F, .03F, fold));
    };
    const int soil = s.add([=](const Hit &h, Look &l) {
        const P2 p = flat(h.p);
        const float fine = fbm(p.x * 21, p.y * 21, 4, 45);
        // The model is a stack of boards; one sees them where it ends.
        if (h.n.z < .72F && torn(p) > .2F) {
            l.color = mix(rgb(0x8d7a5c), rgb(0xa39a86), smooth(.3F, .7F, fract(h.p.z / .08F))) *
                      (.8F + .3F * noise(h.p.z * 160, p.x * 3 + p.y * 3, 47));
            return;
        }
        switch (stage(p, true)) {
        case 0: {
            l.color = paper(p);
            l.color = mix(l.color, ink,
                          drawn(p, h.p.z,
                                h.p.z > .02F ? std::sqrt(std::max(0.F, 1 - h.n.z * h.n.z)) /
                                                   std::max(.05F, h.n.z)
                                             : 0));
            // A torn edge shows the white inside of the paper.
            const float edge = torn(p);
            if (edge < .09F)
                l.color = mix(rgb(0xc3c5c2) * (.8F + .3F * fine), l.color,
                              smooth(.04F, .09F, edge + .04F * (fine - .5F)));
            break;
        }
        case 1: {
            l.color = rgb(0xa9a498) * (.86F + .1F * fine + .1F * fbm(p.x * .7F, p.y * .7F, 3, 46));
            if (h.n.z < .95F) l.color = mix(l.color, rgb(0x8d7a5c), .7F); // edges of the layers
            if (to_line(p.x, 2.7F) < .006F || to_line(p.y, 2.7F) < .006F) l.color = l.color * .7F;
            break;
        }
        default: {
            const float near = fbm(p.x * 1.3F, p.y * 1.3F, 4, 48);
            const float mow = fract((p.x + p.y) / .62F) < .5F ? 1.08F : .92F;
            l.color = mix(rgb(0x4f7d33), rgb(0x7f9d43), near) * (.62F + .7F * fine) * mow;
        }
        }
    });
    m.use(soil).sheet(
        {-15.5F, -15.5F}, {15.5F, 15.5F}, 560, 560, [&](float x, float y) { return level({x, y}); },
        [&](float x, float y) {
            const P2 q = to_uv({x, y});
            const bool finer = x > -3.6F && x < 7.F && y > -5.95F && y < -2.3F; // laid below
            return torn({x, y}) > -.15F && std::abs(q.x) < 15 && std::abs(q.y) < 15.5F && !finer;
        });
    m.sheet({-3.75F, -6.1F}, {7.15F, -2.15F}, 436, 158,
            [&](float x, float y) { return level({x, y}); });
    s.material(soil).hole = [torn](V p, V) { return torn(flat(p)) < 0; };
    // Below the hole lies the next sheet, in the dark.
    m.use(s.add([=](const Hit &h, Look &l) {
         l.color =
             mix(paper(flat(h.p) + P2{3, 7}), ink, drawn(flat(h.p) + P2{.1F, .1F}, 0, 0)) * .3F;
     })).flat({{-3, -11, -.62F}, {4, -11, -.62F}, {4, -4, -.62F}, {-3, -4, -.62F}});

    // ---- the road in its three states
    Asphalt look;
    look.color = rgb(0x5a5b5e), look.marks.edge = .03F;
    const auto real_road = asphalt(look);
    const float mud_from = at(3.4F, 4.3F), mud_to = at(.8F, 4.3F);
    const int surface = s.add([=](const Hit &h, Look &l) {
        // Tile by tile it changes from one state to the next.
        const float a = h.t.x, side = h.t.y, half = h.t.z / 2;
        const int ix = static_cast<int>(std::floor(a / .22F)),
                  iy = static_cast<int>(std::floor(side / .22F));
        const float shifted = a + (hash(ix, iy, 3, 49) - .5F) * 2.2F;
        const int kind = stage_on(shifted);
        const P2 p = flat(h.p);
        const float fine = fbm(p.x * 20, p.y * 20, 4, 50);
        if (kind == 0) {
            l.color = paper(p) * 1.35F + V{.012F, .02F, .03F};
            const float edge = half - std::abs(side);
            float line = smooth(.018F, .008F, std::abs(edge - .03F)); // the border
            line =
                std::max(line, .55F * smooth(.012F, .005F, std::abs(edge - .1F))); // and its double
            const float beat = fract(a / .72F); // dash, dot, dash
            if (beat < .62F || (beat > .76F && beat < .86F))
                line = std::max(line, .9F * smooth(.014F, .006F, std::abs(side)));
            if (to_line(a, .45F) < .008F && edge < .2F) line = std::max(line, .7F); // stations
            const float hatch = std::abs(fract((a + side) / .11F) - .5F);
            if (edge > .1F && edge < .2F && hatch > .42F) line = std::max(line, .3F);
            l.color = mix(l.color, ink, line * (.8F + .3F * fine));
        } else if (kind == 1) {
            l.color = rgb(0x77756f) * (.9F + .1F * fine);
            const float edge = half - std::abs(side);
            if (std::abs(edge - .08F) < .013F || (std::abs(side) < .013F && fract(a / .6F) < .55F))
                l.color = rgb(0xb9b4a8);
            if (to_line(a, 2.4F) < .008F) l.color = l.color * .6F; // joints of the card
        } else {
            real_road(h, l);
            const float wet = smooth(mud_from - .1F, mud_from + .1F, a + .3F * (fine - .5F)) *
                              smooth(mud_to + .1F, mud_to - .1F, a + .3F * (fine - .5F));
            if (wet > 0) {
                const float rut = std::min(std::abs(std::abs(side) - .16F),
                                           std::abs(std::abs(side + .22F) - .1F));
                V c = rgb(0x8c8a84) * (.72F + .3F * fbm(p.x * 3, p.y * 3, 4, 51) + .1F * fine) *
                      (1 - .3F * smooth(.05F, .02F, rut));
                l.color = mix(l.color, c, wet), l.shine = .7F * wet, l.mirror = .1F * wet;
                bump(l, h.p, .02F, .05F * wet, [](V q) { return fbm(q.x * 5, q.y * 5, 4, 52); });
            }
        }
    });
    pave(m, road, surface);
    const int white = s.add(plain(rgb(0xb8b7b0), .06F)), card = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0xb3ada0) * (.92F + .1F * noise(h.p.x * 30, h.p.y * 30 + h.p.z * 30, 53));
    }),
              dark = s.add(plain(rgb(0x2c3138), .15F));
    const int pen = s.add([](const Hit &, Look &l) {
        l.color = rgb(0x9fc0de), l.glow = rgb(0x9fc0de) * .42F;
    }),
              faint = s.add([](const Hit &, Look &l) {
                  l.color = rgb(0x4f80b8), l.glow = rgb(0x4f80b8) * .3F;
              });
    const int concrete_ = s.add(concrete(rgb(0x98948b))),
              steel = s.add(metal(rgb(0x8f9aa2), .12F, .25F)),
              yellow = s.add(gloss(rgb(0xcf9a1e), .04F)),
              orange = s.add(gloss(rgb(0xc9571d), .04F)),
              balsa = s.add(planks(rgb(0xb99d6e), .03F, .9F, .006F)),
              red = s.add(gloss(rgb(0xb5302a), .06F));

    // ---- the bridge: real at first, then card, then only lines
    const auto bridge = [&](float a, float b, int body) {
        pave(m, road, body, {.from = a, .to = b, .lift = -.012F, .beyond = .1F, .thick = .08F});
    };
    const float fades = at(-5.4F, 1.5F);
    bridge(bridge_from - .5F, fades, concrete_);
    bridge(fades, at(-7.6F, 1.5F), card);
    for (const float x : {.35F, -2.9F, -6.15F}) {
        const auto p = path.at(at(x, 1.5F));
        const float foot = ground.at(flat(p.p)) - p.p.z - .1F;
        m.use(x > -5 ? concrete_ : card).box(p.frame(), {-.07F, -.16F, foot}, {.07F, .16F, -.08F}),
            m.box(p.frame(), {-.09F, -p.width / 2 - .06F, -.16F},
                  {.09F, p.width / 2 + .06F, -.08F});
    }

    // ---- barriers in the same three states
    for (const auto &wall : t.walls)
        for (const auto &[kind, line] : split(beside(wall, .05F), [&](P2 p) {
                 const float a = path.where(p);
                 return a > bridge_from - .3F && a < at(-7.F, 1.5F) ? (a < fades ? 3 : 4)
                                                                    : stage_on(a);
             })) {
            if (line.points.size() < 3) continue;
            const auto rails = [&](std::initializer_list<float> heights, float radius) {
                for (const float z : heights) {
                    auto rail = line;
                    for (V &p : rail.points) p.z += z;
                    m.tube(rail.points, radius, 5);
                }
            };
            switch (kind) {
            case 0:
                m.use(pen), rails({.02F, .13F}, .0065F);
                every(line, .36F, [&](const Frame &f, int i) {
                    m.use(pen).rod(f.at({0, 0, 0}), f.at({0, 0, .13F}), .0055F, 4),
                        m.use(faint).rod(f.at({0, 0, i % 2 ? .02F : .13F}),
                                         f.at({.36F, 0, i % 2 ? .13F : .02F}), .004F, 4);
                });
                break;
            case 1:
            case 4:
                sweep(m.use(card), line,
                      {{-.014F, -.02F}, {-.014F, .12F}, {.014F, .12F}, {.014F, -.02F}}, false);
                every(line, .7F, [&](const Frame &f, int) {
                    m.use(balsa).box(f, {-.012F, -.045F, -.02F}, {.012F, -.014F, .1F});
                });
                break;
            case 2: guard_rail(m, line, steel, dark, .1F); break;
            default:
                sweep(m.use(concrete_), line,
                      {{-.02F, -.02F}, {-.02F, .05F}, {.04F, .05F}, {.04F, -.02F}}, false);
                m.use(red), rails({.08F, .12F}, .009F);
                every(line, .3F, [&](const Frame &f, int) {
                    m.use(red).box(f, {-.01F, -.02F, .04F}, {.01F, 0, .12F});
                });
            }
        }

    // ---- what stands in the plan: only edges
    const auto stick = [&](const Frame &f, V a, V b, bool strong = true) {
        m.use(strong ? pen : faint).rod(f.at(a), f.at(b), strong ? .0065F : .0042F, 4);
    };
    const auto frame_house = [&](const Frame &f, V z) { // z: length, depth, height
        const float x = z.x / 2, y = z.y / 2;
        for (const float h : {0.F, z.z}) {
            const std::array<V, 4> c{V{-x, -y, h}, V{x, -y, h}, V{x, y, h}, V{-x, y, h}};
            for (std::size_t i = 0; i < 4; ++i)
                stick(f, c[i], c[(i + 1) % 4], !(h == 0 && (i == 2 || i == 3)));
        }
        for (const float a : {-x, x})
            for (const float b : {-y, y}) stick(f, {a, b, 0}, {a, b, z.z}, !(a < 0 && b > 0));
        const int floors = std::max(1, static_cast<int>(z.z / .24F));
        const float rise = z.z / static_cast<float>(floors);
        for (int i = 0; i < floors; ++i) {
            const float low = rise * static_cast<float>(i);
            if (i)
                stick(f, {-x, -y, low}, {x, -y, low}, false),
                    stick(f, {x, -y, low}, {x, y, low}, false);
            for (float a = -x + .1F; a < x - .12F; a += .19F)
                for (const float e : {low + .06F, low + rise - .05F})
                    stick(f, {a, -y, e}, {a + .1F, -y, e}, false);
            for (float a = -x + .1F; a < x - .12F; a += .19F)
                for (const float e : {a, a + .1F})
                    stick(f, {e, -y, low + .06F}, {e, -y, low + rise - .05F}, false);
            for (float a = -y + .1F; a < y - .12F; a += .19F) {
                for (const float e : {low + .06F, low + rise - .05F})
                    stick(f, {x, a, e}, {x, a + .1F, e}, false);
                for (const float e : {a, a + .1F})
                    stick(f, {x, e, low + .06F}, {x, e, low + rise - .05F}, false);
            }
        }
        if (z.z < .5F) { // a gable
            const float top = z.z + z.y * .4F;
            stick(f, {-x, 0, top}, {x, 0, top});
            for (const float a : {-x, x})
                for (const float b : {-y, y}) stick(f, {a, b, z.z}, {a, 0, top}, !(a < 0 && b > 0));
        } else
            stick(f, {-x, -y, z.z}, {x, y, z.z}, false),
                stick(f, {x, -y, z.z}, {-x, y, z.z}, false);
    };
    const auto ring = [&](const Frame &f, float radius, bool strong) {
        m.use(strong ? pen : faint).torus(f, radius, strong ? .0065F : .0042F, 28, 4);
    };
    const auto drawn_tree = [&](P2 p, float size) { // the sign for a tree, and its idea
        const Frame f = place(lift(p, level(p) + .008F), r(0, 6));
        if (r.chance(.5F)) {
            ring(f, size * .4F, true);
            for (int i = 0; i < 9; ++i) {
                const float a = static_cast<float>(i) * 2 * pi / 9;
                stick(f, {0, 0, 0}, {size * .4F * std::cos(a), size * .4F * std::sin(a), 0},
                      i % 3 == 0);
            }
        } else {
            stick(f, {0, 0, 0}, {0, 0, size});
            const Frame up{f.at({0, 0, size * .72F}),
                           {std::sqrt(.5F), std::sqrt(.5F), 0},
                           {0, 0, 1},
                           {std::sqrt(.5F), -std::sqrt(.5F), 0}};
            ring(up, size * .3F, true), ring(up.moved({.05F, .02F, 0}), size * .2F, false),
                ring(Frame{up.o, up.x, up.z, -up.y}, size * .3F, false);
        }
    };
    // ---- and in the model: card, balsa, cork
    const int cork = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x7f8a63), rgb(0xa09f78), noise(h.p * 60.F, 54)) * .92F;
    }),
              slot = s.add(plain(rgb(0x57544d), .1F));
    const auto card_house = [&](const Frame &f, V z) {
        m.use(card).box(f, {-z.x / 2, -z.y / 2, -.1F}, {z.x / 2, z.y / 2, z.z});
        const int floors = std::max(1, static_cast<int>(z.z / .24F));
        const float rise = z.z / static_cast<float>(floors);
        for (int i = 0; i < floors; ++i) {
            const float low = rise * static_cast<float>(i);
            for (float a = -z.x / 2 + .08F; a < z.x / 2 - .1F; a += .17F)
                m.use(slot).box(f, {a, -z.y / 2 - .003F, low + .06F},
                                {a + .1F, -z.y / 2 + .02F, low + rise - .05F});
            for (float a = -z.y / 2 + .08F; a < z.y / 2 - .1F; a += .17F)
                m.use(slot).box(f, {z.x / 2 - .02F, a, low + .06F},
                                {z.x / 2 + .003F, a + .1F, low + rise - .05F});
            m.use(balsa).box(f, {-z.x / 2 - .015F, -z.y / 2 - .015F, low + rise - .014F},
                             {z.x / 2 + .015F, z.y / 2 + .015F, low + rise + .004F});
        }
        if (r.chance(.5F))
            m.use(card).box(f.moved({-z.x * .15F, z.y * .1F, z.z}), {-.09F, -.07F, 0},
                            {.09F, .07F, .09F});
        else
            m.use(red).ball(f.moved({z.x * .2F, 0, z.z + .13F}), .028F, 12),
                m.use(steel).rod(f.at({z.x * .2F, 0, z.z}), f.at({z.x * .2F, 0, z.z + .12F}), .004F,
                                 4);
    };
    const auto card_tree = [&](P2 p, float size) {
        const Frame f = place(lift(p, level(p)));
        m.use(balsa).rod(f.at({0, 0, -.02F}), f.at({0, 0, size * .7F}), .012F, 6);
        if (r.chance(.6F))
            m.use(cork).ball(f.moved({0, 0, size * .72F}), size * .27F, 14);
        else
            for (int i = 0; i < 4; ++i)
                m.use(cork).cylinder(f.moved({0, 0, size * (.35F + .17F * static_cast<float>(i))}),
                                     size * (.27F - .06F * static_cast<float>(i)), .02F, 14);
    };
    // ---- and in the town: brick, tiles, leaves
    const std::array<int, 5> walls{
        s.add(bricks(rgb(0xa65a42), rgb(0x9a8a78), .06F, .026F, .12F)),
        s.add(plain(rgb(0xc9ae7c), .1F)), s.add(plain(rgb(0x6f93a6), .1F)),
        s.add(plain(rgb(0xb98a7a), .1F)), s.add(plain(rgb(0xa9a58f), .1F))};
    const std::array<int, 3> roofs{s.add(tiles(rgb(0x8a3a2a), .05F, .06F)),
                                   s.add(tiles(rgb(0x4e5a66), .05F, .06F)),
                                   s.add(tiles(rgb(0x7a5a3a), .05F, .06F))};
    const int pane = s.add(glowing(rgb(0xffcc7a), .7F)), trunk = s.add(bark(rgb(0x6d543c))),
              leaf = s.add(leaves(rgb(0x4f8030), rgb(0x8ea43c))),
              blossom = s.add(leaves(rgb(0xc27a8a), rgb(0xd8a0a8)));

    // Lots between the roads, square to the paper.
    const P2 pit = P2{-6.65F, 4.5F} * k; // the tall one stands here
    const auto open = [&](P2 p, float half) {
        float far = 9, view = 9;
        for (const float x : {-half, 0.F, half})
            for (const float y : {-half, 0.F, half})
                far = std::min(far, ground.gap(p + P2{x, y})),
                view = std::min(view, ground.room(p + P2{x, y}));
        const P2 q = p * (1 / k);
        if (far < .16F || torn(p) < half + .15F) return 0.F;
        if (std::abs(q.y - 1.5F) < 1.05F + half && q.x < 1.9F && q.x > -8.3F)
            return 0.F; // the bridge
        if (length(p - pit) < 1.5F) return 0.F;
        // Lettering stays readable.
        if (q.x > 1.4F && q.x < 8.2F && q.y > -12.4F && q.y < -9.9F) return 0.F;
        if (q.x > -2.3F && q.x < 1.5F && q.y > -11.4F && q.y < -8.9F) return 0.F;
        if (q.x > -1.8F && q.x < 6.F && q.y > -7.6F && q.y < -6.45F) return 0.F;
        if (length(q - P2{10.3F, 3.F}) < 1.4F || (q.y < -9.2F && q.y > -9.8F) ||
            (q.x > 9.2F && q.x < 9.8F))
            return 0.F;
        return view;
    };
    std::vector<P2> used;
    const auto free_lot = [&](P2 p, float apart) {
        for (const P2 &q : used)
            if (length(p - q) < apart) return false;
        used.push_back(p);
        return true;
    };
    for (int i = 0; i < 6000; ++i) {
        const P2 p{std::round(r(-10.4F, 10.4F) / .3F) * .3F,
                   std::round(r(-10.4F, 10.4F) / .3F) * .3F};
        const P2 q = p * (1 / k);
        if (std::max(std::abs(q.x), std::abs(q.y)) > 11.4F) continue;
        const float view = open(p, .36F);
        if (view < .5F || !free_lot(p, stage(p) == 0 ? 1.3F : 1.02F)) continue;
        const int kind = stage(p);
        const bool along_ = r.chance(.5F);
        const Frame f = place(lift(p, level(p)), along_ ? 0.F : pi / 2 * 0);
        const V size{along_ ? r(.62F, .74F) : r(.48F, .56F), along_ ? r(.48F, .56F) : r(.62F, .74F),
                     0};
        // Blocks of several floors where nothing stands behind.
        const float high = std::min(view - .12F, view > 1.5F ? r(.5F, 1.5F) : r(.26F, .8F));
        if (kind == 0)
            frame_house(f, {size.x, size.y, view < .75F ? std::min(.36F, view - .25F) : high});
        else if (kind == 1)
            card_house(f, {size.x, size.y, high});
        else
            house(m, f, {.62F, .46F, std::min(.36F, view - .28F)},
                  walls[static_cast<std::size_t>(r.pick(5))],
                  roofs[static_cast<std::size_t>(r.pick(3))], pane, white, .42F);
    }
    for (int i = 0; i < 9000; ++i) {
        const P2 p{r(-10.6F, 10.6F), r(-10.6F, 10.6F)};
        const float view = open(p, .08F);
        bool near = false;
        for (const P2 &q : used) near |= std::max(std::abs(p.x - q.x), std::abs(p.y - q.y)) < .5F;
        if (view < .32F || near || !r.chance(stage(p) == 0 ? .13F : .5F)) continue;
        used.push_back(p);
        const float size = std::min(view - .04F, r(.34F, .62F));
        switch (stage(p)) {
        case 0: drawn_tree(p, size); break;
        case 1: card_tree(p, size); break;
        default:
            broadleaf(m, place(lift(p, level(p)), r(0, 6)), trunk, r.chance(.2F) ? blossom : leaf,
                      size, r, .9F);
        }
    }

    // ---- the tower: built below, a model in the middle, drawn on top
    {
        const Frame f = place(lift(pit, 0));
        const float half = .62F, floor_ = .2F;
        const int glass_ = s.add(windows({.wall = rgb(0x8f8a80),
                                          .pane = rgb(0x1d3448),
                                          .share = .3F,
                                          .width = .155F,
                                          .height = .2F,
                                          .fill_x = .82F,
                                          .fill_y = .74F}));
        m.use(concrete_).box(f, {-half - .3F, -half - .3F, -.02F}, {half + .3F, half + .3F, .05F});
        for (int i = 0; i < 8; ++i) {
            const Frame g = f.moved({0, 0, .05F + floor_ * static_cast<float>(i)});
            if (i < 2)
                m.use(glass_).box(g, {-half, -half, 0}, {half, half, floor_}),
                    m.use(steel).box(g, {-half - .02F, -half - .02F, floor_ - .025F},
                                     {half + .02F, half + .02F, floor_});
            else if (i < 3) { // bare floors
                m.use(concrete_).box(g, {-half, -half, floor_ - .05F}, {half, half, floor_});
                for (float x = -half + .05F; x < half; x += .38F)
                    for (float y = -half + .05F; y < half; y += .38F)
                        m.box(g, {x - .03F, y - .03F, 0}, {x + .03F, y + .03F, floor_});
                m.use(orange).box(g, {-half, -half - .012F, .0F}, {half, -half - .002F, .06F}),
                    m.box(g, {half + .002F, -half, 0}, {half + .012F, half, .06F});
            } else if (i < 4)
                m.use(card).box(g, {-half + .03F, -half + .03F, 0},
                                {half - .03F, half - .03F, floor_ - .015F}),
                    m.use(balsa).box(g, {-half, -half, floor_ - .02F}, {half, half, floor_});
            else
                frame_house(g, {half * 2, half * 2, floor_});
        }
        // Its crane, half real and half a sketch.
        const Frame c = f.moved({half + .34F, half - .1F, 0});
        const auto lattice = [&](V a, V b, float wide_, bool real) {
            const V d = unit(b - a), side = unit(cross(d, V{.31F, .2F, .93F})), up = cross(side, d);
            const float all = length(b - a);
            const int n = static_cast<int>(all / (wide_ * 1.3F));
            m.use(real ? yellow : pen);
            const std::array<V, 4> corner{side * wide_ + up * wide_, up * wide_ - side * wide_,
                                          -side * wide_ - up * wide_, side * wide_ - up * wide_};
            for (const V &q : corner) m.rod(a + q * .5F, b + q * .5F, real ? .012F : .006F, 4);
            for (int i = 0; i < n; ++i) {
                const V x = a + d * (all * static_cast<float>(i) / static_cast<float>(n)),
                        y = a + d * (all * static_cast<float>(i + 1) / static_cast<float>(n));
                for (std::size_t j = 0; j < 4; ++j)
                    m.rod(x + corner[j] * .5F, y + corner[(j + 1) % 4] * .5F, real ? .007F : .004F,
                          3);
            }
        };
        const V top = c.at({0, 0, 1.75F});
        lattice(c.o, c.at({0, 0, 1.05F}), .13F, true),
            lattice(c.at({0, 0, 1.05F}), top, .13F, false);
        lattice(top, top + V{-.95F, -1.35F, 0}, .1F, false),
            lattice(top, top + V{.35F, .5F, 0}, .1F, false);
        m.use(yellow).box(place(c.at({0, 0, 1.05F})), {-.09F, -.09F, 0}, {.09F, .09F, .05F});
        m.use(pen).rod(top + V{-.8F, -1.13F, 0}, top + V{-.8F, -1.13F, -.42F}, .004F, 3);
    }

    // ---- notes on the plan
    const auto note = [&](float x, float y, bool up, const std::string &text, float high,
                          int paint = -1, float place_ = 0) { // written along x, or along y
        const Frame f{lift(P2{x, y} * k, .012F),
                      up ? V{0, 1, 0} : V{1, 0, 0},
                      up ? V{-1, 0, 0} : V{0, 1, 0},
                      {0, 0, 1}};
        letters(m, f, text, high, paint < 0 ? pen : paint, place_);
    };
    const auto flat_line = [&](P2 a, P2 b, bool strong = true) {
        m.use(strong ? pen : faint)
            .rod(lift(a * k, .01F), lift(b * k, .01F), strong ? .007F : .0045F, 4);
    };
    const auto measure = [&](P2 a, P2 b, const std::string &text) {
        const P2 d = unit(b - a), n{-d.y, d.x};
        flat_line(a, b);
        for (const auto &[p, way] : {std::pair{a, d}, std::pair{b, d * -1.F}})
            flat_line(p, p + way * .22F + n * .08F), flat_line(p, p + way * .22F - n * .08F),
                flat_line(p - n * .28F, p + n * .28F, false);
        const P2 mid = (a + b) * .5F;
        const bool up = std::abs(d.y) > std::abs(d.x);
        note(up ? mid.x - .08F : mid.x, up ? mid.y : mid.y + .08F, up, text, .17F, -1, .5F);
    };
    measure({-7.F, -9.5F}, {-.4F, -9.5F}, "6.60"), measure({1.3F, -9.5F}, {7.F, -9.5F}, "5.70"),
        measure({9.5F, -7.F}, {9.5F, 6.6F}, "13.60"), measure({-9.5F, -7.F}, {-9.5F, .4F}, "7.40"),
        measure({-3.2F, 9.1F}, {7.F, 9.1F}, "10.20");
    measure({-6.9F, -6.6F}, {-6.9F, -.2F}, "6.40");
    note(-1.7F, -10.5F, false, "TO DO", .34F,
         s.add([](const Hit &, Look &l) { l.color = rgb(0xd8573a), l.glow = l.color * .3F; })),
        note(-1.7F, -10.9F, false, "BUILD THIS PART", .16F);
    flat_line({.2F, -10.F}, {.45F, -9.1F}), flat_line({.45F, -9.1F}, {.28F, -9.32F}),
        flat_line({.45F, -9.1F}, {.52F, -9.36F});
    note(3.F, -7.05F, false, "STRAIGHT ON", .15F), note(7.05F, -4.6F, true, "HILL 0.50 HIGH", .15F),
        note(-6.95F, 6.9F, false, "SEE MODEL", .15F);
    for (const P2 &c :
         {P2{-6.85F, -6.85F}, P2{6.85F, -6.85F}, P2{6.85F, 6.45F}, P2{-3.25F, 6.45F}}) {
        flat_line(c - P2{.3F, 0}, c + P2{.3F, 0}, false),
            flat_line(c - P2{0, .3F}, c + P2{0, .3F}, false);
        const P2 out = unit(P2{c.x < 0 ? -1.F : 1.F, c.y < 0 ? -1.F : 1.F});
        flat_line(c, c + out * .78F, false),
            note(c.x + (c.x < 0 ? .1F : -.5F), c.y + (c.y < 0 ? .16F : -.34F), false, "R1.35",
                 .11F);
    }
    { // the title block, at the front corner
        const P2 a{2.2F, -11.7F}, b{7.4F, -10.1F};
        for (const float grow : {0.F, .09F}) {
            const std::array<P2, 4> c{P2{a.x - grow, a.y - grow}, P2{b.x + grow, a.y - grow},
                                      P2{b.x + grow, b.y + grow}, P2{a.x - grow, b.y + grow}};
            for (std::size_t i = 0; i < 4; ++i) flat_line(c[i], c[(i + 1) % 4]);
        }
        flat_line({a.x, -10.85F}, {b.x, -10.85F}), flat_line({5.3F, a.y}, {5.3F, -10.85F}),
            flat_line({a.x, -11.27F}, {b.x, -11.27F}, false);
        note(2.4F, -10.68F, false, "WORK IN PROGRESS", .34F),
            note(2.35F, -11.17F, false, "SHEET 29 OF 30", .16F),
            note(5.45F, -11.17F, false, "SCALE 1:1", .16F),
            note(2.35F, -11.6F, false, "EXPERIMENTAL LEAGUE", .16F),
            note(5.45F, -11.6F, false, "REV. 7", .16F);
    }
    { // north
        const Frame f = place(P2{10.3F, 3.F} * k, .012F);
        ring(f, .62F, true), ring(f, .55F, false);
        for (int i = 0; i < 24; ++i) {
            const P2 d = polar(static_cast<float>(i) * pi / 12, 1);
            stick(f, {d.x * .55F, d.y * .55F, 0},
                  {d.x * (i % 6 ? .62F : .74F), d.y * (i % 6 ? .62F : .74F), 0}, i % 6 == 0);
        }
        m.use(pen).flat({f.at({-.13F, 0, .002F}), f.at({0, 0, .002F}), f.at({0, .5F, .002F})});
        stick(f, {0, .5F, 0}, {.13F, 0, 0}), stick(f, {.13F, 0, 0}, {0, 0, 0}),
            stick(f, {-.13F, 0, 0}, {0, -.4F, 0}), stick(f, {.13F, 0, 0}, {0, -.4F, 0});
        letters(m, f.moved({0, .8F, 0}), "N", .24F, pen, .5F);
    }
    // Scale figures, cars and works along the way.
    const Folk white_folk{{card}, {card}, card}, folk_ = folk(w);
    const Folk plan_folk{{pen}, {pen}, pen};
    const CarParts parts = car_parts(w), card_parts{slot, slot, card, card, card};
    for (int i = 0; i < 1400; ++i) {
        const P2 p{r(-10.4F, 10.4F), r(-10.4F, 10.4F)};
        if (ground.gap(p) > .5F || open(p, .04F) < .24F) continue;
        bool near = false;
        for (const P2 &q : used)
            near |= std::max(std::abs(p.x - q.x), std::abs(p.y - q.y)) <
                    (length(p - q) < .3F ? .3F : .44F);
        if (near || !r.chance(.3F)) continue;
        used.push_back(p);
        const int kind = stage(p);
        person(m, place(lift(p, level(p)), r(0, 6)),
               kind == 0   ? plan_folk
               : kind == 1 ? white_folk
                           : folk_,
               r, kind == 2 && r.chance(.4F));
    }
    const auto park = [&](float x, float y, float yaw, Vehicle what, int body,
                          const CarParts &with) {
        const P2 p = P2{x, y} * k;
        if (ground.gap(p) > .16F) vehicle(m, place(lift(p, level(p)), yaw), what, body, with, .85F);
    };
    park(-3.6F, -3.7F, 0, Vehicle::saloon, card, card_parts),
        park(-2.6F, -3.7F, 0, Vehicle::van, card, card_parts),
        park(3.65F, -2.4F, pi / 2, Vehicle::bus, card, card_parts),
        park(5.8F, -1.F, pi / 2, Vehicle::saloon, card, card_parts);
    park(2.4F, 5.35F, 0, Vehicle::truck, yellow, parts),
        park(3.7F, 2.6F, pi / 2, Vehicle::saloon, red, parts),
        park(.6F, 3.25F, 0, Vehicle::pickup, orange, parts),
        park(-2.2F, 3.4F, -pi / 2, Vehicle::van, s.add(gloss(rgb(0x3f7a9a), .06F)), parts);
    const int cone_ = s.add(gloss(rgb(0xd0521a), .03F));
    for (float a = mud_from - .3F; a < mud_to + .4F; a += .45F)
        for (const float side : {-1.F, 1.F}) {
            const V p = road.on(a, side * .74F);
            if (ground.room(flat(p)) > .12F)
                cone(m, place(lift(flat(p), level(flat(p)))), cone_, white, .11F);
        }
    { // the little square inside the last bend, with water that already runs
        const Frame f = place(P2{.33F, .1F} * k, .05F);
        const int pool = s.add([](const Hit &h, Look &l) {
            l.color = mix(rgb(0x2f8a96), rgb(0x9fc9c9),
                          smooth(.55F, .7F, noise(h.p.x * 16, h.p.y * 16, 55))),
            l.mirror = .15F, l.shine = .8F;
        });
        m.use(concrete_).lathe(f, {{.34F, 0}, {.34F, .07F}, {.29F, .07F}, {.29F, .04F}}, 32),
            m.use(pool).cylinder(f, .29F, .045F, 32),
            m.use(concrete_).lathe(
                f, {{.05F, .04F}, {.03F, .16F}, {.12F, .19F}, {.12F, .2F}, {0, .2F}}, 20);
        for (int i = 0; i < 10; ++i) {
            std::vector<V> arc;
            const P2 d = polar(static_cast<float>(i) * pi / 5, 1);
            for (int j = 0; j <= 8; ++j) {
                const float a = static_cast<float>(j) / 8;
                arc.push_back(f.at({d.x * .22F * a, d.y * .22F * a, .2F + .3F * a - .46F * a * a}));
            }
            m.use(pool).tube(arc, .007F, 4);
        }
    }
    // The ramp of the missing piece, and a warning.
    const int stripes = s.add([](const Hit &h, Look &l) {
        l.color = fract((h.t.x + h.t.y) / .13F) < .5F ? rgb(0xcf9a1e) : rgb(0x1f2228);
    });
    stripe(m, road, stripes, jump - .2F, jump - .03F, 0, 1.F),
        stripe(m, road, stripes, land_ + .03F, land_ + .15F, 0, 1.F);
    pave(m, road, balsa,
         {.from = jump - .9F, .to = jump, .lift = -.012F, .beyond = .06F, .thick = .05F}),
        pave(m, road, balsa,
             {.from = land_, .to = land_ + .5F, .lift = -.012F, .beyond = .06F, .thick = .05F});
    chevrons(m, road, jump - 2.5F, 0, yellow, .2F, 3, .24F);
    for (float a = .1F; a < .9F; a += .2F)
        for (const float side : {-.52F, .52F}) {
            const float at_ = jump + a;
            const V p = path.at(at_).beside(side);
            m.use(pen).rod({p.x, p.y, .1F}, V{p.x, p.y, .1F} + path.at(at_).frame().x * .1F, .006F,
                           4);
        }

    start_gantry(w, {.post = pen, .board = faint, .checks = checker(w), .lamp = dark});
    start_marks(w, pen, checker(w));
    paint_records(w);
}

const Register add{{29, "blueprint", "Drawing Board", "Inside an architect's plan",
                    "Start on the drawing, race through the white card model and arrive in the "
                    "finished town. Mind the part that is not built yet.",
                    3,
                    "square spiral, line drawing that turns real, jump, wet concrete, long bridge",
                    layout, dress}};

} // namespace
} // namespace studio
