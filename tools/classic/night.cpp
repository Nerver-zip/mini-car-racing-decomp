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
    {{5.6F, 16.2F}, 0x3b3d4a, 0x6f6978, 0xb8522a, 0xffc676, 2.35F},  // 06 Cable Pass (warm alpine sodium)
    {{1.8F, 15.6F}, 0x2c3844, 0x606872, 0x346f84, 0x6ecaff, 2.55F},  // 07 Tidal Gates (cyan east / amber west)
    {{-2.2F, 1.6F}, 0x4b3d33, 0x7e6d5b, 0xb68632, 0xffad4c, 2.65F},  // 08 Knotwork (industrial amber viaducts)
    {{5.0F, 12.2F}, 0x24342d, 0x525c64, 0x4b7f72, 0x9ce2d8, 2.75F},  // 09 Timber Crest (moonlit forest rally)
    {{-10.4F, 2.1F}, 0x353642, 0x606370, 0x9e3a3e, 0xc8e0ff, 2.45F}, // 10 Cutter Yard (mercury-vapor rail yard)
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

// Verify an entire rectangular structure footprint (center, mid-edges, and all 4 corners)
// stays cleanly clear of every road/kerb and within camera sightline room.
bool footprint_clear(const Land &land, const Frame &f, float hx, float hy, float top_z,
                     float margin) {
    for (const float x : {-hx, 0.F, hx})
        for (const float y : {-hy, 0.F, hy}) {
            const P2 q = flat(f.at({x, y, 0.F}));
            if (land.gap(q) < margin || land.room(q) < top_z) return false;
        }
    return true;
}

