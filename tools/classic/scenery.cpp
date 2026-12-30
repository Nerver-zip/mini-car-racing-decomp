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
    int soil, shade, stone, accent, leaf, autumn;
};
// Natural earthy palettes inspired by canonical Asphalt Duell courses
// (avoids oversaturated neon-plastic greens, oranges, and turquoise rails).
constexpr Setting palette[]{
    {0x556f2e, 0x26391c, 0x8f8572, 0xb82e24, 0x456b26, 0x9e6a24}, // 01 Orchard Park
    {0xa36841, 0x623620, 0x8c4d32, 0xb63226, 0x4d6833, 0x7c7432}, // 02 Red Mesa
    {0x536b3c, 0x283a2c, 0x666c72, 0xb83624, 0x274d32, 0x8d6326}, // 03 Three Viaducts
    {0x516b2f, 0x25391e, 0x78766d, 0xb62d24, 0x26482b, 0x986122}, // 04 Fir Hollow
    {0xad7347, 0x6e3b26, 0x7f4c36, 0xc27a24, 0x566c36, 0x886c32}, // 05 Sunset Basin
};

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
    const auto f = land.frame(landmark, uv_yaw, n == 4 ? 1.18F : 1.32F, .05F);
    const CarParts cars = car_parts(w, false);
    const int car_body = s.add(gloss(rgb(n == 1 ? 0x365c8c : n == 4 ? 0x8c3028 : 0xc8a468), .14F));
    const int brick_wall = s.add(bricks(rgb(0x9a3d2a), rgb(0xb8aea0), .08F, .035F, .12F));
    const int timber_wall = s.add(planks(rgb(0x7c5434), .06F, .42F, .01F));
    const int stucco = s.add(concrete(rgb(0xd8ccb4), 0.F));
    if (n == 1 || n == 4) {
        house(m, f, {.86F, .42F, .34F}, n == 1 ? brick_wall : timber_wall,
              s.add(tiles(rgb(n == 1 ? 0x454143 : 0x464a50))), dark, pale, .38F, .04F);
        if (n == 1) {
            // Timber barn doors with white bracing, ribbed silo, paddock vehicles and hay.
            m.use(wood).box(f.moved({0, -.22F, .012F}), {.26F, .024F, .28F});
            m.use(pale);
            for (float x : {-.12F, .12F}) {
                m.rod(f.at({x, -.235F, .04F}), f.at({-x, -.235F, .27F}), .010F);
                m.rod(f.at({x, -.235F, .02F}), f.at({x, -.235F, .28F}), .013F);
            }
            const auto silo = f.moved({-.66F, 0, -.08F});
            m.use(stucco).cylinder(silo, .13F, .56F);
            for (float z : {.22F, .35F, .48F})
                m.use(post).cylinder(silo.moved({0, 0, z}), .134F, .014F);
            m.use(dark).cylinder(silo.moved({0, 0, .56F}), .144F, .09F, 16, .03F);
            for (float x : {.62F, .84F})
                hay_bale(m, land.frame(landmark + uv(x, -.10F), uv_yaw + x * .2F, 1, .03F), gold,
                         {.22F, .18F, .15F});
            const P2 park = landmark + uv(.85F, -.48F);
            if (land.gap(park) > .45F && land.room(park) > .3F)
                vehicle(m, land.frame(park, uv_yaw + .18F, 1.F, .01F), Vehicle::pickup, car_body,
                        cars);
        } else {
            // Proper alpine timber lodge set cleanly back on a stone terrace clearing,
            // with wooden front door, stacked firewood logs, crates, and a parked pickup.
            m.use(dark).box(f, {-.50F, -.28F, -.12F}, {.50F, .26F, .01F});
            m.use(wood).box(f.moved({0, -.22F, .01F}), {.11F, .024F, .21F});
            m.use(pale).box(f.moved({0, -.232F, .22F}), {.14F, .028F, .018F});
            for (float x : {-.26F, .26F}) {
                m.use(pale).box(f.moved({x, -.22F, .12F}), {.12F, .024F, .11F});
                m.use(dark).box(f.moved({x, -.228F, .12F}), {.09F, .022F, .085F});
            }
            // Stacked cut firewood logs beside the chalet.
            m.use(wood);
            for (int row = 0; row < 2; ++row)
                for (int c = 0; c < 3 - row; ++c) {
                    const float lx = .54F + .075F * static_cast<float>(c) + .038F * static_cast<float>(row);
                    const float lz = .04F + .062F * static_cast<float>(row);
                    m.rod(f.at({lx, -.16F, lz}), f.at({lx, .16F, lz}), .034F, 7);
                }
            const P2 park = landmark + uv(-.95F, -.10F);
            if (land.gap(park) > .55F && land.room(park) > .35F)
                vehicle(m, land.frame(park, uv_yaw + .12F, 1.F, .01F), Vehicle::pickup, car_body,
                        cars);
        }
    } else if (n == 3) {
        // Alpine checkpoint cabin, water barrel rack, and race flags beside the first viaduct.
        house(m, f.moved({-.35F, .12F, 0}), {.62F, .34F, .28F}, timber_wall,
              s.add(tiles(rgb(0x4c4d52))), dark, pale, .40F, .035F);
        for (int j = -1; j <= 1; ++j)
            flag(m, f.moved({.32F * static_cast<float>(j) + .35F, -.05F, 0}), post,
                 j == 0 ? pale : accent, .38F, {.24F, .14F});
    } else if (n == 2) {
        // Desert sandstone butte + adobe outpost + wooden water tower.
        const auto sandstone = rock(rgb(0xb45e38), rgb(0x632f1e), 2.8F);
        const auto band = s.add([=](const Hit &hit, Look &look) {
            sandstone(hit, look);
            const float height = hit.p.z - f.o.z + .04F * noise(hit.p * 6.F);
            if ((height > .16F && height < .22F) || (height > .32F && height < .35F))
                look.color = mix(look.color, rgb(0xd89d64), .68F);
        });
        struct Buttress {
            float x, y, height, radius;
        };
        m.use(band);
        for (auto [x, y, h, r] : {Buttress{-.65F, .02F, .26F, .22F},
                                  {-.34F, .06F, .46F, .26F},
                                  {-.04F, .12F, .42F, .27F},
                                  {.28F, .10F, .30F, .19F},
                                  {.54F, -.03F, .34F, .21F},
                                  {.76F, .04F, .16F, .18F}}) {
            const auto ledge = f.moved({x, y, -.08F}).turned(2 * x).sized({r, r, h + .08F});
            m.lathe(
                ledge,
                {{0, 0}, {1.36F, 0}, {1.12F, .46F}, {.88F, .82F}, {.95F, .91F}, {.81F, 1}, {0, 1}},
                7, false);
        }
        for (float x : {-.62F, -.28F, .04F, .34F, .58F}) {
            const auto p = landmark + uv(x, -.24F);
            boulder(m, lift(p, land.at(p) - .03F), {.18F, .11F, .12F}, g, 8, .42F);
        }
        // Wooden desert water tower beside the mesa (classic Asphalt Duell B3 motif).
        const P2 wt = landmark + uv(1.15F, .12F);
        if (land.gap(wt) > .6F && land.room(wt) > .75F) {
            const auto tf = land.frame(wt, uv_yaw, 1.F, .04F);
            m.use(wood);
            for (float sx : {-.11F, .11F})
                for (float sy : {-.11F, .11F})
                    m.rod(tf.at({sx * 1.25F, sy * 1.25F, -.06F}), tf.at({sx, sy, .42F}), .018F, 6);
            m.cylinder(tf.moved({0, 0, .42F}), .16F, .24F, 16);
            for (float z : {.47F, .55F, .62F})
                m.use(dark).cylinder(tf.moved({0, 0, z}), .164F, .012F, 16);
            m.use(dark).cylinder(tf.moved({0, 0, .66F}), .18F, .09F, 16, .01F);
        }
    } else {
        // Desert adobe hacienda with clay roof, porch, palms, and parked pickup.
        house(m, f, {.84F, .46F, .34F}, stucco, s.add(tiles(rgb(0x8e331f))), dark, wood, .34F,
              .045F);
        m.use(wood).box(f.moved({-.005F, -.24F, .006F}), {.12F, .024F, .22F});
        m.use(accent).box(f.moved({-.005F, -.245F, .23F}), {.15F, .028F, .03F});
        for (float x : {-.62F, .64F})
            palm(m, f.moved({x, .22F, 0}), wood, leaf, .78F, g);
        for (float x : {-.34F, -.13F, .09F, .33F})
            m.use(wood).box(f.moved({x, -.29F, -.012F}), {.022F, .022F, .28F});
        m.use(wood).box(f.moved({0, -.295F, .27F}), {.82F, .14F, .022F});
        const P2 park = landmark + uv(-.95F, -.30F);
        if (land.gap(park) > .45F && land.room(park) > .3F)
            vehicle(m, land.frame(park, uv_yaw - .25F, 1.F, .01F), Vehicle::pickup, car_body,
                    cars);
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
        sun(s, 32, 26, {3.15F, 1.85F, 1.02F}, rgb(0x6d7db0), rgb(0xe8a878), .024F);
        s.exposure = 1.05F;
        s.saturation = 1.00F;
        s.contrast = 1.12F;
        s.bounce_scale = .60F;
    } else if (blue) {
        sun(s, 38, 35, {.43F, .55F, 1.03F}, rgb(0x425ca3), rgb(0x9998be), .04F);
        s.exposure = 1.34F;
        s.bloom = .22F;
        s.bounce_scale = .65F;
    } else {
        sun(s, 36, 42, {2.65F, 2.38F, 1.98F}, rgb(0x5c89c2), rgb(0xc2c9d0), .018F);
        s.saturation = .98F;
        s.contrast = 1.12F;
        s.bounce_scale = .58F;
    }
    const int dark = s.add(metal(rgb(0x32343a), .10F, .40F));
    const int post = s.add(metal(rgb(0x6d7176), .16F, .38F));
    const int pale = s.add(concrete(rgb(0xddd7c4), 0.F));
    const int accent = s.add(plain(rgb(colors.accent), .10F, 14.F));
    const int stone = s.add(rock(rgb(colors.stone) * 1.32F, rgb(colors.stone) * .42F, 1.45F));
    const int wood = s.add(bark(rgb(0x785232)));
    const int leaf = s.add(leaves(rgb(colors.leaf), rgb(colors.leaf) * .44F, .16F));
    const int autumn_leaf = s.add(leaves(rgb(colors.autumn), rgb(colors.leaf) * .55F, .18F));
    const int cactus_mat = s.add([](const Hit &h, Look &l) {
        const float n = fbm(h.p * 18.F, 3, 29);
        l.color = mix(rgb(0x284e22), rgb(0x467230), n) * (.82F + .28F * noise(h.p * 65.F, 7));
        bump(l, h.p, .008F, .04F, [](V q) { return fbm(q * 36.F, 3, 19); });
    });
    const int gold = s.add(bark(rgb(desert ? 0xb88b4c : 0x937436)));
    const int lamp = s.add(glowing(rgb(0xffd399), blue ? 5.F : 1.F));
    // Keep the skyline low. A racing camera sees only .86 world units
    // above the road, and every unit away from the viewer costs another .36.
    struct Site {
        float x, y, back;
    };
    constexpr Site sites[]{{80, 345, 1.25F},
                           {936, 164, 1.71F},
                           {1417, 343, 1.2F},
                           {455, 788, 1.85F},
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
    const auto outcrop = rock(rgb(colors.stone) * 1.25F, rgb(colors.stone) * .30F, 2.8F);
    const int ground = s.add([=](const Hit &h, Look &l) {
        const float macro = fbm(h.p.x * 1.15F, h.p.y * 1.15F, 5, 14);
        const float mid = fbm(h.p.x * 5.8F, h.p.y * 5.8F, 4, 23);
        const float grit = noise(h.p.x * 52.F, h.p.y * 52.F, 17);
        const float fine = noise(h.p * 130.F);
        V col = mix(rgb(colors.shade), rgb(colors.soil), clamp01(macro * 1.55F - .22F));
        // Dry dirt patches in meadows and gravel grit in deserts break up uniform fills.
        if (!desert) {
            const float dirt_patch = smooth(.60F, .74F, fbm(h.p.x * .9F + 7.F, h.p.y * .9F, 4, 31));
            col = mix(col, rgb(0x7c5d38), dirt_patch * .58F);
        } else {
            const Cells pebbles = cells(h.p.x * 14.F, h.p.y * 14.F, 19);
            if (pebbles.near < .22F && hash(pebbles.id, 3) < .35F) col *= .68F;
        }
        l.color = col * (.56F + .34F * mid + .28F * grit + .24F * fine);
        bump(l, h.p, .012F, desert ? .065F : .05F,
             [](V q) { return fbm(q.x * 11.F, q.y * 11.F, 4, 9) + .35F * noise(q.x * 42.F, q.y * 42.F, 3); });
        if (h.n.z < .91F) {
            const V grass = l.color;
            const V gn = l.n;
            outcrop(h, l);
            const float w_blend = smooth(.66F, .91F, h.n.z);
            l.color = mix(l.color, grass, w_blend);
            l.n = unit(mix(l.n, gn, w_blend));
        }
    });
    const float radius = t.extent + 8.5F;
    const P2 low{-radius, -radius}, high{radius, radius};
    land.lay(m, ground, low, high, .085F);

    Asphalt surface;
    surface.color = rgb(n == 1   ? 0x4e4e52
                        : n == 2 ? 0x575456
                        : n == 3 ? 0x494f54
                        : n == 4 ? 0x535458
                                 : 0x524c4f);
    surface.patches = .65F;
    surface.cracks = .48F;
    surface.grain = 1.15F;
    surface.marks.centre = 0;
    surface.marks.edge = .024F;
    surface.marks.edge_in = .079F;
    surface.marks.wear = .28F;
    const auto tar = asphalt(surface);
    const auto shoulder = dirt(rgb(n == 2   ? 0xb58d58
                                   : n == 5 ? 0xb4864f
                                   : n == 1 ? 0x76853c
                                            : 0x9b8c72),
                               rgb(colors.shade), 0);
    const auto first = m.vertices.size();
    pave(m, road, s.add([=](const Hit &h, Look &l) {
        const float edge = h.t.z * .5F - std::abs(h.t.y);
        if (edge < 0)
            shoulder(h, l);
        else if (edge < .054F) {
            const auto stripe = fract(h.t.x * 2.3F) < .5F;
            const float grime = .76F + .30F * noise(h.p * 55.F);
            l.color = rgb(stripe ? 0xb52d22 : 0xded8c8) * grime;
        } else {
            tar(h, l);
            l.color *= .88F + .22F * noise(h.p * 95.F);
            bump(l, h.p, .009F, .0045F, [](V q) { return noise(q.x * 55.F, q.y * 55.F, 11); });
        }
    }));
    for (auto i = first; i < m.vertices.size(); ++i) {
        auto &v = m.vertices[i];
        v.p.z = height(n, v.t.x, v.p.y);
    }
    const int slab = s.add(concrete(rgb(0x9a968c), .48F));
    for (auto span : road.level.spans()) {
        // The west crossing at Red Mesa is a weathered steel plate girder.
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
    // Weathered galvanized steel and timber barriers (no neon-plastic rails).
    const int rail = s.add(metal(rgb(n == 2 ? 0x8b7e6e : 0x8a8e92), .18F, .38F));
    const int bridge_rail = s.add(metal(rgb(0x70747a), .22F, .34F));
    const int fence = s.add(bark(rgb(0x988262)));
    for (const auto &wall : t.walls) {
        const auto line = beside(wall, .037F);
        // Set lower rails on the camera side, especially on the viaducts.
        for (const auto &[front, section] :
             split(line, [&](P2 p) { return near_side(road, wall, p); })) {
            if (section.points.size() < 2)
                continue;
            const float height = front ? .05F : .085F;
            if (n == 1)
                wood_fence(m, section, fence, height, .29F, front ? 1 : 2);
            else if (n == 5)
                kerb(m, section, slab, .067F, height);
            else
                guard_rail(m, section, wall.level ? bridge_rail : rail, dark, height);
        }
    }
    // Fictional motorsport sponsor hoardings along the far wall by the grid
    // (skipping any segment that would clip a roadside landmark building).
    const int side = n == 3 ? -1 : 1;
    Line3 panels_at_start;
    for (int i = -46; i <= 26; ++i) {
        const float a = t.start + .075F * static_cast<float>(side * i);
        const V pt = road.on(a, static_cast<float>(side) * (road.half(a, side) + .035F));
        if (length(flat(pt) - landmark) < 1.25F) {
            if (panels_at_start.points.size() >= 10)
                sponsor_hoarding(w, panels_at_start, .145F, .60F, false);
            panels_at_start.points.clear();
            continue;
        }
        panels_at_start.points.push_back(pt);
    }
    if (panels_at_start.points.size() >= 10)
        sponsor_hoarding(w, panels_at_start, .145F, .60F, false);

    // Second far-side hoarding run on a fast bend/straight mid-lap (if clear of view).
    {
        Line3 mid_ads;
        const float mid_s = t.onto(t.start + t.lap() * (n == 5 ? .34F : .52F));
        for (int i = -24; i <= 24; ++i) {
            const float a = t.onto(mid_s + .075F * static_cast<float>(i));
            const auto pl = path.at(a);
            const int far = to_uv(pl.left()).y >= 0.F ? 1 : -1;
            const V pt = road.on(a, static_cast<float>(far) * (road.half(a, far) + .04F));
            if (road.level.at(a, path.length()) > .5F || land.room(flat(pt)) < .26F) {
                if (mid_ads.points.size() >= 10) sponsor_hoarding(w, mid_ads, .14F, .58F, false);
                mid_ads.points.clear();
                continue;
            }
            mid_ads.points.push_back(pt);
        }
        if (mid_ads.points.size() >= 10) sponsor_hoarding(w, mid_ads, .14F, .58F, false);
    }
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
    // Freestanding graphic roadside billboards behind straights and corners.
    struct BoardSpec {
        float frac;
        const char *brand;
        const char *tag;
        int bg, stripe, ink;
        AdTheme theme;
    };
    static constexpr std::array<BoardSpec, 6> catalog{{
        {.14F, "OILCO 99", "SYNTHETIC GT", 0x8e1c1a, 0xe4be40, 0xf4f0e4, AdTheme::oil},
        {.46F, "GRIPPA", "SLICK TIRES", 0x1a2638, 0xe6be32, 0xf2f0e4, AdTheme::tires},
        {.78F, "FIZZO!", "ICE COLD", 0xb61e22, 0xf2d268, 0xf8f4e8, AdTheme::soda},
        {.14F, "KRONOMAT", "RACE TIMING", 0x17442c, 0xdcb848, 0xf2eee0, AdTheme::chrono},
        {.46F, "OCTANA", "100 SUPER", 0x1a2844, 0xd86220, 0xf4eee2, AdTheme::fuel},
        {.78F, "ZAPPER", "IGNITION PRO", 0x173a6b, 0xeb7e24, 0xf4f4ec, AdTheme::spark},
    }};
    std::vector<P2> placed_boards;
    for (int k = 0; k < 3; ++k) {
        const auto &b = catalog[static_cast<std::size_t>((n + k) % 6)];
        const float frac = k == 0 ? .14F : k == 1 ? .46F : .78F;
        const float s_at = t.onto(t.start + t.lap() * frac);
        const auto pl = path.at(s_at);
        const int far = to_uv(pl.left()).y >= 0.F ? 1 : -1;
        const P2 foot = flat(road.on(s_at, static_cast<float>(far) * (road.half(s_at, far) + .58F)));
        if (land.gap(foot) > .45F && land.room(foot) > 1.05F && length(foot - landmark) > 2.2F &&
            length(foot - start) > 1.4F) {
            billboard(w, lift(foot, land.at(foot) - .02F), b.brand, b.tag, rgb(b.bg), rgb(b.stripe),
                      rgb(b.ink), post, 1.04F, .46F, .26F, uv_yaw + pi / 2, blue, b.theme);
            placed_boards.push_back(foot);
        }
    }
    const auto free = [&](P2 p, float gap, float height) {
        const float away = land.gap(p);
        if (length(p - start - uv(0, -1.65F)) <= .49F || length(p - start) <= .42F ||
            away <= gap || away >= 3.5F || length(p - landmark) <= 1.1F ||
            land.room(p) <= height)
            return false;
        // Keep billboard footprints and camera-side foreground sightlines clear of trees/rocks.
        for (const P2 b : placed_boards) {
            if (length(p - b) < 1.25F) return false;
            const P2 d = to_uv(p - b);
            if (d.y < .35F && d.y > -2.1F && std::abs(d.x) < 1.25F) return false;
        }
        return true;
    };

    // The orchard follows the field rows at real tree scale.
    if (n == 1) {
        const int fruit = s.add(plain(rgb(0xb83620)));
        for (int row = -14; row < 15; ++row)
            for (int col = -14; col < 15; ++col) {
                const P2 p{static_cast<float>(row) * .92F, static_cast<float>(col) * .88F};
                const auto q = to_uv(p);
                const float h = std::min(.95F, land.room(p) - .08F);
                if (q.x > 1 || q.y < 1 || h < .55F || !free(p, .58F, h))
                    continue;
                const auto tree = land.frame(p, g(0, 6), 1.F, .04F);
                broadleaf(m, tree, wood, g.chance(.22F) ? autumn_leaf : leaf, h, g, 1.15F);
                for (float x : {-.12F, .08F, .15F})
                    m.use(fruit).cylinder(tree.moved({x, -.14F, g(.42F, .62F)}), .016F, .028F, 6);
            }
    }
    // Real-scale trees, groves, and fluted desert cacti clamped strictly to Land::room.
    scatter(
        g, 11000, low, high, desert ? .82F : .72F,
        [&](P2 p) {
            return !(n == 1 && to_uv(p).x < 1.5F && to_uv(p).y > .5F) && free(p, .50F, .48F) &&
                   noise(p.x * .62F, p.y * .62F, 4) > (desert ? .36F : .33F);
        },
        [&](P2 p) {
            const float room = land.room(p) - .08F;
            const Frame at = land.frame(p, g(0, 6), 1.F, .05F);
            if (desert) {
                if (n == 5 && room > .72F && g.chance(.34F))
                    palm(m, at, wood, leaf, std::min(room, g(.78F, 1.08F)), g);
                else if (room > .42F) {
                    const float ch = std::min(room, g(.46F, .78F));
                    cactus(m, at, cactus_mat, ch, g);
                    // Pair saguaros with low barrel cacti like canonical A5/B3/G4.
                    if (g.chance(.55F)) {
                        const P2 bp = p + uv(g(-.30F, .30F), g(-.25F, .25F));
                        if (land.gap(bp) > .30F && land.room(bp) > .20F)
                            barrel_cactus(m, land.frame(bp, g(0, 6), 1.F, .02F), cactus_mat,
                                          g(.085F, .135F), g);
                    }
                }
            } else if (alpine) {
                const float ph = std::min(room, g(.68F, 1.22F));
                if (ph > .45F)
                    pine(m, at, wood, g.chance(.16F) ? autumn_leaf : leaf, ph, g, 8);
            } else {
                const float bh = std::min(room, g(.72F, 1.18F));
                if (bh > .48F)
                    broadleaf(m, at, wood, g.chance(.28F) ? autumn_leaf : leaf, bh, g, 1.12F);
            }
        });
    // Angular boulders and ground scrub tufts in natural clusters.
    scatter(
        g, 19000, low, high, .20F, [&](P2 p) { return free(p, .24F, .18F); },
        [&](P2 p) {
            const auto foot = lift(p, land.at(p) - .03F);
            if (g.chance(n == 1 ? .16F : .50F)) {
                const float size = g(.055F, .24F);
                m.use(stone);
                boulder(m, foot, {size * 1.15F, size * .85F, size * .72F}, g, 8, .42F);
            } else if (desert && g.chance(.18F)) {
                barrel_cactus(m, land.frame(p, g(0, 6), 1.F, .02F), cactus_mat, g(.07F, .11F), g);
            } else
                tuft(m, foot, g.chance(.46F) ? gold : leaf, g(.08F, .19F), g);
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
