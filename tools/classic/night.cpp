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
struct Jump {
    P2 at;
    float rise, width, lip, landing, runoff;
};
struct Night {
    std::span<const Corner> corners;
    P2 start;
    std::span<const Rise> rises;
    std::span<const Jump> jumps;
    P2 landmark;
    int ground, rock, rail, light;
    float spacing;
};

// A skewed figure eight. The northbound diagonal stays high at the centre;
// the return crosses under it on the way to the small western loop.
constexpr Corner ridge[]{{-12, -9, 2.7F, 1.35F}, {9, 8.7F, 2.2F, 1.58F},
                         {12, 4, 2.4F, 1.17F}, {11, -2, 2.3F, 1.26F},
                         {5, -6, 2.4F, 1.48F}, {1, -5.1F, 2.1F, 1.3F},
                         {-10, 5.7F, 2.4F, 1.18F}, {-14, 1.8F, 2.1F, 1.28F},
                         {-15, -4.8F, 2.1F, 1.49F}};
constexpr Rise ridge_rises[]{{{-4.3F,-2.52F},{3.7F,4.23F}, 6.2F, 8.2F, .85F, true},
                             {{-13.9F,-.1F},{-14.2F,-1.8F}, 3.5F, 5.2F, .37F}};
constexpr Jump ridge_jumps[]{{{7.6F,-4.25F}, 1.65F, 0.F, .24F, 0.F, 3.4F}};

// The quays make a hooked route with two launches at right angles to one
// another. A wide grid funnels to narrower straight ramp approaches.
constexpr Corner harbor[]{{10, 10, 2.0F, 1.73F}, {10, -8, 2.5F, 1.52F},
                          {4, -11, 2.4F, 1.36F}, {-9, -11, 2.4F, 1.34F},
                          {-12, -7, 2.3F, 1.22F}, {-10, -2, 2.0F, 1.24F},
                          {2, -2, 2.1F, 1.30F}, {4, 1.8F, 2.1F, 1.14F},
                          {1.4F, 5, 2.0F, 1.17F}, {-10, 5, 2.3F, 1.43F},
                          {-11, 10, 2.4F, 1.55F}, {-5, 13, 2.0F, 1.32F},
                          {6, 12, 2.2F, 1.55F}};
constexpr Rise harbor_rises[]{{{-4.F,5.F},{-7.F,5.F}, 5.4F, 5.7F, .46F}};
constexpr Jump harbor_jumps[]{{{10,-3.0F}, 1.85F, .48F, .28F, .135F, 3.3F},
                              {{-.8F,-11}, 1.7F, .62F, .32F, .16F, 3.6F}};

// A vertical quarry loop with an inward passage. The short haul lane leaves
// the first shelf and rejoins above the switchback.
constexpr Corner quarry[]{{5,-13,2.4F,1.40F},{10,-8,2.7F,1.43F},{9,-1,2.4F,1.33F},
                          {3,1,2.25F,1.23F},{-3,0,1.8F,1.18F},{-6,4,2.15F,1.18F},
                          {-1,7,2.1F,1.22F},{5,5,1.95F,1.22F},{8,10,2.1F,1.34F},
                          {3,14,2.7F,1.51F},{-5,13,2.2F,1.63F},{-10,8,2.25F,1.60F},
                          {-11,-3,2.5F,1.48F},{-7,-9,2.7F,1.28F},{0,-11,2.5F,1.42F}};
constexpr Rise quarry_rises[]{{{-.2F,-11.F},{3.1F,-12.2F}, 5.4F, 5.3F, .63F},
                              {{-10.55F,2.1F},{-10.84F,-1.2F}, 5.4F, 6.2F, .61F}};
constexpr Jump quarry_jumps[]{{{9.55F,-4.9F}, 1.75F, 0.F, .39F, 0.F, 4.F}};

// The high straight threads across three low roads. Its descent begins
// after it has cleared the third, before the south turnaround.
constexpr Corner timber[]{{-12,-9,2.5F,1.41F},{8,-8,2.7F,1.33F},{12,-4,3.5F,1.82F},
                          {-6.4F,-4,2.1F,1.59F},{-10,1.3F,2.4F,1.18F},{8.2F,1.3F,2.4F,1.18F},
                          {11,7.8F,2.6F,1.45F},{1,11,2.7F,1.36F},{-6,8.8F,3.1F,1.28F},
                          {4.6F,-15,2.8F,1.34F},{-7.5F,-15,2.7F,1.38F},
                          {-13.5F,-12.4F,2.5F,1.4F}};
