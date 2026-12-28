#include "circuits.hpp"
#include "props.hpp"

#include <array>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace studio::classic {
namespace {
struct Setting {
    int soil, shade, stone, accent, leaf;
};
constexpr Setting palette[]{{0x608533, 0x234628, 0xb69c78, 0xc03422, 0x608431},
                            {0xad7047, 0x793521, 0xa74a2b, 0x14818a, 0x749048},
                            {0x688451, 0x354e4b, 0x78838a, 0xdf5923, 0x286043},
                            {0x668236, 0x294522, 0x908676, 0xd32926, 0x255434},
                            {0xb88054, 0x854030, 0x8b4936, 0xe79929, 0x939947}};

// Slot coordinates mark the nose. Reserve more than the measured maximum
// collision extents across all eight models, including room for the bodywork.
void check_grid(const Track &t, int number) {
    const auto &road = t.route();
    const auto &path = road.path;
    const float direction = number == 3 ? -1.F : 1.F;
    const auto &gate = t.lines.front();
    const auto forward = to_uv(unit(left_of(flat(gate.b - gate.a))));
    const bool diagonal = number == 1 || number == 2 || number == 5;
    if (gate.kind != 2 || direction * forward.x <= 0 ||
        (diagonal ? forward.y <= 0 : std::abs(forward.y) > .10F) ||
        dot(forward, to_uv(path.at(t.start).way)) < .999F)
        throw std::runtime_error("reversed timing gate");
    std::vector<std::array<P2, 4>> cars;
    for (int i = 0; i < places; ++i) {
        const auto [s, side] = grid(t, i);
        const auto at = path.at(s);
        const auto p = seated(t, {s, side});
        if (i == 0 && (length(p - t.grid[1]) > .01F || std::abs(at.yaw() - t.grid_yaw[1]) > .01F))
            throw std::runtime_error("solo slot is not pole");
        if (direction * to_uv(at.way).x <= 0 || (diagonal && to_uv(at.way).y <= 0))
            throw std::runtime_error("reversed grid");
        std::array<P2, 4> box;
        std::size_t index = 0;
        for (float x : {-.385F, .085F})
            for (float y : {-.13F, .13F}) {
                const auto q = flat(p) + at.way * x + at.left() * y;
                box[index++] = q;
                const auto floors = t.floors(q);
                if (floors.empty() || path.nearest(q).distance > at.width / 2 - .05F)
                    throw std::runtime_error("grid exceeds pavement");
                for (const auto &floor : floors)
                    if (std::abs(floor.z - p.z) > .05F)
                        throw std::runtime_error("grid crosses a deck");
            }
        for (const auto &other : cars) {
            bool separated = false;
            for (auto axis :
                 {at.way, at.left(), unit(other[1] - other[0]), unit(other[2] - other[0])}) {
                float lo = 1e6F, hi = -1e6F;
                for (auto q : box)
                    for (auto v : other) {
                        const float delta = dot(q - v, axis);
                        lo = std::min(lo, delta);
                        hi = std::max(hi, delta);
                    }
                separated |= lo > .02F || hi < -.02F;
            }
            if (!separated)
                throw std::runtime_error("grid overlaps");
        }
        cars.push_back(box);
    }
}

// Simple enamel panels with a chequer and a wing motif, painted along
// the rail so that the pattern wraps the turns without extending onto the road.
Paint race_panels(V accent) {
    return [=](const Hit &h, Look &l) {
        const float u = h.t.x / .61F, x = fract(u), y = h.t.y / .096F;
        const int panel = static_cast<int>(std::floor(u)) % 3;
        const V light = rgb(0xeee3c2), dark = rgb(0x1e3049);
        if (x < .018F || y < .06F || y > .94F) {
            l.color = dark;
            return;
        }
        if (panel == 0) {
            const float at = x - .045F * y;
            const bool check = fract(at * 12) + .02F < .52F;
            l.color = check == (fract(y * 2) < .5F) ? dark : light;
        } else {
            const float a = std::abs(x - .5F - .07F * y);
            const float b = std::abs(y - .5F);
            const bool wing = a < .39F && b < .32F - .55F * a && b > .055F;
            const bool hub = a * 5.F + b < .34F;
            l.color = wing  ? light
                      : hub ? (panel == 1 ? dark : accent)
                            : (panel == 1 ? accent : dark);
        }
    };
}

Paint plate_girder(float top) {
    return [top](const Hit &h, Look &l) {
        const float depth = top - h.p.z;
        const float plate = fract(h.t.x * 5.F);
        const bool lip = depth < .026F || depth > .088F;
        const float light = plate < .10F   ? .48F
                            : plate < .17F ? 1.36F
                                           : .86F + .22F * noise(h.p * 70);
        l.color = rgb(lip ? 0xd7942f : 0x86441c) * light;
    };
}

void starting_line(Work &w, int post, int dark, int accent, const Land &land) {
    auto &t = w.track;
    const auto &r = t.route();
    const int white = road_paint(w.scene, rgb(0xfff4d2), .16F);
    const int checks = checker(w);
    const auto at = r.path.at(t.start);
    if (std::abs(to_uv(at.way).x) > .98F) {
        // A gantry seen end-on would cover the timing line and stack the
        // four lights. Mount the lights low on the camera side instead.
        auto &m = w.mesh();
        const P2 base = flat(at.p) + uv(0, -1.65F);
        const auto signal = place(lift(base, at.p.z), uv_yaw);
        const auto floor = land.at(base);
        for (float x : {-.17F, .17F})
            m.use(post).box(signal, {x - .02F, 0.F, floor - at.p.z - .2F}, {x + .02F, .04F, .14F});
        m.use(accent).box(signal, {-.24F, 0, .016F}, {.24F, .034F, .249F});
        m.use(dark).box(signal, {-.23F, -.035F, .027F}, {.23F, 0, .239F});
        lamp_row(w, signal.at({-.156F, -.055F, .083F}), signal.dir({.104F, 0, 0}), dark);
    } else {
        start_gantry(
            w, {.post = post, .board = accent, .checks = checks, .lamp = dark, .height = .48F});
    }
    stripe(w.mesh(), r, on_road(w.scene, checks), t.start - .067F, t.start + .067F, 0,
           r.path.at(t.start).width);
    // Leave a strip of asphalt between the outside boxes and the edge
    // paint, even in the foreshortened view of the westbound grid.
    const float half = std::min(.112F, .5F * at.width - grid(t, 0).side - .106F);
    for (int i = 0; i < places; ++i) {
        const auto [s, y] = grid(t, i);
        stripe(w.mesh(), r, white, s - .015F, s + .002F, y, 2 * half);
        for (float side : {.007F - half, half - .007F})
            stripe(w.mesh(), r, white, s - .1F, s - .007F, y + side, .014F);
    }
}
void place_landmark(Work &w, int n, const Land &land, P2 landmark, int post, int dark, int accent,
                    int pale, int wood, int gold, int leaf) {
    auto &m = w.mesh();
    auto &s = w.scene;
    auto &g = w.random;
    const auto f = land.frame(landmark, uv_yaw, n == 4 ? .87F : 1.F, .045F);
    if (n == 1 || n == 4) {
        house(m, f, {.72F, .34F, .285F}, n == 1 ? accent : wood,
              s.add(tiles(rgb(n == 1 ? 0x51494a : 0xa53426))), dark, pale, .34F, .033F);
        if (n == 1) {
            // Timber door with white bracing on the barn, ribbed silo beside it.
            m.use(wood).box(f.moved({0, -.183F, .012F}), {.235F, .021F, .25F});
            m.use(pale);
            for (float x : {-.11F, .11F}) {
                m.rod(f.at({x, -.196F, .04F}), f.at({-x, -.196F, .25F}), .009F);
                m.rod(f.at({x, -.196F, .02F}), f.at({x, -.196F, .26F}), .012F);
            }
            m.box(f, {-.13F, -.205F, .24F}, {.13F, -.18F, .264F});
            for (float x : {-.12F, .12F})
                m.box(f, {x - .01F, -.205F, 0}, {x + .01F, -.184F, .25F});
            const auto silo = f.moved({-.56F, 0, -.08F});
            m.cylinder(silo, .108F, .46F);
            for (float z : {.20F, .31F, .42F})
                m.use(post).cylinder(silo.moved({0, 0, z}), .11F, .012F);
            m.use(dark).cylinder(silo.moved({0, 0, .46F}), .12F, .075F, 16, .025F);
            for (float x : {.51F, .71F})
                hay_bale(m, land.frame(landmark + uv(x, -.08F), uv_yaw + x * .2F, 1, .025F), gold,
                         {.19F, .16F, .135F});
        } else {
            m.use(pale);
            for (float x : {-.26F, -.09F, .08F, .25F})
                m.box(f.moved({x, -.182F, .196F}), {.105F, .032F, .014F});
            m.use(wood);
            for (float x : {-.33F, 0.F, .33F})
                m.box(f.moved({x, -.225F, -.019F}), {.022F, .022F, .26F});
            m.use(accent).box(f.moved({0, -.226F, .235F}), {.75F, .14F, .022F});
            m.use(pale).box(f.moved({0, -.254F, .128F}), {.74F, .024F, .03F});
        }
    } else if (n == 3) {
        // The first bridge is just past the orange flags.
        for (int j = -1; j <= 1; ++j)
            flag(m, f.moved({.292F * static_cast<float>(j) + .065F, 0, 0}), post,
                 j == 0 ? pale : accent, .30F, {.215F, .13F});
    } else if (n == 2) {
        // Sandstone faces share a pale stratum but erode to different heights.
        const auto sandstone = rock(rgb(0xbb5a33), rgb(0x773523), 3.F);
        const auto band = s.add([=](const Hit &hit, Look &look) {
            sandstone(hit, look);
            const float height = hit.p.z - f.o.z + .037F * noise(hit.p * 6.F);
            if ((height > .148F && height < .197F) || (height > .288F && height < .305F))
                look.color = mix(look.color, rgb(0xe5a365), .72F);
        });
        struct Buttress {
            float x, y, height, radius;
        };
        m.use(band);
        for (auto [x, y, h, r] : {Buttress{-.55F, .012F, .20F, .18F},
                                  {-.296F, .045F, .38F, .21F},
                                  {-.052F, .10F, .35F, .22F},
                                  {.23F, .09F, .24F, .145F},
                                  {.47F, -.028F, .29F, .166F},
                                  {.65F, .04F, .125F, .14F}}) {
            const auto ledge = f.moved({x, y, -.07F}).turned(2 * x).sized({r, r, h + .07F});
            m.lathe(
                ledge,
                {{0, 0}, {1.36F, 0}, {1.12F, .46F}, {.88F, .82F}, {.95F, .91F}, {.81F, 1}, {0, 1}},
                7, false);
        }
        for (float x : {-.54F, -.23F, .014F, .29F, .49F}) {
            const auto p = landmark + uv(x, -.205F);
            boulder(m, lift(p, land.at(p)), {.154F, .086F, .097F}, g, 7);
        }
    } else {
        house(m, f, {.62F, .36F, .275F}, pale, s.add(tiles(rgb(0x992e1b))), dark, accent, .32F);
        m.use(wood).box(f.moved({-.005F, -.187F, .006F}), {.104F, .021F, .19F});
        m.use(accent).box(f.moved({-.005F, -.191F, .196F}), {.125F, .024F, .026F});
        for (float x : {-.5F, .52F})
            palm(m, f.moved({x, .18F, 0}), wood, leaf, .49F, g);
        for (float x : {-.27F, -.11F, .07F, .26F})
            m.use(wood).box(f.moved({x, -.235F, -.011F}), {.018F, .018F, .25F});
        m.use(wood).box(f.moved({0, -.238F, .235F}), {.65F, .12F, .019F});
    }
}
} // namespace

