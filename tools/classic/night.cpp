#include "circuits.hpp"
#include "props.hpp"

#include <array>
#include <cmath>
#include <span>

namespace studio::classic {
namespace {
struct Corner {
    float u, v, radius, width;
};
struct Rise {
    P2 from, to; // flat part of the deck, reached in driving order
    float up, down, height;
    bool bridge{};
};
float where(const Path &path, P2 p) { return path.where(uv(p.x, p.y)); }

float after(float s, float a, float length) {
    const float d = s - a;
    return d - std::floor(d / length) * length;
}

// Layout coordinates follow the approved HUD drawings. Positive v points
// up the screen. Heights are in world units, independent of the map scale.
struct Station {
    float x, y, z, width;
};

struct Night {
    P2 landmark;
    int ground, rock, rail, light;
    float spacing;
};

constexpr Night nights[]{
    {{5.6F, 16.2F}, 0x3b3d4a, 0x6f6978, 0xb8522a, 0xffcc88, 3.2F},  // 06 Cable Pass
    {{8.5F, 5.8F}, 0x323d46, 0x6a6e74, 0x346f84, 0xa8d8f8, 3.1F},   // 07 Tidal Gates
    {{-2.2F, 1.6F}, 0x514338, 0x8a7864, 0xb68632, 0xffc66e, 3.3F},  // 08 Knotwork
    {{5.0F, 12.2F}, 0x2a3b34, 0x5c646c, 0x4b7f72, 0xc2e4df, 3.3F},  // 09 Timber Crest
    {{-10.4F, 2.1F}, 0x3d3c48, 0x696b78, 0x9e3a3e, 0xffdca8, 3.2F}, // 10 Cutter Yard
};

constexpr float scale = .34F;
P2 map_point(float x, float y) { return uv((x - 50.F) * scale, (50.F - y) * scale); }

Path ribbon(std::span<const Station> stations, bool closed = true) {
    std::vector<Knot> knots;
    for (const auto &p : stations) {
        const auto xy = map_point(p.x, p.y);
        knots.push_back({xy.x, xy.y, p.z, p.width});
    }
    return Path::smooth(std::move(knots), closed, 2.1F);
}

// One climb, a level summit and a steady descent along five shelves.
constexpr Station cable[]{
    {13,72,0,1.80F}, {14,56,0,1.8F}, {16,31,1.05F,1.54F}, {20,12,1.90F,1.42F},
    {32,6,2.1F,1.37F}, {65,8,2.1F,1.28F}, {79,16,2.05F,1.18F}, {78,24,1.96F,1.04F},
    {68,29,1.85F,1.21F}, {43,26,1.65F,1.4F}, {34,28,1.56F,1.28F}, {31,36,1.49F,1.12F},
    {38,43,1.39F,1.25F}, {81,46,1.16F,1.52F}, {93,52,1.06F,1.56F}, {90,62,.98F,1.38F},
    {78,66,.90F,1.21F}, {42,62,.73F,1.25F}, {29,64,.64F,1.17F}, {28,73,.56F,1.07F},
    {39,78,.45F,1.16F}, {65,82,.31F,1.31F}, {68,90,.17F,1.25F}, {58,95,.09F,1.18F},
    {28,93,0,1.48F}, {14,87,0,1.8F},
};

// The two shores share the causeway. Both intersections are flat through
// the entire width of the fork, including the part where the pavements overlap.
constexpr Station tidal[]{
    {46,57,0,1.84F}, {45,70,0,1.84F}, {42,82,0,1.9F}, {30,94,0,1.6F},
    {13,87,.15F,1.43F}, {6,68,.71F,1.5F}, {7,40,.06F,1.58F}, {17,28,0,1.41F},
    {28,29,0,1.16F}, {32,17,0,1.05F}, {42,7,0,1.44F}, {53,18,0,1.83F},
    {60,34,0,1.76F}, {56,45,0,1.8F},
};
constexpr Station east[]{
    {42,82,0,1.8F}, {56,92,0,1.32F}, {83,87,.28F,1.2F}, {94,73,.55F,1.09F},
    {91,57,.39F,1.21F}, {81,51,.22F,1.27F}, {73,42,.18F,1.4F}, {77,24,.05F,1.52F},
    {68,11,0,1.64F}, {53,18,0,1.78F},
};

// One long deck slips over the two short roads on the west side of the yard.
constexpr Station yard[]{
    {80,78,0,1.75F}, {66,89,0,1.75F}, {49,94,.3F,1.63F}, {39,84,.87F,1.51F},
    {36,70,1.18F,1.44F}, {42,56,1.18F,1.44F}, {58,42,1.18F,1.38F}, {76,26,1.14F,1.3F},
    {83,14,.95F,1.26F}, {73,5,.67F,1.38F}, {61,10,.4F,1.48F}, {48,23,.18F,1.58F},
    {36,30,0,1.61F}, {15,31,0,1.72F}, {6,41,0,1.75F}, {9,58,0,1.78F},
    {19,76,0,1.61F}, {55,74,0,1.52F}, {72,64,0,1.55F}, {87,52,0,1.27F},
    {94,56,0,1.35F}, {92,68,0,1.64F},
};
constexpr Station shortcut[]{
    {6,45,0,1.62F}, {8,51,0,1.58F}, {15,53,0,1.36F}, {21,51,0,1.1F},
    {25,45,0,1.14F}, {30,39,0,1.10F}, {37,40,0,1.18F}, {48,49,0,1.21F},
    {56,54,0,1.12F}, {62,62,0,1.27F}, {72,62,0,1.50F}, {80,57,0,1.54F},
};

// The three lobes of the drawing are a single curve. Give the two high
// sections their own flat decks and let the grade solver round the transitions.
Path knotwork() {
    std::vector<Knot> knots;
    constexpr int count = 504;
    for (int i = 0; i < count; ++i) {
        const float a = static_cast<float>(i) * 2.F * pi / count;
        const float y = 51.F + 15.F * (std::cos(a) - 2.F * std::cos(2.F * a));
        const float x = 40.F + 15.F * (std::sin(a) + 2.F * std::sin(2.F * a)) +
                        .21F * y + 4.F * std::cos(2.F * a);
        const auto p = map_point(x, y + 4.F * std::sin(3.F * a));
        const float position = .5F * static_cast<float>(i);
        const float rise = smooth(63.F, 98.F, position);
        const float fall = 1.F - smooth(183.F, 226.F, position);
        const float z = 1.19F * rise * fall;
        const float width = 1.12F + .65F * smooth(74.F, 113.F, position) *
                                     (1.F - smooth(135.F, 180.F, position)) +
                            .30F * (1.F - smooth(22.F, 48.F, position)) +
                            .30F * smooth(201.F, 235.F, position);
        knots.push_back({p.x, p.y, z, width});
    }
    return Path::points(std::move(knots), true);
}

constexpr Corner timber[]{{-12,-9,2.5F,1.41F},{8,-8,2.7F,1.33F},{12,-4,3.2F,1.88F},
                          {-6.4F,-4,2.1F,1.59F},{-10,1.3F,2.4F,1.18F},{8.2F,1.3F,2.4F,1.18F},
                          {11,7.8F,2.6F,1.45F},{1,11,2.7F,1.36F},{-6,8.8F,3.1F,1.28F},
                          {4.6F,-15,2.8F,1.34F},{-7.5F,-15,2.7F,1.38F},
                          {-13.5F,-12.4F,2.5F,1.4F}};
constexpr Rise timber_rises[]{{{-3.8F,3.87F},{2.3F,-9.84F}, 8.5F, 7.1F, 1.12F, true},
                              {{-2.1F,-8.51F},{2.1F,-8.29F}, 5.8F, 5.2F, .30F}};

Path forest() {
    std::vector<Knot> corners;
    for (const auto &p : timber)
        corners.push_back(at_uv(p.u, p.v, 0.F, p.width, p.radius));
    const auto plan = Path::corners(std::move(corners), true, .56F);
    const float length = plan.length();
    const int count = static_cast<int>(std::ceil(length / .05F));
    std::vector<Knot> profile;
    for (int i = 0; i < count; ++i) {
        const float s = length * static_cast<float>(i) / static_cast<float>(count);
        const auto p = plan.at(s);
        float z = 0.F;
        float width = p.width;
        for (const auto &rise : timber_rises) {
            const float from = where(plan, rise.from);
            const float run = after(where(plan, rise.to), from, length);
            const float a = after(s, from - rise.up, length) - rise.up;
            z += rise.height * smooth(-rise.up, 0.F, a) *
                 (1.F - smooth(run, run + rise.down, a));
            if (rise.bridge) {
                const float taper = smooth(-1.65F, 0.F, a) *
                                    (1.F - smooth(run, run + 1.65F, a));
                width = mix(width, .92F, taper);
            }
        }
        const float grid_weight = 1.F - smooth(2.1F, 3.F,
            std::abs(std::remainder(s - where(plan, {6.4F,-4}), length)));
        profile.push_back({p.p.x, p.p.y, z, mix(width, 1.70F, grid_weight)});
    }
    return Path::points(std::move(profile), true);
}

void fork(Track &t, std::span<const Station> stations, float shoulder, bool rough_lane = false) {
    auto &main = t.roads.front();
    const auto at = [&](const Station &p) { return main.path.where(map_point(p.x, p.y)); };
    const float a = at(stations.front()), b = at(stations.back());
    const auto start = main.path.at(a), end = main.path.at(b);
    std::vector<Knot> knots{{start.p.x, start.p.y, start.p.z, stations.front().width}};
    for (const auto &p : stations.subspan(1, stations.size() - 2)) {
        const auto xy = map_point(p.x, p.y);
        knots.push_back({xy.x, xy.y, p.z, p.width});
    }
    knots.push_back({end.p.x, end.p.y, end.p.z, stations.back().width});
    Grade grade{.hold = .12F, .upright = .18F};
    grade.keep = {{flat(start.p), 2.7F}, {flat(end.p), 2.7F}};
    auto path = Path::smooth(std::move(knots), false, 1.8F).graded(grade);
    auto &cut = t.road("alternate road", path.joined(main.path));
    cut.extra_left.base(shoulder);
    cut.extra_right.base(shoulder);
    if (rough_lane) {
        // Coarse gravel dogleg before and after the viaduct underpass: shorter
        // distance traded for lower grip so the boosted outer road wins cleanly,
        // while keeping tarmac under the bridge so cars cross without long occlusion.
        const float len = cut.path.length();
        const float cross = cut.path.where(uv(-3.13F, 1.98F));
        cut.rough.set(len * .10F, cross - 3.6F, 1.F);
        cut.rough.set(cross + 2.6F, len * .88F, 1.F);
    }
    // The studio trims the collision edges at the exact same-height overlap.
    t.branches.push_back({1, a, b, {}});
}

template <int Index> void prepare(Work &w) {
    auto &t = w.track;
    const auto flat_floor = [](V &p) { if (std::abs(p.z) < .0006F) p.z = 0.F; };
    for (auto &p : t.vertices) flat_floor(p);
    for (auto &wall : t.walls)
        for (auto &p : wall.points) flat_floor(p);
    place_grid(t);
}

template <int Index> void layout(Work &w) {
    auto &t = w.track;
    t.extent = 22;
    t.theme = Index == 1 || Index == 4 ? 2 : 4;
    // Tidal Gates (77 u) runs 2 laps; the long 128-156 u circuits run 1 lap
    // so every race hits the snappy 35-65 s Asphalt Duell window.
    t.laps = (Index == 1) ? 2 : 1;
    t.route_minimap = true;
    t.fall = [](P2) { return -1.20F; };
    w.margin_x = 410;
    w.margin_y = 275;
    Path plan;
    P2 start;
    Grade grade{.hold = .12F, .upright = .18F};
    if constexpr (Index == 0) {
        plan = ribbon(cable);
        start = map_point(13,72);
    } else if constexpr (Index == 1) {
        plan = ribbon(tidal);
        start = map_point(45,64);
        grade.hold = .23F;
        grade.keep = {{map_point(42,82), 2.7F}, {map_point(53,18), 2.7F},
                      {map_point(22,28), 3.F}, {map_point(35,14), 4.F}};
    } else if constexpr (Index == 2) {
        plan = knotwork();
        start = map_point(46,6);
    } else if constexpr (Index == 3) {
        plan = forest();
        start = uv(6.4F,-4);
        grade.hold = .29F;
        grade.upright = .12F;
    } else {
        plan = ribbon(yard);
        start = map_point(80,78);
        grade.keep = {{map_point(6,45), 2.7F}, {map_point(80,57), 2.7F}};
    }
    grade.keep.push_back({start, 2.2F});
    auto &road = t.road("night circuit", plan.graded(grade));
    const auto &path = road.path;
    t.start = path.where(start);
    road.extra_left.base(.13F);
    road.extra_right.base(.13F);
    const auto deck = [&](P2 a, P2 b) {
        road.level.set(path.where(a), path.where(b), 1.F);
    };
    if constexpr (Index == 0)
        t.boosters(road, path.where(map_point(14,53)), .12F, 3);
    if constexpr (Index == 2) {
        deck(map_point(41,58), map_point(33,24));
        deck(map_point(67,23), map_point(48,80));
        t.boosters(road, path.where(map_point(78,78)), -.10F, 3);
    }
    if constexpr (Index == 3) {
        deck(uv(-3.8F,3.87F), uv(2.3F,-9.84F));
        // Leave room for the wider cars to unwind the last turn onto the grid.
        road.extra_left.set(where(path, {10,-6}), where(path, {8.5F,-4}), .24F, 1.25F);
    }
    if constexpr (Index == 4) {
        // Carry the entire raised north shelf as a real viaduct on piers (no cliff wall).
        deck(map_point(39,84), map_point(80,19));
        t.boosters(road, path.where(map_point(46,75)), .06F, 3);
    }
    for (float f : {.12F,.26F,.40F,.54F,.68F,.82F,.94F})
        t.checkpoints.push_back(t.onto(t.start + f * path.length()));
    if constexpr (Index == 2) {
        t.checkpoints.clear();
        for (float f : {.06F,.18F,.32F,.42F,.54F,.67F,.82F,.92F})
            t.checkpoints.push_back(t.onto(t.start + f * path.length()));
    }
    if constexpr (Index == 3) {
        t.checkpoints.clear();
        for (const P2 p : {P2{-6.65F,-3.8F}, P2{6.4F,1.32F}, P2{8.4F,8.6F},
                           P2{-3.7F,9.65F}, P2{3.84F,-11.7F}, P2{-5.F,-15.F}, P2{-8.8F,-8.9F}})
            t.checkpoints.push_back(where(path, p));
    }
    if constexpr (Index == 1) {
        fork(t, east, 0.F, false);
        // Give the east bend some recovery room without widening either gate.
        auto &shore = t.roads.back();
        const float from = shore.path.where(map_point(80,51));
        const float to = shore.path.where(map_point(71,36));
        shore.extra_left.set(from, to, .08F, 1.6F);
        shore.extra_right.set(from, to, .08F, 1.6F);
    }
    if constexpr (Index == 4)
        fork(t, shortcut, .1F, true);
}

int lit(Work &w, int color, float strength) {
    return w.scene.add(glowing(rgb(color), strength, rgb(color) * .15F));
}

void grid_marks(Work &w, int rail, int pale, int dark, int post) {
    auto &t = w.track;
    const auto &road = t.route();
    auto &m = w.mesh();
    const auto start = road.path.at(t.start);
    const int far = to_uv(start.left()).y >= 0.F ? 1 : -1;
    // Pure E/W roads show an overhead arch edge-on; use a camera-facing truss tower there.
    const bool end_on = std::abs(to_uv(start.way).x) > .92F;
    const int timing = checker(w);
    if (!end_on) {
        // Proper illuminated start gantry arch over E/W and diagonal grids.
        start_gantry(
            w, {.post = post, .board = rail, .checks = timing, .lamp = dark, .height = .50F});
        w.scene.lights.push_back({start.beside(0, .55F), rgb(0xffe0b0) * .55F, 3.2F, .04F});
    } else {
        // On N/S grids an end-on gantry would stack its lamps; build a tall
        // cantilevered steel truss signal tower facing the camera cleanly.
        const float side = static_cast<float>(far) * (road.half(t.start, far) + .42F);
        const auto f = place(road.on(t.start, side), uv_yaw);
        m.use(post);
        for (float x : {-.22F, .22F}) {
            m.box(f, {x - .022F, -.03F, -.22F}, {x + .022F, .03F, .38F});
            m.rod(f.at({x, 0, .05F}), f.at({-x, 0, .28F}), .01F, 5);
        }
        m.use(rail).box(f, {-.30F, -.04F, .10F}, {.30F, .04F, .37F});
        m.use(dark).box(f, {-.26F, -.065F, .13F}, {.26F, -.03F, .34F});
        lamp_row(w, f.at({-.166F, -.085F, .21F}), f.dir({.11F, 0, 0}), dark);
        w.scene.lights.push_back({f.at({0, -.25F, .42F}), rgb(0xffe0b0) * .48F, 2.8F, .04F});
    }
    stripe(m, road, on_road(w.scene, timing), t.start - .072F, t.start + .072F, 0.F, start.width);
    for (int i = 0; i < places; ++i) {
        const auto [s, side] = grid(t, i);
        const auto stem = road.path.at(s);
        const auto p = seated(t, {s, side});
        for (float x : {-.37F, .09F}) {
            for (float y : {-.13F, .13F}) {
                const auto corner = flat(p) + stem.way * x + stem.left() * y;
                if (t.floors(corner).empty() || road.path.nearest(corner).distance >
                                                  stem.width * .5F - .035F)
                    throw std::runtime_error("night grid exceeds pavement");
            }
        }
        stripe(m, road, pale, s - .014F, s + .006F, side, .218F);
        for (float y : {side - .10F, side + .10F})
            stripe(m, road, pale, s - .11F, s, y, .018F);
    }
}

void landmark(Work &w, const Land &land, int index, const Night &spec, int wall, int roof, int pale,
              int dark, int glow, int wood) {
    auto &m = w.mesh();
    auto &s = w.scene;
    const CarParts cars = car_parts(w, true);
    const int truck_body = s.add(gloss(rgb(0x9a4834), .14F));
    const int rust_box = s.add(corrugated(rgb(0x7c342e), .035F, .38F));
    const int blue_box = s.add(corrugated(rgb(0x2b4e6e), .035F, .32F));
    const int olive_box = s.add(corrugated(rgb(0x3a523c), .035F, .35F));
    P2 p = uv(spec.landmark.x, spec.landmark.y);
    const P2 origin = p;
    for (const P2 shift : {P2{0, 0}, P2{0, 1.F}, P2{1.F, 1.F}, P2{-1.F, 1.F},
                           P2{0, 2.F}, P2{-1.F, 2.F}}) {
        p = origin + uv(shift.x, shift.y);
        if (land.gap(p) > 1.05F && land.room(p) > .55F) break;
    }
    if (land.gap(p) < 1.05F || land.room(p) < .55F) return;
    const auto f = land.frame(p, uv_yaw, 1.F, .04F);
    if (index == 0) {
        // Cable Pass summit lift station + 3 hillside cableway pylons and cables!
        const float summit = w.track.route().path.at(
            w.track.route().path.where(map_point(65,8))).p.z;
        const auto station = place(lift(p, summit - .05F), uv_yaw);
        m.use(wall).box(station, {-.84F, -.42F, -2.0F}, {.84F, .42F, .06F});
        m.use(dark).box(station, {-.72F, -.34F, .05F}, {.72F, .34F, .56F});
        m.use(roof).box(station, {-.84F, -.42F, .56F}, {.84F, .42F, .64F});
        for (float x : {-.52F, -.18F, .18F, .52F})
            m.use(glow).box(station, {x - .12F, -.36F, .20F}, {x + .12F, -.34F, .38F});
        for (float x : {-.50F, .50F}) {
            m.use(pale).box(station, {x - .03F, .08F, .60F}, {x + .03F, .15F, 1.08F});
            m.use(dark).cylinder(station.moved({x, .115F, 1.04F}), .14F, .06F, 16);
        }
        m.use(dark).box(station, {-.58F, .08F, 1.04F}, {.58F, .15F, 1.09F});
        s.lights.push_back({station.at({0, -.58F, .65F}), rgb(spec.light) * .65F, 3.2F, .04F});
        // Cableway pylons climbing from the summit station along the visible north ridge.
        V prev_l = station.at({-.50F, .12F, 1.06F});
        V prev_r = station.at({.50F, .12F, 1.06F});
        for (const P2 tower_uv : {P2{1.2F, 16.4F}, P2{-3.8F, 16.6F}}) {
            const P2 tp = uv(tower_uv.x, tower_uv.y);
            if (land.gap(tp) < .65F || land.room(tp) < 1.10F) continue;
            const auto tf = land.frame(tp, uv_yaw, 1.F, .06F);
            const float th = 1.05F;
            m.use(pale);
            for (float x : {-.10F, .10F})
                for (float y : {-.08F, .08F})
                    m.rod(tf.at({x * 1.4F, y * 1.4F, -.1F}), tf.at({x * .6F, y * .6F, th}), .018F,
                          6);
            m.box(tf, {-.42F, -.04F, th - .04F}, {.42F, .04F, th + .03F});
            const V cur_l = tf.at({-.36F, 0, th}), cur_r = tf.at({.36F, 0, th});
            m.use(dark);
            m.rod(prev_l, cur_l, .012F, 5);
            m.rod(prev_r, cur_r, .012F, 5);
            prev_l = cur_l, prev_r = cur_r;
        }
        return;
    }
    if (index == 1) {
        // Tidal Gates harbor terminal on solid dock apron: stacked containers + gantry crane.
        m.use(pale).box(f, {-1.25F, -.65F, -.55F}, {1.25F, .65F, .02F});
        container(m, f.moved({-.62F, -.12F, .02F}), blue_box, pale, 1.15F);
        container(m, f.moved({.12F, -.12F, .02F}), rust_box, pale, 1.15F);
        container(m, f.moved({-.62F, -.12F, .31F}), olive_box, pale, 1.12F);
        container(m, f.moved({.78F, .10F, .02F}).turned(.08F), blue_box, pale, 1.15F);
        // Harbor crane legs + illuminated cross-beam.
        m.use(roof);
        for (float x : {-.95F, .95F}) {
            m.rod(f.at({x, -.42F, 0}), f.at({x * .85F, 0, .92F}), .032F, 6);
            m.rod(f.at({x, .42F, 0}), f.at({x * .85F, 0, .92F}), .032F, 6);
        }
        m.box(f, {-1.15F, -.06F, .88F}, {1.15F, .06F, .96F});
        m.use(glow).box(f, {-.22F, -.12F, .78F}, {.22F, .12F, .88F});
        s.lights.push_back({f.at({0, -.3F, .85F}), rgb(0xffd090) * .55F, 2.8F, .04F});
        return;
    }
    if (index == 2) {
        // Knotwork quarry pump-house + weathered silos + overhead steel pipes + truck.
        house(m, f.moved({-.55F, .08F, 0}), {.82F, .46F, .38F}, wall, roof, glow, pale, .22F, .03F);
        m.use(wall).box(f.moved({.42F, 0, 0}), {-.48F, -.30F, -.15F}, {.48F, .30F, .20F});
        for (float x : {.10F, .42F, .74F}) {
            m.use(pale).cylinder(f.moved({x, 0, .18F}), .14F, .42F, 14);
            m.use(dark).cylinder(f.moved({x, 0, .57F}), .15F, .04F, 14);
        }
        m.use(dark).rod(f.at({-.15F, 0, .36F}), f.at({.74F, 0, .48F}), .028F, 8);
        const P2 tp = p + uv(.95F, -.55F);
        if (land.gap(tp) > .55F && land.room(tp) > .4F)
            vehicle(m, land.frame(tp, uv_yaw - .3F, 1.F, .01F), Vehicle::truck, truck_body, cars);
    } else if (index == 3) {
        // Timber Crest moonlit sawmill lodge + log stacks + parked logging truck.
        house(m, f, {1.12F, .52F, .44F}, wood, roof, glow, pale, .34F, .045F);
        house(m, f.moved({.95F, .12F, 0}), {.56F, .36F, .28F}, wood, dark, glow, pale, .24F, .03F);
        // Stacked timber logs beside the mill.
        m.use(wood);
        for (int row = 0; row < 3; ++row)
            for (int c = 0; c < 4 - row; ++c) {
                const float x = -.85F + (.12F * static_cast<float>(c) + .06F * static_cast<float>(row));
                const float z = .05F + .095F * static_cast<float>(row);
                m.rod(f.at({x, -.32F, z}), f.at({x, .32F, z}), .052F, 8);
            }
        const P2 tp = p + uv(-1.15F, -.48F);
        if (land.gap(tp) > .55F && land.room(tp) > .4F)
            vehicle(m, land.frame(tp, uv_yaw + .15F, 1.F, .01F), Vehicle::truck, truck_body, cars);
    } else {
        // Cutter Yard signal house + rail siding + organized double-stacked containers!
        house(m, f, {1.05F, .58F, .44F}, wall, roof, glow, pale, .20F, .04F);
        for (float x : {-.36F, .36F})
            m.use(dark).cylinder(f.moved({x, .14F, .46F}), .052F, .44F, 8);
        const auto siding = f.moved({.2F, .78F, .015F});
        for (int i = -12; i <= 12; ++i)
            m.use(wood).box(siding.moved({.15F * static_cast<float>(i), 0, 0}),
                            {.045F, .32F, .025F});
        for (float y : {-.105F, .105F})
            m.use(pale).box(siding, {-1.85F, y - .014F, .02F}, {1.85F, y + .014F, .04F});
        container(m, siding.moved({-.85F, 0, .04F}), blue_box, pale, 1.05F);
        container(m, siding.moved({-.05F, 0, .04F}), rust_box, pale, 1.05F);
        container(m, siding.moved({.75F, 0, .04F}), olive_box, pale, 1.05F);
        container(m, siding.moved({-.05F, 0, .30F}), blue_box, pale, 1.02F);
    }
    s.lights.push_back({f.at({0, -.52F, .48F}), rgb(spec.light) * .52F, 2.4F, .04F});
}

// Collision layers split a wall at the entrance and exit of a bridge.
// Follow the matching endpoints before sweeping its visible profile.
std::vector<Line3> wall_lines(const Track &track) {
    std::vector<Wall> pending = track.walls;
    std::vector<Line3> lines;
    // A fork places successive ends a few centimetres apart on either side
    // of the joint. Stitch those ends in travel order, across layers too.
    constexpr float joint = .22F;
    while (!pending.empty()) {
        Wall wall = std::move(pending.back());
        pending.pop_back();
        while (!wall.closed) {
            auto next = pending.end();
            float nearest = joint;
            for (auto part = pending.begin(); part != pending.end(); ++part) {
                if (part->closed) continue;
                const float gap = length(wall.points.back() - part->points.front());
                if (gap < nearest) {
                    next = part;
                    nearest = gap;
                }
            }
            if (next == pending.end()) {
                const float gap = length(wall.points.front() - wall.points.back());
                if (wall.points.size() > 2 && gap < joint) {
                    if (gap < .001F) wall.points.pop_back();
                    wall.closed = true;
                }
                break;
            }
            const auto first = next->points.begin() + (nearest < .001F ? 1 : 0);
            wall.points.insert(wall.points.end(), first, next->points.end());
            pending.erase(next);
        }
        lines.push_back(beside(wall, .012F));
    }
    return lines;
}

// Both meshes cover the same flat patch at a junction. Use the interior of
// their union for the asphalt and stripe only its exposed boundary.
V pavement(const Road &road, V point) {
    const auto near = road.path.nearest(flat(point), 2.F, &point.z);
    if (near.distance > 1.5F || std::abs(point.z - near.z) > .04F ||
        near.distance > std::abs(near.side) + .015F)
        return {0, 2.F, 0};
    return {near.s, near.side, near.width};
}

float inside_edge(V surface) { return surface.z * .5F - std::abs(surface.y); }

template <int Index> void dress(Work &w) {
    constexpr const auto &spec = nights[Index];
    auto &s = w.scene;
    auto &m = w.mesh();
    const auto &t = w.track;
    const auto &road = t.route();
    const auto &path = road.path;
    // Moonlit key from the front-right (matching the game's dynamic car shadow)
    // with deeper contrast and warm/cool lamp pools along the road.
    sun(s, 36.F + 3.F * Index, 34.F, {.34F, .38F, .50F},
        {.08F, .13F, .22F}, {.16F, .20F, .29F}, .020F);
    s.exposure = 1.48F;
    s.contrast = 1.12F;
    s.saturation = 1.05F;
    s.bounce_scale = .55F;
    s.bloom = .20F;
    s.bloom_from = .80F;
    w.shadow_color = 0x2a2844;
    const auto earth = dirt(rgb(spec.ground), rgb(spec.ground) * .42F, .12F);
    const auto granite = rock(rgb(spec.rock), rgb(spec.rock) * .34F, 1.25F);
    const int ground = s.add([=](const Hit &h, Look &look) {
        earth(h, look);
        const float fine = noise(h.p.x * 58.F, h.p.y * 58.F, 19);
        look.color *= .78F + .38F * fine;
        bump(look, h.p, .012F, .055F,
             [](V q) { return fbm(q.x * 13.F, q.y * 13.F, 4, 7) + .3F * noise(q.x * 48.F, q.y * 48.F, 3); });
        float stone = smooth(.93F, .66F, h.n.z);
        if constexpr (Index == 0)
            stone = std::max(stone, smooth(.48F, 1.38F, h.p.z));
        if constexpr (Index == 1)
            stone = std::max(stone, smooth(-.02F, -.22F, h.p.z) * .65F); // wet rocky seabed/quay
        if (stone > 0.F) {
            Look rlook = look;
            granite(h, rlook);
            look.color = mix(look.color, rlook.color, stone);
            look.n = unit(mix(look.n, rlook.n, stone));
        }
    });
    const int rock_face = s.add(rock(rgb(spec.rock), rgb(spec.rock) * .36F, 1.4F));
    const int dark = s.add(metal(rgb(0x2d323c), .14F, .38F));
    const int steel = s.add(metal(rgb(0x7c828c), .22F, .36F));
    const int rail_accent = s.add(metal(rgb(spec.rail), .18F, .38F));
    const int pale = road_paint(s, rgb(0xf0e4c4), .12F, .09F);
    const int front_lamp = lit(w, spec.light, 3.8F);
    const int harbor_lamp = Index == 1 ? lit(w, 0xffc27a, 3.8F) : front_lamp;
    const int guide_lamp = lit(w, Index == 1 ? 0xffbb72 : 0xaddcff, 1.35F);
    const int wood = s.add(bark(rgb(0x5c4836)));
    const int leaves_ = s.add(leaves(rgb(0x274c3e), rgb(0x1b2e33), .12F));
    Land land(t,
              [&](P2 p) {
                  const float rolling = fbm(p.x * .55F, p.y * .55F, 4, 32 + Index) - .5F;
                  if constexpr (Index == 1) {
                      // Natural harbor basin with irregular coastline under a flat water plane.
                      const auto q = to_uv(p);
                      const float coast =
                          std::hypot(q.x * .085F, (q.y + .5F) * .095F) +
                          .16F * (fbm(p.x * .38F, p.y * .38F, 4, 19) - .5F);
                      return mix(-.46F, .18F + rolling * .38F, smooth(.62F, 1.15F, coast));
                  }
                  if constexpr (Index == 0) {
                      const auto q = to_uv(p);
                      return -.26F + 2.15F * smooth(-12.F, 13.F, q.y) + rolling * .55F;
                  }
                  return -.30F + rolling * (Index == 2 ? 1.10F : .72F);
              },
              .12F, .72F);
    // Keep terrain natural under bridges/viaducts (eliminates styrofoam cliff walls).
    for (const auto &span : road.level.spans())
        land.skip("night circuit", span.from, span.to);
    const float extent = t.extent + 7.5F;
    land.lay(m, ground, {-extent, -extent}, {extent, extent}, .105F);

    // Keep the terrain cell cleanly below road shoulders and open under bridges.
    for (auto &vertex : m.vertices) {
        const auto p = flat(vertex.p);
        constexpr float bed = 0.F;
        for (const auto &piece : t.roads) {
            auto near = piece.path.nearest(p, 2.1F);
            if (near.distance > 1.58F) continue;
            if (near.z > .40F) {
                const auto low = piece.path.nearest(p, 2.2F, &bed);
                if (low.distance < low.width * .5F + .50F && low.z + .32F < near.z)
                    near = low;
            }
            const int side = near.side >= 0.F ? 1 : -1;
            const float half = piece.half(near.s, side);
            const float verge = near.distance - half;
            if (verge > .47F) continue;
            const auto place = piece.path.at(near.s);
            const float raised = smooth(.2F, .95F, place.p.z) *
                                 (piece.level.at(near.s, piece.path.length()) > .5F ? 1.F : 0.F);
            const float rim = piece.on(near.s, std::clamp(near.side, -half, half)).z;
            const float ceiling = mix(rim - .085F, std::min(rim - .38F, -.24F), raised);
            vertex.p.z = std::min(vertex.p.z, ceiling + 1.2F * smooth(.25F, .47F, verge));
        }
    }

    // Real flat reflective harbor water plane on Tidal Gates (Index == 1).
    // Capture `land` by value (shared_ptr table) so the shader outlives dress().
    if constexpr (Index == 1) {
        const int sea = s.add([land](const Hit &h, Look &look) {
            const P2 p = flat(h.p);
            const float depth = clamp01((-.14F - land.quick(p)) * 2.8F);
            const float swell = fbm(p.x * 1.4F + p.y * .5F, p.y * 1.6F, 4, 21);
            V c = mix(rgb(0x1f5266), rgb(0x091d2e), std::pow(depth, .65F));
            c *= .78F + .35F * swell;
            const float shore = std::abs(land.quick(p) + .14F);
            const float foam = smooth(.055F, .006F, shore) * (.5F + .5F * noise(p.x * 14.F, p.y * 14.F, 7));
            c = mix(c, rgb(0x88a8b8), foam * .52F);
            look.color = c;
            bump(look, h.p, .022F, .020F,
                 [](V q) { return fbm(q.x * 5.5F, q.y * 8.5F, 3, 6) + .35F * noise(q.x * 24.F, q.y * 30.F, 2); });
            const float fresnel = std::pow(1.F - clamp01(dot(h.view, look.n)), 3.F);
            look.mirror = (.12F + .34F * fresnel) * (1.F - foam);
            look.rough = .06F;
            look.shine = .75F * (1.F - foam);
            look.shine_size = 85.F;
        });
        m.use(sea).flat({{-extent, -extent, -.14F}, {extent, -extent, -.14F},
                         {extent, extent, -.14F}, {-extent, extent, -.14F}});
    }

    Asphalt surface;
    surface.color = rgb(Index == 0 || Index == 2 ? 0x4c4b52 : 0x4a5058);
    surface.marks.edge = .024F;
    surface.marks.edge_in = .094F;
    surface.marks.centre = 0;
    surface.patches = .52F;
    surface.cracks = .36F;
    surface.grain = 1.05F;
    surface.shine = Index == 1 || Index == 4 ? .16F : .07F;
    const auto asphalt_ = asphalt(surface);
    const auto coarse_lane = dirt(rgb(0x6e645a), rgb(0x3a3430), .55F);
    const auto apron = dirt(rgb(Index == 1 || Index == 4 ? 0x5c636c : 0x7a736a),
                            rgb(spec.ground) * .55F, 0.F);
    const int fascia = s.add(concrete(rgb(0x6e737b), .30F));
    const int pier = s.add(concrete(rgb(0x736e68), .40F));
    const auto *branch = t.branches.empty() ? nullptr : &t.roads.at(t.branches.front().road);
    for (const auto &piece : t.roads) {
        const auto *other = &piece == &road ? branch : &road;
        const auto *current = &piece;
        const bool is_coarse = Index == 4 && &piece != &road;
        const int painted = s.add([=](const Hit &h, Look &look) {
            Hit sample = h;
            if (branch && std::abs(h.t.y) < 2.F) {
                const V adjacent = pavement(*other, h.p);
                if (inside_edge(adjacent) > -.2F) {
                    const V own = pavement(*current, h.p);
                    sample.t = inside_edge(own) > inside_edge(adjacent) ? own : adjacent;
                }
            }
            const float edge = inside_edge(sample.t);
            if (edge < 0.F) {
                apron(h, look);
            } else if (edge < .061F) {
                const bool pale_stripe = fract(sample.t.x * 1.9F) < .52F;
                const float grime = .78F + .26F * noise(h.p * 52.F);
                look.color = rgb(pale_stripe ? 0xe4dfd4 : 0xa82e24) * grime;
                look.glow = look.color * (pale_stripe ? .06F : .02F);
            } else if (is_coarse &&
                       current->rough.at(sample.t.x, current->path.length()) > .5F) {
                // Visually distinct coarse gravel/cobble service lane on Cutter Yard shortcut.
                coarse_lane(sample, look);
            } else {
                asphalt_(sample, look);
                bump(look, h.p, .009F, .0045F, [](V q) { return noise(q.x * 50.F, q.y * 50.F, 13); });
            }
        });
        // The side road ends flush with the main road. A slab end there
        // casts a diagonal shadow across the meeting point.
        pave(m, piece, painted, {.thick = &piece == &road ? .065F : 0.F});
        for (const auto &span : piece.level.spans()) {
            // Leaner deck fascia on Timber Crest keeps lower-road occlusion well below 0.85 s.
            const float beyond = Index == 3 ? .020F : .042F;
            const float thick = Index == 3 ? .085F : .125F;
            pave(m, piece, fascia, {.from = span.from, .to = span.to, .lift = -.012F,
                                   .beyond = beyond, .thick = thick});
            for (float at = span.from + .45F; at < span.to - .25F; at += 2.2F) {
                const auto mid = piece.path.at(at);
                for (const float side : {-1.F, 1.F}) {
                    const auto q = mid.frame(side * .45F, -.12F);
                    const auto low = flat(q.o);
                    if (std::ranges::any_of(t.floors(low), [&](const auto &f) { return f.z + .38F < q.o.z; }))
                        continue;
                    bool clear = true;
                    for (const float x : {-.18F,.18F})
                        for (const float y : {-.19F,.19F})
                            for (const auto &f : t.floors(flat(q.at({x,y,0}))))
                                clear &= f.z + .24F >= q.o.z;
                    if (clear)
                        m.use(pier).box(q, {-.13F,-.12F,-1.7F}, {.13F,.12F,0.F});
                }
            }
        }
    }
    for (const auto &line : wall_lines(t)) {
        if constexpr (Index == 2) {
            kerb(m, line, fascia, .062F, .058F);
        } else {
            const float rail_h = Index == 4 ? .045F : Index == 3 ? .058F : .070F;
            kerb(m, line, fascia, .048F, Index == 4 ? .028F : .036F);
            guard_rail(m, line, steel, dark, rail_h);
        }
    }

    // Trackside illuminated fictional sponsor hoardings along far-side start straight.
    {
        const auto st = path.at(t.start);
        const int far = to_uv(st.left()).y >= 0.F ? 1 : -1;
        Line3 ads_line;
        for (int i = -36; i <= 26; ++i) {
            const float a = t.onto(t.start + .08F * static_cast<float>(i));
            if (road.level.at(a, path.length()) > .5F) continue;
            const V pt = road.on(a, static_cast<float>(far) * (road.half(a, far) + .045F));
            if (land.room(flat(pt)) < .26F || land.gap(flat(pt)) < .02F) {
                if (ads_line.points.size() >= 10) sponsor_hoarding(w, ads_line, .145F, .60F, true);
                ads_line.points.clear();
                continue;
            }
            ads_line.points.push_back(pt);
        }
        if (ads_line.points.size() >= 10) sponsor_hoarding(w, ads_line, .145F, .60F, true);
    }

    const auto light_road = [&](const Road &piece, float from, float to) {
        for (float a = from; a < to; a += spec.spacing) {
            const auto mid = piece.path.at(a);
            const int far = to_uv(mid.left()).y >= 0.F ? 1 : -1;
            const float side = static_cast<float>(far);
            // Skip sharp outer bends where bend_signs sit (prevents visual lamp-vs-chevron clash).
            if (std::abs(mid.bend) > .32F && (mid.bend > 0.F ? -1 : 1) == far) continue;
            const auto edge = piece.on(a, side * (piece.half(a, far) + .085F));
            const auto foot = flat(edge);
            if (land.gap(foot) < .045F || land.room(foot) < .58F ||
                length(flat(mid.p - path.at(t.start).p)) < 1.35F ||
                piece.level.at(a, piece.path.length()) > .5F ||
                std::abs(land.at(foot) - edge.z) > .22F)
                continue;
            if (branch) {
                const auto &b = t.branches.front();
                if (length(flat(mid.p - path.at(b.leaves).p)) < 2.8F ||
                    length(flat(mid.p - path.at(b.returns).p)) < 2.8F)
                    continue;
            }
            const bool west = Index == 1 && to_uv(foot).x < -4.F;
            const auto base = place(edge, mid.yaw() - side * pi * .5F);
            m.use(steel).box(base, {-.055F, -.055F, -.25F}, {.055F, .055F, .055F});
            lamp_post(w, edge, mid.yaw() - side * pi * .5F, dark,
                      west ? harbor_lamp : front_lamp, rgb(west ? 0xffc580 : spec.light),
                      1.20F, .64F, 4.1F);
            const auto marker = mid.frame(-side * (piece.half(a, -far) + .012F));
            m.use(guide_lamp).box(marker, {-.034F, -.021F, .067F}, {.034F, .021F, .077F});
        }
    };
    light_road(road, t.start + 1.5F, t.start + path.length() - 1.5F);
    auto marks = Marks{.paint = rgb(0xf4e8c8), .board = rgb(0xe8ae38),
                       .centre = true, .wear = .18F, .glow = .14F, .sharp = .36F,
                       .skip = {{t.start - 2.1F, t.start + .25F}}};
    for (const auto &record : t.records) {
        const float at = path.nearest(flat(record.p), 1.F, &record.p.z).s;
        marks.skip.push_back({at - .34F, at + .34F});
    }
    for (const auto &b : t.branches) {
        const auto &cut = t.roads.at(b.road);
        const auto approach = path.at(b.leaves - 1.65F);
        const float lane = approach.width * .23F;
        const auto arrow = [&](float side, P2 target) {
            const auto heading = unit(mix(approach.way, target, .55F));
            const auto vertex = [&](float x, float y) {
                const auto offset = heading * x + left_of(heading) * y;
                return road.on(approach.s + dot(offset, approach.way),
                               side + dot(offset, approach.left()), .006F);
            };
            m.use(pale);
            m.flat({vertex(-.21F,-.02F), vertex(.055F,-.02F),
                    vertex(.055F,.02F), vertex(-.21F,.02F)});
            m.flat({vertex(.04F,-.085F), vertex(.22F,0.F), vertex(.04F,.085F)});
        };
        arrow(-lane, path.at(b.leaves + 1.8F).way);
        arrow(lane, cut.path.at(1.8F).way);
        // Painted split gore chevron stripes at the fork crotch so the asphalt triangle reads cleanly.
        const auto gore = path.at(b.leaves + .95F);
        const auto cut_g = cut.path.at(.95F);
        const V mid_gore = (gore.p + cut_g.p) * .5F;
        const P2 gore_way = unit(gore.way + cut_g.way);
        const Frame gf = place(mid_gore + V{0, 0, .006F}, std::atan2(gore_way.y, gore_way.x));
        m.use(pale);
        for (int k = 0; k < 3; ++k) {
            const float x0 = -.28F + .22F * static_cast<float>(k);
            const float hw = .10F + .08F * static_cast<float>(k);
            m.flat({gf.at({x0, -hw, 0}), gf.at({x0 + .06F, -hw, 0}),
                    gf.at({x0 + .14F, 0, 0}), gf.at({x0 + .08F, 0, 0})});
            m.flat({gf.at({x0 + .08F, 0, 0}), gf.at({x0 + .14F, 0, 0}),
                    gf.at({x0 + .06F, hw, 0}), gf.at({x0, hw, 0})});
        }
        const auto clear_length = [](const Road &piece, const Road &other, float start, float sign) {
            for (float d = 0.F; d < 8.F; d += .1F) {
                const auto p = piece.path.at(start + d * sign);
                if (inside_edge(pavement(other, p.p)) < -.25F) return d + .35F;
            }
            return 8.F;
        };
        const float end = cut.path.length();
        const float exit = clear_length(cut, road, 0.F, 1.F);
        const float entry = clear_length(cut, road, end, -1.F);
        marks.skip.push_back({b.leaves - 1.25F, b.leaves + clear_length(road, cut, b.leaves, 1.F)});
        marks.skip.push_back({b.returns - clear_length(road, cut, b.returns, -1.F), b.returns + .8F});
        light_road(cut, exit + .8F, end - entry - .8F);
        mark(w, cut, dark, {.paint = rgb(0xf4e8c8), .centre = Index != 4, .wear = .20F,
                            .glow = .12F, .sharp = .58F, .skip = {{0.F, exit}, {end - entry, end}}});
    }
    // Suppress chevrons on sheer bridge spans (prevents floating boards on Cutter Yard).
    if constexpr (Index == 4) {
        for (const auto &span : road.level.spans())
            marks.skip.push_back({span.from - .4F, span.to + .4F});
    }
    // Knotwork has continuous curvature: lower sharp threshold so its 3 main lobes get chevrons.
    if constexpr (Index == 2) marks.sharp = .22F;
    mark(w, road, dark, marks);
    grid_marks(w, rail_accent, pale, dark, steel);
    paint_records(w);

    landmark(w, land, Index, spec, rock_face, rail_accent, steel, dark, front_lamp, wood);

    // Two illuminated roadside billboards per night track (invented brands, gated by room).
    struct NightBoard {
        float frac;
        const char *brand;
        const char *tag;
        int bg, stripe, ink;
    };
    static constexpr std::array<NightBoard, 2> nboards{{
        {Index == 0 ? .42F : .24F, "VOLT", "NIGHT SERIES", 0x1a304c, 0x4aa4c4, 0xf2f4ec},
        {.72F, "REDLINE", "TURBO OIL", 0x6e1e1c, 0xe0b640, 0xf4eee0},
    }};
    for (const auto &nb : nboards) {
        const float s_at = t.onto(t.start + t.lap() * nb.frac);
        const auto pl = path.at(s_at);
        const int far = to_uv(pl.left()).y >= 0.F ? 1 : -1;
        const P2 foot = flat(road.on(s_at, static_cast<float>(far) * (road.half(s_at, far) + .62F)));
        if (land.gap(foot) > .45F && land.room(foot) > 1.05F &&
            length(foot - uv(spec.landmark.x, spec.landmark.y)) > 2.4F &&
            (Index != 1 || land.at(foot) > -.02F)) {
            billboard(w, lift(foot, land.at(foot) - .02F), nb.brand, nb.tag, rgb(nb.bg),
                      rgb(nb.stripe), rgb(nb.ink), steel, .94F, .42F, .26F, uv_yaw + pi / 2, true);
        }
    }

    // Real-scale night pines, angular rocks, and scrub tufts (NO scattered containers in hills/water!).
    scatter(
        w.random, 4800, {-extent + 1.F, -extent + 1.F}, {extent - 1.F, extent - 1.F}, .62F,
        [&](P2 p) {
            if (land.room(p) < .35F || length(p - uv(spec.landmark.x, spec.landmark.y)) < 1.35F)
                return false;
            if constexpr (Index == 1) {
                if (land.at(p) < -.04F) return false; // strictly above harbor water level!
            }
            const float distance = land.gap(p);
            const float grove = fbm(p.x * .48F, p.y * .48F, 3, 71 + Index);
            return distance > .52F && distance < 5.5F &&
                   grove > (Index == 3 ? .34F : Index == 0 ? .40F : .46F);
        },
        [&](P2 p) {
            const float room = land.room(p) - .08F;
            const auto f = land.frame(p, w.random(0, 6), 1.F, .045F);
            if constexpr (Index == 0 || Index == 3 || Index == 2) {
                const float tree_chance = Index == 3 ? .78F : Index == 0 ? .52F : .26F;
                if (room > .52F && w.random.chance(tree_chance)) {
                    const float ph = std::min(room, w.random(.68F, Index == 3 ? 1.24F : 1.05F));
                    pine(m, f, wood, leaves_, ph, w.random, 8);
                    return;
                }
            }
            m.use(rock_face);
            const float size = w.random(.09F, .28F);
            boulder(m, f.o, {size * 1.15F, size * .85F, size * .72F}, w.random, 8, .44F);
        });
}

const Register one{{6, "classic06", "Cable Pass", "Night hillside", "", 3, "", layout<0>, dress<0>, prepare<0>}};
const Register two{{7, "classic07", "Tidal Gates", "Night harbor", "", 4, "", layout<1>, dress<1>, prepare<1>}};
const Register three{{8, "classic08", "Knotwork", "Night viaducts", "", 4, "", layout<2>, dress<2>, prepare<2>}};
const Register four{{9, "classic09", "Timber Crest", "Moonlit forest", "", 4, "", layout<3>, dress<3>, prepare<3>}};
const Register five{{10, "classic10", "Cutter Yard", "Night rail yard", "", 3, "", layout<4>, dress<4>, prepare<4>}};
} // namespace
} // namespace studio::classic
