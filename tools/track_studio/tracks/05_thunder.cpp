#include "../catalogue.hpp"
#include "../props.hpp"

namespace studio {
namespace {

// Supercross under floodlights. Four lanes of clay fold into an arena; the
// last one ramps up and leaps across the second. A tabletop, a row of whoops
// and three rollers keep the cars in the air.
constexpr float front = -5.2F, low = -3.15F, middle = -.45F, top = 3.35F, leap_u = 2.7F;
constexpr float lip = -.07F, land_ = -.92F; // the gap above the middle lane

void layout(Work &w) {
    Track &t = w.track;
    t.theme = 2, t.extent = 13, t.laps = 2;
    std::vector<Knot> k;
    const auto add = [&](float u, float v, float z = 0, float wide = 1.2F) {
        k.push_back(at_uv(u, v, z, wide));
    };
    const auto run = [&](float u0, float u1, float v, const std::function<float(float)> &z) {
        const int n = static_cast<int>(std::abs(u1 - u0) / .2F);
        for (int i = 0; i <= n; ++i) {
            const float u = mix(u0, u1, static_cast<float>(i) / static_cast<float>(n));
            add(u, v, z(u),
                v == middle ? mix(.96F, 1.2F, smooth(.7F, 1.5F, std::abs(u - leap_u))) : 1.2F);
        }
    };
    const auto turn = [&](float u, float v, float radius, float from, float to, float z0 = 0,
                          float z1 = 0) {
        const int n = static_cast<int>(std::abs(to - from) * radius * pi / 180 / .3F);
        for (int i = 1; i < n; ++i) {
            const float x = static_cast<float>(i) / static_cast<float>(n),
                        a = mix(from, to, x) * pi / 180;
            add(u + radius * std::cos(a), v + radius * std::sin(a), mix(z0, z1, x), 1.3F);
        }
    };
    const auto table = [](float u) { return .34F * smooth(-1.9F, -.5F, u) * smooth(2.4F, .9F, u); };
    const auto whoops = [](float u) {
        return u < .7F && u > -4.5F ? .055F * (1 - std::cos((u - .7F) / 1.04F * 2 * pi)) : 0.F;
    };
    const auto rollers = [](float u) {
        return u > -4.2F && u < .3F ? .1F * (1 - std::cos((u + 4.2F) / 1.5F * 2 * pi)) : 0.F;
    };
    const float right = (middle - front) / 2, left = (top - middle) / 2;
    run(-6.6F, 5.4F, front, table);
    turn(5.4F, front + right, right, -90, 90);
    run(5.4F, -5.6F, middle, whoops);
    turn(-5.6F, middle + left, left, 270, 90);
    run(-5.6F, 1.35F, top, rollers);
    turn(1.35F, top - 1.35F, 1.35F, 90, 0, 0, .12F);
    for (const auto &[v, z] : {std::pair{1.9F, .12F},
                               {1.45F, .28F},
                               {1.F, .46F},
                               {.55F, .6F},
                               {lip, .68F},
                               {land_, .25F},
                               {-1.4F, .15F},
                               {-1.95F, .04F}})
        add(leap_u, v, z);
    turn(leap_u - 1.2F, low + 1.2F, 1.2F, 0, -90, .08F, 0);
    run(leap_u - 1.2F, -6.6F, low, [](float) { return 0.F; });
    turn(-6.6F, (low + front) / 2, (low - front) / 2, 90, 270);
    auto &road = t.road("clay", Path::smooth(k, true, .3F));
    const auto at = [&](float u, float v) { return road.path.where(uv(u, v)); };
    road.gap.set(at(leap_u, lip), at(leap_u, land_), 1);
    road.level.set(at(leap_u, 1.6F), at(leap_u, -1.75F), 1);
    t.start = at(-4.4F, front);
    t.checkpoints = {at(4.8F, front), at(4.6F, middle), at(-5.F, middle), at(-5.F, top),
                     at(1.2F, top),   at(0, low),       at(-6.F, low)};
    w.margin_y = 420;
    t.fall = [](P2) { return -.25F; };
}

void dress(Work &w) {
    Scene &s = w.scene;
    Track &t = w.track;
    Mesh &m = w.mesh();
    Random &r = w.random;
    const Road &road = t.route();
    const Path &path = road.path;
    const auto at = [&](float u, float v) { return path.where(uv(u, v)); };
    sun(s, 24, 52, {1.25F, 1.3F, 1.5F}, rgb(0x2c3a66), rgb(0x4a4250), .05F);
    s.saturation = 1.08F, s.bloom = .35F, s.bloom_from = .95F;
    constexpr float west = -9.1F, east = 9.6F, back = 4.35F, fore = -6.1F; // the arena floor
    const float ramp_from = at(leap_u, 1.85F), lip_at = at(leap_u, lip),
                land_at = at(leap_u, land_), ramp_to = at(leap_u, -1.8F);
    Land ground(
        t,
        [&](P2 p) {
            const P2 q = to_uv(p);
            const float n = fbm(p.x * .8F, p.y * .8F, 4, 3);
            float z = -.03F + .3F * smooth(.5F, .8F, n) + .05F * fbm(p.x * 4, p.y * 4, 3, 4);
            const float edge = std::min({q.x - west, east - q.x, back - q.y, q.y - fore});
            return mix(-.02F, z, smooth(.05F, .5F, edge));
        },
        .03F, .22F);
    ground.skip("clay", ramp_from + .25F, ramp_to - .1F);

    // ---- clay
    const auto earth = [](V light, V dark, float ruts) {
        return [=](const Hit &h, Look &l) {
            const P2 p = flat(h.p);
            const float n = fbm(p.x * 1.3F, p.y * 1.3F, 5, 5), fine = fbm(p.x * 20, p.y * 20, 4, 6),
                        clod = cells(p.x * 15, p.y * 15, 7).near;
            V c = mix(light, dark, n) * (.62F + .5F * fine) * (.8F + .25F * smooth(.1F, .5F, clod));
            const float wet_ = smooth(.56F, .66F, fbm(p.x * .9F + 5, p.y * .9F, 4, 8));
            c = c * (1 - .28F * wet_), l.shine = .15F + .5F * wet_, l.shine_size = 20;
            if (ruts > 0) {
                float deep = 0;
                for (int i = 0; i < 6; ++i) {
                    const float way = -.36F + .145F * static_cast<float>(i) +
                                      .05F * std::sin(h.t.x * (.7F + .2F * static_cast<float>(i)) +
                                                      static_cast<float>(i) * 2.3F);
                    deep = std::max(
                        deep, smooth(.03F, .008F, std::abs(h.t.y - way)) *
                                  (.35F + .65F * noise(h.t.x * .9F, static_cast<float>(i) * 7, 9)));
                }
                c = c * (1 - .42F * ruts * deep) *
                    (1 - .1F * std::sin(h.t.x * 2 * pi / .055F) * deep);
                const float edge = h.t.z / 2 - std::abs(h.t.y);
                if (edge < .055F && edge > .02F && noise(h.p * 24.F, 10) > .25F)
                    c = rgb(0xe8e4da) * (.75F + .3F * fine); // lime
            }
            l.color = c;
            bump(l, h.p, .016F, .05F, [](V q) { return fbm(q.x * 9, q.y * 9, 3, 11); });
        };
    };
    const int clay = s.add(earth(rgb(0xc07a48), rgb(0x8f5230), 1.F)),
              loose = s.add(earth(rgb(0xa8673c), rgb(0x6f4128), 0.F));
    ground.lay(m, loose, {-17, -17}, {17, 17}, .05F, [&](P2 p) {
        const P2 q = to_uv(p);
        return q.x > west - .1F && q.x < east + .1F && q.y > fore - .1F && q.y < back + .1F;
    });
    pave(m, road, clay, {.from = 0, .to = ramp_from + .3F}),
        pave(m, road, clay, {.from = ramp_to - .15F});
    // The leap is built from steel and plywood.
    const int ply = s.add([](const Hit &h, Look &l) {
        const float fine = noise(h.t.x * 5, h.t.y * 70, 12), n = fbm(h.p * 3.F, 4, 13);
        l.color = mix(rgb(0xc89a5c), rgb(0xa87a44), fine) * (.75F + .35F * n);
        if (std::min(to_line(h.t.x, .55F), to_line(h.t.y, .6F)) < .007F) l.color = l.color * .4F;
        l.color = mix(l.color, rgb(0x8a5230),
                      .55F * smooth(.45F, .65F, fbm(h.p.x * 3, h.p.y * 3, 4, 14)));
        const float edge = h.t.z / 2 - std::abs(h.t.y);
        if (edge < .07F)
            l.color = fract((h.t.x + h.t.y) / .16F) < .5F ? rgb(0xf0b81e) : rgb(0x1a1a1c);
    });
    const int steel = s.add(metal(rgb(0x8a929c), .15F, .3F)),
              black = s.add(plain(rgb(0x15161a), .15F)), white = s.add(plain(rgb(0xeeeae0), .06F)),
              red = s.add(gloss(rgb(0xd02a22), .04F, .5F)),
              yellow = s.add(gloss(rgb(0xf2b81e), .04F, .5F)),
              blue = s.add(gloss(rgb(0x2a5ad0), .04F, .5F));
    pave(m, road, ply, {.from = ramp_from + .2F, .to = lip_at, .lift = .004F, .thick = .05F}),
        pave(m, road, ply, {.from = land_at, .to = ramp_to, .lift = .004F, .thick = .05F});
    for (const auto &[a0, a1] :
         {std::pair{ramp_from + .3F, lip_at - .04F}, {land_at + .04F, ramp_to - .1F}})
        for (const float side : {-1.F, 1.F}) {
            V last{};
            bool first = true;
            for (float a = a0; a <= a1 + .01F; a += (a1 - a0) / 6) {
                const V top_ = road.on(a, side * .56F, -.05F), foot = lift(flat(top_), -.02F);
                if (top_.z > .06F) {
                    m.use(steel).rod(foot, top_, .018F, 7);
                    if (!first) {
                        m.rod(last, top_, .014F, 6), m.rod(lift(flat(last), -.02F), top_, .01F, 5),
                            m.rod(lift(flat(last), .02F), foot + V{0, 0, .04F}, .012F, 5);
                    }
                }
                last = top_, first = false;
            }
        }

    // ---- barriers: foam blocks with the sponsors' names
    const std::array<std::pair<std::string, int>, 6> names{
        {{"VOLT", 0}, {"MUD KING", 1}, {"BIG AIR", 2}, {"TORQUE", 0}, {"THUNDER", 1}, {"GRIT", 2}}};
    const std::array<int, 3> foam{red, yellow, blue};
    const auto lifted = [&](P2 p) {
        const float a = path.nearest(p).s;
        return a > ramp_from - .1F && a < ramp_to + .1F ? 1 : 0;
    };
    int number = 0;
    for (const auto &wall : t.walls)
        for (const auto &[kind, part] : split(beside(wall, .06F), [&](P2 p) {
                 return lifted(p) ? 1 : near_side(road, wall, p) ? 2 : 0;
             })) {
            if (part.points.size() < 2) continue;
            if (kind == 1) { // pipes beside the ramp
                for (const float up : {.07F, .13F}) {
                    Line3 pipe = part;
                    for (V &p : pipe.points) p.z += up;
                    m.use(yellow).tube(pipe.points, std::vector<float>(pipe.points.size(), .012F),
                                       7);
                }
                every(part, .3F, [&](const Frame &f, int) {
                    m.use(steel).rod(f.at({0, 0, -.03F}), f.at({0, 0, .14F}), .011F, 6);
                });
                continue;
            }
            // Low between road and viewer, or they would hide a car.
            const float tall = kind == 2 ? .08F : .135F;
            line_up(
                part, .78F, .05F,
                [&](const Frame &f, float l) {
                    const auto &[name, color] =
                        names[static_cast<std::size_t>(number) % names.size()];
                    m.use(foam[static_cast<std::size_t>(color)])
                        .block(f, {l * .97F, .085F, tall}, .02F);
                    const bool face = dot(f.y, lift(uv(0, 1), 0)) > 0;
                    const Frame g = face ? f.moved({0, -.045F, tall * .26F})
                                         : f.moved({0, .045F, tall * .26F}).turned(pi);
                    if (std::abs(dot(f.y, lift(uv(0, 1), 0))) > .6F)
                        letters(m, facing(g.o, std::atan2(g.x.y, g.x.x) + pi / 2), name,
                                tall * .555F, color == 1 ? black : white, .5F, .004F);
                    ++number;
                },
                .16F,
                [&](const Frame &f, int i) {
                    m.use(i % 2 ? white : red).block(f, {.155F, .085F, tall}, .02F);
                });
        }

    // ---- stands full of people
    const int concrete_ = s.add([](const Hit &h, Look &l) {
        l.color = rgb(0x5a5e68) * (.75F + .3F * fbm(h.p * 5.F, 4, 15));
    }),
              seat = s.add(plain(rgb(0x2a3a5a), .2F)),
              glow = s.add(glowing({1.F, .96F, .85F}, 3.2F)),
              board = s.add(plain(rgb(0x181a22), .1F));
    const Folk crowd = folk(w);
    const auto stand =
        [&](P2 from, P2 to, float yaw, int rows,
            float base) { // the first row runs from `from` to `to`; rows climb along `yaw`
            const P2 out = polar(yaw), way = unit(to - from);
            const float l = length(to - from);
            constexpr float deep = .23F, step = .115F;
            for (int i = 0; i < rows; ++i) {
                const float z = base + step * static_cast<float>(i);
                const Frame f =
                    place(lift(from + out * (deep * (static_cast<float>(i) + .5F)) + way * (l / 2),
                               -.05F),
                          std::atan2(way.y, way.x));
                m.use(i % 2 ? concrete_ : seat).box(f, {l, deep, z + .05F});
                for (float x = .08F; x < l - .05F; x += .105F) {
                    if (std::abs(fract(x / 3.2F) - .5F) > .46F || r.chance(.07F))
                        continue; // aisles
                    const P2 p = from + way * (x + r(-.02F, .02F)) +
                                 out * (deep * (static_cast<float>(i) + .45F));
                    person(m, place(lift(p, z), yaw + pi + r(-.4F, .4F)), crowd, r, r.chance(.4F),
                           r(.78F, .9F));
                }
            }
        };
    const float away = uv_yaw + pi / 2;
    // Boards at the foot of the stands, with bulbs that spell the name of the place.
    const auto wall_ = [&](P2 a, P2 b, float h) {
        const P2 way = b - a;
        m.use(board).box(place(lift((a + b) * .5F, -.05F), std::atan2(way.y, way.x)),
                         {length(way), .05F, h + .05F});
    };
    wall_(uv(west - .05F, back), uv(east + .05F, back), .24F),
        wall_(uv(west, fore), uv(west, back), .2F), wall_(uv(east, fore), uv(east, back), .2F),
        wall_(uv(west, fore), uv(east, fore), .05F);
    for (float u = west + 1.2F; u < east; u += 2.3F) {
        const auto &[name, color] = names[static_cast<std::size_t>(number++) % names.size()];
        letters(m, facing(lift(uv(u, back - .03F), .05F), uv_yaw + pi / 2), name, .12F,
                color == 1   ? yellow
                : color == 0 ? red
                             : white,
                .5F, .006F);
    }
    stand(uv(west, back + .05F), uv(east, back + .05F), away, 16, .2F);
    stand(uv(west - .05F, back), uv(west - .05F, fore - 1.2F), uv_yaw + pi, 13, .16F),
        stand(uv(east + .05F, back), uv(east + .05F, fore - 1.2F), uv_yaw, 13, .16F);
    for (int i = 0; i < 9;
         ++i) { // the near stand lies below the view, one row in front of the next
        const float v = fore - .16F - .23F * static_cast<float>(i),
                    z = std::min(-.04F, .05F - .03F * static_cast<float>(i));
        m.use(i % 2 ? concrete_ : seat)
            .box(place(lift(uv((west + east) / 2, v), z - .1F), uv_yaw),
                 {east - west + .4F, .23F, .1F});
        for (float u = west; u < east; u += .105F)
            if (std::abs(fract(u / 3.2F) - .5F) < .46F && !r.chance(.08F))
                person(m, place(lift(uv(u + r(-.02F, .02F), v), z), away + r(-.4F, .4F)), crowd, r,
                       r.chance(.35F), r(.8F, .92F));
    }
    // Flashes in the crowd and flags above it.
    for (int i = 0; i < 90; ++i) {
        const float u = r(west, east), row = r(0, 14);
        m.use(glow).ball(place(lift(uv(u, back + .1F + .23F * row), .2F + .115F * row + .24F)),
                         .014F, 6);
    }

    // ---- light
    const auto beam = [&](P2 foot, float h, P2 to, V color, float strength) {
        const V top_ = lift(foot, h);
        m.use(steel).rod(lift(foot, -.05F), top_, .03F, 8);
        const float yaw = std::atan2(to.y - foot.y, to.x - foot.x);
        const Frame f = place(top_, yaw).pitched(.5F);
        m.use(black).box(f, {.06F, .62F, .34F});
        for (int a = 0; a < 5; ++a)
            for (int b = 0; b < 3; ++b)
                m.use(glow).box(f.moved({.035F, -.24F + .12F * static_cast<float>(a),
                                         .05F + .1F * static_cast<float>(b)}),
                                {.012F, .09F, .075F});
        s.lights.push_back(
            {lift(foot + unit(to - foot) * .5F, h + .1F), color * strength, 7.5F, .25F});
    };
    for (const auto &[u, v, tu, tv] : {std::tuple{-9.4F, 4.6F, -5.F, 1.F},
                                       {9.9F, 4.6F, 5.F, 1.F},
                                       {-9.5F, -6.4F, -5.F, -3.F},
                                       {9.9F, -6.4F, 6.F, -3.F}})
        beam(uv(u, v), v > 0 ? 1.75F : .55F, uv(tu, tv), {1.F, .95F, .84F}, 2.3F);
    for (const auto &[u, v, k] : {std::tuple{-3.5F, 1.4F, 1.5F},
                                  {5.4F, -2.8F, 1.5F},
                                  {-3.F, -4.2F, 1.1F},
                                  {6.4F, 2.2F, 1.4F},
                                  {1.F, -1.9F, 1.F}})
        s.lights.push_back({lift(uv(u, v), 2.6F), V{1.F, .93F, .8F} * k, 6.F, .4F});

    // ---- inside the arena
    const CarParts parts = car_parts(w);
    const int purple = s.add(gloss(rgb(0x6a2ac8), .1F, .9F)),
              green = s.add(gloss(rgb(0x4ac82a), .1F, .9F)),
              junk = s.add([](const Hit &h, Look &l) {
                  l.color =
                      mix(rgb(0x8a8f94), rgb(0x8a4a2a), smooth(.4F, .6F, fbm(h.p * 9.F, 4, 16))) *
                      (.7F + .3F * noise(h.p * 30.F, 17));
              });
    const auto monster = [&](P2 p, float z, float yaw, int body) {
        const Frame f = place(lift(p, z), yaw);
        for (const float x : {-.27F, .27F})
            for (const float y : {-.24F, .24F}) {
                m.use(black).torus(Frame{f.at({x, y, .19F}), f.x, f.z, f.y * -1.F}, .125F, .068F,
                                   26, 10);
                m.use(yellow).cylinder(Frame{f.at({x, y + (y > 0 ? .06F : -.06F), .19F}), f.x, f.z,
                                             f.y * (y > 0 ? -1.F : 1.F)},
                                       .065F, .02F, 14);
                for (int i = 0; i < 16; ++i) {
                    const P2 d = polar(static_cast<float>(i) * pi / 8, .19F);
                    m.use(black).box(Frame{f.at({x + d.x, y, .19F + d.y}),
                                           unit(f.x * d.x + f.z * d.y), f.y,
                                           unit(cross(unit(f.x * d.x + f.z * d.y), f.y))},
                                     {.022F, .12F, .03F});
                }
            }
        for (const float y : {-.1F, .1F})
            m.use(steel).rod(f.at({-.27F, y, .2F}), f.at({.27F, y, .2F}), .018F, 6),
                m.rod(f.at({-.2F, y, .2F}), f.at({-.1F, y, .34F}), .012F, 6),
                m.rod(f.at({.2F, y, .2F}), f.at({.1F, y, .34F}), .012F, 6);
        vehicle(m, f.moved({0, 0, .28F}), Vehicle::pickup, body, parts, 1.35F);
        for (const float y : {-.09F, .09F})
            m.use(steel).rod(f.at({-.1F, y, .5F}), f.at({-.1F, y, .72F}), .012F, 6);
    };
    // Two monster trucks and their victims, on the spare ground at the right.
    for (int i = 0; i < 6; ++i) {
        const Frame f =
            place(lift(uv(4.35F + .33F * static_cast<float>(i), 1.35F + r(-.05F, .05F)),
                       ground.at(uv(4.35F + .33F * static_cast<float>(i), 1.35F)) - .02F),
                  away + r(-.08F, .08F));
        vehicle(m, Frame{f.o, f.x, f.y, f.z * r(.5F, .75F)}, Vehicle::saloon,
                i % 3   ? junk
                : i % 2 ? blue
                        : white,
                parts, .85F);
    }
    monster(uv(5.1F, 1.35F), .12F, uv_yaw + .12F, purple),
        monster(uv(7.5F, 1.9F), ground.at(uv(7.5F, 1.9F)), uv_yaw + 2.6F, green);
    // A gate of fire on both sides of the leap, and at the tabletop.
    const int fire = s.add([](const Hit &h, Look &l) {
        const float up = h.t.y;
        l.color = {0, 0, 0}, l.glow = mix(V{1.F, .75F, .25F}, V{1.F, .22F, .03F},
                                          up + .3F * (noise(h.p * 12.F, 18) - .5F)) *
                                      mix(3.4F, 1.F, up);
    });
    const auto flame = [&](V foot, float h) {
        m.use(black).cylinder(place(foot), .06F, .08F, 14);
        for (int i = 0; i < 5; ++i) {
            const float a = static_cast<float>(i) * 1.3F, k = i == 0 ? 1.F : r(.5F, .8F);
            const Frame f = place(foot + lift(polar(a, i ? .035F : 0.F), .08F), a);
            std::vector<std::vector<std::uint32_t>> rings;
            for (int j = 0; j <= 9; ++j) {
                const float x = static_cast<float>(j) / 9,
                            size = .055F * k *
                                   (std::sin(std::min(1.F, x * 1.6F + .25F) * pi * .5F) -
                                    x * x * .98F);
                rings.emplace_back();
                for (int q = 0; q < 10; ++q) {
                    const P2 d = polar(static_cast<float>(q) * 2 * pi / 10);
                    rings.back().push_back(m.use(fire).vertex(
                        f.at({d.x * size + .03F * std::sin(x * 6 + a), d.y * size, x * h * k}),
                        unit(f.x * d.x + f.y * d.y), {0, x, 0}));
                }
            }
            for (std::size_t j = 1; j < rings.size(); ++j)
                for (std::size_t q = 0; q < 10; ++q)
                    m.quad(rings[j - 1][q], rings[j - 1][(q + 1) % 10], rings[j][(q + 1) % 10],
                           rings[j][q]);
        }
        s.lights.push_back({foot + V{0, 0, h * .6F}, V{1.F, .45F, .12F} * 1.1F, 2.6F, .08F});
    };
    for (const float side : {-.95F, .95F})
        flame(lift(uv(leap_u + side, .35F), ground.at(uv(leap_u + side, .35F))), .55F);
    flame(lift(uv(-.55F, -4.25F), ground.at(uv(-.55F, -4.25F))), .3F),
        flame(lift(uv(1.35F, -4.25F), ground.at(uv(1.35F, -4.25F))), .3F);
    // The big screen, tyres, bales, tents and crews.
    {
        const Frame f = place(lift(uv(5.9F, 3.55F), ground.at(uv(5.9F, 3.55F)) - .03F), uv_yaw);
        const int screen = s.add([](const Hit &h, Look &l) {
            const float x = h.t.x, y = h.t.y;
            V c = mix(rgb(0x3a0a5a), rgb(0xf0601a), smooth(0, 1.1F, y + .25F * std::sin(x * 2.4F)));
            const float ray = fract(std::atan2(y - .1F, x) / (2 * pi) * 18);
            if (ray < .5F) c = c * 1.35F;
            float bolt = 9;
            const std::array<P2, 6> z{
                {{.25F, 1.1F}, {-.12F, .62F}, {.1F, .6F}, {-.2F, .08F}, {.34F, .74F}, {.1F, .76F}}};
            for (std::size_t i = 0; i < z.size(); ++i) {
                const P2 a = z[i], b = z[(i + 1) % z.size()], p = P2{x, y} - a, way = b - a;
                bolt = std::min(bolt, length(p - way * clamp01(dot(p, way) / dot(way, way))));
            }
            if (bolt < .035F) c = rgb(0xfff2a0) * 1.6F;
            const float dots = .6F + .4F * smooth(.008F, .003F,
                                                  std::hypot(fract(x / .02F) * .02F - .01F,
                                                             fract(y / .02F) * .02F - .01F));
            l.color = {0, 0, 0}, l.glow = c * 1.15F * dots;
        });
        for (const float x : {-1.35F, 1.35F})
            for (const float y : {0.F, .22F})
                m.use(steel).rod(f.at({x, y, 0}), f.at({x, y, 1.75F}), .025F, 7);
        m.use(black).box(f.moved({0, .05F, .45F}), {2.6F, .1F, 1.28F});
        m.use(screen).flat(
            std::array{f.at({-1.22F, -.004F, .52F}), f.at({1.22F, -.004F, .52F}),
                       f.at({1.22F, -.004F, 1.68F}), f.at({-1.22F, -.004F, 1.68F})},
            std::array{V{-1.22F, 0, 0}, V{1.22F, 0, 0}, V{1.22F, 1.16F, 0}, V{-1.22F, 1.16F, 0}});
        letters(m, facing(f.at({0, -.03F, .16F}), uv_yaw + pi / 2), "THUNDER DOME", .24F,
                s.add(glowing({1.F, .72F, .16F}, 1.8F)), .5F, .02F);
        for (const float x : {-1.75F, 1.75F})
            for (int i = 0; i < 4; ++i)
                m.use(black).block(f.moved({x, 0, .3F * static_cast<float>(i)}), {.36F, .3F, .28F},
                                   .02F),
                    m.use(concrete_).lathe(
                        Frame{f.at({x, -.152F, .14F + .3F * static_cast<float>(i)}), f.x, f.z,
                              f.y * -1.F},
                        {{.1F, 0}, {.03F, -.03F}, {0, -.03F}}, 18);
        s.lights.push_back({f.at({0, -.8F, 1.F}), V{.9F, .35F, .3F} * 1.F, 3.6F, .4F});
    }
    std::vector<std::pair<P2, float>> kept{
        {uv(5.9F, 3.55F), 1.9F}, {uv(5.1F, 1.35F), 1.2F}, {uv(7.5F, 1.9F), .7F}};
    const auto free_at = [&](P2 p, float need) {
        const P2 q = to_uv(p);
        if (q.x < west + need || q.x > east - need || q.y < fore + need || q.y > back - need - .05F)
            return false;
        for (const auto &[c, size] : kept)
            if (length(p - c) < need + size) return false;
        return ground.gap(p) > need + .12F;
    };
    scatter(
        r, 6000, {-12, -12}, {12, 12}, .55F,
        [&](P2 p) { return free_at(p, .2F) && ground.room(p) > .16F; },
        [&](P2 p) {
            const Frame f = place(lift(p, ground.at(p) - .01F), r(0, 6.3F));
            kept.push_back({p, .2F});
            switch (r.pick(4)) {
            case 0:
                for (int i = 0; i < 1 + r.pick(2); ++i)
                    m.use(i ? white : black)
                        .torus(f.moved({0, 0, .045F + .085F * static_cast<float>(i)}), .1F, .045F,
                               20, 8);
                break;
            case 1: hay_bale(m, f, s.add(plain(rgb(0xd8b04a), .25F, 30))); break;
            case 2:
                person(m, f, crowd, r, r.chance(.3F)),
                    person(m, f.moved({.16F, .05F, 0}).turned(2), crowd, r);
                break;
            default:
                cone(m, f, red, white, .13F), cone(m, f.moved({.17F, .02F, 0}), red, white, .13F);
            }
        });
    for (const auto &[u, v, color] : {std::tuple{-3.6F, 1.5F, red},
                                      {-1.2F, 1.55F, yellow},
                                      {5.3F, -2.9F, blue},
                                      {7.1F, -2.7F, red}}) { // tents
        const Frame f = place(lift(uv(u, v), ground.at(uv(u, v)) - .02F), uv_yaw + .1F);
        for (const float x : {-.42F, .42F})
            for (const float y : {-.3F, .3F})
                m.use(steel).rod(f.at({x, y, 0}), f.at({x, y, .4F}), .012F, 6);
        for (int k = 0; k < 4; ++k) {
            const auto c = [&](int j) {
                return f.at({(j == 0 || j == 3 ? -.48F : .48F), (j < 2 ? -.36F : .36F), .38F});
            };
            m.use(color).flat({c(k), c((k + 1) % 4), f.at({0, 0, .58F})}),
                m.flat(
                    {c(k) - V{0, 0, .06F}, c((k + 1) % 4) - V{0, 0, .06F}, c((k + 1) % 4), c(k)});
        }
        person(m, f.moved({-.15F, 0, 0}), crowd, r),
            person(m, f.moved({.2F, .05F, 0}).turned(1), crowd, r),
            m.use(black).box(f.moved({0, .15F, 0}), {.5F, .14F, .14F});
    }
    for (const auto &[u, v] : {std::pair{-7.9F, -.6F}, {8.6F, -.2F}, {8.6F, -5.6F}, {-8.5F, 3.8F}})
        flag(m, place(lift(uv(u, v), ground.at(uv(u, v))), uv_yaw), steel,
             r.chance(.5F) ? red : yellow, .5F, {.26F, .15F});
    s.air = [](V p, V c) {
        const P2 q = to_uv(flat(p));
        return mix(c, V{.42F, .36F, .36F},
                   .16F * smooth(.45F, .8F, fbm(q.x * .4F, q.y * .5F + p.z, 4, 19)));
    }; // dust in the light
    start_gantry(w, {.post = steel, .board = red, .checks = checker(w), .lamp = black});
    start_marks(w, white, checker(w));
    paint_records(w);
}

const Register add{{5, "thunder", "Thunder Dome", "Supercross under floodlights",
                    "Clay, noise and big air. A tabletop, whoops and rollers fold into one arena, "
                    "and the last ramp throws you across the lane you have just left.",
                    3, "wide berms, a row of whoops, a leap over your own lane, two laps", layout,
                    dress}};

} // namespace
} // namespace studio