constexpr Rise timber_rises[]{{{-3.8F,3.87F},{2.3F,-9.84F}, 8.5F, 7.1F, 1.12F, true},
                              {{-2.1F,-8.51F},{2.1F,-8.29F}, 5.8F, 5.2F, .24F}};
constexpr Jump timber_jumps[]{{{-.7F,-15}, 1.85F, .53F, .27F, .055F, 3.45F}};

// The long high road along the freight yard leads into a tight inner S.
// A narrow service road bypasses that S and returns by the signal box.
constexpr Corner works[]{{-13,-7,2.5F,1.34F},{-6,-12,2.5F,1.38F},{3,-11,2.45F,1.62F},
                         {12,-6,2.8F,1.58F},{13,1,3.2F,1.23F},{6,5.8F,2.4F,1.46F},
                         {1,1.25F,2.0F,1.15F},{-3.8F,2.1F,1.85F,1.16F},
                         {-5.4F,8.2F,2.3F,1.47F},{-11.5F,11,2.5F,1.59F},
                         {-15,3.0F,2.4F,1.30F}};
constexpr Rise works_rises[]{{{10.2F,-7.0F},{12.85F,-1.9F}, 7.0F, 7.0F, .97F, true}};
constexpr Jump works_jumps[]{{{-2.5F,-11.61F}, 2.F, 0.F, .41F, 0.F, 4.F}};

constexpr Night nights[]{
    {ridge, {4.2F,4.64F}, ridge_rises, ridge_jumps, {-12.4F,6.9F},
     0x454660, 0x857592, 0xde853c, 0xffce8f, 2.65F},
    {harbor, {10,5.6F}, harbor_rises, harbor_jumps, {-6,7.1F},
     0x344855, 0x797981, 0x297e98, 0xaadeff, 2.55F},
    {quarry, {-7.5F,10.5F}, quarry_rises, quarry_jumps, {-.3F,9.6F},
     0x695041, 0xb19574, 0xd5a039, 0xffc76f, 2.9F},
    {timber, {6.4F,-4}, timber_rises, timber_jumps, {5,12.2F},
     0x324848, 0x677181, 0x489d91, 0xc3e8e6, 3.0F},
    {works, {-8.5F,9.63F}, works_rises, works_jumps, {3.4F,8.0F},
     0x49465b, 0x76778c, 0xb94751, 0xffdfad, 2.7F},
};

float where(const Path &path, P2 p) { return path.where(uv(p.x, p.y)); }

float after(float s, float a, float length) {
    const float d = s - a;
    return d - std::floor(d / length) * length;
}

struct Deck {
    float from, to;
    const Rise &rise;
};

Deck deck(const Path &path, const Rise &rise) {
    return {where(path, rise.from), where(path, rise.to), rise};
}

