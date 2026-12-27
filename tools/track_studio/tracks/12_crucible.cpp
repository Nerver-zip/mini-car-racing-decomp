#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

constexpr float deck = .8F; // height of the strip above the hall floor

// A loop round the casting pit on the floor of the hall, and back over it on a
// strip of steel that has just left the rolling mill.
void layout(Work &w) {
    Track &t = w.track;
    t.theme = 9, t.extent = 15;
    std::vector<Knot> k;
    const auto put = [&](float u, float v, float z = 0, float width = 1.12F) {
        k.push_back(at_uv(u, v, z, width));
    };
    const auto bend = [&](P2 c, P2 size, float from, float to, float z0, float z1, int n = 5) {
        for (int i = 0; i <= n; ++i) {
            const float x = static_cast<float>(i) / static_cast<float>(n),
                        a = mix(from, to, x) * pi / 180;
            put(c.x + size.x * std::cos(a), c.y + size.y * std::sin(a), mix(z0, z1, x));
        }
    };
    put(-9.2F, -4.F), put(-6.9F, -4.F);
    bend({-4.6F, -2.F}, {2.F, 2.F}, -90, 0, 0, 0);
    // Straight on until the strip above hides the road no more.
    put(-2.6F, .4F), put(-2.6F, 2.5F);
    bend({.0F, 4.4F}, {2.6F, 1.9F}, 180, 0, 0, 0, 8);
    put(2.6F, 2.5F), put(2.6F, .2F);
    bend({4.6F, -2.F}, {2.F, 2.F}, 180, 270, 0, 0);
    put(6.4F, -4.F, .02F), put(7.05F, -4.F, .2F), put(7.9F, -4.F, -.02F, 1.16F),
        put(9.2F, -4.F, 0); // over the runner
    bend({10.1F, -1.35F}, {2.2F, 2.65F}, -70, 78, 0, deck - .12F, 7);
    put(9.F, 1.45F, deck - .02F), put(7.8F, 1.5F, deck);
    for (float u = 6; u > -7.5F; u -= 2.2F) put(u, 1.5F, deck);
    put(-7.8F, 1.5F, deck), put(-9.F, 1.45F, deck - .02F);
    bend({-10.1F, -1.35F}, {2.2F, 2.65F}, 102, 250, deck - .12F, 0, 7);
    auto &road =
        t.road("strip",
               Path::smooth(k, true, .35F).graded({.floor = 0, .keep = {{uv(7.4F, -4.F), 1.2F}}}));
    const auto find = [&](float u, float v, float z = 0) {
        float best = 1e9F, found = 0;
        for (float a = 0; a < road.path.length(); a += .02F)
            if (const float d = length(road.path.at(a).p - lift(uv(u, v), z)); d < best)
                best = d, found = a;
        return found;
    };
    road.gap.set(find(7.08F, -4.F, .2F), find(7.82F, -4.F), 1);
    for (const float u : {2.6F, -2.6F}) {
        const float a = find(u, 1.5F, deck), b = find(u, 1.5F);
        road.level.set(a - 1.4F, a + 1.4F, 1), t.no_lines.push_back({a - 1.3F, a + 1.3F, 0, 0}),
            t.no_lines.push_back({b - 1.3F, b + 1.3F, 0, 0});
    }
    t.no_lines.push_back({find(5.F, -3.9F), find(9.2F, -4.F), 0, 0});
    road.surface.set(find(-4.4F, 1.5F, deck), find(-7.2F, 1.5F, deck),
                     static_cast<float>(surface_ice)); // below the water curtains
    t.start = find(-7.4F, -4.F);
    t.checkpoints = {find(-2.6F, .0F),       find(0, 6.3F),       find(4.F, -3.9F),
                     find(12.2F, -1.F, .4F), find(0, 1.5F, deck), find(-12.2F, -1.4F, .4F)};
    t.boosters(road, find(2.6F, 3.4F), 0, 2), t.boosters(road, find(5.9F, 1.5F, deck), 0, 3);
    t.fall = [](P2) { return -.7F; };
}

