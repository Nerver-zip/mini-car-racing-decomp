#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

constexpr float jet_u = -12.2F, jet_v = -.6F; // where the wings of the parked jumbo meet

// Two runways cross on the ground. At one end the road passes the gates, at the
// other it climbs the wing of a parked jumbo, crosses its back and leaps off.
void layout(Work &w) {
    Track &t = w.track;
    t.theme = 1, t.extent = 16, w.margin_y = 470;
    std::vector<Knot> k;
    const auto put = [&](float u, float v, float z = 0, float width = 1.2F) {
        k.push_back(at_uv(u, v, z, width));
    };
    constexpr float run = 1.75F;
    put(-8.2F, -5.F, 0, 1.5F), put(-6.4F, -4.15F, 0, run), put(-3.2F, -2.5F, 0, run),
        put(0, -.85F, 0, run), put(3.2F, .8F, 0, run), put(6.2F, 2.35F, 0, run),
        put(8.4F, 3.4F, 0, 1.5F);
    put(10.3F, 3.95F), put(11.9F, 3.4F), put(12.5F, 2.F), put(11.7F, .85F), put(10.3F, .2F),
        put(9.5F, -.9F), put(10.F, -2.15F), put(11.5F, -2.75F), put(12.65F, -4.1F),
        put(11.9F, -5.45F), put(10.1F, -5.7F);
    put(8.2F, -5.F, 0, 1.5F), put(6.4F, -4.15F, 0, run), put(3.2F, -2.5F, 0, run),
        put(0, -.85F, 0, run), put(-3.2F, .8F, 0, run), put(-6.2F, 2.35F, 0, run),
        put(-8.2F, 3.4F, 0, 1.4F);
    put(-10.F, 4.F), put(-11.5F, 3.7F), put(jet_u, 2.8F, .04F), put(jet_u, 2.F, .2F),
        put(jet_u, 1.2F, .42F, 1.16F), put(jet_u, .3F, .58F, 1.16F), put(jet_u, jet_v, .66F, 1.16F),
        put(jet_u, -1.5F, .57F, 1.16F), put(jet_u, -2.35F, .5F, 1.16F),
        put(jet_u, -2.7F, .52F, 1.16F), put(jet_u, -3.45F, .22F, 1.2F),
        put(jet_u, -4.4F, .02F, 1.2F), put(-11.4F, -5.5F), put(-9.8F, -5.65F, 0, 1.3F);
    auto &road = t.road("runway", Path::smooth(k, true, .35F));
    const auto find = [&](float u, float v, float z = 0) {
        float best = 1e9F, found = 0;
        for (float a = 0; a < road.path.length(); a += .02F)
            if (const float d = length(road.path.at(a).p - lift(uv(u, v), z)); d < best)
                best = d, found = a;
        return found;
    };
    road.gap.set(find(jet_u, -2.72F, .52F), find(jet_u, -3.42F, .23F), 1);
    { // the road crosses itself on the ground: no wall stands on the crossing
        const P2 one = unit(uv(3.2F, .8F) - uv(-3.2F, -2.5F)),
                 two = unit(uv(-3.2F, .8F) - uv(3.2F, -2.5F)), c = uv(0, -.85F);
        const float reach = (run / 2 + .02F) / std::abs(cross(one, two));
        Area middle;
        middle.name = "crossing", middle.z = [](P2) { return 0.F; };
        for (const auto &[x, y] : {std::pair{1.F, 1.F}, {1.F, -1.F}, {-1.F, -1.F}, {-1.F, 1.F}})
            middle.outline.push_back(c + one * (x * reach) + two * (y * reach));
        t.areas.push_back(middle);
    }
    for (float a = 0; a < road.path.length(); a += .1F)
        if (const auto p = road.path.at(a);
            std::hypot(to_uv(flat(p.p)).x, to_uv(flat(p.p)).y + .85F) < .06F)
            t.no_lines.push_back({a - 2.3F, a + 2.3F, 0, 0});
    t.no_lines.push_back({find(jet_u, 1.6F, .3F), find(jet_u, -4.2F, .04F), 0, 0});
    t.start = find(-5.6F, -3.75F);
    t.checkpoints = {find(4.8F, 1.63F), find(12.4F, 2.F),   find(9.5F, -.9F),
                     find(12.4F, -4.F), find(4.8F, -3.33F), find(-4.8F, 1.63F),
                     find(-11.F, 3.9F), find(-11.4F, -5.5F)};
    t.boosters(road, find(-2.6F, -2.2F), 0, 3), t.boosters(road, find(2.6F, -2.2F), 0, 3);
    t.fall = [](P2) { return -.6F; };
}

