#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// Farm lanes that wander over rolling fields. The lane folds into a corn maze
// on its way, a rough cut crosses the maze, and a hedge lane leads home.

// The land rolls: a hill behind the north road, a swell by the east lane.
float roll(P2 q) {
    const float hill =
        .6F * std::exp(-((q.x - 3.F) * (q.x - 3.F) / 45.F + (q.y - 9.5F) * (q.y - 9.5F) / 20.F));
    const float mound =
        .45F * std::exp(-((q.x - 9.F) * (q.x - 9.F) / 14.F + (q.y + 4.F) * (q.y + 4.F) / 16.F));
    const float dip =
        -.14F * std::exp(-((q.x + 4.F) * (q.x + 4.F) / 10.F + (q.y + 2.F) * (q.y + 2.F) / 10.F));
    return .03F + hill + mound + dip + .14F * (fbm(q.x * .35F, q.y * .35F, 3, 17) - .5F);
}
const P2 pond_uv{6.F, 1.2F};

// The corn: a box in the middle of the map, with ragged edges.
bool in_corn(P2 p) {
    const P2 q = to_uv(p);
    const float e = .35F * (noise(q.x * .9F, q.y * .9F, 9) - .5F);
    return q.x > -3.4F + e && q.x < 3.0F + e && q.y > -2.9F + e && q.y < 6.5F + e;
}
// Crop of the field at a place.
enum Crop { wheat, stubble, sunflowers, pumpkins, ploughed, lavender, meadow, corn, yard };
int crop(P2 p) {
    if (in_corn(p)) return corn;
    const P2 q = to_uv(p);
    if (std::hypot((q.x + 5.3F) / 2.1F, (q.y + 2.4F) / 3.F) < 1) return yard;
    if (std::hypot((q.x - 5.7F) / 2.F, (q.y + .2F) / 3.4F) < 1) return meadow;
    return static_cast<int>(hash(cells(p.x * .36F, p.y * .36F, 21).id, 41) * 6.F);
}
bool hedge(P2 p) {
    const int c = crop(p);
    return c != corn && c != yard && cells(p.x * .36F, p.y * .36F, 21).edge() < .05F;
}
float row_dir(P2 p) { return hash(cells(p.x * .36F, p.y * .36F, 21).id, 9) * pi; }