void landmark(Work &w, const Land &land, int index, const Night &spec, int wall, int roof, int pale,
              int dark, int /*glow*/, int wood, std::vector<P2> &keep_clear) {
    auto &m = w.mesh();
    auto &s = w.scene;
    const CarParts cars = car_parts(w, true);
    const int truck_body = s.add(gloss(rgb(0x9a4834), .14F));
    const int rust_box = s.add(corrugated(rgb(0x7c342e), .035F, .38F));
    const int blue_box = s.add(corrugated(rgb(0x2b4e6e), .035F, .32F));
    const int olive_box = s.add(corrugated(rgb(0x3a523c), .035F, .35F));
    const int warm_win = lit(w, 0xffc974, 3.4F);
    const int red_beacon = lit(w, 0xff2c22, 4.6F);
    const int green_beacon = lit(w, 0x2ce86c, 4.2F);
    const int white_flood = lit(w, 0xfff0d4, 4.2F);
    const auto add_chalet = [&](P2 cp, float yaw, float scale = 1.F) {
        const auto cf = land.frame(cp, yaw, 1.F, .04F);
        if (!footprint_clear(land, cf, .42F * scale, .32F * scale, .65F * scale, .55F)) return;
        house(m, cf, {.68F * scale, .42F * scale, .34F * scale}, wood, roof, warm_win, pale,
              .24F * scale, .035F);
        s.lights.push_back(
            {cf.at({0, -.42F * scale, .36F * scale}), rgb(0xffc472) * .72F, 3.4F, .04F});
        keep_clear.push_back(cp);
    };
    const auto add_tower = [&](P2 tp, float yaw, V col, float h = 1.48F, bool beacon = true) {
        const auto tf = land.frame(tp, yaw, 1.F, .02F);
        if (!footprint_clear(land, tf, .22F, .22F, h + .18F, .48F)) return;
        floodlight_tower(w, lift(tp, land.at(tp) - .02F), yaw, pale, white_flood, col, h, 1.75F,
                         5.8F, beacon);
        keep_clear.push_back(tp);
    };
    // Required full-footprint half-extents for each track's primary landmark so no slab/building
    // corner can ever encroach on a road kerb or guard-rail.
    const float lm_hx = index == 1 ? 1.32F : index == 3 ? 1.25F : .95F;
    const float lm_hy = index == 1 ? .72F : .55F;
    const float lm_top = index == 1 ? 1.05F : .65F;
    P2 p = uv(spec.landmark.x, spec.landmark.y);
    const P2 origin = p;
    bool placed = false;
    for (const P2 shift : {P2{0, 0}, P2{0, .8F}, P2{0, 1.6F}, P2{0, 2.4F},
                           P2{1.F, 1.F}, P2{-1.F, 1.F}, P2{0, 3.2F}, P2{-1.F, 2.F}}) {
        p = origin + uv(shift.x, shift.y);
        const auto cand = land.frame(p, uv_yaw, 1.F, .04F);
        if (footprint_clear(land, cand, lm_hx, lm_hy, lm_top, .55F)) {
            placed = true;
            break;
        }
    }
    if (!placed) return;
    const auto f = land.frame(p, uv_yaw, 1.F, .04F);
    if (index == 0) {
        // Cable Pass summit lift station + lit cableway pylons, gondola cabin & hillside chalets.
        const float summit = w.track.route().path.at(
            w.track.route().path.where(map_point(65,8))).p.z;
        const auto station = place(lift(p, summit - .05F), uv_yaw);
        m.use(wall).box(station, {-.84F, -.42F, -2.0F}, {.84F, .42F, .06F});
        m.use(dark).box(station, {-.72F, -.34F, .05F}, {.72F, .34F, .56F});
        m.use(roof).box(station, {-.84F, -.42F, .56F}, {.84F, .42F, .64F});
        for (float x : {-.52F, -.18F, .18F, .52F})
            m.use(warm_win).box(station, {x - .12F, -.36F, .20F}, {x + .12F, -.34F, .38F});
        for (float x : {-.50F, .50F}) {
            m.use(pale).box(station, {x - .03F, .08F, .60F}, {x + .03F, .15F, 1.08F});
            m.use(dark).cylinder(station.moved({x, .115F, 1.04F}), .14F, .06F, 16);
        }
        m.use(dark).box(station, {-.58F, .08F, 1.04F}, {.58F, .15F, 1.09F});
        m.use(red_beacon).box(station, {-.035F, .09F, 1.10F}, {.035F, .16F, 1.17F});
        s.lights.push_back({station.at({0, -.68F, .78F}), rgb(0xffc980) * 1.15F, 4.6F, .05F});
        // Cableway pylons climbing from the summit station with red aviation beacons & lit cabin.
        V prev_l = station.at({-.50F, .12F, 1.06F});
        V prev_r = station.at({.50F, .12F, 1.06F});
        bool gondola_placed = false;
        for (const P2 tower_uv : {P2{1.2F, 16.4F}, P2{-3.8F, 16.6F}}) {
            const P2 tp = uv(tower_uv.x, tower_uv.y);
            if (land.gap(tp) < .65F || land.room(tp) < 1.15F) continue;
            const auto tf = land.frame(tp, uv_yaw, 1.F, .06F);
            const float th = 1.05F;
            m.use(pale);
            for (float x : {-.10F, .10F})
                for (float y : {-.08F, .08F})
                    m.rod(tf.at({x * 1.4F, y * 1.4F, -.1F}), tf.at({x * .6F, y * .6F, th}), .018F,
                          6);
            m.box(tf, {-.42F, -.04F, th - .04F}, {.42F, .04F, th + .03F});
            m.use(red_beacon).box(tf, {-.03F, -.03F, th + .04F}, {.03F, .03F, th + .10F});
            s.lights.push_back({tf.at({0, 0, th + .10F}), rgb(0xff3b2c) * .55F, 2.0F, .03F});
            s.dynamic_lighting.extra.push_back({.position = tf.at({0, 0, th + .10F}),
                                                .color = rgb(0xff3526),
                                                .intensity = 0.85F,
                                                .range = 2.6F,
                                                .affects_ground = true,
                                                .affects_vehicles = true,
                                                .pulse_hz = 0.75F,
                                                .pulse_depth = 0.78F,
                                                .tag = "aviation_beacon"});
            const V cur_l = tf.at({-.36F, 0, th}), cur_r = tf.at({.36F, 0, th});
            m.use(dark);
            m.rod(prev_l, cur_l, .012F, 5);
            m.rod(prev_r, cur_r, .012F, 5);
            if (!gondola_placed) {
                const V mid = (prev_l + cur_l) * .5F;
                const auto gf = place(mid - V{0, 0, .28F}, uv_yaw);
                m.use(dark).rod(mid, gf.at({0, 0, .18F}), .01F, 5);
                m.use(roof).box(gf, {-.16F, -.11F, 0}, {.16F, .11F, .18F});
                m.use(warm_win).box(gf, {-.13F, -.12F, .05F}, {.13F, -.10F, .14F});
                s.lights.push_back({gf.at({0, -.16F, .09F}), rgb(0xffd084) * .52F, 2.2F, .03F});
                gondola_placed = true;
            }
            prev_l = cur_l, prev_r = cur_r;
        }
        // Warm illuminated alpine chalets scattered across the visible hillside terraces.
        add_chalet(uv(-10.5F, 15.2F), uv_yaw + .15F, 1.05F);
        add_chalet(uv(12.2F, 9.6F), uv_yaw - .22F, .95F);
        add_chalet(uv(-5.2F, 8.8F), uv_yaw + .08F, .92F);
        add_chalet(uv(5.5F, 3.6F), uv_yaw - .14F, .90F);
        add_chalet(uv(-6.4F, -4.8F), uv_yaw + .12F, .94F);
        add_chalet(uv(-1.2F, -11.4F), uv_yaw + .10F, 1.0F);
        add_chalet(uv(10.8F, -8.5F), uv_yaw - .12F, .92F);
        add_tower(p + uv(1.3F, -.55F), uv_yaw - .4F, rgb(0xffd292), 1.45F, true);
        add_tower(uv(4.2F, 3.8F), uv_yaw - .3F, rgb(0xffc882), 1.38F, false);
        return;
    }
    if (index == 1) {
        // Tidal Gates working night harbor: floodlit north quay + crane + lit boats & buoys right beside the road!
        m.use(pale).box(f, {-1.25F, -.65F, -.55F}, {1.25F, .65F, .02F});
        container(m, f.moved({-.62F, -.12F, .02F}), blue_box, pale, 1.15F);
        container(m, f.moved({.12F, -.12F, .02F}), rust_box, pale, 1.15F);
        container(m, f.moved({-.62F, -.12F, .31F}), olive_box, pale, 1.12F);
        container(m, f.moved({.78F, .10F, .02F}).turned(.08F), blue_box, pale, 1.15F);
        // Harbor crane legs + illuminated cross-beam + red masthead beacon.
        m.use(roof);
        for (float x : {-.95F, .95F}) {
            m.rod(f.at({x, -.42F, 0}), f.at({x * .85F, 0, .92F}), .032F, 6);
            m.rod(f.at({x, .42F, 0}), f.at({x * .85F, 0, .92F}), .032F, 6);
        }
        m.box(f, {-1.15F, -.06F, .88F}, {1.15F, .06F, .96F});
        m.use(white_flood).box(f, {-.26F, -.12F, .78F}, {.26F, .12F, .88F});
        m.use(red_beacon).box(f, {-.03F, -.03F, .96F}, {.03F, .03F, 1.04F});
        s.lights.push_back({f.at({0, -.35F, .86F}), rgb(0xffd088) * 1.25F, 4.8F, .05F});
        add_tower(p + uv(-1.6F, -.2F), uv_yaw + .4F, rgb(0xffcc84), 1.48F, true);
        add_tower(p + uv(1.6F, .1F), uv_yaw - .5F, rgb(0xb8e0ff), 1.42F, true);
        // Harbor channel navigation buoys (red port & green starboard reflecting on water near the causeway!).
        struct Buoy {
            P2 uvp;
            bool green;
        };
        for (const auto &b : std::array<Buoy, 6>{{
                 {{-3.2F, 3.6F}, false},
                 {{-3.6F, -4.4F}, true},
                 {{-9.5F, -1.8F}, false},
                 {{3.4F, 2.2F}, true},
                 {{3.2F, -4.2F}, false},
                 {{8.2F, -3.5F}, true},
             }}) {
            const P2 bp = uv(b.uvp.x, b.uvp.y);
            if (land.at(bp) > -.16F || land.gap(bp) < .78F) continue;
            const auto bf = place(lift(bp, -.14F), uv_yaw);
            const int bmat = b.green ? green_beacon : red_beacon;
            m.use(b.green ? olive_box : rust_box).cylinder(bf, .13F, .08F, 12);
            m.use(pale).rod(bf.at({0, 0, .06F}), bf.at({0, 0, .28F}), .014F, 6);
            m.use(bmat).box(bf, {-.035F, -.035F, .26F}, {.035F, .035F, .34F});
            s.lights.push_back({bf.at({0, 0, .33F}),
                                rgb(b.green ? 0x36f07a : 0xff3b2c) * .95F, 3.4F, .03F});
            s.dynamic_lighting.extra.push_back({.position = bf.at({0, 0, .33F}),
                                                .color = rgb(b.green ? 0x2ef47c : 0xff3528),
                                                .intensity = 1.25F,
                                                .range = 3.8F,
                                                .affects_ground = true,
                                                .affects_vehicles = true,
                                                .layer = 0,
                                                .pulse_hz = b.green ? 0.65F : 0.85F,
                                                .pulse_depth = 0.68F,
                                                .tag = "harbor_buoy"});
        }
        // Two moored harbor workboats / barges with glowing cabin & deck lights reflecting beside the causeway!
        for (const auto &[b_uv, yaw] :
             std::array<std::pair<P2, float>, 2>{{{{-5.4F, 0.4F}, .35F}, {{5.2F, -1.0F}, -2.4F}}}) {
            const P2 bp = uv(b_uv.x, b_uv.y);
            if (land.at(bp) > -.16F || land.gap(bp) < 1.05F) continue;
            const auto bf = place(lift(bp, -.14F), yaw);
            m.use(dark).box(bf, {-.44F, -.18F, -.02F}, {.44F, .18F, .09F});
            m.use(rust_box).box(bf, {-.48F, -.15F, .02F}, {.48F, .15F, .11F});
            m.use(pale).box(bf, {-.15F, -.12F, .11F}, {.22F, .12F, .31F});
            m.use(warm_win).box(bf, {-.12F, -.13F, .17F}, {.18F, .13F, .27F});
            m.use(pale).rod(bf.at({.04F, 0, .31F}), bf.at({.04F, 0, .56F}), .012F, 6);
            m.use(white_flood).box(bf, {.01F, -.03F, .54F}, {.07F, .03F, .60F});
            s.lights.push_back({bf.at({0, 0, .50F}), rgb(0xffd48c) * 1.15F, 4.2F, .04F});
        }
        // Warm shoreline harbor offices & floodlight towers around the visible bay perimeter.
        add_chalet(uv(-11.2F, 8.2F), uv_yaw + .25F, 1.05F);
        add_chalet(uv(11.6F, 5.2F), uv_yaw - .22F, 1.0F);
        add_chalet(uv(12.2F, -7.8F), uv_yaw - .30F, .95F);
        add_tower(uv(-12.4F, -4.6F), uv_yaw + .6F, rgb(0xffcc84), 1.42F, true);
        add_tower(uv(12.8F, -2.5F), uv_yaw - .6F, rgb(0xb8e0ff), 1.42F, true);
        return;
    }
    if (index == 2) {
        // Knotwork floodlit quarry pit: pump-house, silos w/ red beacons, high-mast towers, truck.
        house(m, f.moved({-.55F, .08F, 0}), {.82F, .46F, .38F}, wall, roof, warm_win, pale, .22F,
              .03F);
        m.use(wall).box(f.moved({.42F, 0, 0}), {-.48F, -.30F, -.15F}, {.48F, .30F, .20F});
        for (float x : {.10F, .42F, .74F}) {
            m.use(pale).cylinder(f.moved({x, 0, .18F}), .14F, .42F, 14);
            m.use(dark).cylinder(f.moved({x, 0, .57F}), .15F, .04F, 14);
            m.use(red_beacon).box(f.moved({x, 0, .61F}), {-.025F, -.025F, 0}, {.025F, .025F, .05F});
        }
        s.lights.push_back({f.at({.42F, 0, .68F}), rgb(0xff3828) * .55F, 2.2F, .03F});
        s.dynamic_lighting.extra.push_back({.position = f.at({.42F, 0, .68F}),
                                            .color = rgb(0xff3424),
                                            .intensity = 1.05F,
                                            .range = 3.2F,
                                            .affects_ground = true,
                                            .affects_vehicles = true,
                                            .pulse_hz = 0.88F,
                                            .pulse_depth = 0.72F,
                                            .tag = "silo_beacon"});
        m.use(dark).rod(f.at({-.15F, 0, .36F}), f.at({.74F, 0, .48F}), .028F, 8);
        const P2 tp = p + uv(.95F, -.55F);
        if (land.gap(tp) > .55F && land.room(tp) > .4F) {
            const auto tf = land.frame(tp, uv_yaw - .3F, 1.F, .01F);
            vehicle(m, tf, Vehicle::truck, truck_body, cars);
            s.lights.push_back({tf.at({.36F, 0, .16F}), rgb(0xffe09c) * .85F, 2.8F, .03F});
        }
        add_tower(p + uv(-1.35F, .45F), uv_yaw - .4F, rgb(0xffcc7c), 1.38F, true);
        add_tower(uv(-10.8F, -4.2F), uv_yaw + .5F, rgb(0xffcc82), 1.44F, true);
        add_tower(uv(9.2F, -5.2F), uv_yaw - .5F, rgb(0xffc878), 1.45F, true);
        add_chalet(uv(-11.4F, 7.6F), uv_yaw + .18F, .95F);
        add_chalet(uv(10.8F, 5.4F), uv_yaw - .22F, .95F);
    } else if (index == 3) {
        // Timber Crest moonlit sawmill compound + floodlight masts + warm forest cabins in playable pockets!
        house(m, f, {1.12F, .52F, .44F}, wood, roof, warm_win, pale, .34F, .045F);
        house(m, f.moved({.95F, .12F, 0}), {.56F, .36F, .28F}, wood, dark, warm_win, pale, .24F,
              .03F);
        // Stacked timber logs beside the mill.
        m.use(wood);
        for (int row = 0; row < 3; ++row)
            for (int c = 0; c < 4 - row; ++c) {
                const float x = -.85F + (.12F * static_cast<float>(c) + .06F * static_cast<float>(row));
                const float z = .05F + .095F * static_cast<float>(row);
                m.rod(f.at({x, -.32F, z}), f.at({x, .32F, z}), .052F, 8);
            }
        const P2 tp = p + uv(-1.15F, -.48F);
        if (land.gap(tp) > .55F && land.room(tp) > .4F) {
            const auto tf = land.frame(tp, uv_yaw + .15F, 1.F, .01F);
            vehicle(m, tf, Vehicle::truck, truck_body, cars);
            s.lights.push_back({tf.at({.36F, 0, .16F}), rgb(0xffe0a4) * .85F, 2.8F, .03F});
        }
        add_tower(p + uv(-1.45F, .35F), uv_yaw + .2F, rgb(0xd4f0e8), 1.48F, false);
        add_tower(p + uv(1.65F, .25F), uv_yaw - .3F, rgb(0xffd292), 1.45F, false);
        // Cozy warm-lit forest cabins tucked visibly among the dark pines.
        add_chalet(uv(-8.2F, 5.2F), uv_yaw + .20F, .96F);
        add_chalet(uv(7.2F, -1.6F), uv_yaw - .18F, .92F);
        add_chalet(uv(-9.6F, -9.8F), uv_yaw + .15F, .96F);
        add_chalet(uv(9.4F, 6.2F), uv_yaw - .22F, .94F);
        add_chalet(uv(-11.4F, 12.2F), uv_yaw + .20F, .96F);
    } else {
        // Cutter Yard floodlit freight rail yard: signal house, diesel shunter, rail signals, masts!
        house(m, f, {1.05F, .58F, .44F}, wall, roof, warm_win, pale, .20F, .04F);
        for (float x : {-.36F, .36F})
            m.use(dark).cylinder(f.moved({x, .14F, .46F}), .052F, .44F, 8);
        const auto siding = f.moved({.2F, .78F, .015F});
        for (int i = -14; i <= 14; ++i)
            m.use(wood).box(siding.moved({.15F * static_cast<float>(i), 0, 0}),
                            {.045F, .32F, .025F});
        for (float y : {-.105F, .105F})
            m.use(pale).box(siding, {-2.15F, y - .014F, .02F}, {2.15F, y + .014F, .04F});
        container(m, siding.moved({-.95F, 0, .04F}), blue_box, pale, 1.05F);
        container(m, siding.moved({-.15F, 0, .04F}), rust_box, pale, 1.05F);
        container(m, siding.moved({-.15F, 0, .30F}), olive_box, pale, 1.02F);
        // Parked diesel shunter locomotive on the right end of the rail siding with glowing headlight!
        const auto loco = siding.moved({.95F, 0, .04F});
        m.use(dark).box(loco, {-.42F, -.12F, 0}, {.42F, .12F, .09F});
        m.use(roof).box(loco, {-.38F, -.11F, .09F}, {.16F, .11F, .25F});
        m.use(roof).box(loco, {.12F, -.12F, .09F}, {.38F, .12F, .34F});
        m.use(warm_win).box(loco, {.16F, -.13F, .18F}, {.34F, .13F, .29F});
        m.use(white_flood).box(loco, {-.40F, -.04F, .16F}, {-.37F, .04F, .22F});
        s.lights.push_back({loco.at({-.52F, 0, .20F}), rgb(0xffe0a2) * 1.15F, 3.6F, .04F});
        // Illuminated railway signal gantry with red + green aspect lamps!
        const auto sig = siding.moved({1.65F, -.36F, 0});
        m.use(pale).box(sig, {-.03F, -.03F, -.06F}, {.03F, .03F, .62F});
        m.use(dark).box(sig, {-.06F, -.06F, .42F}, {.06F, .06F, .64F});
        m.use(red_beacon).box(sig, {-.07F, -.04F, .54F}, {.07F, .04F, .60F});
        m.use(green_beacon).box(sig, {-.07F, -.04F, .45F}, {.07F, .04F, .51F});
        s.lights.push_back({sig.at({0, -.12F, .55F}), rgb(0x40f080) * .55F, 2.2F, .03F});
        s.dynamic_lighting.extra.push_back({.position = sig.at({0, -.14F, .56F}),
                                            .color = rgb(0x28f478),
                                            .intensity = 1.45F,
                                            .range = 3.6F,
                                            .affects_ground = true,
                                            .affects_vehicles = true,
                                            .layer = 0,
                                            .pulse_hz = 0.55F,
                                            .pulse_depth = 0.45F,
                                            .tag = "rail_signal_green"});
        s.dynamic_lighting.extra.push_back({.position = sig.at({0, -.14F, .60F}),
                                            .color = rgb(0xff2e22),
                                            .intensity = 0.95F,
                                            .range = 2.6F,
                                            .affects_ground = false,
                                            .affects_vehicles = true,
                                            .layer = 0,
                                            .tag = "rail_signal_red"});
        // High-mast rail-yard floodlight towers + illuminated yard shacks in visible pockets!
        add_tower(p + uv(-1.35F, .35F), uv_yaw - .3F, rgb(0xffd698), 1.52F, true);
        add_tower(uv(1.5F, -4.5F), uv_yaw + .4F, rgb(0xffcf88), 1.48F, true);
        add_tower(uv(7.2F, -4.2F), uv_yaw - .4F, rgb(0xffd28c), 1.48F, true);
        add_tower(uv(11.8F, 7.6F), uv_yaw - .5F, rgb(0xc8e4ff), 1.48F, true);
        add_chalet(uv(-2.0F, 9.6F), uv_yaw + .10F, .94F);
        add_chalet(uv(8.8F, -4.8F), uv_yaw - .18F, .96F);
    }
    s.lights.push_back({f.at({0, -.58F, .56F}), rgb(spec.light) * .95F, 3.8F, .05F});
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
    // Distinct nighttime atmospheres tailored around dynamic lighting and functional headlights:
    // darker moonlight, deeper contrast, and per-track color temperature & vehicle shading profiles.
    struct NightMood {
        V sun_color, zenith, horizon;
        float exposure, bounce, bloom, bloom_from;
        V dyn_ambient, dyn_shade, dyn_sky;
        float veh_exp, ground_dyn, spec_str, head_scale, env_veh_scale;
    };
    static constexpr std::array<NightMood, 5> moods{{
        // 06 Cable Pass — deep alpine twilight with warm golden switchback pockets & dark hairpins
        {{.14F, .18F, .29F}, {.03F, .06F, .13F}, {.07F, .10F, .18F}, 1.18F, .36F, .26F, .72F,
         {.12F, .15F, .25F}, {.04F, .06F, .11F}, {.18F, .22F, .35F}, 1.15F, 1.25F, 1.05F, 1.10F, 1.65F},
        // 07 Tidal Gates — wet maritime harbor night: warm amber west quay vs icy cyan east pier
        {{.10F, .16F, .26F}, {.02F, .05F, .11F}, {.05F, .09F, .16F}, 1.12F, .32F, .28F, .70F,
         {.10F, .15F, .24F}, {.035F, .055F, .11F}, {.15F, .21F, .34F}, 1.15F, 1.28F, 1.25F, 1.12F, 1.70F},
        // 08 Knotwork — industrial viaduct quarry: amber high decks over deep dark underpasses
        {{.12F, .13F, .20F}, {.03F, .04F, .09F}, {.07F, .08F, .14F}, 1.14F, .34F, .26F, .72F,
         {.12F, .13F, .20F}, {.035F, .04F, .08F}, {.17F, .19F, .28F}, 1.15F, 1.28F, 1.05F, 1.15F, 1.75F},
        // 09 Timber Crest — deepest midnight forest rally with long unlit bends & three underpasses
        {{.09F, .14F, .21F}, {.02F, .05F, .09F}, {.05F, .08F, .13F}, 1.06F, .28F, .24F, .72F,
         {.085F, .125F, .18F}, {.03F, .045F, .08F}, {.14F, .19F, .28F}, 1.18F, 1.35F, 1.05F, 1.22F, 1.75F},
        // 10 Cutter Yard — mercury-vapor freight viaduct, rail signals & pitch-dark gravel shortcut
        {{.11F, .14F, .22F}, {.03F, .04F, .10F}, {.06F, .08F, .15F}, 1.14F, .34F, .26F, .70F,
         {.11F, .14F, .21F}, {.035F, .045F, .09F}, {.16F, .20F, .30F}, 1.15F, 1.30F, 1.10F, 1.18F, 1.70F},
    }};
    const auto &mood = moods[Index];
    sun(s, 36.F + 3.F * Index, 34.F, mood.sun_color, mood.zenith, mood.horizon, .020F);
    s.exposure = mood.exposure;
    s.contrast = 1.14F;
    s.saturation = 1.08F;
    s.bounce_scale = mood.bounce;
    s.bloom = mood.bloom;
    s.bloom_from = mood.bloom_from;
    s.dynamic_lighting.enabled = true;
    s.dynamic_lighting.headlights = true;
    s.dynamic_lighting.ambient = mood.dyn_ambient;
    s.dynamic_lighting.shade_ambient = mood.dyn_shade;
    s.dynamic_lighting.sky_color = mood.dyn_sky;
    s.dynamic_lighting.vehicle_exposure = mood.veh_exp;
    s.dynamic_lighting.ground_dynamic_scale = mood.ground_dyn;
    s.dynamic_lighting.specular_strength = mood.spec_str;
    s.dynamic_lighting.headlight_scale = mood.head_scale;
    s.dynamic_lighting.env_vehicle_scale = mood.env_veh_scale;
    w.shadow_color = 0x1d1c30;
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
    surface.shine = Index == 1 ? .28F : Index == 4 ? .20F : .11F;
    surface.mirror = Index == 1 ? .08F : 0.F;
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
    // How high the wall beside the road is: whatever stands behind it starts there.
    constexpr float wall_top = Index == 4 ? .045F : Index == 2 || Index == 3 ? .058F : .070F;
    for (const auto &line : wall_lines(t)) {
        if constexpr (Index == 2) {
            kerb(m, line, fascia, .062F, wall_top);
        } else {
            kerb(m, line, fascia, .048F, Index == 4 ? .028F : .036F);
            guard_rail(m, line, steel, dark, wall_top);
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
            ads_line.points.push_back(pt + V{0, 0, wall_top});
        }
        if (ads_line.points.size() >= 10) sponsor_hoarding(w, ads_line, .145F, .60F, true);
    }

    const auto light_road = [&](const Road &piece, float from, float to, bool is_main) {
        const float plen = piece.path.length();
        for (float a = from; a < to; a += spec.spacing) {
            const float lap_frac = after(a, t.start, plen) / std::max(plen, 1.F);
            const auto mid = piece.path.at(a);
            const int far = to_uv(mid.left()).y >= 0.F ? 1 : -1;
            const float side = static_cast<float>(far);
            const bool on_bridge = piece.level.at(a, plen) > .5F;

            // Deliberately create dark unlit road stretches and shadowed underpasses per track
            // so headlights become an essential, contrasting part of nighttime driving!
            if constexpr (Index == 0) {
                // Cable Pass: two dark mountain switchback shelves interrupted by corner accents.
                if (is_main && ((lap_frac > .30F && lap_frac < .46F) ||
                                (lap_frac > .63F && lap_frac < .78F)))
                    continue;
            }
            if constexpr (Index == 1) {
                // Tidal Gates: keep central causeway and far outer headlands dark so buoys &
                // headlights contrast sharply against the warm west & cyan east quays.
                const auto uvp = to_uv(flat(mid.p));
                if (std::abs(uvp.x) < 3.6F && std::abs(uvp.y) < 6.8F) continue;
            }
            if constexpr (Index == 2) {
                // Knotwork: suppress lamps directly beneath overpass crossings so lower roads
                // plunge into genuine viaduct shadow illuminated by headlights.
                if (!on_bridge && t.floors(flat(mid.p)).size() > 1U) continue;
            }
            if constexpr (Index == 3) {
                // Timber Crest: moody midnight forest rally — keep long pine-forest switchbacks
                // and underpasses unlit; light only the start straight, viaduct, and sawmill zone.
                if (!on_bridge && ((lap_frac > .11F && lap_frac < .37F) ||
                                   (lap_frac > .53F && lap_frac < .81F)))
                    continue;
            }
            if constexpr (Index == 4) {
                // Cutter Yard: keep the rough gravel underpass shortcut completely unlit!
                if (!is_main) continue;
                // Also leave the dark outer south-west hairpin unlit before the boost straight.
                if (!on_bridge && lap_frac > .62F && lap_frac < .79F) continue;
            }

            // Skip sharp outer ground bends where bend_signs sit (prevents visual lamp-vs-chevron clash).
            if (!on_bridge && std::abs(mid.bend) > .32F && (mid.bend > 0.F ? -1 : 1) == far)
                continue;
            const auto edge = piece.on(a, side * (piece.half(a, far) + (on_bridge ? .045F : .085F)));
            const auto foot = flat(edge);
            if (length(flat(mid.p - path.at(t.start).p)) < 1.30F) continue;
            if (branch) {
                const auto &b = t.branches.front();
                if (length(flat(mid.p - path.at(b.leaves).p)) < 2.6F ||
                    length(flat(mid.p - path.at(b.returns).p)) < 2.6F)
                    continue;
            }
            if (on_bridge) {
                // Mount sleek parapet highway lamp-posts on viaduct far edges.
                if (land.room(foot) < .65F) continue;
                const auto base = place(edge, mid.yaw() - side * pi * .5F);
                m.use(steel).box(base, {-.042F, -.042F, -.08F}, {.042F, .042F, .05F});
                lamp_post(w, edge, mid.yaw() - side * pi * .5F, dark, front_lamp, rgb(spec.light),
                          1.45F, .58F, 4.5F);
                const auto marker = mid.frame(-side * (piece.half(a, -far) + .012F));
                m.use(guide_lamp).box(marker, {-.032F, -.018F, .055F}, {.032F, .018F, .065F});
                continue;
            }
            if (land.gap(foot) < .045F || land.room(foot) < .58F ||
                std::abs(land.at(foot) - edge.z) > .24F)
                continue;
            const bool west = Index == 1 && to_uv(foot).x < -2.2F;
            const auto base = place(edge, mid.yaw() - side * pi * .5F);
            m.use(steel).box(base, {-.055F, -.055F, -.25F}, {.055F, .055F, .055F});
            lamp_post(w, edge, mid.yaw() - side * pi * .5F, dark,
                      west ? harbor_lamp : front_lamp, rgb(west ? 0xffb860 : spec.light),
                      1.55F, .64F, 4.8F);
            const auto marker = mid.frame(-side * (piece.half(a, -far) + .012F));
            m.use(guide_lamp).box(marker, {-.034F, -.021F, .067F}, {.034F, .021F, .077F});
        }
    };
    light_road(road, t.start + 1.4F, t.start + path.length() - 1.4F, true);
    // Start-grid high-mast stadium floodlight towers flanking the starting straight.
    {
        const auto st = path.at(t.start);
        const int far = to_uv(st.left()).y >= 0.F ? 1 : -1;
        for (const float along : {-1.45F, 1.35F}) {
            const float s_at = t.onto(t.start + along);
            if (road.level.at(s_at, path.length()) > .5F) continue;
            const P2 fp = flat(road.on(s_at, static_cast<float>(far) * (road.half(s_at, far) + .78F)));
            if (land.gap(fp) > .55F && land.room(fp) > 1.55F &&
                (Index != 1 || land.at(fp) > -.02F)) {
                floodlight_tower(w, lift(fp, land.at(fp) - .02F),
                                 st.yaw() - static_cast<float>(far) * pi * .5F, steel, front_lamp,
                                 rgb(0xffe0b2), 1.42F, 1.65F, 5.4F, false);
            }
        }
    }
    auto marks = Marks{.paint = rgb(0xf4e8c8), .board = rgb(0xe8ae38),
                       .centre = true, .wear = .18F, .glow = .14F, .sharp = .36F,
                       .skip = {{t.start - 2.1F, t.start + .25F}}};
    for (const auto &record : t.records) {
        const float at = path.nearest(flat(record.p), 1.F, &record.p.z).s;
        marks.skip.push_back({at - .34F, at + .34F});
    }
    for (const auto &b : t.branches) {
        const auto &cut = t.roads.at(b.road);
        const auto paint_arrow = [&](const Road &on_road_, float s_at, float side, P2 target) {
            const auto base = on_road_.path.at(s_at);
            const auto heading = unit(mix(base.way, target, .50F));
            const auto vertex = [&](float x, float y) {
                const auto offset = heading * x + left_of(heading) * y;
                return on_road_.on(s_at + dot(offset, base.way),
                                   side + dot(offset, base.left()), .0055F);
            };
            m.use(pale);
            m.flat({vertex(-.22F, -.022F), vertex(.06F, -.022F),
                    vertex(.06F, .022F), vertex(-.22F, .022F)});
            m.flat({vertex(.045F, -.088F), vertex(.23F, 0.F), vertex(.045F, .088F)});
        };
        // 1. FORK (split): paired diverging arrows on the approach + clean chevron sign on the nose.
        const auto approach = path.at(b.leaves - 1.60F);
        const float lane = approach.width * .24F;
        paint_arrow(road, b.leaves - 1.60F, -lane, path.at(b.leaves + 1.8F).way);
        paint_arrow(road, b.leaves - 1.60F, lane, cut.path.at(1.8F).way);

        // 2. MERGE (rejoin): incoming merge arrows on BOTH branches + confirmation arrows on exit
        // so drivers arriving from either side immediately read the continuation direction.
        const float end = cut.path.length();
        const P2 merge_exit = path.at(b.returns + 1.6F).way;
        const float m_road_s = b.returns - 1.75F;
        const float m_cut_s = end - 1.75F;
        paint_arrow(road, m_road_s, 0.F, merge_exit);
        paint_arrow(cut, m_cut_s, 0.F, merge_exit);
        // Confirmation pair just past the merge apex on the reunited straight.
        const auto post_merge = path.at(b.returns + .85F);
        const float pm_lane = post_merge.width * .22F;
        paint_arrow(road, b.returns + .85F, -pm_lane, path.at(b.returns + 2.2F).way);
        paint_arrow(road, b.returns + .85F, pm_lane, path.at(b.returns + 2.2F).way);

        const auto clear_length = [](const Road &piece, const Road &other, float start, float sign) {
            for (float d = 0.F; d < 8.F; d += .1F) {
                const auto p = piece.path.at(start + d * sign);
                if (inside_edge(pavement(other, p.p)) < -.25F) return d + .20F;
            }
            return 8.F;
        };
        const float exit = clear_length(cut, road, 0.F, 1.F);
        const float entry = std::max(clear_length(cut, road, end, -1.F), 2.15F);
        const float road_in = std::max(clear_length(road, cut, b.returns, -1.F), 2.15F);
        marks.skip.push_back({b.leaves - 1.15F, b.leaves + clear_length(road, cut, b.leaves, 1.F)});
        marks.skip.push_back({b.returns - road_in, b.returns + 1.25F});
        light_road(cut, exit + .8F, end - entry - .8F, false);
        mark(w, cut, dark, {.paint = rgb(0xf4e8c8), .centre = Index != 4, .wear = .20F,
                            .glow = .12F, .sharp = .58F, .skip = {{0.F, exit}, {end - entry, end}}});
    }
    // Knotwork has continuous curvature: lower sharp threshold so its 3 main lobes get chevrons.
    // (Elevated viaduct spans keep full centerline + edge markings; kit.cpp guide() skips bridge posts.)
    if constexpr (Index == 2) marks.sharp = .22F;
    mark(w, road, dark, marks);
    grid_marks(w, rail_accent, pale, dark, steel);
    paint_records(w);

    std::vector<P2> keep_clear;
    landmark(w, land, Index, spec, rock_face, rail_accent, steel, dark, front_lamp, wood,
             keep_clear);

    // Two illuminated graphic roadside billboards per night track (varied themes, clear sightlines).
    struct NightBoard {
        float frac;
        const char *brand;
        const char *tag;
        int bg, stripe, ink;
        AdTheme theme;
    };
    static constexpr std::array<NightBoard, 6> ncatalog{{
        {.24F, "ZAPPER", "IGNITION PRO", 0x173a6b, 0xeb7e24, 0xf4f4ec, AdTheme::spark},
        {.72F, "BASSLINE", "CAR STEREO", 0x1d1f3e, 0x36b8c8, 0xf0f4f8, AdTheme::stereo},
        {.24F, "FIZZO!", "ICE COLD", 0xb61e22, 0xf2d268, 0xf8f4e8, AdTheme::soda},
        {.72F, "STOP-GT", "CARBON DISC", 0x252a32, 0xc82a22, 0xf0eee4, AdTheme::brakes},
        {.24F, "OILCO 99", "SYNTHETIC GT", 0x8e1c1a, 0xe4be40, 0xf4f0e4, AdTheme::oil},
        {.72F, "OCTANA", "100 SUPER", 0x1a2844, 0xd86220, 0xf4eee2, AdTheme::fuel},
    }};
    std::vector<P2> placed_boards;
    for (int k = 0; k < 2; ++k) {
        const auto &nb = ncatalog[static_cast<std::size_t>((Index * 2 + k) % 6)];
        const float frac = k == 0 ? (Index == 0 ? .42F : Index == 4 ? .56F : .24F) : .72F;
        const float s_at = t.onto(t.start + t.lap() * frac);
        if (road.level.at(s_at, path.length()) > .5F) continue;
        const auto pl = path.at(s_at);
        const int far = to_uv(pl.left()).y >= 0.F ? 1 : -1;
        const P2 foot = flat(road.on(s_at, static_cast<float>(far) * (road.half(s_at, far) + .62F)));
        // Never tuck a billboard directly behind an elevated viaduct span.
        bool near_deck = false;
        for (const auto &sp : road.level.spans()) {
            for (float ds = sp.from; ds <= sp.to; ds += 1.0F)
                if (length(foot - flat(path.at(ds).p)) < 2.2F) near_deck = true;
        }
        if (!near_deck && land.gap(foot) > .48F && land.room(foot) > 1.05F &&
            length(foot - uv(spec.landmark.x, spec.landmark.y)) > 2.4F &&
            (Index != 1 || land.at(foot) > -.02F)) {
            billboard(w, lift(foot, land.at(foot) - .02F), nb.brand, nb.tag, rgb(nb.bg),
                      rgb(nb.stripe), rgb(nb.ink), steel, 1.04F, .46F, .26F, uv_yaw + pi / 2, true,
                      nb.theme);
            // Colored neon/advertising spill onto passing vehicles near each night billboard.
            s.dynamic_lighting.extra.push_back({.position = lift(foot, land.at(foot) + .55F),
                                                .color = rgb(nb.stripe),
                                                .intensity = 1.45F,
                                                .range = 3.8F,
                                                .affects_ground = false,
                                                .affects_vehicles = true,
                                                .tag = "billboard_neon"});
            placed_boards.push_back(foot);
        }
    }

    // Real-scale night pines, angular rocks, and scrub tufts (clear of billboards & water!).
    scatter(
        w.random, 4800, {-extent + 1.F, -extent + 1.F}, {extent - 1.F, extent - 1.F}, .62F,
        [&](P2 p) {
            if (land.room(p) < .35F || length(p - uv(spec.landmark.x, spec.landmark.y)) < 1.35F)
                return false;
            for (const P2 c : keep_clear)
                if (length(p - c) < 1.15F) return false;
            for (const P2 b : placed_boards) {
                if (length(p - b) < 1.25F) return false;
                const P2 d = to_uv(p - b);
                if (d.y < .35F && d.y > -2.1F && std::abs(d.x) < 1.25F) return false;
            }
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
