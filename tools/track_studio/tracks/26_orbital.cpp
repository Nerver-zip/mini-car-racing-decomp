#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// A ring station high above a planet. The road runs round the ring, out along
// a truss with solar wings, leaps to a docked ship and from its nose back to
// the ring. There is little gravity, so the leaps are long.
constexpr float ring = 5.2F, deck = 1.3F;
constexpr P2 hub{-5.2F, .6F}; // in u and v
float tilt(float v) { return .5F + .065F * (v - hub.y); }

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 5, t.extent = 16;
    std::vector<Knot> k;
    // Clockwise round the ring, from the lower right to the upper right.
    for (int i = 0; i <= 14; ++i) {
        const float a = (-40.F - static_cast<float>(i) * 280.F / 14) * pi / 180;
        const float v = hub.y + ring * std::sin(a);
        k.push_back(at_uv(hub.x + ring * std::cos(a), v, tilt(v), deck));
    }
    k.push_back(at_uv(1.F, 2.2F, .8F, deck));
    k.push_back(at_uv(3.4F, 2.1F, .9F, deck));
    k.push_back(at_uv(6.F, 2.5F, 1.F, deck));
    k.push_back(at_uv(8.3F, 4.3F, 1.1F, deck)); // the loop at the end of the truss
    k.push_back(at_uv(11.F, 5.F, 1.2F, deck));
    k.push_back(at_uv(13.6F, 3.6F, 1.25F, deck));
    k.push_back(at_uv(14.4F, 1.F, 1.25F, deck));
    k.push_back(at_uv(13.F, -1.6F, 1.17F, deck));
    k.push_back(at_uv(10.4F, -2.3F, 1.04F, deck));
    k.push_back(at_uv(9.7F, -2.24F, 1.02F, deck));
    k.push_back(at_uv(9.F, -2.17F, .78F, deck));
    k.push_back(at_uv(7.6F, -2.F, .7F, deck)); // on the ship
    k.push_back(at_uv(4.4F, -1.8F, .7F, deck));
    k.push_back(at_uv(1.4F, -1.6F, .73F, deck));
    auto &road = t.road("deck", Path::smooth(k, true).graded({.keep = {{uv(9.1F, -2.2F), 1.2F}}}));
    const auto at = [&](float u, float v) { return road.path.where(uv(u, v)); };
    road.gap.set(at(9.8F, -2.25F), at(8.6F, -2.12F), 1);
    road.gap.set(at(1.28F, -1.6F), at(.26F, -1.6F), 1);
    t.no_lines = {{at(13.8F, -.4F), at(7.2F, -2.F), 1, 0},
                  {at(5.2F, -1.85F), at(-.9F, -2.F), 1, 0}};
    t.start = at(-4.F, hub.y - ring), t.laps = 2;
    t.checkpoints = {at(-10.4F, .6F), at(-5.2F, hub.y + ring), at(4.F, 2.1F), at(13.9F, 2.8F),
                     at(6.F, -1.9F)};
    t.fall = [](P2) { return -1.6F; };
}