void branch(Track &t, P2 leave, P2 join, std::initializer_list<P2> bends, bool rough) {
    auto &main = t.roads.front();
    const float a = where(main.path, leave), b = where(main.path, join);
    const auto start = main.path.at(a), end = main.path.at(b);
    const auto knot = [](V p, float width) { return Knot{p.x, p.y, p.z, width}; };
    std::vector<Knot> knots{knot(start.p, .96F),
                            knot(start.p + lift(start.way) * .85F, .96F)};
    for (auto p : bends) knots.push_back(at_uv(p.x, p.y, 0, rough ? 1.16F : .95F));
    knots.push_back(knot(end.p - lift(end.way) * .85F, 1.06F));
    knots.push_back(knot(end.p, 1.12F));
    auto &cut = t.road("service lane", Path::smooth(std::move(knots), false, .48F).joined(main.path));
    if (rough) cut.rough.set(.8F, cut.path.length() - .8F, 1);
    main.open_left.set(a - .1F, a + 1.5F, 1);
    main.open_right.set(a - .1F, a + 1.5F, 1);
    main.open_left.set(b - 1.5F, b + .1F, 1);
    main.open_right.set(b - 1.5F, b + .1F, 1);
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
    constexpr const auto &spec = nights[Index];
    auto &t = w.track;
    t.extent = 22;
    t.theme = Index == 1 || Index == 4 ? 2 : 4;
    t.laps = 2;
    t.route_minimap = true;
    t.fall = [](P2) { return -1.20F; };
    w.margin_x = 410;
    w.margin_y = 275;
    std::vector<Knot> corners;
    for (const auto &p : spec.corners)
        corners.push_back(at_uv(p.u, p.v, 0.F, p.width, p.radius));
    const auto plan = Path::corners(std::move(corners), true, .56F);
    std::vector<Deck> decks;
    for (const auto &rise : spec.rises) decks.push_back(deck(plan, rise));
    const float length = plan.length();
    const float start = where(plan, spec.start);
    std::vector<float> lips;
    for (const auto &jump : spec.jumps) lips.push_back(where(plan, jump.at));
    const int count = static_cast<int>(std::ceil(length / .05F));
    std::vector<Knot> profile;
    for (int i = 0; i < count; ++i) {
        const float s = length * static_cast<float>(i) / static_cast<float>(count);
        const auto p = plan.at(s);
        float z = 0.F;
        float width = p.width;
        for (const auto &d : decks) {
            const float run = after(d.to, d.from, length);
            const float a = after(s, d.from - d.rise.up, length) - d.rise.up;
            z += d.rise.height * smooth(-d.rise.up, 0.F, a) *
                 (1.F - smooth(run, run + d.rise.down, a));
            if (Index == 3 && d.rise.bridge) {
                // Taper to two narrow lanes on the deck to shorten the
                // overhead cover on each of the lower roads.
                const float taper = smooth(-1.65F, 0.F, a) *
                                    (1.F - smooth(run, run + 1.65F, a));
                width = mix(width, .98F, taper);
            }
        }
        for (std::size_t j = 0; j < lips.size(); ++j) {
            const auto &jump = spec.jumps[j];
            const float a = std::remainder(s - lips[j], length);
            const float drop = jump.width > 0.F ? jump.width - .025F : 0.F;
            const float catch_ = jump.width > 0.F ? jump.width + .25F : .11F;
            z += jump.lip * smooth(-jump.rise, 0.F, a) *
                 (1.F - smooth(drop, jump.width > 0.F ? jump.width + .025F : jump.runoff, a));
            if (jump.width > 0.F)
                z += jump.landing * smooth(.02F, drop, a) *
                     (1.F - smooth(catch_, jump.runoff + jump.width, a));
        }
        // All twelve grid places remain on a passing straight, even when
        // the first turn beyond it narrows to a single racing line.
        const float grid_weight = 1.F - smooth(2.1F, 3.0F, std::abs(std::remainder(s-start,length)));
        profile.push_back({p.p.x, p.p.y, z, mix(width, spec.corners.front().width + .29F, grid_weight)});
    }
    auto way = Path::points(std::move(profile), true);
    Grade grade{.hold = .29F, .upright = .12F};
    for (std::size_t j = 0; j < lips.size(); ++j) {
        // Preserve the lip. Let the grade solver blend the runout into
        // the next bend so the wheels stay planted after touchdown.
        const float hold = Index == 0 ? 1.15F : (Index == 1 ? 1.05F : 2.7F);
        grade.keep.push_back({flat(plan.at(lips[j]).p), hold});
    }
    if constexpr (Index == 2) {
        // Keep the two meshes coplanar through the quarry split and merge.
        grade.keep.push_back({uv(2.2F, .84F), 2.6F});
        grade.keep.push_back({uv(3.8F, 5.4F), 2.25F});
    }
    if constexpr (Index == 4) {
        grade.keep.push_back({uv(7.05F, 5.04F), 2.15F});
        grade.keep.push_back({uv(-7.1F, 8.98F), 2.25F});
    }
    way = way.graded(grade);
    auto &road = t.road("night circuit", std::move(way));
    t.start = start;
    road.extra_left.base(.13F);
    road.extra_right.base(.13F);
    for (const auto &d : decks)
        if (d.rise.bridge)
            road.level.set(d.from - .40F, d.from + after(d.to, d.from, length) + .40F, 1.F);
    for (std::size_t j = 0; j < lips.size(); ++j) {
        const auto &jump = spec.jumps[j];
        const float a = lips[j];
        if (jump.width > 0.F)
            road.gap.set(a, a + jump.width, 1.F);
        t.airs.push_back({a - .75F, a + jump.width + jump.runoff + .65F});
        t.no_lines.push_back({a - .50F, a + jump.width + 1.25F});
    }
    for (float f : {.12F,.26F,.40F,.54F,.68F,.82F,.94F}) {
        float at = t.onto(t.start + f * length);
        for (const auto &jump : t.no_lines)
            if (at > jump.from - .5F && at < jump.to + .5F) at = t.onto(jump.from - 1.F);
        t.checkpoints.push_back(at);
    }
    if constexpr (Index == 3) {
        t.checkpoints.clear();
        for (const P2 p : {P2{-6.65F,-3.8F}, P2{6.4F,1.32F}, P2{8.4F,8.6F},
                           P2{-3.7F,9.65F}, P2{3.84F,-11.7F}, P2{-5.F,-15.F}, P2{-8.8F,-8.9F}})
            t.checkpoints.push_back(where(road.path, p));
    }
    if constexpr (Index == 2)
        branch(t, {2.2F,.84F}, {3.8F,5.4F}, {{-.2F,1.37F},{-.55F,2.9F},
                   {-.45F,4.75F},{1.35F,5.84F}}, true);
    if constexpr (Index == 4)
        branch(t, {7.05F,5.04F}, {-7.1F,8.98F}, {{4.85F,6.95F},{.65F,8.45F},{-3.8F,9.1F}}, false);
}