void scenery(Work &w, int n) {
    auto &s = w.scene;
    auto &m = w.mesh();
    auto &g = w.random;
    const auto &t = w.track;
    fit_surface(w.track, n);
    place_grid(w.track);
    check_grid(t, n);
    const auto &road = t.route();
    const auto &path = road.path;
    const auto colors = palette[n - 1];
    const bool desert = n == 2 || n == 5;
    const bool alpine = n == 3 || n == 4;
    // Compare lighting in separate studio renders of Sunset Basin only.
    const auto *override_light = std::getenv("MCR_CLASSIC_LIGHTING");
    const std::string_view lighting = override_light ? override_light : "";
    const bool blue = n == 5 && lighting == "blue";
    const bool sunset = n == 5 && !blue && lighting != "day";
    if (sunset) {
        sun(s, 32, 24, {3.35F, 1.82F, .92F}, rgb(0x7b88c0), rgb(0xffba85), .045F);
        s.exposure = 1.1F;
    } else if (blue) {
        sun(s, 38, 35, {.43F, .55F, 1.03F}, rgb(0x425ca3), rgb(0x9998be), .06F);
        s.exposure = 1.34F;
        s.bloom = .22F;
    } else
        sun(s, 38, 43, {2.57F, 2.29F, 1.9F}, rgb(0x689cda), rgb(0xd3d7dd), .035F);
    const int dark = s.add(plain(rgb(0x303137))), post = s.add(plain(rgb(0x666663)));
    const int pale = s.add(plain(rgb(0xe8e3cd))), accent = s.add(plain(rgb(colors.accent)));
    const int stone = s.add(rock(rgb(colors.stone) * 1.42F, rgb(colors.stone) * .45F, 1.2F));
    const int wood = s.add(bark(rgb(0x916239))),
              leaf = s.add(leaves(rgb(colors.leaf), rgb(colors.leaf) * .45F));
    const int gold = s.add(bark(rgb(desert ? 0xd4a158 : 0xa7823b)));
    const int lamp = s.add(glowing(rgb(0xffd399), blue ? 5.F : 1.F));
    // Keep the skyline low. A racing camera sees only .86 world units
    // above the road, and every unit away from the viewer costs another .36.
    struct Site {
        float x, y, back;
    };
    constexpr Site sites[]{{80, 345, 1.25F},
                           {936, 164, 1.71F},
                           {1417, 343, 1.2F},
                           {486, 788, 1.2F},
                           {785, 1302, 1.36F}};
    const auto site = sites[n - 1];
    const auto landmark = maps[n - 1].point(site.x, site.y) + uv(0, site.back);
    const float terrace = path.nearest(landmark).z - .055F;
    Land land(
        t,
        [=](P2 p) {
            float h = fbm(p.x * .52F, p.y * .52F, 4, 56) - .5F;
            if (n == 2)
                h = .18F * std::floor(6 * h) + .3F * h;
            const float natural = h * (alpine ? 1.65F : .6F) - .06F;
            return mix(terrace, natural, smooth(.85F, 1.22F, length(p - landmark)));
        },
        .22F, .88F);
    const auto outcrop = rock(rgb(colors.stone) * 1.3F, rgb(colors.stone) * .32F, 2.5F);
    const int ground = s.add([=](const Hit &h, Look &l) {
        float a = fbm(h.p.x * 1.7F, h.p.y * 1.7F, 4, 14);
        const float b = noise(h.p.x * 85, h.p.y * 85, 17);
        const float fleck = noise(h.p * 164.F);
        if (n == 1)
            a += .13F * std::sin(39 * h.p.x);
        l.color = mix(rgb(colors.shade), rgb(colors.soil), clamp01(a * 1.7F - .27F)) *
                  (.47F + .55F * b + .47F * fleck);
        if (h.n.z < .9F) {
            const V grass = l.color;
            outcrop(h, l);
            l.color = mix(l.color, grass, smooth(.68F, .9F, h.n.z));
        }
    });
    const float radius = t.extent + 3;
    const P2 low{-radius, -radius}, high{radius, radius};
    land.lay(m, ground, low, high, .1F);

    Asphalt surface;
    surface.color = rgb(n == 1   ? 0x57565c
                        : n == 2 ? 0x635e60
                        : n == 3 ? 0x505960
                        : n == 4 ? 0x626267
                                 : 0x5b5256);
    surface.marks.centre = 0;
    surface.marks.edge = .024F;
    surface.marks.edge_in = .079F;
    surface.marks.wear = .2F;
    const auto tar = asphalt(surface);
    const auto shoulder = dirt(rgb(n == 2   ? 0xcba064
                                   : n == 5 ? 0xca995b
                                   : n == 1 ? 0x8ca947
                                            : 0xb8a07b),
                               rgb(colors.shade), 0);
    const auto first = m.vertices.size();
    pave(m, road, s.add([=](const Hit &h, Look &l) {
        const float edge = h.t.z * .5F - std::abs(h.t.y);
        if (edge < 0)
            shoulder(h, l);
        else if (edge < .054F) {
            const auto stripe = fract(h.t.x * 2.3F) < .5F;
            l.color = rgb(stripe ? colors.accent : 0xf1e6cb) * (.74F + .33F * noise(h.p * 60));
        } else {
            tar(h, l);
            l.color *= .79F + .34F * noise(h.p * 97.F);
        }
    }));
    for (auto i = first; i < m.vertices.size(); ++i) {
        auto &v = m.vertices[i];
        v.p.z = height(n, v.t.x, v.p.y);
    }
    const int slab = s.add(concrete(rgb(0xb2aea2), .48F));
    for (auto span : road.level.spans()) {
        // The west crossing at Red Mesa is a painted plate girder.
        // Its ochre flanges distinguish the return leg from the concrete
        // east bridge when entering the canyon from below.
        const auto start = path.at(span.from);
        const bool west = n == 2 && to_uv(flat(start.p)).x < 0;
        const int deck = west ? s.add(plate_girder(start.p.z)) : slab;
        pave(m, road, deck,
             {.from = span.from, .to = span.to, .lift = -.009F, .beyond = .045F, .thick = .095F});
        for (float a : {span.from + .13F, span.to - .13F}) {
            for (float side : {-.48F, .48F})
                m.use(slab).box(path.at(a).frame(side, -.88F), {.19F, .19F, .8F});
        }
    }
    const int rail = s.add(plain(rgb(n == 2 ? 0xa3917a : 0xbfbfc1)));
    const int fence = s.add(plain(rgb(0xccc4a7)));
    const int panels = s.add(race_panels(rgb(colors.accent)));
    for (const auto &wall : t.walls) {
        const auto line = beside(wall, .037F);
        // Set lower rails on the camera side, especially on the viaducts.
        for (const auto &[front, section] :
             split(line, [&](P2 p) { return near_side(road, wall, p); })) {
            if (section.points.size() < 2)
                continue;
            const float height = front ? .05F : .081F;
            if (n == 1)
                wood_fence(m, section, fence, height, .29F, front ? 1 : 2);
            else if (n == 5)
                kerb(m, section, slab, .067F, height);
            else
                guard_rail(m, section, wall.level ? accent : rail, dark, height);
        }
    }
    // Panels run along the far wall by the grid. Each follows
    // the verge, including the gentle bend behind the starting grid.
    const int side = n == 3 ? -1 : 1;
    Line3 panels_at_start;
    for (int i = -48; i <= 28; ++i) {
        float a = t.start + .075F * static_cast<float>(side * i);
        panels_at_start.points.push_back(
            road.on(a, static_cast<float>(side) * (road.half(a, side) + .016F)));
    }
    m.use(panels);
    sweep(m, panels_at_start, {{0, 0}, {0, .096F}, {-.012F, .096F}, {-.012F, 0}}, false, true);
    mark(w, road, dark,
         {.paint = rgb(0xfff6db),
          .board = rgb(0xffc62e),
          .wear = .19F,
          .glow = blue ? .18F : 0.F,
          .sharp = n == 2 ? .27F : .39F,
          .skip = {{t.start - 2.15F, t.start + .15F}}});
    starting_line(w, post, dark, accent, land);
    paint_records(w);
    // Follow the camber under the spill. Keep a reflective fringe,
    // a dark oil slick at sunset and a honey-coloured pool of glue.
    for (const auto &record : t.records) {
        if (record.thing != Thing::oil && record.thing != Thing::glue)
            continue;
        const auto at = path.nearest(flat(record.p));
        const auto patch = [&](float ahead, float side, float size, int color, float rise) {
            std::array<V, 24> edge;
            for (std::size_t i = 0; i < edge.size(); ++i) {
                float a = 2 * pi * static_cast<float>(i) / 24;
                float radius = size * (1 + .12F * std::sin(3 * a) + .06F * std::cos(5 * a));
                edge[i] = road.on(at.s + ahead + 1.28F * radius * std::cos(a),
                                  at.side + side + radius * std::sin(a), rise);
            }
            m.use(on_road(s, s.add(plain(rgb(color))))).flat(edge);
        };
        if (record.thing == Thing::glue) {
            patch(0, 0, .133F, 0xb77017, .006F);
            patch(-.005F, .003F, .116F, 0xe8ae27, .008F);
            patch(-.047F, .055F, .016F, 0xffedaf, .010F);
            patch(-.175F, -.071F, .021F, 0xe9b627, .006F);
            patch(.126F, .103F, .017F, 0xe9b627, .006F);
            continue;
        }
        patch(0, 0, .101F, 0x0e0d1d, .007F);
        patch(-.037F, .065F, .013F, 0xb7a9ce, .009F);
        patch(-.163F, -.045F, .019F, 0x171226, .006F);
        patch(-.112F, .094F, .012F, 0x171226, .006F);
    }

    place_landmark(w, n, land, landmark, post, dark, accent, pale, wood, gold, leaf);

    const auto start = flat(path.at(t.start).p);
    const auto free = [&](P2 p, float gap, float height) {
        const float away = land.gap(p);
        return length(p - start - uv(0, -1.65F)) > .49F && length(p - start) > .42F && away > gap &&
               away < 3.5F && length(p - landmark) > 1.1F && land.room(p) > height;
    };
    // The orchard follows the field rows. Leave the two grass aprons open.
    if (n == 1) {
        const int fruit = s.add(plain(rgb(0xcd4322)));
        for (int row = -14; row < 15; ++row)
            for (int col = -14; col < 15; ++col) {
                const P2 p{static_cast<float>(row) * .76F, static_cast<float>(col) * .73F};
                const auto q = to_uv(p);
                if (q.x > 1 || q.y < 1 || !free(p, .54F, .68F))
                    continue;
                const auto tree = land.frame(p);
                broadleaf(m, tree, wood, leaf, .58F, g, .94F);
                for (float x : {-.092F, .064F, .12F})
                    m.use(fruit).cylinder(tree.moved({x, -.112F, g(.28F, .4F)}), .014F, .026F, 6);
            }
    }
    scatter(
        g, 9500, low, high, desert ? .87F : .65F,
        [&](P2 p) {
            return !(n == 1 && to_uv(p).x < 1.5F && to_uv(p).y > .5F) && free(p, .48F, .63F) &&
                   noise(p.x * .81F, p.y * .81F, 4) > .37F;
        },
        [&](P2 p) {
            const Frame at = land.frame(p, g(0, 6), 1, .05F);
            if (desert) {
                if (n == 5 && g.chance(.36F))
                    palm(m, at, wood, leaf, .57F, g);
                else
                    cactus(m, at, leaf, g(.26F, .51F), g);
            } else if (alpine)
                pine(m, at, wood, leaf, g(.35F, .62F), g, 5);
            else
                broadleaf(m, at, wood, leaf, g(.34F, .55F), g, .5F);
        });
    scatter(
        g, 17500, low, high, .21F, [&](P2 p) { return free(p, .23F, .15F); },
        [&](P2 p) {
            const auto foot = lift(p, land.at(p) - .02F);
            if (g.chance(n == 1 ? .12F : .48F)) {
                float size = g(.045F, .19F);
                m.use(stone);
                boulder(m, foot, {size, size * .78F, size * .75F}, g, 6);
            } else
                tuft(m, foot, g.chance(.48F) ? gold : leaf, g(.07F, .17F), g);
        });
    // Paired boards give advance warning at the end of a fast run.
    if (n == 1 || n == 2 || n == 5) {
        const P2 approach = n == 1 ? P2{449, 118} : n == 2 ? P2{1181, 152} : P2{866, 1276};
        const float bend = path.where(maps[n - 1].point(approach.x, approach.y));
        for (int i : {1, 2}) {
            float a = bend - 1.22F * static_cast<float>(i);
            auto p = flat(road.on(a, road.half(a, 1) + .17F));
            if (land.room(p) < .19F || land.gap(p) < .1F)
                continue;
            auto board = land.frame(p, uv_yaw);
            m.use(post).box(board, {.034F, .034F, .16F});
            m.use(dark).box(board.moved({0, 0, .065F}), {.19F, .023F, .115F});
            for (int j = 0; j < i; ++j) {
                float offset = i == 1 ? 0.F : j == 0 ? -.038F : .038F;
                m.use(pale).box(board.moved({offset, -.014F, .077F}), {.03F, .006F, .091F});
            }
        }
    }
    // Space the course markers well apart. Only the blue-hour study
    // needs a continuous row of lights.
    for (float a = 1; a < t.lap(); a += blue ? 3.1F : 5.8F) {
        for (int side : {-1, 1}) {
            const float sign = static_cast<float>(side);
            auto p = flat(road.on(a, sign * (road.half(a, side) + .31F)));
            if (!free(p, .22F, .27F))
                continue;
            const auto at = land.frame(p, uv_yaw);
            if (blue && land.room(p) > .75F)
                lamp_post(w, at.o, path.at(a).yaw() - sign * pi * .5F, post, lamp, rgb(0xffd8a6),
                          .6F, .63F, 2.6F);
            else if (n == 1)
                hay_bale(m, at, gold);
            else
                cone(m, at, accent, pale);
            break;
        }
    }
}
} // namespace studio::classic