// The planet, the night and the stars, by true distances on the picture.
V backdrop(float x, float y) {
    constexpr float size = 30;
    const P2 middle{11.5F, 3.4F - size}, off{x - middle.x, y - middle.y};
    const float far = std::hypot(off.x, off.y);
    if (far > size) {
        const float beyond = far - size;
        V c = rgb(0x05060d) +
              rgb(0x2a2350) *
                  (.55F * smooth(.45F, .8F, fbm(x * .22F + y * .3F, y * .5F - x * .12F, 5, 3)));
        for (int layer = 0; layer < 2; ++layer) {
            const float grid = layer ? 5.F : 13.F, gx = x * grid, gy = y * grid;
            const int ix = static_cast<int>(std::floor(gx)), iy = static_cast<int>(std::floor(gy));
            if (const float h = hash(ix, iy, layer, 7); h > .82F) {
                const float cx = .3F + .4F * hash(ix, iy, 3, 7),
                            cy = .3F + .4F * hash(ix, iy, 4, 7);
                const float d =
                    std::hypot(gx - static_cast<float>(ix) - cx, gy - static_cast<float>(iy) - cy) /
                    grid;
                const V tint = mix(rgb(0xffd9b0), rgb(0xb8d4ff), hash(ix, iy, 5, 7));
                c += tint * ((h - .8F) * 5.F * std::exp(-d * d * (layer ? 9000.F : 26000.F)));
            }
        }
        // A small moon.
        const P2 m{x + 8.6F, y - 3.05F};
        if (const float q = std::hypot(m.x, m.y) / .5F; q < 1) {
            const V n{m.x / .5F, m.y / .5F, std::sqrt(1 - q * q)};
            c = rgb(0xb9b3a8) * ((.6F + .5F * fbm(m.x * 9, m.y * 9, 4, 5)) *
                                 std::max(0.F, dot(n, unit(V{.8F, .3F, .25F}))));
        }
        return c + rgb(0x5fb4ff) * (.9F * std::exp(-beyond * 3.4F)) +
               rgb(0xbfe6ff) * (.6F * std::exp(-beyond * 16.F));
    }
    // Places on the ball crowd together towards its edge.
    const float turn = std::asin(std::min(1.F, far / size)) * size / far;
    const float px = off.x * turn, py = off.y * turn;
    const float warp = fbm(px * .16F, py * .16F, 4, 21);
    const float land = fbm(px * .11F + warp, py * .11F - warp * .7F, 6, 22);
    V c = mix(rgb(0x0d3a78), rgb(0x1b6a9c), smooth(.42F, .5F, land));
    if (land > .5F)
        c = mix(rgb(0x4c6a3a), rgb(0xa58a5a),
                clamp01((land - .5F) * 8 + fbm(px * 1.3F, py * 1.3F, 4, 23) - .5F));
    const float swirl = fbm(px * .3F + 2.4F * warp, py * .42F + 1.8F * land, 6, 24);
    const float clouds = smooth(.5F, .72F, swirl);
    const float raised = smooth(
        .5F, .72F, fbm((px + .1F) * .3F + 2.4F * warp, (py + .1F) * .42F + 1.8F * land, 6, 24));
    c = mix(c, rgb(0xc9d2dc) * (.78F + .5F * clamp01(clouds - raised + .3F)), .92F * clouds);
    // Evening towards the lower left, with the lights of cities.
    const float day = smooth(-12.F, 3.F, x * .75F + (y - 1) * .9F);
    V night = rgb(0x040813);
    const float towns = noise(px * 34, py * 34, 25) *
                        smooth(.4F, .62F, fbm(px * 2.6F, py * 2.6F, 4, 26)) *
                        smooth(.49F, .53F, land) * (1 - clouds);
    night += rgb(0xffb45e) * (2.6F * smooth(.5F, .8F, towns)) +
             rgb(0x5a3a18) * (.8F * smooth(.5F, .62F, fbm(px * 2.6F, py * 2.6F, 4, 26)) *
                              smooth(.49F, .53F, land) * (1 - clouds));
    c = mix(night, c * mix(rgb(0xffb080), V{1, 1, 1}, smooth(.2F, .8F, day)), day);
    const float edge = (size - far) / 1.6F;
    return mix(c, rgb(0x8ccaff), .75F * std::exp(-edge * 1.7F));
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    const auto at = [&](float u, float v) { return path.where(uv(u, v)); };
    sun(s, 38, 42, {2.7F, 2.5F, 2.28F}, {}, {}, .008F);
    s.sky.glow = [](V d) {
        return d.z < 0 ? rgb(0x4f8fd0) * (.55F * clamp01(-d.z * 2)) : rgb(0x1c2238) * .75F;
    };
    s.saturation = 1.1F, s.bloom = .3F, s.bloom_from = 1.F;
    w.shadow_color = 0x101018;
    s.backdrop = [](P2 pixel, const Camera &camera) {
        const P2 q = to_uv(flat(camera.on_ground(pixel)));
        return backdrop(q.x, q.y * Camera::down / Camera::across);
    };
    Land air(t, [](P2) { return -3.F; }, 0, .01F);
    air.open_view(false);
    const auto sight = [&](P2 p) { return air.room(p) + air.at(p); };

    // Where the road lies on what.
    const float ring_end = at(.4F, 2.4F), truss_end = at(9.8F, -2.25F),
                ship_from = at(8.6F, -2.12F), ship_to = at(1.28F, -1.6F),
                ring_from = at(.26F, -1.6F);
    const auto on_ring = [=, &path](float a) {
        return ring_from < ring_end ? a >= ring_from && a <= ring_end
                                    : a >= ring_from || a <= ring_end;
    };

    // ---- the road: deck plates
    const int plates = s.add([](const Hit &h, Look &l) {
        const float side = h.t.y, half = h.t.z / 2, along = h.t.x;
        const int nx = static_cast<int>(std::floor(along / .5F)),
                  ny = static_cast<int>(std::floor(side / .325F));
        const float ex = to_line(along, .5F), ey = to_line(side, .325F);
        l.color = rgb(0x6d747d) *
                  (.8F + .22F * hash(nx, ny, 3) + .12F * (fbm(along * 5, side * 5, 3, 4) - .5F));
        if (hash(nx, ny, 8) < .16F)
            l.color = rgb(0x4d6e86) * (.8F + .3F * hash(nx, ny, 9)); // a plate that was replaced
        if (ex < .006F || ey < .006F)
            l.color = l.color * .35F;
        else if (std::hypot(ex - .03F, ey - .03F) < .008F)
            l.color = l.color * .55F; // bolts
        // Studs for grip.
        const float gx = fract(along / .05F +
                               (static_cast<int>(std::floor(side / .05F)) % 2 ? .5F : 0.F)) -
                         .5F,
                    gy = fract(side / .05F) - .5F;
        if (ex > .05F && ey > .05F && std::hypot(gx, gy) < .22F) l.color = l.color * 1.18F;
        // Tyre marks where everyone drives.
        const float worn = smooth(.34F, .1F, std::abs(std::abs(side) - .16F) * 3) *
                           fbm(along * .7F, side * 3, 4, 6);
        l.color = l.color * (1 - .4F * worn);
        if (const float in = half - std::abs(side); in < .12F) {
            l.color = fract((along + side * (side > 0 ? 1.F : -1.F)) / .2F) < .5F
                          ? rgb(0xd99a1c) * .95F
                          : rgb(0x23262b);
            if (in > .112F) l.color = rgb(0x23262b);
        }
        l.shine = .5F, l.shine_size = 45, l.mirror = .02F;
    });
    pave(m, road, plates, {.thick = .07F});
    const int amber = s.add(painted_line(rgb(0xe8a23a), .25F));
    for (float a = 0; a < path.length(); a += 1.15F)
        if (road.gap.at(a, path.length()) < .5F && road.gap.at(a + .3F, path.length()) < .5F)
            stripe(m, road, amber, a, a + .3F, 0, .035F);

    // ---- hulls
    const auto panels = [](V light, V other, float size, float share) {
        return [=](const Hit &h, Look &l) {
            const float a = h.t.x / (size * 1.9F), b = (h.t.y + h.t.z * .6F) / size;
            const int nx = static_cast<int>(
                          std::floor(a + .5F * std::fmod(std::abs(std::floor(b)), 2.F))),
                      ny = static_cast<int>(std::floor(b));
            const float in = std::min(
                to_line(a + .5F * std::fmod(std::abs(std::floor(b)), 2.F), 1.F) * size * 1.9F,
                to_line(b, 1.F) * size);
            const float kind = hash(nx, ny, 31);
            l.color = mix(light, other, kind < share ? 1.F : 0.F) *
                      (.86F + .18F * hash(nx, ny, 32)) * (.93F + .14F * fbm(h.p * 5.F, 3, 33));
            if (in < .006F) l.color = l.color * .45F;
            if (kind > .9F && in > size * .2F) l.color = rgb(0x3a4048); // hatches
            l.shine = .6F, l.shine_size = 50, l.mirror = .03F;
        };
    };
    const int hull = s.add(panels(rgb(0xb9bec4), rgb(0x8d959e), .2F, .3F)),
              dark = s.add(panels(rgb(0x4a515b), rgb(0x363c45), .16F, .4F));
    const int gold = s.add([](const Hit &h, Look &l) { // foil
        l.color = rgb(0xd08a2a) * (.55F + .8F * std::abs(fbm(h.p * 16.F, 3, 5) - .5F) * 3);
        bump(l, h.p, .01F, .035F, [](V p) { return fbm(p * 14.F, 3, 6); });
        l.shine = 1.4F, l.shine_size = 25, l.mirror = .12F;
    });
    const int steel = s.add(metal(rgb(0xa9b0b8), .2F, .2F)),
              white = s.add(plain(rgb(0xb4b8bd), .08F, 5)),
              black = s.add(plain(rgb(0x1d2026), .2F, 6));
    const int orange = s.add(plain(rgb(0xd5651f), .12F, 6)),
              red = s.add(plain(rgb(0xb0332a), .1F, 6));
    const int pane = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0x101a26), l.shine = 1, l.shine_size = 80;
        if (hash(static_cast<int>(std::floor(h.p.x * 3.1F)),
                 static_cast<int>(std::floor(h.p.y * 3.1F)), 41) < .72F)
            l.glow = rgb(0xffd28a) * 1.5F;
    });

    // The ring is a tube with windows. Its rim shows below the road on the near
    // side, its inner wall on the far side.
    const auto part = [&](float from, float to, float side, float up) {
        Line3 line;
        if (to < from) to += path.length();
        const int many = static_cast<int>((to - from) / .08F);
        for (int i = 0; i <= many; ++i)
            line.points.push_back(
                road.on(road.limit(mix(from, to, static_cast<float>(i) / static_cast<float>(many))),
                        side, up));
        return line;
    };
    constexpr float half = deck / 2;
    for (const float side : {-1.F, 1.F}) {
        Line3 rim = part(ring_from, ring_end, side * half, 0);
        if (side > 0) std::reverse(rim.points.begin(), rim.points.end()); // out is to the right
        sweep(m.use(hull), rim, {{.0F, .015F}, {.12F, .015F}, {.2F, -.03F}, {.24F, -.16F}});
        sweep(m.use(dark), rim, {{.24F, -.16F}, {.2F, -.185F}, {.2F, -.335F}, {.24F, -.36F}},
              false);
        sweep(m.use(hull), rim,
              {{.24F, -.36F}, {.17F, -.52F}, {0, -.62F}, {-.3F, -.7F}, {-half, -.72F}});
        every(rim, .17F, [&](const Frame &f, int i) {
            if (i % 7 == 6)
                m.use(steel).box(f, {-.03F, -.235F, -.35F}, {.03F, -.19F, -.17F});
            else
                m.use(pane).block(f.moved({0, -.2F, -.305F}), {.12F, .02F, .09F}, .012F);
        });
        every(rim, 2.1F, [&](const Frame &f, int i) { // belts, tanks and nozzles
            m.use(i % 2 ? orange : white).box(f, {-.09F, -.262F, -.4F}, {.09F, -.1F, -.1F});
            if (i % 3 == 1)
                m.use(gold).lathe(f.moved({.55F, -.34F, -.36F}),
                                  {{0, -.2F}, {.09F, -.16F}, {.12F, 0}, {.09F, .13F}, {0, .17F}},
                                  16);
            if (i % 3 == 2)
                for (const float x : {-.05F, .05F})
                    m.use(steel).lathe(along(f.at({x, -.26F, -.5F}), f.dir({0, -1, -.6F})),
                                       {{.015F, 0}, {.05F, .1F}}, 12);
        });
    }

    // ---- barriers: two pipes on posts, with a strip of light
    for (const auto &wall : t.walls)
        for (const auto &[kind, line] : split(beside(wall, .06F), [&](P2 p) {
                 const float a = path.where(p);
                 return on_ring(a) ? 0 : 1;
             })) {
            if (line.points.size() < 3) continue;
            for (const float z : {.055F, .115F}) {
                auto pipe = line;
                for (V &p : pipe.points) p.z += z;
                m.use(z > .1F ? steel : orange)
                    .tube(pipe.points, z > .1F ? .014F : .01F, 6, pipe.closed);
            }
            every(line, .3F, [&](const Frame &f, int) {
                m.use(steel).box(f, {-.012F, -.02F, -.05F}, {.012F, .012F, .115F});
            });
            auto strip = line;
            for (V &p : strip.points) p.z += .012F;
            neon(w, strip, kind ? rgb(0xffa33a) : rgb(0x49c8ff), .16F, .01F, .75F, 1.1F);
        }
    // Edges of the leaps, with lights that point the way.
    const int beacon = s.add(glowing(rgb(0xff4a2a), 3)), guide = s.add(glowing(rgb(0x7dff9a), 3));
    const auto lip = [&](float a, bool leave) {
        const auto p = path.at(a);
        const Frame f = p.frame();
        m.use(orange).box(f, {leave ? 0.F : -.05F, -half - .1F, -.12F},
                          {leave ? .05F : 0.F, half + .1F, .004F});
        for (int i = -4; i <= 4; ++i)
            m.use(leave ? guide : beacon)
                .box(f.moved({0, static_cast<float>(i) * .145F, 0}),
                     {leave ? .05F : -.055F, -.03F, -.05F}, {leave ? .055F : -.05F, .03F, -.02F});
        for (const float side : {-1.F, 1.F}) {
            m.use(leave ? guide : beacon).ball(f.moved({0, side * (half + .1F), .06F}), .035F, 12);
            s.lights.push_back({f.at({0, side * half, .16F}),
                                (leave ? rgb(0x7dff9a) : rgb(0xff4a2a)) * .35F, 1.6F});
        }
    };
    lip(truss_end, true), lip(ship_from, false), lip(ship_to, true), lip(ring_from, false);

    // ---- the truss below the arm and the loop
    {
        const auto left = part(ring_end, truss_end, .42F, -.1F),
                   right = part(ring_end, truss_end, -.42F, -.1F),
                   low = part(ring_end, truss_end, 0, -.62F);
        m.use(steel).tube(left.points, .03F, 7), m.tube(right.points, .03F, 7),
            m.tube(low.points, .035F, 7);
        for (std::size_t i = 0, step = 7; i + step < low.points.size(); i += step) {
            const std::size_t j = i + step, k = i + step / 2;
            for (const auto *side : {&left, &right})
                m.use(steel).rod(side->points[i], low.points[k], .014F, 5),
                    m.rod(low.points[k], side->points[j], .014F, 5);
            m.rod(left.points[i], right.points[i], .012F, 5);
            if (i / step % 5 == 2)
                m.use(i / step % 2 ? gold : white)
                    .block(
                        place(low.points[k] + V{0, 0, .1F},
                              path.at(road.limit(ring_end + static_cast<float>(k) * .08F)).yaw()),
                        {.5F, .3F, .3F}, .04F);
        }
    }

    // ---- solar wings
    const int cells = s.add([](const Hit &h, Look &l) {
        const float ex = to_line(h.t.x, .11F), ey = to_line(h.t.y, .11F);
        const int nx = static_cast<int>(std::floor(h.t.x / .11F)),
                  ny = static_cast<int>(std::floor(h.t.y / .11F));
        l.color =
            mix(rgb(0x14265c), rgb(0x23459a), hash(nx, ny, 51)) * (.9F + .3F * fract(h.t.x * 9));
        if (std::min(ex, ey) < .005F) l.color = rgb(0x9fb0c4);
        if (to_line(h.t.x, .88F) < .012F) l.color = rgb(0xc7a75a);
        l.shine = 1.3F, l.shine_size = 18, l.mirror = .1F;
    });
    const auto wing = [&](V root, V way, V side, float size, float wide) {
        // A mast with a blanket of cells on each side of it.
        const Frame f{root, unit(way), unit(side), unit(cross(way, side))};
        m.use(steel).rod(root, f.at({size, 0, 0}), .028F, 8);
        for (const float k : {-1.F, 1.F}) {
            const float a = .07F, b = wide;
            m.use(cells);
            const std::array<V, 4> p{f.at({.35F, k * a, .02F}), f.at({size, k * a, .02F}),
                                     f.at({size, k * b, .02F}), f.at({.35F, k * b, .02F})};
            const std::array<V, 4> q{V{.35F, a, 0}, V{size, a, 0}, V{size, b, 0}, V{.35F, b, 0}};
            const bool turned = dot(cross(p[1] - p[0], p[2] - p[0]), Camera::direction()) > 0;
            if (turned)
                m.flat(std::array<V, 4>{p[3], p[2], p[1], p[0]},
                       std::array<V, 4>{q[3], q[2], q[1], q[0]});
            else
                m.flat(p, q);
            for (const float x : {.35F, size})
                m.use(gold).rod(f.at({x, k * a, 0}), f.at({x, k * b, 0}), .022F, 6);
            for (float x = .35F + .88F; x < size - .1F; x += .88F)
                m.use(steel).rod(f.at({x, k * a, -.01F}), f.at({x, k * b, -.01F}), .009F, 5);
        }
        m.use(white).ball(place(root), .12F, 16);
    };
    // Behind the arm nothing is in the way: they rise into the dark.
    for (const float u : {2.1F, 4.9F}) {
        const V root = lift(uv(u, 3.35F), .72F);
        m.use(steel).rod(path.at(at(u, 2.2F)).p - V{0, 0, .3F}, root, .05F, 8);
        wing(root, lift(uv(-.12F, .6F), 1.F), lift(uv(1, 0), 0), 3.1F, 1.05F);
    }
    for (const float u : {11.F, 13.6F})
        wing(lift(uv(u, u > 12 ? 5.F : 6.2F), .8F), lift(uv(.2F, .6F), .9F), lift(uv(1, 0), 0),
             2.8F, 1.F);
    // Before the loop they hang below the road.
    for (const float u : {10.2F, 12.9F})
        wing(lift(uv(u, u > 11 ? -3.2F : -3.6F), .2F), lift(uv(.06F, -1.F), -.28F),
             lift(uv(1, 0), 0), 4.4F, 1.05F);

    // ---- inside the ring: hub, spokes and a garden below glass
    const V middle = lift(uv(hub.x, hub.y), .3F);
    for (int i = 0; i < 6; ++i) {
        // Five spokes, and a boom with a docked ship towards the open side.
        const bool boom = i == 5;
        const float a = (boom ? -4.F : static_cast<float>(i) * 56 + 54) * pi / 180,
                    reach = boom ? 3.5F : ring - .7F;
        const P2 way = uv(std::cos(a), std::sin(a));
        const float v = hub.y + reach * std::sin(a);
        const V outer = lift(uv(hub.x, hub.y) + way * reach, tilt(v) - .3F),
                inner = middle + lift(way * .8F, -.25F);
        const Frame f = along(inner, outer - inner);
        const float size = length(outer - inner);
        m.use(hull).lathe(f, {{.15F, 0}, {.15F, size}}, 20);
        for (float x = .3F; x < size; x += .62F)
            m.use(static_cast<int>(x * 2) % 3 ? white : orange)
                .lathe(f.moved({0, 0, x}), {{.15F, 0}, {.185F, .02F}, {.185F, .1F}, {.15F, .12F}},
                       20);
        for (float x = .5F; x < size - .1F; x += .155F) {
            const V o = f.at({0, 0, x});
            const V up{0, 0, .155F}, off = unit(cross(f.z, up)) * .06F;
            m.use(pane).ball(place(o + up * .82F + off), .028F, 8);
        }
        if (boom) {
            const Frame g = f.moved({0, 0, size});
            m.use(steel).lathe(g, {{.15F, 0}, {.24F, .04F}, {.24F, .12F}, {.12F, .16F}}, 22);
            m.use(white).lathe(g, {{.1F, .16F}, {.16F, .2F}, {.3F, .52F}, {.3F, .6F}}, 26);
            m.use(gold).lathe(
                g,
                {{.27F, .6F}, {.27F, 1.05F}, {.12F, 1.08F}, {.2F, 1.28F}, {.19F, 1.28F}, {0, 1.1F}},
                26);
            wing(g.at({0, 0, .84F}), lift(uv(.5F, 1.F), .1F), lift(uv(1, 0), 0), 1.5F, .34F),
                wing(g.at({0, 0, .84F}), lift(uv(-.5F, -1.F), -.1F), lift(uv(1, 0), 0), 1.5F, .34F);
        }
        if (i % 2 == 0) { // modules that dock beside it
            const V c = f.at({0, 0, size * .55F});
            const Frame g = along(c, lift(left_of(way)) * (i == 2 ? -1.F : 1.F));
            m.use(i == 0 ? gold : hull)
                .lathe(g,
                       {{.1F, .1F},
                        {.1F, .22F},
                        {.23F, .32F},
                        {.23F, 1.F},
                        {.12F, 1.12F},
                        {.12F, 1.22F},
                        {0, 1.24F}},
                       22);
            m.use(orange).lathe(g, {{.236F, .5F}, {.236F, .58F}}, 22);
        }
    }
    m.use(hull).lathe(place(middle),
                      {{.2F, -1.5F},
                       {.34F, -1.35F},
                       {.34F, -.95F},
                       {.6F, -.8F},
                       {.6F, -.5F},
                       {.95F, -.36F},
                       {1.02F, -.2F},
                       {1.02F, .02F},
                       {.92F, .1F},
                       {.9F, .1F}},
                      44);
    m.use(orange).lathe(place(middle),
                        {{1.03F, -.17F}, {1.04F, -.15F}, {1.04F, -.09F}, {1.03F, -.07F}}, 44);
    for (int i = 0; i < 26; ++i)
        m.use(pane).block(
            place(middle + lift(polar(static_cast<float>(i) * 2 * pi / 26, 1.02F), -.03F),
                  static_cast<float>(i) * 2 * pi / 26),
            {.02F, .14F, .07F}, .01F);
    for (int i = 0; i < 3; ++i) { // aerials below
        const P2 d = polar(static_cast<float>(i) * 2.1F, .3F);
        m.use(steel).rod(middle + lift(d, -1.3F), middle + lift(d * 2.4F, -2.1F), .012F, 5);
    }
    {
        const int grass = s.add([](const Hit &h, Look &l) {
            l.color = mix(rgb(0x3f7a2c), rgb(0x74a83c), fbm(h.p.x * 7, h.p.y * 7, 4, 61));
        });
        const int pond = s.add(gloss(rgb(0x1f6f8e), .15F, 1)), trail = s.add(plain(rgb(0xc4ab80)));
        const int bark_ = s.add(bark(rgb(0x6a4a30))),
                  leaf = s.add(leaves(rgb(0x3f8a34), rgb(0x86b83c))),
                  bloom_ = s.add(leaves(rgb(0xe07aa0), rgb(0xf4b0c0)));
        m.use(grass).lathe(place(middle), {{.9F, .1F}, {.6F, .17F}, {.3F, .22F}, {0, .24F}}, 40);
        m.use(trail).torus(place(middle + V{0, 0, .165F}).sized({1, 1, .3F}), .62F, .035F, 40, 6);
        m.use(pond).lathe(place(middle + lift(uv(.32F, -.3F), .19F)),
                          {{.17F, 0}, {.15F, .015F}, {0, .015F}}, 24);
        for (int i = 0; i < 13; ++i) {
            const P2 d = polar(static_cast<float>(i) * 2.4F, .2F + .55F * r());
            broadleaf(m, place(middle + lift(d, .15F), r(0, 6)), bark_, i % 4 == 1 ? bloom_ : leaf,
                      r(.26F, .42F), r, .5F);
        }
        s.lights.push_back({middle + V{0, 0, .62F}, rgb(0xffe2b0) * .35F, 2.2F, .1F});
        const int dome = s.add(glass(rgb(0xe4f2fa), .06F));
        s.material(dome).glass = true;
        std::vector<P2> arc;
        for (int i = 0; i <= 14; ++i) {
            const float a = static_cast<float>(i) / 14 * pi / 2;
            arc.push_back({.93F * std::cos(a), .1F + .78F * std::sin(a)});
        }
        m.use(dome).lathe(place(middle), arc, 48);
        for (int i = 0; i < 10; ++i) {
            std::vector<V> rib;
            for (const P2 p : arc)
                rib.push_back(middle +
                              lift(polar(static_cast<float>(i) * pi / 5 + .1F, p.x * 1.005F), p.y));
            m.use(white).tube(rib, .012F, 5);
        }
        m.use(white).torus(place(middle + V{0, 0, .1F + .78F * .6F}), .93F * .8F, .012F, 48, 6);
        m.use(steel).rod(middle + V{0, 0, .87F}, middle + V{0, 0, 1.35F}, .015F, 6),
            m.use(beacon).ball(place(middle + V{0, 0, 1.36F}), .035F, 10);
        m.use(white).lathe(
            along(middle + V{0, 0, 1.12F}, lift(uv(-.6F, -.8F), .5F)),
            {{0, .02F}, {.12F, .05F}, {.21F, .13F}, {.2F, .14F}, {.11F, .065F}, {0, .04F}}, 24);
    }

    // ---- the ship: a cargo shuttle with the road on its back
    {
        const auto tail = path.at(ship_from), nose = path.at(ship_to);
        const V way = unit(nose.p - tail.p),
                side_ = lift(P2{-way.y, way.x}); // left of its course, towards the viewer
        const float size = length(nose.p - tail.p);
        const Frame f{(tail.p + nose.p) * .5F, unit(lift(flat(way))), unit(side_), {0, 0, 1}};
        // Sections from the engines to the tip of the nose: place, half width, top, bottom.
        const float back_ = -size / 2 - .25F, front = size / 2;
        struct Section {
            float x, wide, top, low;
        };
        const std::array<Section, 9> body{Section{back_, .86F, -.02F, -.86F},
                                          {back_ + .5F, .98F, -.02F, -.95F},
                                          {0, .98F, -.02F, -.95F},
                                          {front - .5F, .96F, -.02F, -.93F},
                                          {front - .02F, .9F, -.04F, -.88F},
                                          {front + .45F, .74F, -.2F, -.8F},
                                          {front + .85F, .5F, -.36F, -.72F},
                                          {front + 1.15F, .24F, -.48F, -.62F},
                                          {front + 1.26F, .02F, -.54F, -.56F}};
        const int skin = s.add([front, f](const Hit &h, Look &l) {
            const V p = h.p - f.o;
            const float x = dot(p, f.x), z = p.z;
            const float ex = to_line(x, .16F), ez = to_line(z, .16F);
            const int nx = static_cast<int>(std::floor(x / .16F)),
                      nz = static_cast<int>(std::floor(z / .16F));
            const bool belly = z < -.62F + .5F * smooth(front - .4F, front + 1.2F, x) * .5F +
                                       .03F * std::sin(x * 3);
            l.color = (belly ? rgb(0x23262c) : rgb(0xc6c9cd)) * (.88F + .18F * hash(nx, nz, 71)) *
                      (.93F + .12F * fbm(h.p * 4.F, 3, 72));
            if (!belly && z < -.3F && z > -.38F) l.color = rgb(0xd5651f);
            if (!belly && z < -.4F && z > -.43F) l.color = rgb(0x2c5f9a);
            if (std::min(ex, ez) < .004F) l.color = l.color * .6F;
            l.shine = .5F, l.shine_size = 40, l.mirror = .02F;
        });
        constexpr int around_ = 40;
        const auto shape = [&](const Section &c, int i) { // a rounded box
            const float a = 2 * pi * static_cast<float>(i) / around_, x = std::cos(a),
                        z = std::sin(a);
            const auto pull = [](float k) {
                return (k < 0 ? -1.F : 1.F) * std::pow(std::abs(k), .5F);
            };
            V p =
                f.at({c.x, pull(x) * c.wide, (c.top + c.low) / 2 + pull(z) * (c.top - c.low) / 2});
            const V deck_ =
                f.at({std::clamp(c.x, -size / 2, size / 2), 0, 0}); // the back follows the road
            p.z += path.nearest(flat(deck_), 1.F, &deck_.z).z - deck_.z - .06F;
            return p;
        };
        m.use(skin);
        std::vector<Section> fine;
        for (std::size_t i = 0; i + 1 < body.size(); ++i)
            for (int k = 0; k < 6; ++k) {
                const float q = static_cast<float>(k) / 6;
                fine.push_back(
                    {mix(body[i].x, body[i + 1].x, q), mix(body[i].wide, body[i + 1].wide, q),
                     mix(body[i].top, body[i + 1].top, q), mix(body[i].low, body[i + 1].low, q)});
            }
        fine.push_back(body.back());
        const auto first = static_cast<std::uint32_t>(m.vertices.size());
        for (std::size_t i = 0; i < fine.size(); ++i)
            for (int k = 0; k < around_; ++k) {
                const V p = shape(fine[i], k);
                const V round = shape(fine[i], k + 1) - shape(fine[i], k - 1),
                        on = shape(fine[std::min(i + 1, fine.size() - 1)], k) -
                             shape(fine[i ? i - 1 : 0], k);
                m.vertex(p, unit(cross(on, round)), {});
            }
        for (std::uint32_t i = 0; i + 1 < fine.size(); ++i)
            for (std::uint32_t k = 0; k < around_; ++k) {
                const std::uint32_t a = first + i * around_ + k,
                                    b = first + i * around_ + (k + 1) % around_;
                m.quad(a, a + around_, b + around_, b);
            }
        std::vector<V> stern;
        for (int k = around_ - 1; k >= 0; --k) stern.push_back(shape(fine[0], k));
        m.use(black).flat(stern);
        for (const P2 e : {P2{-.45F, -.62F}, P2{.45F, -.62F}, P2{0, -.3F}}) {
            const Frame g = along(f.at({back_, e.x, e.y}), f.dir({-1, 0, 0}));
            m.use(steel).lathe(g,
                               {{.1F, -.05F},
                                {.12F, .06F},
                                {.2F, .24F},
                                {.27F, .46F},
                                {.255F, .46F},
                                {.18F, .22F},
                                {0, .1F}},
                               24);
        }
        // Cargo doors, laid open; the near one hangs lower than the road.
        for (const float k : {-1.F, 1.F})
            for (int i = 0; i < 5; ++i) {
                const float x = mix(back_ + 1.1F, front - .5F, (static_cast<float>(i) + .5F) / 5),
                            wide = (front - back_ - 1.6F) / 5 - .03F;
                const float lift_ = k < 0 ? .42F : -.02F; // -1 is away from the viewer
                std::vector<V> arc;
                for (int q = 0; q <= 5; ++q) {
                    const float a = static_cast<float>(q) / 5;
                    arc.push_back(
                        {0, k * (.8F + .62F * a), -.03F + lift_ * a * a - .06F * std::sin(a * pi)});
                }
                for (std::size_t q = 0; q + 1 < arc.size(); ++q)
                    for (const float up : {0.F, -.035F}) {
                        const std::array<V, 4> c{f.at(arc[q] + V{x - wide / 2, 0, up}),
                                                 f.at(arc[q] + V{x + wide / 2, 0, up}),
                                                 f.at(arc[q + 1] + V{x + wide / 2, 0, up}),
                                                 f.at(arc[q + 1] + V{x - wide / 2, 0, up})};
                        m.use(up < 0 ? hull : i % 2 ? white : steel);
                        if ((k > 0) == (up == 0))
                            m.flat(c);
                        else
                            m.flat(std::array<V, 4>{c[3], c[2], c[1], c[0]});
                    }
            }
        // Wings, a fin behind the road, and windows in the nose.
        for (const float k : {-1.F, 1.F}) {
            const std::vector<P2> plan{{back_ + .1F, k * .8F},
                                       {front - 1.2F, k * .8F},
                                       {front - 2.6F, k * 1.35F},
                                       {back_ + 1.2F, k * 3.F},
                                       {back_ + .2F, k * 3.1F}};
            m.use(white).prism(f.moved({0, 0, -.72F}), plan, .07F, .02F);
            const std::vector<P2> edge{{front - 1.18F, k * .8F},  {front - 1.05F, k * .8F},
                                       {front - 2.5F, k * 1.42F}, {back_ + 1.25F, k * 3.1F},
                                       {back_ + 1.15F, k * 3.F},  {front - 2.6F, k * 1.35F}};
            m.use(black).prism(f.moved({0, 0, -.73F}), edge, .085F);
            m.use(orange).prism(f.moved({0, 0, -.649F}),
                                std::vector<P2>{{back_ + .3F, k * 2.4F},
                                                {back_ + 1.7F, k * 2.4F},
                                                {back_ + 1.55F, k * 2.55F},
                                                {back_ + .3F, k * 2.55F}},
                                .003F);
        }
        letters(m,
                Frame{f.at({back_ + 1.9F, 1.7F, -.645F}),
                      unit(lift(uv(1, 0))),
                      unit(lift(uv(0, 1))),
                      {0, 0, 1}},
                "CARGO 26", .3F, black, .5F);
        const Frame fin{f.at({back_ + .1F, -.88F, -.1F}), f.x, V{0, 0, 1}, f.y};
        m.use(white).prism(fin.moved({0, 0, -.05F}),
                           std::vector<P2>{{1.5F, 0}, {-.1F, 0}, {-.55F, 1.35F}, {-.05F, 1.35F}},
                           .1F, .02F);
        m.use(orange).prism(
            fin.moved({0, 0, -.055F}),
            std::vector<P2>{{.42F, .9F}, {-.4F, .9F}, {-.48F, 1.15F}, {.15F, 1.15F}}, .11F);
        for (int i = -3; i <= 3; ++i)
            m.use(pane).block(place(shape({front + .52F, .7F, -.24F, -.78F}, 10 + i) + V{0, 0, .0F},
                                    std::atan2(f.x.y, f.x.x)),
                              {.12F, .07F, .06F}, .015F);
        for (const float k : {-1.F, 1.F})
            m.use(beacon).ball(f.moved({back_ + .7F, k * 3.05F, -.66F}), .035F, 10);
    }

    // ---- people and things that float
    const int suit = s.add(plain(rgb(0xc8ccd2), .08F, 14)),
              visor = s.add(metal(rgb(0xe0a63c), .3F, .08F)), cord = s.add(plain(rgb(0xd8b04a)));
    const auto astronaut = [&](V p, float yaw, float roll, V tie) {
        const Frame f = place(p, yaw).rolled(roll).sized(1.25F);
        m.use(suit).block(f.moved({0, 0, -.05F}), {.05F, .075F, .1F}, .02F);
        m.block(f.moved({-.04F, 0, -.04F}), {.04F, .07F, .1F}, .012F);
        m.ball(f.moved({0, 0, .075F}), .036F, 14);
        m.use(visor).ball(f.moved({.014F, 0, .077F}), .028F, 12);
        for (const float k : {-1.F, 1.F}) {
            const V elbow = f.at({.03F, k * .075F, .02F}), knee = f.at({.03F, k * .03F, -.1F});
            m.use(suit).rod(f.at({0, k * .04F, .035F}), elbow, .016F, 7),
                m.rod(elbow, f.at({.08F, k * .06F, .04F + .03F * k}), .014F, 7);
            m.rod(f.at({0, k * .022F, -.045F}), knee, .02F, 7),
                m.rod(knee, f.at({-.02F, k * .034F, -.17F}), .018F, 7);
        }
        std::vector<V> line;
        for (int i = 0; i <= 14; ++i) {
            const float a = static_cast<float>(i) / 14;
            line.push_back(mix(p, tie, a) + V{0, 0, .16F * std::sin(a * pi) * std::sin(a * 7)});
        }
        m.use(cord).tube(line, .006F, 4);
    };
    const auto beside_road = [&](float u, float v, float side, float up) {
        const auto p = path.at(at(u, v));
        return p.beside(side, up);
    };
    astronaut(beside_road(-8.F, -3.2F, 1.5F, -.1F), 2.2F, .5F,
              beside_road(-8.F, -3.2F, .86F, -.3F));
    astronaut(beside_road(-2.F, -3.5F, 1.35F, -.35F), 1.2F, -.7F,
              beside_road(-2.6F, -3.5F, .86F, -.3F));
    astronaut(beside_road(-9.6F, 2.6F, -1.45F, .1F), .4F, .3F,
              beside_road(-9.6F, 2.9F, -.86F, -.2F));
    astronaut(beside_road(-4.F, 5.8F, 1.3F, .45F), 5.F, -.4F, beside_road(-4.6F, 5.8F, .86F, 0));
    astronaut(beside_road(3.4F, 2.1F, -1.3F, .05F), 3.6F, .9F,
              beside_road(3.8F, 2.1F, -.42F, -.1F));
    astronaut(beside_road(10.F, 4.8F, -1.3F, .1F), .9F, -.3F, beside_road(10.F, 4.8F, -.42F, -.1F));
    astronaut(beside_road(14.4F, 1.F, 1.15F, .3F), 2.9F, .5F, beside_road(14.4F, 1.4F, .42F, -.1F));
    // A robot arm hands a container to the loop.
    {
        const V a = beside_road(11.5F, 5.F, -.75F, -.05F), b = a + lift(uv(.5F, -1.3F), .35F),
                c = a + lift(uv(1.1F, -2.6F), .0F);
        m.use(white).rod(a, b, .045F, 12), m.rod(b, c, .035F, 12),
            m.use(orange).ball(place(a), .08F, 16), m.ball(place(b), .07F, 16),
            m.ball(place(c), .05F, 14);
        container(m, place(c - V{0, 0, .34F}, uv_yaw + .3F),
                  s.add(corrugated(rgb(0x2f79a8), .04F, .1F)), steel, 1.5F);
    }
    // Satellites and lost things far below.
    const auto satellite = [&](V p, float yaw, float size) {
        const Frame f = place(p, yaw, size).pitched(.4F);
        m.use(gold).block(f, {.2F, .2F, .26F}, .02F);
        for (const float k : {-1.F, 1.F}) {
            m.use(steel).rod(f.at({0, k * .1F, .13F}), f.at({0, k * .24F, .13F}), .012F, 5);
            m.use(cells).box(f, {-.13F, std::min(k * .24F, k * .95F), .12F},
                             {.13F, std::max(k * .24F, k * .95F), .14F});
        }
        m.use(white).lathe(f.moved({0, 0, .26F}),
                           {{0, .02F}, {.09F, .05F}, {.14F, .11F}, {.13F, .115F}, {0, .035F}}, 20);
    };
    satellite(lift(uv(2.6F, .3F), .1F), .9F, 1.1F);
    satellite(lift(uv(-12.2F, -2.6F), .3F), 2.5F, 1.4F),
        satellite(lift(uv(-10.6F, 7.2F), 1.2F), .6F, 1.2F),
        satellite(lift(uv(5.4F, -6.4F), -.4F), 1.9F, 1.3F);
    satellite(lift(uv(16.6F, -2.6F), .4F), 2.2F, 1.3F);
    for (int i = 0; i < 26; ++i) {
        const P2 p = uv(r(-13.F, 17.F), r(-8.F, 8.F));
        if (air.gap(p) < .5F) continue;
        const float z = std::min(sight(p) - .25F, r(-.6F, 1.2F));
        const Frame f = place(lift(p, z), r(0, 6)).rolled(r(0, 3)).pitched(r(0, 3));
        switch (r.pick(4)) {
        case 0: crate(m, f, .16F, white, orange); break;
        case 1: barrel(m, f, .2F, red, steel); break;
        case 2: m.use(steel).torus(f, .08F, .02F, 6, 6); break;
        default: m.use(gold).block(f, {.14F, .1F, .06F}, .015F); break;
        }
    }
    start_gantry(w, {.post = white, .board = black, .checks = checker(w), .lamp = black});
    mark(w, road, black, {.paint = rgb(0xe8a23a), .centre = false});
    start_marks(w, s.add(plain(rgb(0xb9bec4))), checker(w));
    paint_records(w);
}

const Register add{{26, "orbital", "Orbital", "A station above the clouds",
                    "Weight is a rumour up here. Round the ring, out past the solar wings, and two "
                    "long leaps by way of the docked ship.",
                    4, "low gravity, two floating leaps, a long ring", layout, dress}};

} // namespace
} // namespace studio