// The maze: two lanes that wind side by side, mirrored, with a hairpin at the bottom.
float maze_right(float v) { return 1.6F + .4F * std::sin(1.2F * v); }
float maze_left(float v) { return -1.6F - .4F * std::sin(1.2F * v); }

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 4, t.extent = 14, t.laps = 2;
    const auto k = [](float u, float v, float width = 1.5F, float r = .8F) {
        return at_uv(u, v, roll({u, v}) + .02F, width, r);
    };
    std::vector<Knot> way{k(-7.6F, -6.F), k(-4.2F, -6.6F),    k(-.6F, -6.4F), k(3.F, -6.F),
                          k(5.8F, -5.F),  k(7.9F, -3.F),      k(8.6F, -.4F),  k(8.5F, 2.2F),
                          k(8.F, 4.6F),   k(6.4F, 6.F),       k(4.4F, 6.6F),  k(3.2F, 6.6F),
                          k(2.3F, 6.3F),  k(1.9F, 5.8F, 1.2F)};
    for (float v = 5.F; v >= -1.F; v -= 1.2F) way.push_back(k(maze_right(v), v, 1.2F, .9F));
    // The hairpin: a real arc of radius about 1.23 round (0, -1), level.
    for (const float a : {-1.F / 6, -2.F / 6, -3.F / 6, -4.F / 6, -5.F / 6}) {
        const float th = a * pi;
        way.push_back(k(1.227F * std::cos(th), -1.F + 1.227F * std::sin(th), 1.2F, 1.2F));
    }
    for (float v = -1.F; v <= 5.F; v += 1.2F) way.push_back(k(maze_left(v), v, 1.2F, .9F));
    way.insert(way.end(), {k(-2.5F, 6.F, 1.2F), k(-3.9F, 6.6F), k(-5.6F, 6.4F), k(-7.4F, 5.F),
                           k(-8.2F, 2.2F, 1.3F), k(-8.F, -.6F, 1.3F), k(-7.9F, -3.4F, 1.3F)});
    auto &lane = t.road("lane", Path::smooth(way, true, .4F).graded());
    const auto at = [&](float u, float v) { return lane.path.where(uv(u, v)); };
    t.start = at(-6.2F, -6.1F);
    const float leaves = at(maze_right(1.4F), 1.4F), returns = at(maze_left(1.4F), 1.4F);

    // Open verges on the outside, and the junctions where the cut leaves and joins the maze.
    lane.open_right.set(at(-7.6F, -6.F), at(3.F, -6.F), 1),
        lane.extra_right.set(at(-7.6F, -6.F), at(3.F, -6.F), .45F);
    lane.open_right.set(at(5.8F, -5.F), at(8.5F, 2.2F), 1),
        lane.extra_right.set(at(5.8F, -5.F), at(8.5F, 2.2F), .3F);
    // The north road crests a hill: keep its walls, so no car leaves it at speed.
    lane.open_left.set(leaves - .3F, leaves + .3F, 1),
        lane.open_right.set(leaves - .3F, leaves + .3F, 1);
    lane.open_left.set(returns - .3F, returns + .3F, 1),
        lane.open_right.set(returns - .3F, returns + .3F, 1);

    // The cut runs through the corn between the two lanes: rough, short, and bent.
    // A shallow arc of radius 2.27 under the maze: no bend tighter than the road can take.
    auto &cut = t.road(
        "cut", Path::smooth({k(maze_right(1.4F), 1.4F, 1.F), k(1.F, .43F, 1.F), k(0.F, .2F, 1.F),
                             k(-1.F, .43F, 1.F), k(maze_left(1.4F), 1.4F, 1.F)},
                            false, .4F)
                   .joined(lane.path));
    cut.rough.set(0, cut.path.length(), 1);
    t.branches.push_back({1, leaves, returns, {}});

    t.checkpoints = {at(8.6F, -.4F), at(4.F, 6.3F), at(0.F, -2.23F), at(-8.F, -.6F)};
    t.boosters(lane, at(1.F, -6.4F), 0, 3);
    t.boosters(lane, at(-6.F, -6.1F), 0, 2);
    t.fall = [](P2) { return -.6F; };
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route(), &cut = t.roads[1];
    const Path &path = road.path;
    const auto at = [&](float u, float v) { return path.where(uv(u, v)); };
    sun(s, 14, 31, {2.75F, 2.05F, 1.25F}, rgb(0x6a86b8), rgb(0xc8a884), .03F);
    s.saturation = 1.05F, s.bloom = .15F;
    const float brook_at = at(8.55F, 1.2F);
    const auto brook = [](P2 q) {
        return q.x > 4.9F ? std::abs(q.y - 1.2F - .3F * std::sin((q.x - 8.5F) * .9F)) : 9.F;
    };
    const auto pond = [](P2 q) {
        return std::hypot((q.x - pond_uv.x) / 1.15F, (q.y - pond_uv.y) / .72F) +
               .06F * std::sin(3 * std::atan2(q.y - pond_uv.y, q.x - pond_uv.x));
    };
    const float wet = roll({8.5F, 1.2F}) - .2F;
    Land ground(
        t,
        [&](P2 p) {
            const P2 q = to_uv(p);
            float z = roll(q) + (hedge(p) ? .03F : 0);
            const float in = std::min(brook(q) / .42F, pond(q));
            return mix(wet - .14F, z, smooth(.75F, 1.35F, in));
        },
        .04F, .35F);
    ground.skip("lane", brook_at - .62F, brook_at + .62F);

    // ---- fields
    const int soil = s.add([&](const Hit &h, Look &l) {
        const P2 p = flat(h.p), q = to_uv(p);
        const float n = fbm(p.x * 1.2F, p.y * 1.2F, 5, 5), fine = fbm(p.x * 22, p.y * 22, 4, 6),
                    dir = row_dir(p), row = p.x * std::cos(dir) + p.y * std::sin(dir);
        const V earth = mix(rgb(0x8a5f3a), rgb(0x5f3f27), n) * (.7F + .5F * fine),
                green = mix(rgb(0x7f9f3e), rgb(0x5a8232), n) * (.7F + .45F * fine);
        V c = green;
        switch (crop(p)) {
        case wheat: c = mix(rgb(0xd8a840), rgb(0xb98528), n) * (.7F + .4F * fine); break;
        case stubble:
            c = mix(rgb(0xdcb868), rgb(0xb8924a), n) * (.72F + .35F * fine) *
                (.82F + .22F * smooth(-.3F, .5F, std::sin(row * 2 * pi / .16F)));
            break;
        case sunflowers:
        case corn: c = mix(green, earth, .6F); break;
        case pumpkins: c = mix(earth, green, smooth(.42F, .6F, fbm(p.x * 4, p.y * 4, 4, 7))); break;
        case ploughed:
            c = earth * (.68F + .42F * smooth(-.7F, .7F, std::sin(row * 2 * pi / .17F)));
            break;
        case lavender: c = mix(earth, green, .3F); break;
        case yard: c = mix(rgb(0xc8a878), rgb(0xa88858), n) * (.75F + .4F * fine); break;
        default:
            if (cells(p.x * 9, p.y * 9, 8).near < .13F)
                c = hash(cells(p.x * 9, p.y * 9, 8).id, 1, 9) < .5F ? rgb(0xf4ecd8) : rgb(0xf0c83a);
        }
        if (hedge(p)) c = green * .8F;
        if (std::min(brook(q) / .42F, pond(q)) < 1.25F)
            c = mix(rgb(0x9a8058), green, smooth(1.05F, 1.25F, std::min(brook(q) / .42F, pond(q))));
        l.color = c;
        if (const int k = crop(p); k == ploughed)
            bump(l, h.p, .02F, .05F, [dir](V o) {
                return .5F +
                       .5F * std::sin((o.x * std::cos(dir) + o.y * std::sin(dir)) * 2 * pi / .17F);
            });
    });
    ground.lay(m, soil, {-18, -18}, {18, 18}, .055F, [](P2 p) {
        const P2 q = to_uv(p);
        return std::abs(q.x) < 13.F && q.y > -11.8F && q.y < 11.F;
    });
    const int water = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        l.color = mix(rgb(0x4a8a96), rgb(0x2a5f74), fbm(q.x * 1.8F, q.y * 1.8F, 4, 10)),
        l.mirror = .3F, l.shine = 1.F, l.shine_size = 90;
        bump(l, h.p, .012F, .04F, [](V p) { return fbm(p.x * 5, p.y * 5, 3, 11); });
    });
    m.use(water).flat({lift(uv(4.2F, -.2F), wet), lift(uv(13, -.2F), wet), lift(uv(13, 2.6F), wet),
                       lift(uv(4.2F, 2.6F), wet)});

    // ---- lanes
    const int lane = s.add([](const Hit &h, Look &l) {
        const float n = fbm(h.p.x * 1.4F, h.p.y * 1.4F, 5, 12),
                    fine = fbm(h.p.x * 20, h.p.y * 20, 4, 13), side = h.t.y,
                    edge = h.t.z / 2 - std::abs(side), wander = .03F * std::sin(h.t.x * 1.3F);
        V c = mix(rgb(0xc89a62), rgb(0x9c7240), n) * (.72F + .42F * fine);
        for (const float x : {.2F, -.2F})
            c = c * (1 - .27F * smooth(.085F, .03F, std::abs(side - x + wander)));
        const float mid = smooth(.09F, .02F, std::abs(side + wander)) *
                          smooth(.42F, .55F, fbm(h.t.x * 1.1F, 3, 4, 14)); // grass between the ruts
        const float verge = smooth(.13F, .0F, edge + .12F * (fine - .5F));
        c = mix(c, mix(rgb(0x7f9a3e), rgb(0x5a7a2c), fine) * (.8F + .3F * noise(h.p * 60.F, 15)),
                std::max(.75F * mid, verge));
        if (cells(h.p.x * 9, h.p.y * 9, 16).near < .1F && noise(h.p.x * 2, h.p.y * 2, 17) > .5F)
            c = rgb(0xb8aa90) * (.7F + .4F * fine);
        l.color = c;
        bump(l, h.p, .016F, .04F, [](V p) { return fbm(p.x * 10, p.y * 10, 3, 18); });
    });
    pave(m, road, lane),
        pave(m, cut, s.add(dirt(rgb(0x9a7446), rgb(0x64472a), 1.4F)), {.lift = -.003F});
    const auto timber = [](V a) {
        return [a](const Hit &h, Look &l) {
            l.color = a * (.62F + .5F * noise(h.p.x * 30 + h.p.z * 7, h.p.y * 30 - h.p.z * 5, 19)) *
                      (.85F + .25F * fbm(h.p * 5.F, 3, 20));
        };
    };
    const int grey_wood = s.add(timber(rgb(0xa89478))), brown_wood = s.add(timber(rgb(0x8a5f3a))),
              stone = s.add([](const Hit &h, Look &l) {
                  l.color = mix(rgb(0xb0a68e), rgb(0x7a7262), noise(h.p * 7.F, 21)) *
                            (.7F + .45F * noise(h.p * 34.F, 22));
              });
    { // the bridge
        const int plank = s.add([](const Hit &h, Look &l) {
            const float row = std::floor(h.t.x / .13F);
            l.color = mix(rgb(0xa8845a), rgb(0x7f5f3c), hash(static_cast<int>(row), 1, 23)) *
                      (.7F + .4F * noise(h.t.x * 50, h.t.y * 5, 24)) *
                      (to_line(h.t.x, .13F) < .008F ? .35F : 1.F);
        });
        pave(m, road, plank,
             {.from = brook_at - .72F, .to = brook_at + .72F, .lift = .004F, .thick = .07F});
        for (const float side : {-1.F, 1.F}) {
            const auto edge = beside(road, brook_at - .72F, brook_at + .72F,
                                     side * (path.at(brook_at).width / 2 + .05F));
            wood_fence(m, edge, brown_wood, .2F, .24F, 2);
            m.use(stone).box(
                place(road.on(brook_at - .68F, side * .5F, -.35F), path.at(brook_at).yaw()),
                {.16F, .6F, .32F}),
                m.box(place(road.on(brook_at + .68F, side * .5F, -.35F), path.at(brook_at).yaw()),
                      {.16F, .6F, .32F});
        }
    }
    const int straw = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0xe8c260), rgb(0xb98a34), noise(h.p * 24.F, 25)) *
                  (.7F + .45F * noise(h.p.x * 90, h.p.y * 90 + h.p.z * 40, 26));
    }),
              string_ = s.add(plain(rgb(0x7a4a2a)));
    const auto kind_of = [&](P2 p) {
        const float a = path.nearest(p).s;
        if (std::abs(a - brook_at) < .75F) return 3;
        const P2 q = to_uv(p);
        return std::abs(q.x) < 3.F && q.y < 5.8F && q.y > -3.F ? 0 : q.x > 2 ? 1 : 2;
    };
    for (const auto &wall : t.walls)
        for (const auto &[kind, part] : split(beside(wall, .06F), kind_of)) {
            if (part.points.size() < 2 || kind == 3) continue;
            if (kind == 1)
                wood_fence(m, part, grey_wood, .17F, .36F, 3);
            else if (kind == 2) {
                // The near side stays low, or it would hide a car that hugs it.
                for (const auto &[front, piece] :
                     split(part, [&](P2 p) { return near_side(road, p) ? 1 : 0; }))
                    if (piece.points.size() > 1)
                        stone_wall(m, piece, stone, r, front ? .075F : .13F, front ? .08F : .1F);
            } else
                every(part, .3F, [&](const Frame &f, int i) {
                    const Frame g = f.turned(r(-.06F, .06F));
                    const bool front = near_side(road, {f.o.x, f.o.y});
                    const float tall = front ? .08F : .14F;
                    m.use(straw).block(g, {.28F, .13F, tall}, .02F);
                    for (const float x : {-.07F, .07F})
                        m.use(string_).box(g.moved({x, 0, 0}), {.008F, .134F, tall + .003F});
                    if (i % 6 == 2 && !front)
                        m.use(straw).block(g.moved({.02F, .01F, .14F}).turned(.2F),
                                           {.27F, .13F, .13F}, .02F);
                });
        }

    // ---- what stands in the fields
    std::vector<std::pair<P2, float>> kept;
    const auto free_at = [&](P2 p, float need) {
        for (const auto &[q, size] : kept)
            if (length(p - q) < need + size) return false;
        const P2 q = to_uv(p);
        return ground.gap(p) > need && std::min(brook(q) / .42F, pond(q)) > 1.3F;
    };
    const auto tall = [&](P2 p, float want) { return std::min(want, ground.room(p)); };
    // The farm: a red barn with white boards, a silo, a house and a windmill.
    const int red_boards = s.add([](const Hit &h, Look &l) {
        const float x = std::abs(h.n.x) > std::abs(h.n.y) ? h.p.y : h.p.x;
        l.color = rgb(0xb0372a) *
                  (.72F + .3F * noise(h.p * 9.F, 27) +
                   .12F * hash(static_cast<int>(std::floor(x / .055F)), 1, 28)) *
                  (to_line(x, .055F) < .005F ? .55F : 1.F);
    }),
              white = s.add([](const Hit &h, Look &l) {
                  l.color = rgb(0xf0ead8) * (.86F + .16F * noise(h.p * 12.F, 29));
              }),
              shingle = s.add(tiles(rgb(0x6a5a50), .06F, .05F)),
              red_tile = s.add(tiles(rgb(0xb8583a), .055F, .055F)),
              dark = s.add(plain(rgb(0x241a14), .2F)), pane = s.add([](const Hit &, Look &l) {
                  l.color = rgb(0x3a4a58), l.mirror = .2F, l.glow = V{.3F, .2F, .08F};
              }),
              tin = s.add(corrugated(rgb(0xb8bcc0), .035F, .25F));
    {
        const P2 c = uv(-4.75F, -3.55F);
        const Frame f = place(lift(c, ground.at(c) - .03F), uv_yaw);
        const float a = 1.15F, b = .52F, h = .46F; // half length, half depth, height of the walls
        m.use(stone).box(f, {2 * a + .06F, 2 * b + .06F, .07F}),
            m.use(red_boards).box(f, {2 * a, 2 * b, h});
        // A gambrel roof.
        const std::array<P2, 5> bend{{{-b - .1F, h - .05F},
                                      {-b * .62F, h + .3F},
                                      {0, h + .46F},
                                      {b * .62F, h + .3F},
                                      {b + .1F, h - .05F}}};
        for (std::size_t i = 0; i < 4; ++i) {
            m.use(shingle).flat({f.at({-a - .08F, bend[i].x, bend[i].y}),
                                 f.at({a + .08F, bend[i].x, bend[i].y}),
                                 f.at({a + .08F, bend[i + 1].x, bend[i + 1].y}),
                                 f.at({-a - .08F, bend[i + 1].x, bend[i + 1].y})});
            m.use(white).rod(f.at({-a - .08F, bend[i].x, bend[i].y}),
                             f.at({-a - .08F, bend[i + 1].x, bend[i + 1].y}), .018F, 5),
                m.rod(f.at({a + .08F, bend[i].x, bend[i].y}),
                      f.at({a + .08F, bend[i + 1].x, bend[i + 1].y}), .018F, 5);
        }
        for (const float x : {-a, a}) {
            std::vector<V> end;
            for (const P2 q : bend) end.push_back(f.at({x, std::clamp(q.x, -b, b), q.y}));
            if (x < 0) std::reverse(end.begin(), end.end());
            m.use(red_boards).flat(end);
        }
        // Doors with white crosses, and a loft window over them.
        for (const float x : {-.62F, .62F}) {
            m.use(dark).box(f, {x - .21F, -b - .006F, 0}, {x + .21F, -b, .37F});
            for (const float side : {-1.F, 1.F}) {
                const Frame d = f.moved({x + side * .33F, -b - .02F, .02F});
                m.use(red_boards).box(d, {.22F, .02F, .36F});
                const auto bar = [&](float x0, float z0, float x1, float z1) {
                    m.use(white).rod(d.at({x0, -.014F, z0}), d.at({x1, -.014F, z1}), .012F, 5);
                };
                bar(-.1F, .01F, .1F, .35F), bar(.1F, .01F, -.1F, .35F), bar(-.1F, .01F, -.1F, .35F),
                    bar(.1F, .01F, .1F, .35F), bar(-.1F, .01F, .1F, .01F),
                    bar(-.1F, .35F, .1F, .35F);
            }
            m.use(straw).block(f.moved({x + .05F, -b - .1F, 0}).turned(.4F), {.26F, .13F, .12F},
                               .02F);
        }
        m.use(white).box(f, {-.09F, -b - .012F, .14F}, {.09F, -b, .32F}),
            m.use(pane).box(f, {-.07F, -b - .02F, .155F}, {.07F, -b, .305F});
        const Frame v = f.moved({0, 0, h + .44F});
        m.use(white).box(v, {.18F, .18F, .12F}),
            m.use(shingle).lathe(v.turned(pi / 4), {{.17F, .12F}, {0, .24F}}, 4);
        kept.push_back({c, .95F}), kept.push_back({c - uv(.8F, 0), .75F}),
            kept.push_back({c + uv(.8F, 0), .75F});
        const P2 e = uv(-6.35F, -3.15F);
        const Frame g = place(lift(e, ground.at(e) - .03F));
        m.use(tin).lathe(g, {{.26F, 0}, {.26F, .85F}}, 30),
            m.use(white).lathe(g, {{.27F, .85F}, {.24F, .98F}, {.13F, 1.08F}, {0, 1.11F}}, 30),
            kept.push_back({e, .34F});
        const P2 i = uv(-5.3F, .05F);
        const Frame k = place(lift(i, ground.at(i) - .03F), uv_yaw - .1F);
        m.use(stone).box(k, {1.24F, .66F, .06F}),
            house(m, k.moved({0, 0, .05F}), {1.15F, .58F, .34F}, white, red_tile, pane, brown_wood),
            m.use(stone).box(k.moved({.35F, .1F, .4F}), {.1F, .1F, .28F}),
            m.use(brown_wood).box(k.moved({0, -.42F, .2F}), {.7F, .26F, .02F});
        for (const float x : {-.32F, .32F})
            m.rod(k.at({x, -.53F, 0}), k.at({x, -.53F, .2F}), .012F, 6);
        kept.push_back({i, .8F});
    }
    {
        const P2 c = uv(-.1F, 7.55F);
        const Frame f = place(lift(c, ground.at(c) - .03F), uv_yaw - .35F);
        m.use(stone).lathe(f, {{.5F, 0}, {.5F, .12F}, {.44F, .14F}}, 24),
            m.use(white).lathe(f, {{.44F, .14F}, {.3F, 1.05F}}, 24),
            m.use(brown_wood).lathe(f, {{.52F, .4F}, {.52F, .43F}, {.36F, .43F}}, 24),
            m.use(red_tile).lathe(f, {{.35F, 1.05F}, {.2F, 1.27F}, {0, 1.36F}}, 24),
            m.use(brown_wood).box(f.moved({0, -.42F, .14F}), {.16F, .06F, .26F});
        for (int i = 0; i < 12; ++i) {
            const P2 d = polar(static_cast<float>(i) * pi / 6, .5F);
            m.rod(f.at({d.x, d.y, .43F}), f.at({d.x, d.y, .54F}), .008F, 5);
        }
        const Frame hub{f.at({0, -.46F, 1.1F}), f.x, f.z, f.y * -1.F};
        m.use(brown_wood).rod(f.at({0, -.2F, 1.1F}), hub.o, .035F, 8);
        for (int i = 0; i < 4; ++i) {
            const Frame b = hub.turned(.5F + static_cast<float>(i) * pi / 2);
            m.use(brown_wood).rod(b.at({0, 0, 0}), b.at({.98F, 0, 0}), .014F, 6);
            m.use(white).flat({b.at({.18F, .01F, 0}), b.at({.96F, .01F, .02F}),
                               b.at({.96F, .2F, .04F}), b.at({.18F, .2F, .02F})}),
                m.flat({b.at({.18F, .2F, .02F}), b.at({.96F, .2F, .04F}), b.at({.96F, .01F, .02F}),
                        b.at({.18F, .01F, 0})});
            for (int j = 0; j <= 6; ++j) {
                const float x = .18F + .13F * static_cast<float>(j);
                m.use(brown_wood).rod(b.at({x, 0, .025F}), b.at({x, .2F, .045F}), .006F, 4);
            }
        }
        kept.push_back({c, .6F});
    }
    // Pumpkins, sunflowers, lavender, corn, wheat and round bales.
    const int pumpkin = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0xf08a22), rgb(0xd8641a), noise(h.p * 8.F, 30)) *
                  (.75F + .3F * noise(h.p * 40.F, 31)),
        l.shine = .5F;
    }),
              stem = s.add(plain(rgb(0x6f7a34), .2F)),
              vine = s.add(leaves(rgb(0x6a9a3a), rgb(0x3f6a24), .2F));
    const auto gourd = [&](V foot, float k) {
        const int seed = r.pick(99);
        m.use(pumpkin).blob(
            place(foot + V{0, 0, k * .62F}, r(0, 6.3F)).sized(V{1, 1, r(.68F, .85F)}), k, 22,
            [seed](V d) {
                const float a = std::atan2(d.y, d.x);
                return -.13F * std::pow(std::abs(std::cos(a * 5)), 6.F) * (1 - .6F * d.z * d.z) -
                       .2F * smooth(.75F, 1.F, std::abs(d.z)) +
                       .03F * std::sin(a + static_cast<float>(seed));
            });
        m.use(stem).rod(foot + V{0, 0, k * 1.1F}, foot + V{k * .15F, 0, k * 1.5F}, k * .11F, 6);
    };
    scatter(
        r, 60000, {-18, -18}, {18, 18}, .3F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 12 && q.y > -9.8F && q.y < 10 && crop(p) == pumpkins &&
                   !hedge(p) && free_at(p, .15F) && ground.room(p) > .1F;
        },
        [&](P2 p) {
            const float k = std::min(r(.07F, .14F), ground.room(p) * .6F);
            gourd(lift(p, ground.at(p) - .01F), k);
            for (int i = 0; i < 5; ++i) {
                const P2 d = polar(r(0, 6.3F), r(.8F, 1.7F) * k + .03F), o = p + d;
                const V c = lift(o, ground.at(o) + .035F);
                const P2 x = polar(r(0, 6.3F), .05F);
                m.use(vine).flat({c - lift(x, 0), c + lift({-x.y * .8F, x.x * .8F}, .012F),
                                  c + lift(x, 0), c - lift({-x.y * .8F, x.x * .8F}, -.012F)});
            }
        });
    const int petal = s.add([](const Hit &, Look &l) {
        l.color = rgb(0xffc41e), l.through = V{.14F, .09F, 0};
    }),
              heart = s.add(plain(rgb(0x4a2a14), .3F)),
              leaf = s.add(leaves(rgb(0x7aa43c), rgb(0x4f7a28), .25F));
    const auto sunflower = [&](P2 p, float h) {
        const V foot = lift(p, ground.at(p) - .01F),
                top = foot + V{r(-.01F, .01F), r(-.01F, .01F), h};
        m.use(leaf).rod(foot, top, .009F, 5);
        for (int i = 0; i < 4; ++i) {
            const V c = mix(foot, top, .3F + .15F * static_cast<float>(i));
            const P2 d = polar(static_cast<float>(i) * 2.4F + p.x * 5), e{-d.y * .4F, d.x * .4F};
            m.flat({c, c + lift(d * .05F + e * .06F, .012F), c + lift(d * .11F, -.015F),
                    c + lift(d * .05F - e * .06F, .012F)});
        }
        const V face = unit(lift(uv(.35F, -1), .75F)), x = unit(cross(V{0, 0, 1}, face)),
                y = cross(face, x);
        for (int ring = 0; ring < 2; ++ring)
            for (int i = 0; i < 11; ++i) {
                const float a =
                    (static_cast<float>(i) + .5F * static_cast<float>(ring)) * 2 * pi / 11;
                const V d = x * std::cos(a) + y * std::sin(a),
                        e = x * -std::sin(a) + y * std::cos(a);
                m.use(petal).flat({top + d * .022F, top + d * .05F - e * .014F + face * .004F,
                                   top + d * .078F + face * (.012F * static_cast<float>(ring)),
                                   top + d * .05F + e * .014F + face * .004F});
            }
        m.use(heart).ball(Frame{top + face * .002F, x, y, face * .45F}, .032F, 9);
    };
    const auto rows = [&](int which, float across, float step,
                          const auto &put) { // plants in the rows of a field
        for (float a = -18; a < 18; a += step)
            for (float b = -18; b < 18; b += step) {
                const P2 raw{a + r(0, step), b + r(0, step)};
                if (crop(raw) != which) continue;
                const float dir = row_dir(raw), row = raw.x * std::cos(dir) + raw.y * std::sin(dir),
                            off = std::round(row / across) * across - row;
                const P2 p = raw + polar(dir, off + r(-.02F, .02F)), q = to_uv(p);
                if (std::abs(q.x) > 12.2F || q.y < -10.2F || q.y > 10.5F || crop(p) != which ||
                    hedge(p) || !free_at(p, .07F))
                    continue;
                put(p);
            }
    };
    rows(sunflowers, .26F, .17F, [&](P2 p) {
        if (const float h = tall(p, r(.27F, .36F)); h > .1F) sunflower(p, h);
    });
    const int blossom = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x8a62d0), rgb(0x6240a8), noise(h.p * 20.F, 32)) *
                  (.7F + .5F * noise(h.p * 60.F, 33));
        bump(l, h.p, .012F, .04F, [](V p) { return noise(p * 50.F, 34); });
    });
    rows(lavender, .3F, .11F, [&](P2 p) {
        const float k = std::min(.1F, ground.room(p) * .7F + .02F);
        if (k > .03F) {
            const int seed = r.pick(999);
            m.use(blossom).blob(place(lift(p, ground.at(p) + k * .3F)).sized(V{1, 1, .85F}), k, 9,
                                [seed](V d) { return .4F * (noise(d * 4.F, seed) - .5F); });
        }
    });
    const int ear = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0xb98a34), rgb(0xf2cc6a), smooth(0, .2F, h.t.y + .1F)) *
                  (.75F + .4F * noise(h.p * 40.F, 35)),
        l.through = V{.1F, .07F, .02F};
    });
    for (float a = -18; a < 18; a += .072F)
        for (float b = -18; b < 18; b += .072F) {
            const P2 p{a + r(0, .07F), b + r(0, .07F)}, q = to_uv(p);
            if (std::abs(q.x) > 12.4F || q.y < -10.4F || q.y > 10.8F || crop(p) != wheat ||
                hedge(p) || ground.gap(p) < .06F)
                continue;
            tuft(m.use(ear), lift(p, ground.at(p) - .01F), 5,
                 std::min(r(.12F, .17F), ground.room(p) + .05F), r, .04F);
        }
    const int stalk = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x7f9a3a), rgb(0xc8a84a), noise(h.p * 5.F, 36)) *
                  (.65F + .5F * noise(h.p * 40.F, 37)),
        l.through = V{.06F, .07F, .01F};
    }),
              cob = s.add(plain(rgb(0xf0c03a), .2F, 40));
    const auto maize = [&](P2 p, float h) {
        const V foot = lift(p, ground.at(p) - .01F),
                top = foot + V{r(-.02F, .02F), r(-.02F, .02F), h};
        m.use(stalk).rod(foot, top, .01F, 5);
        for (int i = 0; i < 7; ++i) {
            const V c = mix(foot, top, .15F + .12F * static_cast<float>(i));
            const P2 d = polar(static_cast<float>(i) * 2.6F + p.x * 7),
                     e{-d.y * .013F, d.x * .013F};
            const float l_ = h * r(.28F, .42F);
            const V mid = c + lift(d * (l_ * .5F), h * .1F), tip = c + lift(d * l_, -h * .04F);
            m.flat({c, mid + lift(e, 0), tip, mid - lift(e, 0)}),
                m.flat({mid - lift(e, 0), tip, mid + lift(e, 0), c});
        }
        if (h > .3F)
            m.use(cob).rod(mix(foot, top, .5F),
                           mix(foot, top, .5F) + lift(polar(p.y * 9, .035F), .07F), .017F, 6);
        for (int i = 0; i < 3; ++i)
            m.use(ear).rod(top, top + lift(polar(static_cast<float>(i) * 2.1F, .03F), .05F), .004F,
                           4);
    };
    rows(corn, .17F, .12F, [&](P2 p) {
        if (const float h = tall(p, r(.48F, .62F)); h > .09F) maize(p, h);
    });
    const auto round_bale = [&](P2 p, float k) {
        const float yaw = r(0, 6.3F);
        const Frame f = place(lift(p, ground.at(p) + k * .96F), yaw);
        m.use(straw).lathe(Frame{f.at({0, -k * .9F, 0}), f.x, f.z * -1.F, f.y},
                           {{0, .012F},
                            {k * .3F, .004F},
                            {k * .35F, .012F},
                            {k * .65F, .002F},
                            {k * .7F, .01F},
                            {k * .97F, 0},
                            {k, .03F},
                            {k, k * 1.77F},
                            {k * .97F, k * 1.8F},
                            {0, k * 1.8F}},
                           26);
        kept.push_back({p, k * 1.1F});
    };
    scatter(
        r, 20000, {-18, -18}, {18, 18}, .85F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 12 && q.y > -9.9F && q.y < 9.8F && crop(p) == stubble &&
                   !hedge(p) && free_at(p, .25F) && ground.room(p) > .3F;
        },
        [&](P2 p) { round_bale(p, .17F); });

    // ---- animals, machines, people
    const int wool = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0xf6efe0) * (.72F + .35F * noise(h.p * 26.F, 38));
        bump(l, h.p, .015F, .05F, [](V p) { return noise(p * 30.F, 39); });
    }),
              hide = s.add([](const Hit &h, Look &l) {
                  l.color = fbm(h.p * 5.F, 3, 40) > .5F ? rgb(0x5a3a28) : rgb(0xf4eee0);
              }),
              black = s.add(plain(rgb(0x1f1a18))), pink = s.add(plain(rgb(0xe8a898)));
    const auto beast = [&](P2 p, float k, int coat, bool cow) {
        const Frame f = place(lift(p, ground.at(p) - .005F), r(0, 6.3F), k);
        for (const float x : {-.11F, .1F})
            for (const float y : {-.045F, .045F})
                m.use(cow ? coat : black).rod(f.at({x, y, 0}), f.at({x, y, .12F}), .018F, 6);
        m.use(coat).blob(f.moved({0, 0, .19F}).sized(V{1.55F, .82F, .8F}), .115F, 16, [cow](V d) {
            return cow ? .1F * std::abs(d.x) : .16F * (noise(d * 6.F, 41) - .5F);
        });
        m.use(cow ? coat : black)
            .blob(f.moved({.21F, 0, cow ? .22F : .21F}).sized(V{1.35F, .75F, .85F}), .055F, 10,
                  [](V) { return 0.F; }),
            m.use(cow ? pink : black).ball(f.moved({.275F, 0, cow ? .2F : .19F}), .024F, 8);
        for (const float y : {-.05F, .05F})
            m.use(cow ? coat : black)
                .rod(f.at({.18F, y * .8F, .25F}), f.at({.17F, y * 1.7F, .25F}), .012F, 5);
        if (cow) m.use(coat).rod(f.at({-.18F, 0, .24F}), f.at({-.21F, 0, .1F}), .008F, 5);
        kept.push_back({p, .22F * k});
    };
    for (const auto &[u, v, cow] : {std::tuple{5.2F, -2.1F, true},
                                    {6.2F, -2.6F, true},
                                    {4.7F, -3.F, true},
                                    {5.9F, -1.4F, true},
                                    {4.4F, -.9F, false},
                                    {4.8F, -.6F, false},
                                    {4.3F, -.4F, false},
                                    {5.3F, -.3F, false},
                                    {6.7F, 2.6F, false},
                                    {6.3F, 2.9F, false},
                                    {5.8F, 2.7F, false},
                                    {6.9F, -1.6F, true}})
        if (free_at(uv(u, v), .2F)) beast(uv(u, v), cow ? 1.05F : .85F, cow ? hide : wool, cow);
    const int green = s.add(gloss(rgb(0x3a7a34), .05F, .7F)),
              yellow = s.add(gloss(rgb(0xf2c02a), .05F, .6F)),
              rubber = s.add(plain(rgb(0x26231f), .2F));
    const auto wheel = [&](const Frame &f, V c, float k, float wide) {
        m.use(rubber).cylinder(Frame{f.at({c.x, c.y - wide / 2, c.z}), f.x, f.z * -1.F, f.y}, k,
                               wide, 22);
        m.use(yellow).cylinder(
            Frame{f.at({c.x, c.y - wide / 2 - .006F, c.z}), f.x, f.z * -1.F, f.y}, k * .55F,
            wide + .012F, 16);
    };
    const auto tractor = [&](P2 p, float yaw) {
        const Frame f = place(lift(p, ground.at(p)), yaw);
        wheel(f, {-.13F, -.13F, .13F}, .13F, .07F), wheel(f, {-.13F, .13F, .13F}, .13F, .07F),
            wheel(f, {.19F, -.1F, .075F}, .075F, .05F), wheel(f, {.19F, .1F, .075F}, .075F, .05F);
        m.use(green).block(f.moved({.1F, 0, .1F}), {.3F, .13F, .12F}, .02F),
            m.block(f.moved({-.13F, 0, .1F}), {.18F, .18F, .08F}, .02F),
            m.box(f.moved({-.13F, 0, .4F}), {.2F, .2F, .02F}),
            m.use(yellow).box(f.moved({.255F, 0, .12F}), {.012F, .1F, .07F});
        for (const float x : {-.22F, -.04F})
            for (const float y : {-.085F, .085F})
                m.use(green).rod(f.at({x, y, .17F}), f.at({x, y, .4F}), .007F, 5);
        m.use(rubber).rod(f.at({.17F, .04F, .2F}), f.at({.17F, .04F, .34F}), .012F, 6),
            kept.push_back({p, .3F});
    };
    tractor(uv(-6.3F, -5.F), uv_yaw + .3F);
    {
        const P2 p = uv(-3.3F, 4.2F);
        if (ground.gap(p) > .4F) {
            tractor(p, uv_yaw + 2.8F);
            const Frame f = place(lift(p, ground.at(p)), uv_yaw + 2.8F).moved({-.62F, 0, 0});
            wheel(f, {0, -.14F, .08F}, .08F, .05F), wheel(f, {0, .14F, .08F}, .08F, .05F),
                m.use(brown_wood).box(f.moved({0, 0, .1F}), {.5F, .24F, .1F});
            for (int i = 0; i < 12; ++i) gourd(f.at({r(-.19F, .19F), r(-.08F, .08F), .17F}), .05F);
            kept.push_back({p + polar(uv_yaw + 2.8F, -.6F), .35F});
        }
    }
    const Folk crowd = folk(w);
    { // a scarecrow among the corn, and people at a farm stall
        const P2 p = uv(-.05F, 3.1F);
        const Frame f = place(lift(p, ground.at(p)), uv_yaw);
        const float h = std::min(.9F, ground.room(p) + .1F);
        m.use(brown_wood).rod(f.o, f.at({0, 0, h}), .016F, 6),
            m.rod(f.at({-.24F, 0, h * .76F}), f.at({.24F, 0, h * .76F}), .013F, 6);
        m.use(s.add(checks(rgb(0xb8382a), rgb(0x3a2a24), .05F)))
            .box(f.moved({0, 0, h * .5F}), {.16F, .08F, h * .32F}),
            m.box(f.moved({0, 0, h * .7F}), {.42F, .06F, .07F}),
            m.use(straw).ball(f.moved({0, 0, h * .93F}), .07F, 12),
            m.use(brown_wood)
                .lathe(f.moved({0, 0, h * .98F}), {{.15F, 0}, {.07F, .02F}, {.05F, .1F}, {0, .11F}},
                       14);
        const P2 q = uv(-3.4F, -4.75F);
        if (ground.gap(q) > .3F) {
            const Frame g = place(lift(q, ground.at(q)), uv_yaw);
            m.use(brown_wood).box(g, {.7F, .22F, .13F});
            for (int i = 0; i < 9; ++i)
                gourd(g.at({-.3F + .075F * static_cast<float>(i), r(-.05F, .05F), .13F}), .038F);
            for (const float x : {-.36F, .36F})
                m.use(white).rod(g.at({x, 0, 0}), g.at({x, 0, .42F}), .012F, 6);
            for (int i = 0; i < 7; ++i)
                m.use(i % 2 ? white : red_boards)
                    .flat({g.at({-.42F + .12F * static_cast<float>(i), -.24F, .36F}),
                           g.at({-.3F + .12F * static_cast<float>(i), -.24F, .36F}),
                           g.at({-.3F + .12F * static_cast<float>(i), .16F, .47F}),
                           g.at({-.42F + .12F * static_cast<float>(i), .16F, .47F})});
            for (int i = 0; i < 4; ++i)
                person(m,
                       g.moved({-.36F + .24F * static_cast<float>(i), i % 2 ? .24F : -.3F, 0})
                           .turned(i % 2 ? -pi / 2 : pi / 2),
                       crowd, r);
            kept.push_back({q, .5F});
        }
    }
    // Orchard and hedgerow trees with a touch of autumn, reeds and wayside flowers.
    const int bark_ = s.add(bark(rgb(0x6a4c34))), apple = s.add(gloss(rgb(0xd0281e), .04F, .6F));
    const auto crown = [&](V a, V b) {
        return s.add([a, b](const Hit &h, Look &l) {
            l.color = mix(a, b, fbm(h.p * 4.F, 3, 42)) * (.55F + .85F * noise(h.p * 38.F, 43)),
            l.through = V{.05F, .05F, .01F};
            bump(l, h.p, .014F, .05F, [](V p) { return noise(p * 36.F, 44); });
        });
    };
    const std::array<int, 4> crowns{
        crown(rgb(0x7fa040), rgb(0x54782c)), crown(rgb(0xd89a30), rgb(0xb0701e)),
        crown(rgb(0x8aa43c), rgb(0xc89a34)), crown(rgb(0xd0602a), rgb(0xa0401e))};
    const auto tree = [&](P2 p, float h, int look, bool fruit) {
        const V foot = lift(p, ground.at(p) - .03F),
                fork = foot + V{r(-.03F, .03F), r(-.03F, .03F), h * .42F};
        m.use(bark_).tube(std::vector<V>{foot, fork},
                          std::vector<float>{.045F * h + .012F, .03F * h + .006F}, 8);
        for (int i = 0; i < 7; ++i) {
            const float a = static_cast<float>(i) * 2.4F, k = h * r(.18F, .27F);
            const V c = fork + lift(polar(a, i ? h * .2F : 0.F), h * r(.12F, .36F));
            const int seed = r.pick(999);
            m.use(crowns[static_cast<std::size_t>(look)])
                .blob(place(c).sized(V{1, 1, .85F}), k, 13,
                      [seed](V d) { return .5F * (fbm(d * 3.F, 4, seed) - .5F); });
            if (fruit)
                for (int j = 0; j < 5; ++j) {
                    const V d = unit(V{r(-1, 1), r(-1, 1), r(-.4F, .8F)});
                    m.use(apple).ball(place(c + d * k * .98F), .018F, 7);
                }
        }
        kept.push_back({p, h * .3F});
    };
    scatter(
        r, 40000, {-18, -18}, {18, 18}, .55F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 12.2F && q.y > -10 && q.y < 10.6F &&
                   (hedge(p) || (crop(p) == meadow && r.chance(.12F))) && free_at(p, .28F) &&
                   ground.room(p) > .4F;
        },
        [&](P2 p) {
            tree(p, std::min(ground.room(p) - .03F, r(.6F, 1.F)), r.pick(4), crop(p) == meadow);
        });
    scatter(
        r, 50000, {-18, -18}, {18, 18}, .16F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 12.4F && q.y > -10.3F && q.y < 10.8F && hedge(p) &&
                   free_at(p, .06F) && ground.room(p) > .07F;
        },
        [&](P2 p) {
            const float k = std::min(r(.09F, .15F), ground.room(p) * .9F);
            const int seed = r.pick(999);
            m.use(crowns[static_cast<std::size_t>(r.pick(3))])
                .blob(place(lift(p, ground.at(p) + k * .3F)), k, 9,
                      [seed](V d) { return .5F * (noise(d * 3.F, seed) - .5F); });
        });
    const int grass = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x8aa040), rgb(0xc8b050), noise(h.p.x * 2, h.p.y * 2, 45));
    }),
              poppy = s.add(plain(rgb(0xe03a22), .1F)), daisy = s.add(plain(rgb(0xf8f4e8), .05F));
    for (int i = 0; i < 60000; ++i) {
        const P2 p{r(-18, 18), r(-18, 18)}, q = to_uv(p);
        if (std::abs(q.x) > 12.3F || q.y < -10.3F || q.y > 10.6F) continue;
        const float gap = ground.gap(p);
        const int c = crop(p);
        if (gap < .03F || (gap > .24F && c != meadow) || (gap > .24F && !r.chance(.3F)) ||
            c == yard || !free_at(p, .02F))
            continue;
        tuft(m.use(grass), lift(p, ground.at(p) - .005F), 6,
             std::min(r(.05F, .1F), ground.room(p) + .05F), r, .03F);
        if (r.chance(.12F))
            m.use(r.chance(.5F) ? poppy : daisy)
                .ball(place(lift(p, ground.at(p) + r(.05F, .09F))), .014F, 6);
    }
    for (int i = 0; i < 260; ++i) {
        const float a = r(0, 6.3F);
        const P2 p = uv(pond_uv.x + 1.32F * std::cos(a), pond_uv.y + .84F * std::sin(a));
        if (ground.gap(p) > .1F && brook(to_uv(p)) > .5F)
            tuft(m.use(stalk), lift(p, ground.at(p) - .02F), 5,
                 std::min(r(.12F, .24F), ground.room(p) + .02F), r, .03F);
    }
    for (const auto &[u, v] : {std::pair{5.6F, 1.1F}, {5.9F, 1.4F}, {6.4F, 1.F}, {6.2F, .85F}}) {
        const Frame f = place(lift(uv(u, v), wet), r(0, 6.3F), .55F);
        m.use(white).blob(f.moved({0, 0, .05F}).sized(V{1.4F, .8F, .7F}), .11F, 10,
                          [](V) { return 0.F; }),
            m.rod(f.at({.11F, 0, .08F}), f.at({.14F, 0, .2F}), .025F, 6),
            m.ball(f.moved({.15F, 0, .21F}), .036F, 8),
            m.use(yellow).rod(f.at({.17F, 0, .21F}), f.at({.23F, 0, .2F}), .012F, 5);
    }
    start_gantry(w, {.post = brown_wood, .board = red_boards, .checks = checker(w), .lamp = black});
    mark(w, road, black,
         {.paint = rgb(0xe9dfc4),
          .board = rgb(0xe8dfcb),
          .stripes = rgb(0xa8322a),
          .edges = true,
          .wear = .3F});
    start_marks(w, white, checker(w));
    paint_records(w);
}

} // namespace

namespace {
const Register add{
    {2, "harvest", "Harvest Run", "Golden fields at harvest",
     "Farm lanes wander past pumpkins, sunflowers and wheat and dive into the corn. A rough cut "
     "through the stalks saves a few lengths.",
     2, "wide dirt lanes, rolling hills, a corn maze, a rough cut, a wooden bridge, boosters",
     layout, dress}};
} // namespace
} // namespace studio