int lit(Work &w, int color, float strength) {
    return w.scene.add(glowing(rgb(color), strength, rgb(color) * .15F));
}

void grid_marks(Work &w, int rail, int pale, int dark) {
    auto &t = w.track;
    const auto &road = t.route();
    auto &m = w.mesh();
    const auto start = road.path.at(t.start);
    const int far = to_uv(start.left()).y >= 0.F ? 1 : -1;
    const bool end_on = std::abs(to_uv(start.way).x) < .58F;
    const float clearance = end_on ? .39F : .29F;
    const float side = static_cast<float>(far) * (road.half(t.start, far) + clearance);
    // On the north/south grid, turn the signal towards the camera so the
    // four countdown lamps do not stack on top of one another.
    const auto f = end_on ? place(road.on(t.start, side), uv_yaw) : start.frame(side);
    m.use(rail).box(f, {-.27F, -.035F, -.12F}, {.27F, .035F, .30F});
    m.use(dark).box(f, {-.24F, -.06F, .075F}, {.24F, -.025F, .28F});
    lamp_row(w, f.at({-.166F, -.076F, .16F}), f.dir({.11F, 0, 0}), dark);
    const int timing = on_road(w.scene, checker(w));
    stripe(m, road, timing, t.start - .072F, t.start + .072F, 0.F, start.width);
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
              int dark, int glow) {
    auto &m = w.mesh();
    P2 p = uv(spec.landmark.x, spec.landmark.y);
    const P2 origin = p;
    for (const P2 shift : {P2{0, 0}, P2{0, 1.F}, P2{1.F, 1.F}, P2{-1.F, 1.F},
                           P2{0, 2.F}, P2{-1.F, 2.F}}) {
        p = origin + uv(shift.x, shift.y);
        if (land.gap(p) > 1.05F && land.room(p) > .55F) break;
    }
    if (land.gap(p) < 1.05F || land.room(p) < .55F) return;
    const auto f = land.frame(p, uv_yaw, 1.F, .03F);
    if (index == 0) {
        m.use(wall).cylinder(f, .21F, .60F, 12);
        m.use(pale).cylinder(f.moved({0, 0, .47F}), .223F, .044F, 12);
        m.use(glow).cylinder(f.moved({0, 0, .575F}), .163F, .092F, 12);
        m.use(roof).cylinder(f.moved({0, 0, .66F}), .21F, .10F, 12, .025F);
    } else if (index == 1) {
        for (float x : {-.4F, .4F}) {
            container(m, f.moved({x, 0, 0}), x < 0 ? wall : roof, pale, 1.1F);
            container(m, f.moved({x, 0, .25F}), x < 0 ? roof : wall, pale);
        }
    } else if (index == 2) {
        m.use(wall).box(f, {-.55F, -.30F, 0}, {.55F, .30F, .23F});
        for (float x : {-.38F, .05F, .41F}) {
            m.use(roof).cylinder(f.moved({x, 0, .22F}), .16F, .31F, 12);
            m.use(pale).cylinder(f.moved({x, 0, .49F}), .167F, .03F, 12);
        }
    } else if (index == 3) {
        house(m, f, {.86F, .4F, .37F}, wall, roof, glow, pale, .32F);
    } else {
        house(m, f, {.91F, .53F, .40F}, wall, roof, glow, pale, .19F);
        for (float x : {-.32F, .31F})
            m.use(dark).cylinder(f.moved({x, .13F, .42F}), .047F, .40F, 8);
        // A short siding and parked freight beside the signal building.
        const auto siding = f.moved({0, .64F, .015F});
        for (int i = -7; i <= 7; ++i)
            m.use(dark).box(siding.moved({.14F * static_cast<float>(i), 0, 0}),
                            {.042F, .29F, .023F});
        for (float y : {-.098F, .098F})
            m.use(pale).box(siding, {-1.05F, y - .012F, .02F}, {1.05F, y + .012F, .037F});
        container(m, siding.moved({.51F, 0, .04F}), wall, pale, .88F);
    }
    w.scene.lights.push_back({f.at({0, -.45F, .39F}), rgb(spec.light) * .38F, 1.6F, .035F});
}