struct Paints {
    int wing{}, engine{}, fan{}, tyre{}, steel{};
};
// An airliner of length 1 per unit of `size`, nose along x, wheels on the ground.
void airliner(Work &w, const Frame &where, float size, V color, const Paints &look,
              const std::string &name, bool wings = true) {
    Mesh &m = w.mesh();
    const Frame f = where.sized(size);
    constexpr float r = .062F, h = .085F; // radius of the body and height of its middle
    const V o = f.at({0, 0, h}), x = unit(f.x), z = unit(f.z);
    const int skin = w.scene.add([=](const Hit &hit, Look &l) {
        const float along = dot(hit.p - o, x) / size, up = dot(hit.p - o, z) / size;
        const float n = noise(hit.p * 20.F, 5);
        V c = up < -.028F ? rgb(0xaeb4be) : rgb(0xeeeae4);
        if (up > -.028F && up < -.012F) c = color;
        if (along < -.3F && up > -.012F) c = mix(c, color, smooth(-.3F, -.33F, along + .35F * up));
        if (up > .008F && up < .022F && along > -.36F && along < .38F && fract(along * 46) < .5F)
            c = fract(std::sin(std::floor(along * 46) * 12.9F) * 43758.5F) < .7F
                    ? rgb(0xffd890) * 1.2F
                    : rgb(0x25303c);
        if (along > .425F && up > .008F && up < .028F) c = rgb(0x18222c);
        l.color = c * (.92F + .1F * n), l.shine = .7F, l.shine_size = 40, l.mirror = .07F;
    }),
              tint = w.scene.add(gloss(color, .06F, .6F));
    const Frame along{o, f.y, f.z, f.x}; // lathe about the length
    m.use(skin).lathe(along,
                      {{.0F, -.5F},
                       {.014F, -.49F},
                       {.036F, -.38F},
                       {r * .92F, -.24F},
                       {r, -.14F},
                       {r, .3F},
                       {r * .92F, .38F},
                       {r * .74F, .44F},
                       {r * .46F, .48F},
                       {.0F, .5F}},
                      28);
    // Fin and tailplanes.
    const auto plate = [&](std::initializer_list<V> outline, V thick, int color_) {
        std::vector<V> a, b;
        for (const V &p : outline) a.push_back(f.at(p + thick)), b.push_back(f.at(p - thick));
        m.use(color_);
        for (std::size_t i = 1; i + 1 < a.size(); ++i)
            m.flat({a[0], a[i], a[i + 1]}), m.flat({b[0], b[i + 1], b[i]}),
                m.flat({a[0], a[i + 1], a[i]}), m.flat({b[0], b[i], b[i + 1]});
        for (std::size_t i = 0; i < a.size(); ++i) {
            const auto j = (i + 1) % a.size();
            m.flat({a[i], b[i], b[j], a[j]}), m.flat({a[j], b[j], b[i], a[i]});
        }
    };
    plate({{-.36F, 0, h + .045F}, {-.47F, 0, h + .03F}, {-.5F, 0, h + .2F}, {-.44F, 0, h + .2F}},
          {0, .005F, 0}, tint);
    for (const float y : {-1.F, 1.F}) {
        plate({{-.4F, y * .02F, h + .02F},
               {-.47F, y * .17F, h + .035F},
               {-.51F, y * .17F, h + .035F},
               {-.48F, y * .02F, h + .02F}},
              {0, 0, .004F}, look.wing);
        if (wings) {
            plate({{.13F, y * .04F, h - .03F},
                   {-.1F, y * .43F, h + .01F},
                   {-.16F, y * .43F, h + .01F},
                   {-.1F, y * .16F, h - .02F},
                   {-.12F, y * .04F, h - .03F}},
                  {0, 0, .006F}, look.wing);
            const Frame g{f.at({.09F, y * .16F, h - .06F}), f.y, f.z, f.x};
            m.use(look.engine)
                .lathe(
                    g,
                    {{.022F, -.07F}, {.03F, -.03F}, {.033F, .03F}, {.029F, .045F}, {.024F, .04F}},
                    18),
                m.use(look.fan).cylinder(g.moved({0, 0, .03F}), .025F, .004F, 16);
        }
        m.use(look.tyre).rod(f.at({-.06F, y * .045F, .014F}), f.at({-.06F, y * .06F, .014F}),
                             .014F * size, 10),
            m.use(look.steel)
                .rod(f.at({-.06F, y * .05F, .014F}), f.at({-.06F, y * .04F, h - .03F}),
                     .005F * size, 6);
    }
    m.use(look.tyre).rod(f.at({.37F, -.012F, .012F}), f.at({.37F, .012F, .012F}), .012F * size, 10),
        m.use(look.steel).rod(f.at({.37F, 0, .012F}), f.at({.36F, 0, h - .03F}), .005F * size, 6);
    if (!name.empty())
        letters(m, facing(f.at({.1F, r + .001F, h + .028F}), std::atan2(f.y.y, f.y.x)), name,
                .034F * size, tint);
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
    sun(s, 22, 17, {2.7F, 1.42F, .72F}, rgb(0x5a62a8), rgb(0xe8a088), .03F);
    s.saturation = 1.08F, s.bloom = .35F, s.bloom_from = 1.F;
    Land field(t, [](P2) { return 0.F; }, .05F, .06F);
    field.open_view(false);

    // ---- ground: grass between the runways, concrete where aircraft stand
    const auto apron = [](P2 p) { // positive inside
        const P2 q = to_uv(p);
        const float wave = .12F * std::sin(q.x * 1.7F) * std::sin(q.y * 1.3F);
        const float left = -8.4F - q.x, right = q.x - 8.7F,
                    wedge = std::min((q.y + .85F) * 1.94F - std::abs(q.x) - 1.75F, q.y - .1F),
                    front = std::min((-q.y - .85F) * 1.94F - std::abs(q.x) - 1.75F, -q.y - 2.9F);
        return std::max({left, right, wedge, front}) + wave;
    };
    const int ground = s.add([apron, field](const Hit &h, Look &l) {
        const P2 p = flat(h.p), q = to_uv(p);
        const float n = fbm(p.x * .8F, p.y * .8F, 5, 2), fine = fbm(p.x * 18, p.y * 18, 4, 3),
                    in = apron(p), near = field.gap(p);
        V grass = mix(rgb(0x6c8a3e), rgb(0x4d7236), n) *
                  (fract((q.x + q.y * .5F) / 1.1F) < .5F ? 1.08F : .9F) *
                  (.72F + .5F * noise(p.x * 60, p.y * 26, 4));
        const int a = static_cast<int>(std::floor(q.x / .9F)),
                  b = static_cast<int>(std::floor(q.y / .9F));
        V slab = mix(rgb(0xa09a98), rgb(0x86828a), n) * (.92F + .1F * hash(a, b, 6)) *
                 (.84F + .26F * fine);
        if (std::min(to_line(q.x, .9F), to_line(q.y, .9F)) < .009F) slab = slab * .62F;
        const bool paved = in > 0 || near < .22F;
        l.color = paved ? slab : grass;
        if (paved && in < .1F && in > .06F && near > .3F) l.color = rgb(0xe0aa28);
        if (paved) {
            const float wet = smooth(.56F, .63F, fbm(p.x * .8F + 9, p.y * .8F, 4, 7));
            l.color = mix(l.color, l.color * .55F, wet), l.mirror = .02F + .3F * wet, l.shine = .3F;
        }
    });
    m.use(ground).flat(
        {{-28, -28, -.012F}, {28, -28, -.012F}, {28, 28, -.012F}, {-28, 28, -.012F}});

    // ---- runways and taxiways
    const auto tarmac = [](V light, V dark, bool runway_) {
        return [=](const Hit &h, Look &l) {
            const P2 p = flat(h.p);
            const float n = fbm(p.x * .9F, p.y * .9F, 5, 11), fine = noise(p.x * 52, p.y * 52, 12),
                        side = std::abs(h.t.y),
                        wet = smooth(.55F, .64F, fbm(p.x * .7F + 3, p.y * .7F, 5, 13));
            V c = mix(light, dark, n) * (.85F + .28F * fine);
            if (runway_)
                c = c * (1 - .32F * smooth(.36F, .1F, side) *
                                 smooth(.35F, .7F, noise(h.t.x * .9F, h.t.y * 26, 14))); // rubber
            l.color = mix(c, c * .6F, wet), l.mirror = .05F + .2F * wet, l.shine = .4F,
            l.shine_size = 40;
        };
    };
    const int runway = s.add(tarmac(rgb(0x5c5a64), rgb(0x47464f), true)),
              taxi = s.add(tarmac(rgb(0x77737a), rgb(0x5f5c66), false));
    const float a0 = find(-7.6F, -4.75F, 0), a1 = find(7.8F, 3.15F, 0), b0 = find(7.6F, -4.75F, 0),
                b1 = find(-7.6F, 3.05F, 0), up = find(jet_u, 2.6F, .07F),
                tip = find(jet_u, 1.55F, .32F), leap = find(jet_u, -2.72F, .52F),
                landed = find(jet_u, -3.42F, .23F), down = find(jet_u, -4.4F, .02F),
                whole = path.length();
    pave(m, road, runway, {.from = a0, .to = a1, .lift = .003F}),
        pave(m, road, runway, {.from = b0, .to = b1, .lift = .001F}),
        pave(m, road, taxi, {.from = a1, .to = b0, .lift = .001F}),
        pave(m, road, taxi, {.from = b1, .to = up, .lift = .001F}),
        pave(m, road, taxi, {.from = down, .to = whole, .lift = .001F});
    if (a0 > .05F) pave(m, road, taxi, {.from = 0, .to = a0, .lift = .001F});
    const int white = s.add(painted_line(rgb(0xf0ece4), .25F)),
              yellow = s.add(painted_line(rgb(0xf0b52c), .15F)),
              steel = s.add(metal(rgb(0xaab0ba), .15F, .25F)),
              dark = s.add(plain(rgb(0x34343c), .15F)), tyre = s.add(plain(rgb(0x202024), .15F)),
              red = s.add(gloss(rgb(0xd03a2c), .04F, .5F)),
              white_ = s.add(gloss(rgb(0xe8e6e0), .05F, .5F)),
              aluminium = s.add([](const Hit &h, Look &l) {
                  l.color = rgb(0xc4c8d0) * (.9F + .12F * noise(h.p.x * 5, h.p.y * 40, 21)),
                  l.mirror = .12F, l.rough = .12F, l.shine = .8F, l.shine_size = 40;
                  if (std::min(to_line(h.t.x, .42F), to_line(h.t.y + .3F, .3F)) < .0045F)
                      l.color = l.color * .6F; // panels
                  const P2 q{fract(h.t.x / .042F) - .5F, fract(h.t.y / .1F) - .5F};
                  if (std::hypot(q.x * .042F, q.y * .1F) < .005F) l.color = l.color * .7F;
                  if (std::abs(std::abs(h.t.y) - .47F) < .014F)
                      l.color = rgb(0xd03a2c); // keep off the edge
              });
    const Paints parts_{aluminium, s.add(gloss(rgb(0xd8dade), .08F, .7F)), dark, tyre, steel};
    // Paint on both runways.
    const auto centre = [&](float a, float b) {
        for (float x = a; x < b; x += .7F)
            stripe(m, road, white, x, std::min(b, x + .4F), 0, .05F, .005F);
    };
    for (const auto &[a, b, one, two] :
         {std::tuple{a0, a1, "06", "24"}, std::tuple{b0, b1, "33", "15"}}) {
        const float cross_ = (a + b) / 2;
        const auto on = [&](float x) { return path.at(x); };
        for (const bool end : {false, true}) {
            const float from = end ? b - .75F : a + .15F;
            for (int i = 0; i < 8; ++i)
                stripe(m, road, white, from, from + .6F, -.63F + .18F * static_cast<float>(i), .1F,
                       .005F);
            const auto p = on(end ? b - 1.25F : a + 1.25F);
            letters(m, place(p.p + V{0, 0, .006F}, p.yaw() + (end ? pi / 2 : -pi / 2)),
                    end ? two : one, .42F, white);
            for (const float x : {2.2F, 2.7F, 3.2F})
                for (const float y : {-1.F, 1.F})
                    for (int i = 0; i < 2; ++i)
                        stripe(m, road, white, end ? b - x - .28F : a + x,
                               end ? b - x : a + x + .28F,
                               y * (.34F + .14F * static_cast<float>(i)), .07F, .005F);
        }
        centre(a + 1.7F, cross_ - 1.9F), centre(cross_ + 1.9F, b - 1.7F);
        for (const float y : {-.76F, .76F})
            stripe(m, road, white, a + .1F, cross_ - 1.75F, y, .035F, .005F),
                stripe(m, road, white, cross_ + 1.75F, b - .1F, y, .035F, .005F);
    }
    for (const auto &[a, b] : {std::pair{a1, b0}, std::pair{b1, up}, std::pair{down, whole}})
        stripe(m, road, yellow, a, b, 0, .035F, .004F);

    // ---- edges: lights on the runways, barriers in the bends
    const int lamp_w = s.add(glowing(V{1.F, .92F, .72F}, 3.F)),
              lamp_b = s.add(glowing(V{.15F, .4F, 1.F}, 3.F)),
              lamp_r = s.add(glowing(V{1.F, .15F, .08F}, 3.F)),
              lamp_g = s.add(glowing(V{.15F, 1.F, .4F}, 3.F)), lip = s.add(concrete(rgb(0xb9b3ae)));
    const int barrier = s.add([](const Hit &h, Look &l) {
        l.color = (fract(h.t.x * 1.1F) < .5F ? rgb(0xd8402c) : rgb(0xeae6de)) *
                  (.86F + .2F * noise(h.p * 30.F, 22));
        if (to_line(h.t.x, .455F) < .008F) l.color = l.color * .4F;
        l.shine = .3F;
    });
    for (const auto &wall : t.walls)
        for (const auto &[kind, line] : split(beside(wall, .04F), [&](P2 p) {
                 float z = 0;
                 for (const auto &q : wall.points)
                     if (std::hypot(q.x - p.x, q.y - p.y) < .13F) {
                         z = q.z;
                         break;
                     }
                 const auto n = path.nearest(p, 3.F, &z);
                 return n.s > up && n.s < down                             ? 2
                        : (n.s > a0 && n.s < a1) || (n.s > b0 && n.s < b1) ? 1
                                                                           : 0;
             })) {
            if (line.points.size() < 2) continue;
            if (kind == 1) {
                sweep(m.use(lip), line,
                      {{-.03F, -.02F}, {-.03F, .035F}, {.03F, .035F}, {.03F, -.02F}}, false);
                every(
                    line, .7F,
                    [&](const Frame &f, int) {
                        m.use(dark).cylinder(f.moved({0, 0, .035F}), .026F, .02F, 10),
                            m.use(lamp_w).lathe(f.moved({0, 0, .055F}),
                                                {{.02F, 0}, {.018F, .02F}, {0, .032F}}, 10);
                        s.lights.push_back(
                            {f.at({0, 0, .16F}), V{1.F, .8F, .5F} * .14F, .8F, .04F});
                    },
                    .3F);
                continue;
            }
            if (kind == 2) {
                every(line, .3F,
                      [&](const Frame &f, int) { m.use(steel).cylinder(f, .009F, .13F, 6); });
                for (const float z : {.075F, .13F}) {
                    Line3 rail = line;
                    for (auto &q : rail.points) q.z += z;
                    m.use(z > .1F ? red : steel)
                        .tube(rail.points, std::vector<float>(rail.points.size(), .009F), 6);
                }
                continue;
            }
            sweep(m.use(barrier), line,
                  {{-.045F, -.02F},
                   {-.045F, .04F},
                   {-.018F, .075F},
                   {-.018F, .12F},
                   {.018F, .12F},
                   {.018F, .075F},
                   {.045F, .04F},
                   {.045F, -.02F}},
                  false);
            every(line, 1.F, [&](const Frame &f, int) {
                m.use(lamp_b).ball(f.moved({0, 0, .135F}), .018F, 8);
                s.lights.push_back({f.at({0, 0, .2F}), V{.15F, .4F, 1.F} * .16F, .8F, .04F});
            });
        }
    for (const float a : {a0 + .05F, b0 + .05F})
        for (int i = 0; i < 9; ++i)
            m.use(lamp_g).ball(place(road.on(a, -.7F + .175F * static_cast<float>(i), .012F)),
                               .014F, 6);
    for (int i = 0; i < 4; ++i) {
        const V p =
            lift(uv(-4.2F + .16F * static_cast<float>(i), -4.55F + .08F * static_cast<float>(i)));
        m.use(dark).box(place(p, uv_yaw), {-.05F, -.05F, 0}, {.05F, .05F, .07F}),
            m.use(i < 2 ? lamp_r : lamp_w).ball(place(p + V{0, 0, .085F}), .025F, 8);
    }

    // ---- the jumbo whose wings are the road
    std::vector<P2> kept;
    {
        const Frame f = place(lift(uv(jet_u - .15F, jet_v)), uv_yaw + pi);
        airliner(w, f, 5.3F, rgb(0x2a58a8), parts_, "", false);
        letters(m, facing(lift(uv(jet_u - 1.45F, jet_v - .3F), .585F), uv_yaw + pi / 2), "JUMBO",
                .13F, s.add(gloss(rgb(0x2a58a8), .05F, .5F))),
            letters(m, facing(lift(uv(jet_u + 1.35F, jet_v - .3F), .585F), uv_yaw + pi / 2),
                    "SKYWAYS", .13F, s.add(gloss(rgb(0x2a58a8), .05F, .5F)));
        pave(m, road, steel, {.from = up, .to = tip, .thick = .05F}),
            pave(m, road, aluminium, {.from = tip, .to = leap, .thick = .07F}),
            pave(m, road, steel, {.from = landed, .to = down, .thick = .05F});
        // Leading and trailing edges beyond the road, wider towards the body.
        for (const float side : {-1.F, 1.F})
            for (float a = tip; a < leap - .01F; a += .1F) {
                const auto wide = [&](float x) {
                    const float v = std::abs(to_uv(flat(path.at(x).p)).y - jet_v) / 2.1F;
                    return side * (.58F + mix(.42F, .1F, std::min(1.F, v)));
                };
                const float b = std::min(leap, a + .1F);
                const std::array<V, 4> top{
                    road.on(a, side * .56F, -.012F), road.on(b, side * .56F, -.012F),
                    road.on(b, wide(b), -.045F), road.on(a, wide(a), -.045F)};
                m.use(aluminium).flat({top[0], top[1], top[2], top[3]}),
                    m.flat({top[3], top[2], top[1], top[0]});
                const V low{0, 0, -.05F};
                m.flat({top[3], top[2], top[2] + low, top[3] + low}),
                    m.flat({top[2], top[3], top[3] + low, top[2] + low});
            }
        for (const float v : {1.15F, .25F, -1.4F, -2.15F}) { // engines hang forward of the wing
            const float z = path.at(find(jet_u, v, .5F)).p.z;
            const Frame g{
                lift(uv(jet_u - .75F, v), z - .2F), lift(uv(0, 1)), {0, 0, 1}, lift(uv(-1, 0))};
            m.use(parts_.engine)
                .lathe(g, {{.08F, -.42F}, {.13F, -.2F}, {.15F, .1F}, {.14F, .2F}, {.115F, .18F}},
                       24),
                m.use(dark).cylinder(g.moved({0, 0, .12F}), .118F, .02F, 20),
                m.use(red).lathe(g.moved({0, 0, .14F}), {{.03F, 0}, {0, .06F}}, 12),
                m.use(aluminium).box(place(lift(uv(jet_u - .6F, v), z - .1F), uv_yaw),
                                     {-.2F, -.02F, -.05F}, {.25F, .02F, .07F});
        }
        for (const float v : {jet_v + .95F, jet_v - .95F}) {
            const Frame g = place(lift(uv(jet_u + .1F, v)), uv_yaw);
            for (const float x : {-.1F, .1F})
                m.use(tyre).rod(g.at({x, -.07F, .07F}), g.at({x, .07F, .07F}), .07F, 14);
            m.use(steel).rod(g.at({0, 0, .07F}), g.at({0, 0, .5F}), .025F, 8);
        }
        for (const float v : {2.25F, 1.75F, -3.55F, -3.9F})
            if (const float z = path.at(find(jet_u, v, .2F)).p.z; z > .08F)
                for (const float x : {-.5F, .5F})
                    m.use(red).box(place(lift(uv(jet_u + x, v)), uv_yaw), {-.03F, -.03F, 0},
                                   {.03F, .03F, z - .03F});
        for (float u = -14.7F; u < -9.4F; u += .5F) kept.push_back(uv(u, jet_v));
        for (float v = -2.8F; v < 2; v += .6F)
            kept.push_back(uv(jet_u - .7F, v)), kept.push_back(uv(jet_u + .6F, v));
    }

    // ---- terminal pier, gates, tower
    const int glass_ = s.add([](const Hit &h, Look &l) {
        const P2 q = to_uv(flat(h.p));
        const float a = fract((q.x + q.y) / .2F), z = fract(h.p.z / .2F);
        l.color = rgb(0x31506a), l.mirror = .3F, l.shine = .8F;
        if (a < .08F || z < .1F) {
            l.color = rgb(0xdedad4), l.mirror = .02F;
            return;
        }
        if (hash(static_cast<int>(std::floor((q.x + q.y) / .2F)),
                 static_cast<int>(std::floor(h.p.z / .2F)), 31) < .6F)
            l.glow = V{1.F, .68F, .32F} * .75F;
    }),
              wall_ = s.add(plain(rgb(0xd8d2cc), .08F));
    {
        const Frame f = place(lift(uv(0, 0)), uv_yaw);
        m.use(glass_).box(f, {-.42F, 1.75F, 0}, {.42F, 4.7F, .5F}),
            m.use(wall_).box(f, {-.5F, 1.68F, .5F}, {.5F, 4.7F, .57F}),
            m.use(glass_).box(f, {-6.F, 4.6F, 0}, {6.F, 5.7F, .72F}),
            m.use(wall_).box(f, {-6.15F, 4.5F, .72F}, {6.15F, 5.8F, .8F});
        for (float u = -5.6F; u < 5.7F; u += 1.12F)
            m.use(wall_).box(f, {u - .4F, 4.7F, .8F}, {u + .4F, 5.6F, .86F});
        letters(m, facing(f.at({-3.F, 4.48F, .82F}), uv_yaw + pi / 2), "SMALLVILLE", .34F, lamp_r),
            letters(m, facing(f.at({3.F, 4.48F, .82F}), uv_yaw + pi / 2), "INTL AIRPORT", .34F,
                    lamp_w);
        for (float v = 1.7F; v < 4.6F; v += .6F) kept.push_back(uv(0, v));
        // The tower stands where both runways are seen.
        const Frame g = f.moved({0, .75F, 0});
        kept.push_back(uv(0, .75F));
        m.use(wall_).lathe(g, {{.3F, 0}, {.3F, .1F}, {.15F, .16F}, {.12F, 1.15F}, {.3F, 1.32F}},
                           20),
            m.use(glass_).lathe(g, {{.3F, 1.32F}, {.37F, 1.56F}}, 14, false),
            m.use(wall_).lathe(g, {{.4F, 1.56F}, {.4F, 1.61F}, {.12F, 1.66F}, {0, 1.66F}}, 20),
            m.use(red).cylinder(g.moved({0, 0, 1.66F}), .018F, .34F, 8),
            m.use(lamp_r).ball(g.moved({0, 0, 2.02F}), .03F, 8),
            m.use(dark).box(g.moved({.12F, 0, 1.7F}).turned(.5F), {-.02F, -.16F, 0},
                            {.02F, .16F, .09F});
        s.lights.push_back({g.at({0, -.6F, 1.5F}), V{1.F, .75F, .4F} * .5F, 1.8F, .1F});
        const std::array<V, 6> liveries{rgb(0xc8322a), rgb(0x2a8a5a), rgb(0xe08a1e),
                                        rgb(0x6a3a9a), rgb(0x1f7a9a), rgb(0xd84a7a)};
        int i = 0;
        for (const float side : {-1.F, 1.F})
            for (const float v : {2.35F, 3.85F}) {
                airliner(w, place(lift(uv(side * 1.75F, v)), uv_yaw + (side < 0 ? 0 : pi)), 2.1F,
                         liveries[static_cast<std::size_t>(i++)], parts_, "");
                m.use(wall_).beam(f.at({side * .42F, v + .3F, .24F}),
                                  f.at({side * 1.F, v + .13F, .22F}), .13F, .13F),
                    m.use(steel).box(f.moved({side * .95F, v + .14F, 0}), {-.03F, -.03F, 0},
                                     {.03F, .03F, .17F});
                for (float u = .9F; u < 2.9F; u += .45F) kept.push_back(uv(side * u, v));
                kept.push_back(uv(side * 1.7F, v + .7F)), kept.push_back(uv(side * 1.7F, v - .6F));
            }
        // At the gates beside the winding road, and on the field in front.
        const auto parked = [&](float u, float v, float yaw, float size, std::size_t c) {
            airliner(w, place(lift(uv(u, v)), yaw), size, liveries[c], parts_, "");
            for (float x = -.45F; x < .5F; x += .15F)
                kept.push_back(uv(u, v) + polar(yaw, x * size));
            for (const float y : {-.35F, .35F})
                kept.push_back(uv(u, v) + left_of(polar(yaw)) * (y * size) -
                               polar(yaw, .1F * size));
        };
        parked(12.4F, -.95F, uv_yaw + pi, 2.F, 4), parked(6.3F, -.9F, uv_yaw + .35F, 1.8F, 5),
            parked(-1.2F, -4.2F, uv_yaw + .5F, 1.7F, 1),
            parked(1.7F, -5.1F, uv_yaw + 2.4F, 1.7F, 2), parked(-5.7F, -.5F, uv_yaw - .4F, 1.8F, 0),
            parked(-2.F, -6.3F, uv_yaw + .2F, 1.6F, 3);
    }
    // One is about to land, its lights on.
    {
        const Frame f{lift(uv(4.7F, -8.4F), 1.25F),
                      lift(uv(.86F, .5F), -.02F),
                      lift(uv(-.5F, .86F)),
                      {0, 0, 1}};
        airliner(w, f, 2.3F, rgb(0xe08a1e), parts_, "");
        for (const float y : {-.05F, .05F}) {
            m.use(lamp_w).ball(place(f.at({.35F, y * 2.3F, .2F})), .035F, 10);
            s.lights.push_back({f.at({1.3F, y * 2, .1F}), V{1.F, .9F, .7F} * .8F, 2.F, .05F});
        }
    }

    // ---- what moves on an airfield
    CarParts parts = car_parts(w, true);
    parts.trim = white_;
    const int cloth = s.add([](const Hit &h, Look &l) {
        l.color = fract(h.p.z * 5 + h.p.x * 3) < .5F ? rgb(0xe06a1c) : rgb(0xf0ece4),
        l.through = V{.2F, .1F, .05F};
    });
    std::vector<int> bags;
    for (const auto c : {0x8a4a2aU, 0x2a5a9aU, 0xc83a3aU, 0x3a3a40U, 0x3a8a5aU, 0xd8a02aU})
        bags.push_back(s.add(gloss(rgb(c), .03F, .4F)));
    const auto clear = [&](P2 p, float need) {
        if (field.gap(p) < need) return false;
        for (const P2 &q : kept)
            if (length(p - q) < need + .32F) return false;
        return true;
    };
    const auto baggage = [&](P2 p, float yaw) { // a tug with three carts
        for (int i = 0; i < 4; ++i) {
            const Frame f = place(lift(p - polar(yaw, .36F * static_cast<float>(i))), yaw);
            for (const float x : {-.09F, .09F})
                for (const float y : {-.075F, .075F})
                    m.use(tyre).rod(f.at({x, y - .01F, .025F}), f.at({x, y + .01F, .025F}), .025F,
                                    8);
            if (!i) {
                m.use(yellow).box(f, {-.14F, -.075F, .03F}, {.14F, .075F, .1F}),
                    m.box(f, {-.14F, -.07F, .1F}, {-.02F, .07F, .16F});
                continue;
            }
            m.use(steel).box(f, {-.14F, -.085F, .04F}, {.14F, .085F, .055F}),
                m.rod(f.at({.14F, 0, .045F}), f.at({.24F, 0, .045F}), .006F, 5);
            for (int j = 0; j < 7; ++j) {
                const float x = r(-.1F, .1F), y = r(-.05F, .05F), z = .055F + (j > 4 ? .06F : 0);
                m.use(bags[static_cast<std::size_t>(r.pick(6))])
                    .box(f, {x - .035F, y - .025F, z}, {x + .035F, y + .025F, z + r(.045F, .07F)});
            }
        }
        for (int i = 0; i < 4; ++i) kept.push_back(p - polar(yaw, .36F * static_cast<float>(i)));
    };
    for (const auto &[u, v, yaw] : {std::tuple{3.1F, 3.05F, .3F}, std::tuple{-3.F, 3.1F, pi - .2F},
                                    std::tuple{-10.F, -2.4F, .15F},
                                    std::tuple{11.6F, .05F, pi - .3F}, std::tuple{.6F, -3.4F, .3F},
                                    std::tuple{-13.6F, -3.3F, 1.F}, std::tuple{10.2F, -4.1F, .1F}})
        if (clear(uv(u, v), .2F)) baggage(uv(u, v), uv_yaw + yaw);
    const Folk people = folk(w);
    scatter(
        r, 9000, {-16, -16}, {16, 16}, .95F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 14.6F && std::abs(q.y) < 8.4F && clear(p, .26F) &&
                   apron(p) > .35F;
        },
        [&](P2 p) {
            const Frame f = place(lift(p), uv_yaw + r(-.4F, .4F) + (r.chance(.5F) ? pi : 0));
            const bool roomy = std::min({field.room(p), field.room(flat(f.at({.35F, 0, 0}))),
                                         field.room(flat(f.at({-.35F, 0, 0})))}) > .34F &&
                               std::min(field.gap(flat(f.at({.35F, 0, 0}))),
                                        field.gap(flat(f.at({-.35F, 0, 0})))) > .2F;
            switch (roomy ? r.pick(7) : 3 + r.pick(2)) {
            case 0: vehicle(m, f, Vehicle::bus, white_, parts, 1.1F); break;
            case 1: vehicle(m, f, Vehicle::truck, red, parts, 1.1F); break;
            case 2: {
                vehicle(m, f, Vehicle::van, yellow, parts);
            } break;
            case 3:
                for (int i = 0; i < 3; ++i) {
                    const Frame g =
                        place(lift(p + polar(static_cast<float>(i) * 2.1F, .1F)), r(0, 6.3F));
                    person(m, g, people, r, i == 0);
                    m.use(lamp_r).ball(place(g.at({0, .07F, .12F})), .012F, 6);
                }
                break;
            case 4:
                for (int i = 0; i < 4; ++i)
                    cone(m, place(lift(p + polar(uv_yaw, .17F * static_cast<float>(i)))), red,
                         white_, .09F);
                break;
            case 5: {
                m.use(steel).box(f, {-.25F, -.09F, .06F}, {.25F, .09F, .09F});
                for (int i = 0; i < 7; ++i)
                    m.use(white_).box(f,
                                      {-.2F + .06F * static_cast<float>(i), -.075F,
                                       .09F + .035F * static_cast<float>(i)},
                                      {-.14F + .06F * static_cast<float>(i), .075F,
                                       .12F + .035F * static_cast<float>(i)});
                for (const float x : {-.17F, .17F})
                    for (const float y : {-.08F, .08F})
                        m.use(tyre).rod(f.at({x, y - .01F, .03F}), f.at({x, y + .01F, .03F}), .03F,
                                        8);
            } break; // stairs
            default:
                m.use(white_).lathe(f, {{.09F, 0}, {.09F, .2F}, {.05F, .24F}, {0, .245F}}, 14),
                    m.use(red).cylinder(f, .1F, .03F, 14);
            }
        });
    // Signs, windsocks and tufts on the grass.
    scatter(
        r, 5000, {-13, -13}, {13, 13}, 1.7F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            return std::abs(q.x) < 13 && std::abs(q.y) < 8 && clear(p, .4F) && apron(p) < -.3F &&
                   field.room(p) > .5F;
        },
        [&](P2 p) {
            const Frame f = place(lift(p), uv_yaw);
            if (r.chance(.35F)) {
                m.use(white_).cylinder(f, .012F, .46F, 8),
                    m.use(cloth).lathe(Frame{f.at({.01F, 0, .43F}), {0, 1, 0}, {0, 0, 1}, f.x},
                                       {{.05F, 0}, {.022F, .26F}}, 12, false);
            } else {
                const std::array<const char *, 5> names{"A1", "B 24", "C", "33 L", "GATE 7"};
                m.use(dark).box(f, {-.2F, -.03F, .03F}, {.2F, .03F, .19F}),
                    m.use(yellow).box(f, {-.18F, -.032F, .045F}, {.18F, -.029F, .175F}),
                    letters(m, facing(f.at({0, -.034F, .07F}), uv_yaw + pi / 2),
                            names[static_cast<std::size_t>(r.pick(5))], .08F, dark),
                    m.box(f, {-.15F, -.01F, 0}, {-.13F, .01F, .04F}),
                    m.box(f, {.13F, -.01F, 0}, {.15F, .01F, .04F});
            }
        });
    s.air = [](V p, V c) {
        return mix(c, V{.86F, .56F, .5F}, .32F * smooth(3.F, 9.F, to_uv(flat(p)).y));
    };
    start_gantry(w, {.post = steel, .board = yellow, .checks = checker(w), .lamp = dark});
    start_marks(w, white, checker(w));
    paint_records(w);
}

const Register add{
    {24, "approach", "Final Approach", "Airport at sunset",
     "Two broad runways that cross on the ground, a dance between the gates, and a climb over the "
     "wings of a parked jumbo.",
     2, "very wide and fast straights, a level crossing with yourself, a jump off a wing", layout,
     dress}};

} // namespace
} // namespace studio
