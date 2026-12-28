#include "circuits.hpp"
#include "props.hpp"

#include <array>
#include <cmath>
#include <span>

namespace studio::classic {
namespace {
struct Corner {
    float u, v, radius;
};
struct Hill {
    P2 at;
    float climb, crest, descent, height;
};
struct Night {
    std::span<const Corner> corners;
    P2 start;
    std::span<const Hill> hills;
    P2 landmark;
    int ground, rock, rail, light;
    float spacing;
};

constexpr Corner ridge[]{{-10, -6, 2.3F}, {9, -6, 2.1F}, {11, -2, 2.4F},
                         {7, 4, 2.7F}, {2, 8, 1.8F}, {-2, 6, 1.6F},
                         {0, 1.7F, 1.6F}, {-6, 2.6F, 1.8F}, {-10, 6, 1.9F}};
constexpr Corner harbor[]{{-10, -5, 1.9F}, {6, -5, 1.8F}, {10, -2, 2.1F},
                          {9, 2.7F, 1.8F}, {4, 5.4F, 1.7F}, {-10, 5.4F, 2.3F},
                          {-12, 1.2F, 2.0F}};
constexpr Hill harbor_hills[]{{{7.5F, 3.3F}, 5.8F, 2.6F, 5.6F, .22F}};
constexpr Corner quarry[]{{-10, -7, 1.9F}, {9, -7, 2.1F}, {11, -3, 2.2F},
                          {7, .4F, 1.7F}, {1, -.3F, 1.7F}, {-1, 2.8F, 1.8F},
                          {7.5F, 4.8F, 1.8F}, {7, 9, 2.3F}, {-7, 8, 2.9F},
                          {-11, 3, 2.3F}, {-7, -.5F, 1.6F}};
constexpr Corner timber[]{{-10, -6, 1.8F}, {8, -6, 2.5F}, {11, -1, 2.3F},
                          {8, 5.5F, 2.4F}, {1, 8, 3.5F}, {-8, 8, 3.2F},
                          {-11, 3, 2.4F}, {-7, .5F, 1.7F}, {-6, -1.8F, 1.6F}};
constexpr Hill timber_hills[]{{{9.3F, -3.8F}, 6.F, 2.6F, 6.3F, .56F},
                              {{-8.3F, 4.7F}, 5.2F, 2.2F, 3.8F, .43F}};
constexpr Corner works[]{{-9, -7, 1.9F}, {9, -7, 2.3F}, {11, -3, 2.2F},
                         {7.5F, 1.4F, 2.4F}, {9.5F, 6.4F, 2.1F}, {4, 8.5F, 2.4F},
                         {1.4F, 6.4F, 1.8F}, {.25F, 2.45F, 1.7F}, {-3.0F, 2.3F, 1.6F},
                         {-5.25F, 5.1F, 1.85F}, {-9.1F, 4.1F, 2.2F}, {-12, -2.8F, 1.9F}};
constexpr Hill works_hills[]{{{9.6F, -4.6F}, 4.3F, 2.3F, 4.6F, .46F},
                             {{8.9F, 4.6F}, 6.4F, 2.3F, 6.0F, .36F},
                             {{-6.4F, 4.8F}, 5.7F, 2.4F, 5.5F, .47F}};

constexpr Night nights[]{
    {ridge, {-.5F, -6}, {}, {1, 9.5F}, 0x454660, 0x857592, 0xde853c, 0xffce8f, 2.35F},
    {harbor, {-2, -5}, harbor_hills, {-4, 8}, 0x344855, 0x797981, 0x297e98, 0xaadeff, 2.15F},
    {quarry, {-2, -7}, {}, {1, 6.4F}, 0x695041, 0xb19574, 0xd5a039, 0xffc76f, 2.42F},
    {timber, {-1, -6}, timber_hills, {3, 10}, 0x324848, 0x677181, 0x489d91, 0xc3e8e6, 2.55F},
    {works, {-2, -7}, works_hills, {-1.3F, 6.3F}, 0x49465b, 0x76778c, 0xb94751, 0xffdfad, 2.3F},
};

float where(const Path &path, P2 p) { return path.where(uv(p.x, p.y)); }

struct Ramp {
    float rise, lip, end, floor;
};
Ramp ramp(const Path &path, int index) {
    if (index == 1) {
        const float lip = where(path, {-.65F, 5.4F});
        return {lip - 1.7F, lip, lip + .40F, lip + 3.8F};
    }
    if (index == 3) {
        const float lip = where(path, {1.4F, 7.65F});
        return {lip - 1.65F, lip, lip + .16F, lip + 3.35F};
    }
    return {};
}

// A hillside sampled at one height on each world-Y row. Making the whole
// ribbon follow this profile removes tiny collision steps at crowned turns.
template <int Index> float hillside(float y) {
    if constexpr (Index == 0)
        return .34F + .064F * y;
    return .49F + .103F * y;
}

template <int Index> void prepare(Work &w) {
    auto &track = w.track;
    if constexpr (Index == 0 || Index == 1 || Index == 2) {
        const auto fit = [](V &p) {
            if constexpr (Index == 1) {
                // Keep the flat landing exact after the grade solver. A small
                // residual can register another flight just as the wheels settle.
                if (std::abs(p.z) < .00025F) p.z = 0.F;
            } else {
                p.z = hillside<Index>(p.y);
            }
        };
        for (auto &p : track.vertices) fit(p);
        for (auto &wall : track.walls)
            for (auto &p : wall.points) fit(p);
        for (auto &line : track.lines) {
            fit(line.a);
            fit(line.b);
        }
    }
    place_grid(track);
}

template <int Index> void layout(Work &w) {
    constexpr const auto &spec = nights[Index];
    auto &t = w.track;
    t.extent = 16;
    t.theme = Index == 1 || Index == 4 ? 2 : 4;
    t.laps = 2;
    t.route_minimap = true;
    t.fall = [](P2) { return -1.15F; };
    w.margin_x = 435;
    w.margin_y = 275;
    std::vector<Knot> corners;
    for (const auto &p : spec.corners)
        corners.push_back(at_uv(p.u, p.v, 0.F, 1.54F, p.radius));
    const auto plan = Path::corners(std::move(corners), true, .48F);
    const auto jump = ramp(plan, Index);
    const auto hill = [&](float s, const Hill &h, float at) {
        const float d = std::remainder(s - at, plan.length());
        return h.height * smooth(-h.climb, -.5F * h.crest, d) *
               (1.F - smooth(.5F * h.crest, h.descent, d));
    };
    std::vector<float> summits;
    for (const auto &h : spec.hills) summits.push_back(where(plan, h.at));
    const int count = static_cast<int>(std::ceil(plan.length() / .045F));
    std::vector<Knot> profile;
    for (int i = 0; i < count; ++i) {
        const float s = plan.length() * static_cast<float>(i) / static_cast<float>(count);
        const auto p = plan.at(s);
        float z = 0.F;
        if constexpr (Index == 0 || Index == 2) z = hillside<Index>(p.p.y);
        for (std::size_t j = 0; j < spec.hills.size(); ++j)
            z += hill(s, spec.hills[j], summits[j]);
        if constexpr (Index == 1) {
            // A short ramp up to a drainage cut. The road after it is low and flat
            // enough to take the jump straight without scrubbing speed on landing.
            z += .17F * smooth(jump.rise, jump.lip - .02F, s) *
                 (1.F - smooth(jump.lip + .03F, jump.end - .02F, s));
            // Raise the catch deck to limit the drop, then slope it gently
            // down after the landing. Both slower and faster models clear it.
            z += .075F * smooth(jump.lip + .05F, jump.end - .02F, s) *
                 (1.F - smooth(jump.end + .32F, jump.floor, s));
        }
        if constexpr (Index == 3) {
            // A blind crest without a gap: easing off keeps the car on the road.
            z += .34F * smooth(jump.rise, jump.lip, s) *
                 (1.F - smooth(jump.end, jump.floor, s));
        }
        profile.push_back({p.p.x, p.p.y, z, p.width});
    }
    auto way = Path::points(std::move(profile), true);
    Grade grade{.hold = .26F, .upright = .14F};
    if constexpr (Index == 1 || Index == 3)
        grade.keep.push_back({flat(plan.at(jump.lip).p), 3.F});
    if constexpr (Index != 0 && Index != 2) way = way.graded(grade);
    auto &road = t.road("night circuit", std::move(way));
    const auto &path = road.path;
    if constexpr (Index == 0 || Index == 2) {
        for (float a = 0.F; a < path.length(); a += .10F) {
            const auto p = path.at(a);
            const float dz = hillside<Index>(1.F) - hillside<Index>(0.F);
            if (std::abs(dz) > .001F) road.bank.set(a, a + .10F, dz * p.left().y, .10F);
        }
    }
    t.start = where(path, spec.start);
    for (float f : {.17F, .34F, .51F, .68F, .85F}) {
        const float checkpoint = Index == 1 && f == .51F
                                     ? jump.rise - 1.7F
                                     : t.onto(t.start + f * path.length());
        t.checkpoints.push_back(checkpoint);
    }
    road.extra_left.base(.16F);
    road.extra_right.base(.16F);
    for (const float f : {.26F, .64F, .89F}) {
        const float s = t.onto(t.start + f * path.length());
        auto &side = f < .5F ? road.extra_left : road.extra_right;
        side.set(s - 1.F, s + 1.15F, .32F, .62F);
    }
    if constexpr (Index == 1) {
        road.gap.set(jump.lip, jump.end, 1.F);
        t.no_lines.push_back({jump.lip - .6F, jump.end + 1.4F});
    }
    if constexpr (Index == 3)
        t.airs.push_back({jump.lip - .85F, jump.floor});
}

int lit(Work &w, int color, float strength) {
    return w.scene.add(glowing(rgb(color), strength, rgb(color) * .15F));
}

void grid_marks(Work &w, int rail, int pale, int dark) {
    auto &t = w.track;
    const auto &road = t.route();
    auto &m = w.mesh();
    const auto start = road.path.at(t.start);
    const auto f = start.frame(road.half(t.start, 1) + .27F);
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
    const P2 p = uv(spec.landmark.x, spec.landmark.y);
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
    const auto joint = ramp(path, Index);
    const Land land(t,
                    [&](P2 p) {
                        const auto q = to_uv(p);
                        float rolling = fbm(p.x * .58F, p.y * .58F, 4, 32 + Index) - .5F;
                        if constexpr (Index == 1)
                            return -.33F + rolling * .14F -
                                   .22F * (1 - smooth(.25F, .78F, std::abs(q.x + .4F))) *
                                       smooth(3.6F, 4.5F, q.y);
                        if constexpr (Index == 2)
                            rolling = .13F * std::floor(rolling * 8.F) + .24F * rolling;
                        return -.14F + rolling * (Index == 2 ? 1.20F : .78F);
                    },
                    .23F, 1.05F);
    const float extent = t.extent + 2.7F;
    land.lay(m, ground, {-extent, -extent}, {extent, extent}, .15F);
    if constexpr (Index == 2) {
        // Push the terraced rock away from the uphill shoulder. Start the
        // transition outside a terrain cell so a face cannot clip the kerb.
        for (auto &vertex : m.vertices) {
            const float ceiling = hillside<Index>(vertex.p.y) - .038F;
            if (vertex.p.z <= ceiling) continue;
            const float verge = land.gap(flat(vertex.p), 2.F);
            if (verge < .46F)
                vertex.p.z = std::min(vertex.p.z, ceiling + smooth(.23F, .46F, verge));
        }
    }
    if constexpr (Index == 1) {
        // The drainage channel is visible through the break in the asphalt.
        // A missed jump still uses the normal checkpoint reset.
        const int water = s.add([](const Hit &hit, Look &look) {
            look.color = mix(rgb(0x153544), rgb(0x285364), noise(hit.p * 17.F));
            look.shine = .7F;
            look.mirror = .12F;
            look.rough = .04F;
        });
        m.use(water).flat({lift(uv(-1.1F, 4.05F), -.28F), lift(uv(.27F, 4.05F), -.28F),
                           lift(uv(.27F, 7.93F), -.28F), lift(uv(-1.1F, 7.93F), -.28F)});
    }

    Asphalt surface;
    surface.color = rgb(Index == 0 || Index == 2 ? 0x67646a : 0x626a74);
    surface.marks.edge = 0;
    surface.marks.centre = 0;
    surface.patches = .38F;
    surface.shine = Index == 1 || Index == 4 ? .22F : .075F;
    const auto asphalt_ = asphalt(surface);
    const auto gravel = dirt(rgb(spec.rock), rgb(spec.ground) * .56F, .24F);
    const auto first_road_vertex = m.vertices.size();
    pave(m, road, s.add([=](const Hit &h, Look &look) {
        const float edge = h.t.z * .5F - std::abs(h.t.y);
        if (edge < 0.F) {
            gravel(h, look);
        } else if (edge < .053F) {
            const bool pale_stripe = fract(h.t.x * 2.05F) < .53F;
            look.color = rgb(pale_stripe ? 0xf3ebdb : spec.rail);
            look.glow = look.color * (pale_stripe ? .083F : .028F);
        } else {
            asphalt_(h, look);
        }
    }));
    if constexpr (Index == 0 || Index == 2)
        for (std::size_t i = first_road_vertex; i < m.vertices.size(); ++i)
            m.vertices[i].p.z = hillside<Index>(m.vertices[i].p.y);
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
    auto marks = Marks{.paint = rgb(0xf8eac7), .board = rgb(0xffbf54), .wear = .12F,
                       .glow = .19F, .sharp = .36F,
                       .skip = {{t.start - 2.1F, t.start + .25F}}};
    if constexpr (Index == 1 || Index == 3) {
        marks.skip.push_back({joint.rise - .55F, joint.end + .6F});
        // Repeated transverse yellow bars give both a braking reference and
        // an unambiguous landing edge in the harbor.
        const int warning = road_paint(s, rgb(0xffbd44), .07F, .19F);
        for (float d : {-.6F, -.34F, -.13F})
            stripe(m, road, warning, joint.lip + d, joint.lip + d + .045F, 0.F, 1.26F);
        if constexpr (Index == 1)
            stripe(m, road, warning, joint.end + .11F, joint.end + .18F, 0.F, 1.40F);
    }
    mark(w, road, dark, marks);
    grid_marks(w, rail, pale, dark);

    landmark(w, land, Index, spec, rock_face, rail, steel, dark, front_lamp);
    scatter(
        w.random, 1750, {-14.F, -14.F}, {14.F, 14.F}, .44F,
        [&](P2 p) {
            if (land.room(p) < .32F || length(p - uv(spec.landmark.x, spec.landmark.y)) < 1.08F)
                return false;
            const float distance = land.gap(p);
            const float grove = fbm(p.x * .53F, p.y * .53F, 3, 71 + Index);
            return distance > (Index == 2 ? .48F : .31F) && distance < 3.6F &&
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