template <int Index> void dress(Work &w) {
    constexpr const auto &spec = nights[Index];
    auto &s = w.scene;
    auto &m = w.mesh();
    const auto &t = w.track;
    const auto &road = t.route();
    const auto &path = road.path;
    // Keep a blue fill between fixtures. A low directional key shapes the land
    // and the fixtures supply separate warm or cool pools over the apexes.
    sun(s, 325.F - 12.F * Index, 31.F, {.24F, .27F, .37F},
        {.10F, .16F, .27F}, {.21F, .25F, .34F}, .032F);
    s.exposure = 1.44F;
    s.contrast = 1.075F;
    s.saturation = 1.16F;
    s.bloom = .22F;
    s.bloom_from = .76F;
    w.shadow_color = 0x332e50;
    const int ground = s.add(dirt(rgb(spec.ground), rgb(spec.ground) * .49F, .10F));
    const int rock_face = s.add(rock(rgb(spec.rock), rgb(spec.rock) * .43F));
    const int dark = s.add(plain(rgb(0x343a48)));
    const int steel = s.add(concrete(rgb(0x91929c), .30F));
    const int rail = s.add(plain(rgb(spec.rail)));
    const int pale = road_paint(s, rgb(0xf6e8c5), .09F, .095F);
    const int front_lamp = lit(w, spec.light, 3.9F);
    const int guide_lamp = lit(w, Index == 1 ? 0xffbb72 : 0xaddcff, 1.45F);
    const int wood = s.add(bark(rgb(0x685746)));
    const int leaves_ = s.add(leaves(rgb(0x33584f), rgb(0x253a41), .14F));
    const Land land(t,
                    [&](P2 p) {
                        float rolling = fbm(p.x * .58F, p.y * .58F, 4, 32 + Index) - .5F;
                        if constexpr (Index == 1)
                            return -.39F + rolling * .15F;
                        if constexpr (Index == 2)
                            rolling = .14F * std::floor(rolling * 7.F) + .22F * rolling;
                        return -.30F + rolling * (Index == 2 ? 1.20F : .68F);
                    },
                    .12F, .72F);
    const float extent = t.extent + 2.7F;
    land.lay(m, ground, {-extent, -extent}, {extent, extent}, .16F);

    // Keep the entire terrain cell below the shoulder wherever it can meet
    // the pavement. Choose the low road at a crossing so the underpass stays open.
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
            const bool raised = piece.level.at(near.s, piece.path.length()) > .5F ||
                                !piece.exists(near.s);
            const float rim = piece.on(near.s, std::clamp(near.side, -half, half)).z;
            const float ceiling = (raised ? std::min(rim - .35F, -.20F) : rim - .085F);
            vertex.p.z = std::min(vertex.p.z, ceiling + 1.2F * smooth(.25F, .47F, verge));
        }
    }

    const int water = s.add([](const Hit &hit, Look &look) {
        look.color = mix(rgb(0x143344), rgb(0x264e61), noise(hit.p * 14.F));
        look.shine = .68F;
        look.mirror = .12F;
        look.rough = .04F;
    });
    for (const auto &jump : spec.jumps) {
        if (jump.width <= 0.F) continue;
        const auto at = path.at(where(path, jump.at) + jump.width * .5F);
        const auto f = place(lift(flat(at.p), -.27F), at.yaw());
        const float a = jump.width * .55F + .035F;
        m.use(water).flat({f.at({-a,-2.1F,0}), f.at({a,-2.1F,0}),
                           f.at({a,2.1F,0}), f.at({-a,2.1F,0})});
    }

    Asphalt surface;
    surface.color = rgb(Index == 0 || Index == 2 ? 0x5c5963 : 0x5a626d);
    surface.marks.edge = 0;
    surface.marks.centre = 0;
    surface.patches = .14F;
    surface.cracks = .18F;
    surface.grain = .65F;
    surface.shine = Index == 1 || Index == 4 ? .18F : .055F;
    const auto asphalt_ = asphalt(surface);
    auto side_surface = surface;
    side_surface.color = rgb(Index == 2 ? 0x756b60 : 0x4c5868);
    side_surface.shine = .025F;
    side_surface.grain = Index == 2 ? 1.5F : .55F;
    const auto service_surface = asphalt(side_surface);
    const auto apron = plain(rgb(Index == 1 || Index == 4 ? 0x596571 : 0x837e85), .04F);
    const int fascia = s.add(concrete(rgb(0x6c7787), .22F));
    const int pier = s.add(concrete(rgb(0x837b76), .36F));
    for (const auto &piece : t.roads) {
        const bool main = &piece == &road;
        const float end = piece.path.length();
        const auto merges = t.branches;
        const int painted = s.add([=](const Hit &h, Look &look) {
            const float edge = h.t.z * .5F - std::abs(h.t.y);
            bool junction = !main && (h.t.x < 1.45F || h.t.x > end - 1.45F);
            if (main)
                for (const auto &b : merges)
                    junction |= std::abs(std::remainder(h.t.x - b.leaves, end)) < 1.50F ||
                                std::abs(std::remainder(h.t.x - b.returns, end)) < 1.50F;
            if (junction) {
                asphalt_(h, look);
            } else if (edge < 0.F) {
                apron(h, look);
            } else if (edge < .061F) {
                const bool pale_stripe = fract(h.t.x * 1.78F) < .59F;
                look.color = rgb(pale_stripe ? 0xf4efe8 : spec.rail);
                look.glow = look.color * (pale_stripe ? .09F : .033F);
            } else if (main) {
                asphalt_(h, look);
            } else {
                service_surface(h, look);
            }
        });
        pave(m, piece, painted, {.thick = .07F});
        for (const auto &span : piece.level.spans()) {
            pave(m, piece, fascia, {.from = span.from, .to = span.to, .lift = -.016F,
                                   .beyond = .048F, .thick = .14F});
            for (float at = span.from + .45F; at < span.to - .25F; at += 2.2F) {
                const auto mid = piece.path.at(at);
                for (const float side : {-1.F, 1.F}) {
                    const auto q = mid.frame(side * .45F, -.15F);
                    const auto low = flat(q.o);
                    if (std::ranges::any_of(t.floors(low), [&](const auto &f) { return f.z + .38F < q.o.z; }))
                        continue;
                    bool clear = true;
                    for (const float x : {-.18F,.18F})
                        for (const float y : {-.19F,.19F})
                            for (const auto &f : t.floors(flat(q.at({x,y,0}))))
                                clear &= f.z + .24F >= q.o.z;
                    if (clear)
                        m.use(pier).box(q, {-.14F,-.13F,-1.7F}, {.14F,.13F,0.F});
                }
            }
        }
    }
    for (const auto &wall : t.walls) {
        const auto line = beside(wall, .029F);
        for (const auto &[front, section] :
             split(line, [&](P2 p) { return near_side(road, wall, p); })) {
            if (section.points.size() < 2)
                continue;
            if constexpr (Index == 2)
                kerb(m, section, steel, .065F, front ? .042F : .080F);
            else
                guard_rail(m, section, front ? steel : rail, dark, front ? .048F : .086F);
        }
    }

    for (float a = t.start + .6F; a < t.start + path.length(); a += spec.spacing) {
        if (!road.exists(a)) continue;
        const auto mid = path.at(a);
        // Always put the tall pole on the far side of the camera. Low markers
        // on the opposite verge remain visible without screening the car.
        const int far = to_uv(mid.left()).y >= 0.F ? 1 : -1;
        const float side = static_cast<float>(far);
        const auto foot = flat(road.on(a, side * (road.half(a, far) + .22F)));
        const float room = land.room(foot);
        if (land.gap(foot) > .13F && room > .31F) {
            const float height = std::clamp(room + .05F, .34F, .72F);
            lamp_post(w, lift(foot, land.at(foot) - .025F), mid.yaw() - side * pi * .5F,
                      dark, front_lamp, rgb(spec.light), 1.25F * height / .72F, height, 3.85F);
        }
        auto marker = mid.frame(-side * (road.half(a, -far) + .07F));
        m.use(dark).box(marker, {-.04F, -.023F, -.045F}, {.04F, .023F, .039F});
        m.use(guide_lamp).box(marker, {-.031F, -.020F, .037F}, {.031F, .020F, .044F});
    }
    auto marks = Marks{.paint = rgb(0xf8eac7), .board = rgb(0xffbf54),
                       .centre = Index != 1 && Index != 2, .wear = .12F, .glow = .19F, .sharp = .36F,
                       .skip = {{t.start - 2.1F, t.start + .25F}}};
    const int warning = road_paint(s, rgb(0xffbd44), .07F, .19F);
    for (const auto &jump : spec.jumps) {
        const float lip = where(path, jump.at);
        const float width = path.at(lip).width - .15F;
        marks.skip.push_back({lip - 1.6F, lip + jump.width + .6F});
        for (float d : {-.68F, -.41F, -.18F})
            stripe(m, road, warning, lip + d, lip + d + .046F, 0.F, width);
        if (jump.width > 0.F)
            stripe(m, road, warning, lip + jump.width + .12F, lip + jump.width + .18F, 0.F, width);
    }
    for (const auto &b : t.branches) {
        marks.skip.push_back({b.leaves - .35F, b.leaves + 1.55F});
        marks.skip.push_back({b.returns - 1.8F, b.returns + .42F});
        const auto &cut = t.roads.at(b.road);
        const auto center = cut.path.at(1.1F);
        guide(w, cut, {.arrow = pale, .post = dark, .sharp = .58F,
                       .skip = {{0.F, center.s}, {cut.path.length() - 1.1F, cut.path.length()}}});
    }
    mark(w, road, dark, marks);
    grid_marks(w, rail, pale, dark);

    landmark(w, land, Index, spec, rock_face, rail, steel, dark, front_lamp);
    scatter(
        w.random, 1700, {-18.F, -18.F}, {18.F, 18.F}, .57F,
        [&](P2 p) {
            if (land.room(p) < .32F || length(p - uv(spec.landmark.x, spec.landmark.y)) < 1.08F)
                return false;
            const float distance = land.gap(p);
            const float grove = fbm(p.x * .53F, p.y * .53F, 3, 71 + Index);
            return distance > .53F && distance < 3.6F &&
                   grove > (Index == 3 ? .43F : .51F);
        },
        [&](P2 p) {
            const auto f = land.frame(p, uv_yaw, 1.F, .035F);
            if constexpr (Index == 0 || Index == 3) {
                if (land.room(p) > .68F && w.random.chance(Index == 3 ? .66F : .22F)) {
                    pine(m, f, wood, leaves_, w.random(.28F, .55F), w.random, 5);
                    return;
                }
            }
            if constexpr (Index == 1 || Index == 4) {
                if (land.room(p) > .53F && land.gap(p) > .8F && w.random.chance(.22F)) {
                    container(m, f.turned(w.random(-.08F, .08F)), rail, steel, .72F);
                    return;
                }
            }
            m.use(rock_face);
            const float size = w.random(.075F, .235F);
            boulder(m, f.o, {size, size * .77F, size * .67F}, w.random, 6);
        });
}

const Register one{{6, "classic06", "Beacon Ridge", "Night hillside", "", 3, "", layout<0>, dress<0>, prepare<0>}};
const Register two{{7, "classic07", "Breakwater Run", "Night harbor", "", 4, "", layout<1>, dress<1>, prepare<1>}};
const Register three{{8, "classic08", "Lantern Quarry", "Night quarry", "", 4, "", layout<2>, dress<2>, prepare<2>}};
const Register four{{9, "classic09", "Timber Crest", "Moonlit forest", "", 4, "", layout<3>, dress<3>, prepare<3>}};
const Register five{{10, "classic10", "Signal Works", "Night rail yard", "", 3, "", layout<4>, dress<4>, prepare<4>}};
} // namespace
} // namespace studio::classic