// Molten steel: bright where it is fresh, a dark skin in plates where it is not.
Paint molten(float fresh, float flow = 1) {
    return [=](const Hit &h, Look &l) {
        const float bend = fbm(h.p.x * 1.4F, h.p.y * 1.4F, 3, 91);
        const Cells c = cells(h.p.x * 3.4F * flow + bend, h.p.y * 3.4F + bend, 92);
        const float heat = clamp01(fresh + .75F * smooth(.12F, .0F, c.edge()) +
                                   .5F * (fbm(h.p.x * 2, h.p.y * 2, 4, 93) - .5F));
        l.color = rgb(0x2a1a14);
        l.glow = mix(V{.22F, .02F, .0F}, V{1.F, .22F, .02F}, smooth(.05F, .5F, heat)) * 1.2F +
                 V{1.F, .55F, .12F} * (2.1F * smooth(.45F, 1.F, heat));
    };
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    const auto find = [&](float u, float v, float z = 0) {
        float best = 1e9F, found = 0;
        for (float a = 0; a < path.length(); a += .02F)
            if (const float d = length(path.at(a).p - lift(uv(u, v), z)); d < best)
                best = d, found = a;
        return found;
    };
    sun(s, 46, 56, {1.15F, 1.3F, 1.6F}, rgb(0x5a6e8c), rgb(0x4f4f5c),
        .09F); // roof lights, wide and cool
    s.bloom = .4F, s.bloom_from = .95F, s.saturation = 1.05F;
    w.shadow_color = 0x1c1c24;
    const auto hot = [&](V p, float strength, float reach) {
        s.lights.push_back({p, V{1.F, .42F, .12F} * strength, reach, .15F});
    };
    const float up0 = find(11.4F, -3.2F, .12F), up1 = find(-11.4F, -3.2F, .12F),
                first = find(7.F, 1.5F, deck), last = find(-7.6F, 1.5F, deck);

    Land hall(t, [](P2) { return 0.F; }, .02F, .03F);
    hall.skip("strip", up0, up1).skip("strip", find(6.2F, -4.F), find(9.F, -4.F)).open_view(false);
    // Channels and moulds are cut into the floor.
    struct Cut {
        P2 a, b;
        float half;
    };
    static const std::array<Cut, 7> cuts{
        Cut{{7.45F, 4.3F}, {7.45F, -5.2F}, .27F}, Cut{{4.4F, -5.65F}, {10.6F, -5.65F}, .42F},
        Cut{{-1.25F, -.9F}, {1.25F, -.9F}, .62F}, Cut{{0, -.9F}, {0, -5.3F}, .2F},
        Cut{{-2.6F, -5.6F}, {2.6F, -5.6F}, .26F}, Cut{{-6.9F, -1.1F}, {-4.3F, -1.1F}, .2F},
        Cut{{-4.3F, -1.1F}, {-4.3F, .6F}, .2F}};
    const auto in_cut = [](P2 p) {
        const P2 q = to_uv(p);
        float best = 1e9F;
        for (const auto &c : cuts) {
            const P2 d = c.b - c.a;
            const float x =
                clamp01(((q.x - c.a.x) * d.x + (q.y - c.a.y) * d.y) / (d.x * d.x + d.y * d.y));
            const P2 o = q - c.a - d * x;
            best = std::min(best, std::max(std::abs(o.x), std::abs(o.y)) - c.half);
        }
        return best;
    };
    const int floor_ = s.add([=](const Hit &h, Look &l) {
        const P2 p = flat(h.p), q = to_uv(p);
        const float n = fbm(p.x * .8F, p.y * .8F, 5, 2), fine = fbm(p.x * 20, p.y * 20, 4, 3),
                    cut = in_cut(p);
        const int a = static_cast<int>(std::floor(q.x / 1.2F)),
                  b = static_cast<int>(std::floor(q.y / 1.2F));
        V c = mix(rgb(0x7a7a80), rgb(0x5f6068), n) * (.86F + .16F * hash(a, b, 4)) *
              (.8F + .3F * fine);
        if (std::min(to_line(q.x, 1.2F), to_line(q.y, 1.2F)) < .012F) c = c * .5F;
        c = mix(c, rgb(0x6a4030),
                .55F * smooth(.55F, .7F, fbm(p.x * 1.3F, p.y * 1.3F, 5, 5))); // scale and rust
        c = mix(c, rgb(0x2c2a2c),
                .6F * smooth(.6F, .72F, fbm(p.x * .9F + 5, p.y * .9F, 4, 6))); // soot
        if (cut < .17F && cut > .05F)
            c = fract((q.x + q.y) * 3.2F) < .5F ? rgb(0xd19f1e) * (.75F + .3F * fine)
                                                : rgb(0x222226);
        const float wet =
            smooth(.6F, .66F, fbm(p.x * .7F + 9, p.y * .7F, 4, 7)) * smooth(-2.F, -5.F, q.x);
        l.color = mix(c, c * .55F, wet), l.mirror = .3F * wet, l.shine = .3F;
    });
    s.material(floor_).hole = [=](V p, V) { return in_cut(flat(p)) < 0; };
    hall.lay(m, floor_, {-19, -19}, {19, 19}, .08F, [](P2 p) {
        const P2 q = to_uv(p);
        return std::abs(q.x) < 17 && std::abs(q.y) < 11;
    });

    // ---- the channels
    const int brick = s.add(bricks(rgb(0x8a5a44), rgb(0x3c302c), .12F, .05F)),
              steel_hot = s.add(molten(.55F)), steel_old = s.add(molten(.12F)),
              black = s.add(plain(rgb(0x26262a), .2F));
    for (std::size_t i = 0; i < cuts.size(); ++i) {
        const auto &c = cuts[i];
        const P2 a{std::min(c.a.x, c.b.x) - c.half, std::min(c.a.y, c.b.y) - c.half},
            b{std::max(c.a.x, c.b.x) + c.half, std::max(c.a.y, c.b.y) + c.half};
        m.use(brick);
        const std::array<P2, 4> ring{a, P2{b.x, a.y}, b, P2{a.x, b.y}};
        for (std::size_t k = 0; k < 4; ++k) {
            const V p = lift(uv(ring[k].x, ring[k].y)),
                    q = lift(uv(ring[(k + 1) % 4].x, ring[(k + 1) % 4].y)), d{0, 0, .5F};
            m.flat({p, q, q - d, p - d}), m.flat({q, p, p - d, q - d});
        }
        const float z = i == 1 || i == 4 ? -.17F : i > 4 ? -.14F : -.13F;
        m.use(i == 1 || i == 4 ? steel_old : steel_hot)
            .flat({lift(uv(a.x, a.y), z), lift(uv(b.x, a.y), z), lift(uv(b.x, b.y), z),
                   lift(uv(a.x, b.y), z)});
        const float length_ = std::max(b.x - a.x, b.y - a.y);
        for (float x = .5F; x < length_; x += 1.3F) {
            const P2 p =
                b.x - a.x > b.y - a.y ? P2{a.x + x, (a.y + b.y) / 2} : P2{(a.x + b.x) / 2, a.y + x};
            hot(lift(uv(p.x, p.y), .22F), i == 1 || i == 4 ? .5F : .85F, 2.1F);
        }
    }

    // ---- roads: steel plates on the floor, the glowing strip above
    const int plates = s.add([](const Hit &h, Look &l) {
        const float fine = fbm(h.p.x * 22, h.p.y * 22, 4, 11), side = std::abs(h.t.y),
                    half = h.t.z / 2;
        const int a = static_cast<int>(std::floor(h.t.x / .7F));
        V c = mix(rgb(0x8f949c), rgb(0x787d86), hash(a, h.t.y > 0, 12)) * (.74F + .35F * fine);
        const P2 q{fract((h.t.x + h.t.y) * 14) - .5F, fract((h.t.x - h.t.y) * 14) - .5F};
        c = c * (1 + .13F * smooth(.3F, .12F, std::hypot(q.x, q.y * 2.4F)));
        if (to_line(h.t.x, .7F) < .009F || side < .008F) c = c * .4F;
        c = mix(c, rgb(0x7a4a32) * (.7F + .5F * fine),
                .5F * smooth(.58F, .7F, fbm(h.p.x * 1.5F, h.p.y * 1.5F, 5, 13)));
        if (side > half - .11F && side < half - .03F) c = rgb(0xd19f1e) * (.75F + .35F * fine);
        l.color = c, l.shine = .5F, l.shine_size = 30, l.mirror = .04F;
    });
    const float whole = path.length();
    const int strip = s.add([=](const Hit &h, Look &l) {
        const float a = h.t.x, side = std::abs(h.t.y), half = h.t.z / 2,
                    fine = noise(h.t.x * 3, h.t.y * 60, 14),
                    n = fbm(h.t.x * .8F, h.t.y * 2.6F, 4, 15);
        const float cold = clamp01((a - first) / (last - first)),
                    before = smooth(first + .1F, first - .1F, a);
        // Hot in the middle, cooler at the edges and where tyres and water were.
        const float heat = (1 - before) * clamp01(1.05F - 1.5F * cold + .3F * (n - .5F) -
                                                  .3F * smooth(half - .22F, half, side) -
                                                  .22F * smooth(.09F, .0F, std::abs(side - .16F)));
        const float scale = smooth(.5F, .68F, fbm(h.t.x * 1.7F, h.t.y * 3.2F, 5, 16));
        V c = mix(rgb(0x6d7a92), rgb(0x8a7a94), n) *
              (.75F + .4F * fine); // the blue of steel that has cooled
        c = mix(c, rgb(0x5a4038), .75F * smooth(.05F, .5F, heat));
        l.color = c, l.shine = .7F, l.shine_size = 30, l.mirror = .07F * (1 - heat);
        l.glow = (V{.75F, .1F, .015F} * smooth(.1F, .6F, heat) +
                  V{.7F, .4F, .1F} * smooth(.55F, 1.1F, heat)) *
                 (1 - .6F * scale);
        if (before > .5F && side > half - .11F && side < half - .03F)
            l.color = fract(a * 2.4F) < .5F ? rgb(0xd19f1e) * (.75F + .35F * fine) : rgb(0x26262a);
        if (before > .5F && std::min(to_line(a, .7F), side) < .008F) l.color = l.color * .4F;
    });
    pave(m, road, plates, {.from = 0, .to = up0, .lift = .004F}),
        pave(m, road, strip, {.from = up0, .to = up1, .thick = .05F}),
        pave(m, road, plates, {.from = up1, .to = whole, .lift = .004F});

    const int steel = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x6c737e), rgb(0x7a4a34), smooth(.52F, .7F, fbm(h.p * 2.6F, 4, 21))) *
                  (.78F + .35F * fbm(h.p * 14.F, 3, 22)),
        l.shine = .4F;
    }),
              yellow = s.add([](const Hit &h, Look &l) {
                  l.color = mix(rgb(0xd19f1e), rgb(0x7a5426),
                                .8F * smooth(.54F, .72F, fbm(h.p * 4.F, 4, 23))) *
                            (.8F + .3F * fbm(h.p * 15.F, 3, 24)),
                  l.shine = .4F;
              }),
              roll = s.add(metal(rgb(0xa9afb8), .2F, .2F)),
              green = s.add([](const Hit &h, Look &l) {
                  l.color = mix(rgb(0x3f7a66), rgb(0x5a4a38),
                                .7F * smooth(.55F, .7F, fbm(h.p * 4.F, 4, 25))) *
                            (.8F + .3F * fbm(h.p * 13.F, 3, 26)),
                  l.shine = .4F;
              }),
              white = s.add(plain(rgb(0xc9c7be), .1F)),
              pane = s.add(glowing(V{1.F, .8F, .45F}, .9F)),
              slag = s.add(rock(rgb(0x6a5f5c), rgb(0x2e2a2c), 3.F)),
              red = s.add(plain(rgb(0xb0341f), .12F));
    // Edges of the low road: kerbs of steel with lamps; of the high one: guides, rollers and legs.
    const int lamp = s.add(glowing(V{1.F, .62F, .18F}, 1.8F));
    for (const auto &wall : t.walls)
        for (const auto &[kind, line] : split(beside(wall, .05F), [&](P2 p) {
                 float z = 0;
                 for (const auto &q : wall.points)
                     if (std::hypot(q.x - p.x, q.y - p.y) < .12F) {
                         z = q.z;
                         break;
                     }
                 const auto n = path.nearest(p, 3.F, &z);
                 return n.s > up0 && n.s < up1 ? 1 : 0;
             })) {
            if (line.points.size() < 3) continue;
            sweep(m.use(kind ? steel : yellow), line,
                  {{-.03F, -.05F}, {-.03F, .09F}, {.03F, .09F}, {.03F, -.05F}}, false, true);
            if (!kind)
                every(line, 1.05F, [&](const Frame &f, int) {
                    m.use(black).box(f, {-.05F, -.045F, -.02F}, {.05F, .045F, .16F}),
                        m.use(lamp).box(f, {-.03F, -.03F, .16F}, {.03F, .03F, .19F});
                });
        }
    for (float a = up0; a < up1; a += .3F) {
        const auto p = path.at(a);
        if (p.p.z < .12F) continue;
        // Shallow, or it would cover too much of the road below.
        const float half = p.width / 2 + .1F;
        const Frame f = p.frame();
        m.use(roll).rod(p.beside(-half, -.1F), p.beside(half, -.1F), .05F, 12);
        for (const float side : {-1.F, 1.F})
            m.use(green).box(Frame{p.beside(side * (half + .03F), -.1F), f.x, f.y, f.z},
                             {-.1F, -.04F, -.05F}, {.1F, .04F, .05F});
        const int i = static_cast<int>((a - up0) / .3F);
        const auto clear = [&](float side) {
            const P2 q = flat(p.beside(side * .62F));
            const float z = 0;
            const auto n = path.nearest(q, 3.F, &z);
            return (std::abs(n.z) > .5F || n.distance > n.width / 2 + .16F) && in_cut(q) > .12F;
        };
        if (i % 6 == 2 && p.p.z > .35F && clear(-1) && clear(1)) {
            for (const float side : {-1.F, 1.F}) {
                const V q = p.beside(side * .62F, 0);
                m.use(steel).box(place(lift(flat(q)), p.yaw()), {-.07F, -.05F, 0},
                                 {.07F, .05F, p.p.z - .2F}),
                    m.use(yellow).box(place(lift(flat(q)), p.yaw()), {-.075F, -.055F, 0},
                                      {.075F, .055F, .2F});
            }
            m.use(steel).beam(p.beside(-.72F, -.24F), p.beside(.72F, -.24F), .12F, .08F);
        }
    }
    for (const float side : {-1.F, 1.F})
        sweep(m.use(green), beside(road, up0 + .4F, up1 - .4F, side * .69F, -.15F),
              {{-.03F, -.03F}, {-.03F, .03F}, {.03F, .03F}, {.03F, -.03F}}, false, true);
    for (float u = -2; u < 7; u += 1.1F) hot(lift(uv(u, 1.5F), deck + .35F), .22F + .05F * u, 1.7F);

    // ---- the mill: a stand through which the strip comes, and its motor
    const auto stand = [&](float u) {
        const Frame f = place(lift(uv(u, 1.5F)), uv_yaw);
        for (const float y : {-.86F, .86F}) {
            m.use(green).box(f, {-.27F, y - .13F, 0}, {.27F, y + .13F, 1.72F});
            m.use(black).box(f, {-.1F, y - .135F, deck - .25F}, {.1F, y + .135F, 1.5F}),
                m.use(roll).box(f, {-.08F, y - .15F, deck + .42F}, {.08F, y + .15F, deck + .6F});
            m.use(yellow).box(f, {-.28F, y - .14F, .25F}, {.28F, y + .14F, .33F});
        }
        m.use(green).box(f, {-.3F, -1.F, 1.72F}, {.3F, 1.F, 1.95F}),
            m.use(roll).rod(f.at({0, -.86F, deck + .5F}), f.at({0, .86F, deck + .5F}), .13F, 20),
            m.rod(f.at({0, -.86F, deck - .16F}), f.at({0, .86F, deck - .16F}), .12F, 20);
        for (const float y : {-.5F, .5F})
            m.use(roll).cylinder(f.moved({0, y, 1.95F}), .11F, .2F, 16);
        m.use(yellow).box(f, {-.31F, -1.01F, 1.78F}, {.31F, -.98F, 1.86F});
        m.use(steel).rod(f.at({0, -.99F, deck + .5F}), f.at({0, -1.7F, deck * .55F}), .05F, 10),
            m.use(red).box(f, {-.24F, -2.3F, 0}, {.24F, -1.65F, .62F}),
            m.use(black).box(f, {-.2F, -2.305F, .12F}, {.2F, -2.295F, .5F});
        for (float z = .16F; z < .5F; z += .07F)
            m.use(steel).box(f, {-.19F, -2.31F, z}, {.19F, -2.3F, z + .03F});
        hot(f.at({-.6F, 0, deck + .3F}), .7F, 1.8F);
    };
    stand(5.05F);
    // Water curtains over the cold end; steam.
    for (const float u : {-4.7F, -5.6F, -6.5F}) {
        const Frame f = place(lift(uv(u, 1.5F)), uv_yaw);
        for (const float y : {-.8F, .8F})
            m.use(steel).rod(f.at({0, y, .75F}), f.at({0, y, 1.62F}), .035F, 8);
        m.use(s.add(gloss(rgb(0x2f6f9a), .06F, .6F)))
            .rod(f.at({0, -.88F, 1.62F}), f.at({0, .88F, 1.62F}), .06F, 14);
        const int fall = s.add([](const Hit &h, Look &l) {
            l.color = rgb(0xb0c8d4), l.through = V{.75F, .8F, .82F}, l.shine = .5F;
            (void)h;
        });
        s.material(fall).glass = true,
        s.material(fall).hole = [](V, V q) { return noise(q.x * 26, q.y * 1.5F, 27) < .52F; };
        m.use(fall);
        const std::array<V, 4> sheet{f.at({0, -.55F, 1.58F}), f.at({0, .55F, 1.58F}),
                                     f.at({0, .55F, deck}), f.at({0, -.55F, deck})};
        std::array<std::uint32_t, 4> ids{};
        for (std::size_t i = 0; i < 4; ++i)
            ids[i] = m.vertex(sheet[i], f.x, {i == 1 || i == 2 ? 1.1F : 0.F, i > 1 ? .6F : 0.F, 0});
        m.quad(ids[0], ids[1], ids[2], ids[3]);
    }

    // ---- the converter tips its steel into a ladle, left behind the strip
    const int shell = s.add([](const Hit &h, Look &l) {
        l.color = mix(rgb(0x70666a), rgb(0x8a4a30), smooth(.45F, .7F, fbm(h.p * 2.2F, 4, 31))) *
                  (.7F + .45F * fbm(h.p * 12.F, 3, 32)),
        l.glow = V{.5F, .08F, .01F} * (.25F * smooth(.5F, .75F, fbm(h.p * 1.6F, 3, 33)));
    }),
              white_hot = s.add(glowing(V{1.F, .62F, .2F}, 2.6F)),
              spark = s.add(glowing(V{1.F, .75F, .3F}, 4.F));
    const auto ladle = [&](V foot, float k, float fill) {
        const Frame f = place(foot, uv_yaw, k);
        m.use(shell).lathe(f,
                           {{.36F, 0},
                            {.4F, .05F},
                            {.5F, .86F},
                            {.54F, .88F},
                            {.54F, .93F},
                            {.46F, .93F},
                            {.44F, fill}},
                           32),
            m.use(steel_hot).cylinder(f.moved({0, 0, fill - .02F}), .46F, .02F, 32);
        for (const float z : {.25F, .62F})
            m.use(steel).lathe(f,
                               {{.42F + z * .1F, z},
                                {.47F + z * .1F, z},
                                {.47F + z * .1F, z + .06F},
                                {.42F + z * .1F, z + .06F}},
                               32);
        for (const float x : {-1.F, 1.F})
            m.use(roll).rod(f.at({x * .48F, 0, .66F}), f.at({x * .68F, 0, .66F}), .07F * k, 14);
        hot(f.at({0, 0, 1.25F}), 1.5F * k, 2.6F);
    };
    const auto pour = [&](V from, V to, float thick, float out) {
        std::vector<V> line;
        std::vector<float> size;
        for (int i = 0; i <= 14; ++i) {
            const float x = static_cast<float>(i) / 14;
            line.push_back({mix(from.x, to.x, std::min(1.F, x * out)),
                            mix(from.y, to.y, std::min(1.F, x * out)), mix(from.z, to.z, x * x)}),
                size.push_back(thick * mix(1.F, .7F, x));
        }
        m.use(white_hot).tube(line, size, 10);
        hot(mix(from, to, .5F) + lift(uv(0, -.5F)), 1.6F, 3.F);
        for (int i = 0; i < 90; ++i) {
            const float a = r(0, 6.3F), d = r(.1F, 1.1F), h = r(.1F, 1.F);
            const V p = to + V{std::cos(a) * d, std::sin(a) * d, h * (1.2F - .6F * d)},
                    q = p + V{std::cos(a) * .05F, std::sin(a) * .05F, .03F * (h - .5F)};
            m.use(spark).rod(p, q, .006F, 4);
        }
    };
    {
        constexpr float k = .78F;
        const V c = lift(uv(-9.5F, -1.2F), .74F);
        const float tilt = -.95F;
        const V x = lift(uv(1, 0)), ax = unit(x * -std::sin(tilt) + V{0, 0, 1} * std::cos(tilt)),
                side = unit(x * std::cos(tilt) + V{0, 0, 1} * std::sin(tilt));
        const Frame f = Frame{c, side, unit(cross(ax, side)), ax}.sized(k);
        m.use(shell).lathe(f,
                           {{.0F, -.95F},
                            {.55F, -.9F},
                            {.86F, -.55F},
                            {.92F, .2F},
                            {.86F, .5F},
                            {.5F, 1.05F},
                            {.46F, 1.05F},
                            {.44F, .9F}},
                           40),
            m.use(white_hot).cylinder(f.moved({0, 0, .86F}), .45F, .02F, 30);
        for (const float z : {-.2F, .3F})
            m.use(steel).lathe(f, {{.9F, z}, {1.02F, z}, {1.02F, z + .14F}, {.9F, z + .14F}}, 40);
        for (const float y : {-.92F, .92F}) {
            const V q = c + lift(uv(0, y));
            m.use(green).prism(Frame{lift(flat(q), 0), x, {0, 0, 1}, cross(x, V{0, 0, 1})},
                               {{-.45F, 0}, {.45F, 0}, {.16F, .88F}, {-.16F, .88F}}, .16F);
            m.use(roll).rod(c, q, .1F, 14);
        }
        const V below = lift(uv(-7.75F, -1.2F));
        ladle(below, .7F, .8F), pour(f.at({-.1F, 0, 1.03F}), below + V{0, 0, .56F}, .055F, 1.5F);
        m.use(steel).box(place(below, uv_yaw), {-.5F, -.36F, .0F}, {.5F, .36F, .04F});
        hot(lift(uv(-8.3F, -2.2F), .5F), 1.3F, 3.F);
    }
    // The blast furnace on the right feeds the runner.
    {
        const Frame f = place(lift(uv(7.45F, 5.35F)), uv_yaw);
        m.use(shell).lathe(f, {{1.15F, 0}, {1.15F, .5F}, {1.F, .6F}, {1.12F, 1.3F}, {.9F, 2.6F}},
                           40);
        std::vector<V> ring;
        for (int i = 0; i < 40; ++i) {
            const P2 d = polar(static_cast<float>(i) * 2 * pi / 40, 1.45F);
            ring.push_back(f.at({d.x, d.y, .95F}));
        }
        m.use(steel).tube(ring, .15F, 12, true);
        for (int i = 0; i < 16; ++i) {
            const P2 d = polar(static_cast<float>(i) * 2 * pi / 16);
            m.use(steel).rod(f.at({d.x * 1.43F, d.y * 1.43F, .85F}),
                             f.at({d.x * 1.1F, d.y * 1.1F, .55F}), .055F, 8),
                m.use(white_hot).ball(place(f.at({d.x * 1.17F, d.y * 1.17F, .42F})), .035F, 8);
        }
        m.use(black).box(f, {-.3F, -1.2F, 0}, {.3F, -1.05F, .38F}),
            m.use(white_hot).box(f, {-.18F, -1.21F, .0F}, {.18F, -1.1F, .22F}),
            hot(f.at({0, -1.7F, .5F}), 1.8F, 3.F);
        for (const float x : {2.5F, 3.7F, 4.9F})
            m.use(green).lathe(f.moved({x, .4F, 0}),
                               {{.5F, 0}, {.5F, 2.2F}, {.42F, 2.5F}, {.0F, 2.7F}}, 30),
                m.use(steel).lathe(f.moved({x, .4F, 0}),
                                   {{.5F, .7F}, {.53F, .7F}, {.53F, .78F}, {.5F, .78F}}, 30),
                m.use(steel).rod(f.at({x, -.1F, .4F}), f.at({x, -.7F, .4F}), .09F, 12),
                m.lathe(f.moved({x, -.7F, 0}), {{.09F, 0}, {.09F, .44F}, {0, .5F}}, 12);
    }
    // In the pit a ladle hangs from the crane and fills the moulds.
    {
        const V c = lift(uv(.0F, -.75F), .42F);
        ladle(c, .72F, .82F);
        m.use(yellow).box(place(c, uv_yaw), {-.62F, -.05F, .98F}, {.62F, .05F, 1.1F});
        for (const float x : {-.42F, .42F})
            m.use(steel).box(place(c, uv_yaw), {x - .025F, -.03F, .45F}, {x + .025F, .03F, 1.F});
        for (const float x : {-.1F, .1F})
            m.use(black).rod(c + lift(uv(x, 0), 1.1F), c + lift(uv(x, 0), 2.6F), .012F, 5);
        pour(c + V{0, 0, .02F}, lift(uv(0, -.78F), -.13F), .05F, 1.F);
        for (const float u : {-1.05F, 1.05F})
            for (const float v : {-2.35F, -3.1F}) {
                const Frame f = place(lift(uv(u, v)), uv_yaw);
                if (hall.gap(flat(f.o)) < .25F) continue;
                m.use(black).box(f, {-.27F, -.2F, 0}, {.27F, .2F, .26F}),
                    m.use(steel_hot).box(f, {-.21F, -.14F, .24F}, {.21F, .14F, .263F}),
                    hot(f.at({0, 0, .5F}), .55F, 1.2F);
            }
    }

    // ---- what a steelworks is full of
    std::vector<P2> used{uv(-9.5F, -1.2F), uv(-10.F, -1.F), uv(-8.6F, -1.2F), uv(-7.7F, -1.2F),
                         uv(-9.F, -2.2F),  uv(7.45F, 5.5F), uv(6.6F, 5.4F),   uv(8.3F, 5.4F),
                         uv(9.9F, 5.7F),   uv(11.1F, 5.7F), uv(12.3F, 5.7F),  uv(0, -.75F),
                         uv(5.05F, -.45F), uv(5.05F, -.1F)};
    const auto free = [&](P2 p, float need) {
        if (hall.gap(p) < need || in_cut(p) < need + .05F) return false;
        for (const P2 &q : used)
            if (length(p - q) < .75F + need) return false;
        return true;
    };
    const auto under = [&](P2 p) {
        const float z = deck;
        const auto n = path.nearest(p, 2.F, &z);
        return n.s > up0 && n.s < up1 && n.distance < .95F;
    };
    const auto coil = [&](const Frame &f, float k, float heat) {
        const Frame g{f.at({0, .26F * k, .3F * k}), f.x, f.z, f.y * -1.F};
        m.use(heat > .5F ? s.add([](const Hit &h, Look &l) {
             l.color = rgb(0x5a3a30) * (.7F + .5F * noise(h.p * 40.F, 41)),
             l.glow = V{.7F, .13F, .02F} * (.35F + .5F * noise(h.p * 24.F, 42));
         })
                         : roll)
            .lathe(g,
                   {{.12F * k, 0},
                    {.29F * k, 0},
                    {.3F * k, .02F},
                    {.3F * k, .5F * k},
                    {.29F * k, .52F * k},
                    {.12F * k, .52F * k},
                    {.12F * k, 0}},
                   30, false);
        for (float d = .15F; d < .29F; d += .035F) {
            std::vector<V> ring;
            for (int i = 0; i < 24; ++i) {
                const P2 e = polar(static_cast<float>(i) * 2 * pi / 24, d * k);
                ring.push_back(g.at({e.x, e.y, .522F * k}));
            }
            m.use(steel).tube(ring, .004F, 4, true);
        }
        for (const float y : {-.18F, .18F})
            m.use(black).box(f, {-.24F * k, (y - .04F) * k, 0},
                             {.24F * k, (y + .04F) * k, .05F * k});
        if (heat > .5F) hot(f.at({0, -.3F, .5F}), .3F, 1.F);
    };
    const int cherry = s.add([](const Hit &h, Look &l) {
        const float n = fbm(h.p * 5.F, 4, 43);
        l.color = rgb(0x4a3430) * (.7F + .5F * n),
        l.glow = V{.9F, .16F, .02F} * (.2F + .75F * smooth(.35F, .65F, n));
    });
    const auto slabs = [&](const Frame &f, float room, bool warm) {
        const int n = std::max(1, static_cast<int>(std::min(room, .62F) / .1F));
        for (int i = 0; i < n; ++i) {
            const float o = r(-.03F, .03F);
            m.use(warm && i == n - 1 ? cherry : steel)
                .box(f, {-.5F + o, -.19F, .025F + .1F * static_cast<float>(i)},
                     {.5F + o, .19F, .095F + .1F * static_cast<float>(i)});
            m.use(black).box(f, {-.3F, -.17F, .1F * static_cast<float>(i)},
                             {-.24F, .17F, .026F + .1F * static_cast<float>(i)}),
                m.box(f, {.24F, -.17F, .1F * static_cast<float>(i)},
                      {.3F, .17F, .026F + .1F * static_cast<float>(i)});
        }
        if (warm) hot(f.at({0, 0, .9F}), .3F, 1.2F);
    };
    const Folk people = folk(w);
    const auto worker = [&](P2 p) {
        const Frame f = place(lift(p), r(0, 6.3F));
        person(m, f, people, r, r.chance(.2F), 1.F);
        m.use(yellow).ball(place(f.at({0, 0, .173F})), .026F, 8);
    };
    scatter(
        r, 9000, {-15, -15}, {15, 15}, 1.55F,
        [&](P2 p) {
            return free(p, .52F) && !under(p) && hall.room(p) > .6F && std::abs(to_uv(p).x) < 15 &&
                   std::abs(to_uv(p).y) < 8.6F;
        },
        [&](P2 p) {
            used.push_back(p);
            const Frame f =
                place(lift(p), uv_yaw + (r.chance(.75F) ? 0.F : pi / 2) + r(-.05F, .05F));
            const float room = hall.room(p);
            switch (r.pick(6)) {
            case 0:
            case 1:
                for (int i = 0; i < 3; ++i)
                    if (const P2 q = p + uv(-.54F + .54F * static_cast<float>(i), 0);
                        hall.gap(q) > .3F && in_cut(q) > .3F && in_cut(q + uv(0, .4F)) > .1F)
                        coil(place(lift(q), uv_yaw), .86F, r.chance(.14F) ? 1.F : 0.F);
                break;
            case 2: slabs(f, room, r.chance(.6F)); break;
            case 3: { // a control cabin with lit windows
                const float h = std::min(room - .1F, .85F);
                m.use(white).box(f, {-.42F, -.26F, h * .35F}, {.42F, .26F, h}),
                    m.use(pane).box(f, {-.38F, -.265F, h * .58F}, {.38F, -.255F, h * .86F}),
                    m.use(black);
                for (const float x : {-.38F, -.13F, .13F, .38F})
                    m.box(f, {x - .012F, -.27F, h * .56F}, {x + .012F, -.25F, h * .88F});
                m.use(red).box(f, {-.45F, -.29F, h}, {.45F, .29F, h + .04F});
                for (const float x : {-.38F, .38F})
                    for (const float y : {-.22F, .22F})
                        m.use(steel).box(f, {x - .03F, y - .03F, 0},
                                         {x + .03F, y + .03F, h * .36F});
                s.lights.push_back({f.at({0, -.6F, h * .6F}), V{1, .8F, .5F} * .35F, 1.4F, .1F});
            } break;
            case 4: { // a bridge of pipes and a tank
                m.use(green).lathe(f.moved({-.2F, 0, 0}),
                                   {{.28F, 0},
                                    {.28F, std::min(.7F, room - .15F)},
                                    {.2F, std::min(.8F, room - .05F)},
                                    {0, std::min(.82F, room - .03F)}},
                                   24);
                for (const float z : {.14F, .26F, .38F})
                    m.use(z > .3F ? red : steel)
                        .rod(f.at({.05F, 0, z}), f.at({.62F, 0, z}), .035F, 10);
                m.use(steel).box(f, {.56F, -.05F, 0}, {.64F, .05F, .45F});
            } break;
            default:
                for (int i = 0; i < 46; ++i) {
                    const float a = r(0, 6.3F), d = r(0, .5F), k = r(.05F, .11F);
                    boulder(m.use(i % 4 ? slag : steel),
                            lift(p + polar(a, d), .3F * std::max(0.F, 1 - d / .5F)),
                            {k * 1.3F, k * .8F, k * .7F}, r, 5);
                }
            }
        });
    scatter(
        r, 12000, {-15, -15}, {15, 15}, .75F,
        [&](P2 p) {
            return free(p, .22F) && !under(p) && hall.room(p) > .26F && std::abs(to_uv(p).x) < 15 &&
                   std::abs(to_uv(p).y) < 8.6F;
        },
        [&](P2 p) {
            const Frame f = place(lift(p), r(0, 6.3F));
            switch (r.pick(6)) {
            case 0:
            case 1: worker(p), worker(p + polar(r(0, 6), .13F)); break;
            case 2:
                for (int i = 0; i < 4; ++i) {
                    const Frame g = f.moved(
                        {.075F * static_cast<float>(i), .02F * static_cast<float>(i % 2), 0});
                    m.use(i % 2 ? red : roll)
                        .lathe(g, {{.033F, 0}, {.033F, .2F}, {.012F, .235F}, {.012F, .25F}}, 10);
                }
                break;
            case 3:
                m.use(red).box(f, {-.13F, -.08F, 0}, {.13F, .08F, .17F}), m.use(black);
                for (const float z : {.05F, .1F})
                    m.box(f, {-.125F, -.085F, z}, {.125F, -.075F, z + .008F});
                break;
            case 4:
                for (int i = 0; i < 3; ++i)
                    barrel(m, place(lift(p + polar(static_cast<float>(i) * 2.1F, .09F))), .16F,
                           i ? steel : red, yellow);
                break;
            default:
                for (int i = 0; i < 3; ++i)
                    m.use(roll).rod(f.at({-.32F, -.06F + .06F * static_cast<float>(i), .03F}),
                                    f.at({.32F, -.06F + .06F * static_cast<float>(i), .03F}), .027F,
                                    9);
            }
        });

    // ---- heat, steam and dust in the light of the roof
    s.air = [](V p, V c) {
        const P2 q = to_uv(flat(p));
        const float y = (q.y * Camera::down * std::sqrt(2.F) + p.z * Camera::up) / 281.6F;
        c = mix(c, V{.2F, .19F, .22F}, .05F + .4F * smooth(5.F, 11.F, q.y));
        const float steam = smooth(.38F, .66F, fbm(q.x * 1.3F, y * 2.2F, 5, 51)) *
                            smooth(2.F, .3F, std::abs(q.x + 5.7F)) * smooth(.2F, .7F, y - .1F) *
                            smooth(1.9F, 1.2F, y);
        c = mix(c, V{.62F, .66F, .7F}, .62F * steam);
        return c +
               V{.05F, .06F, .08F} * (smooth(.5F, .7F, fbm((q.x + .5F * y) * 1.F, 3.F, 4, 52)) *
                                      smooth(-2.4F, 2.F, y)) +
               V{.09F, .03F, .005F} * smooth(2.4F, .0F, std::abs(q.x - 7.4F));
    };
    start_gantry(w, {.post = steel, .board = yellow, .checks = checker(w), .lamp = black});
    mark(w, road, black, {.paint = rgb(0xe2a92a), .edges = true});
    start_marks(w, white, checker(w));
    paint_records(w);
}

const Register add{{12, "crucible", "Crucible", "Steelworks",
                    "Round the casting pit, over the molten runner, through the rolling mill and "
                    "back on a strip of steel that still glows.",
                    4,
                    "a high strip that crosses the low road twice, a jump over molten steel, a wet "
                    "and slippery cooling line",
                    layout, dress}};

} // namespace
} // namespace studio
