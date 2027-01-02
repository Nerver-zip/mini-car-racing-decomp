#include "site.hpp"

#include "catalogue.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>

namespace studio::elements {
namespace {

using classic::inside_edge;
using classic::pavement;

int far_side(const Path::Place &p) { return to_uv(p.left()).y >= 0.F ? 1 : -1; }
// Whether something as high as that may stand at the far edge of a road without hiding another one.
// Asked a little beyond the edge, as the road itself does not count.
bool clear_behind(const Land &land, V edge, float height) {
    const P2 behind = flat(edge) + P2{-.2F, .2F};
    return land.room(behind) + land.at(behind) > edge.z + height;
}

} // namespace

namespace {
constexpr V fire{1.F, .31F, .065F}; // light of molten rock
// Lava lights its surroundings from above, as the lit smoke does: from the surface itself the
// walls would leave the road beside it dark. Below a bridge the light stays under the deck.
float glow_height(const Work &w, V p, float wanted) {
    for (const auto &floor : w.track.floors(flat(p)))
        if (floor.z > p.z && floor.z < p.z + wanted + .15F)
            return std::min(wanted, std::max(.08F, (floor.z - p.z) * .45F));
    return wanted;
}
} // namespace

// ---- light ------------------------------------------------------------------

void daylight(Work &w, const Day &d) {
    auto &s = w.scene;
    sun(s, d.azimuth, d.height, d.sun, d.zenith, d.horizon, .022F);
    s.exposure = d.exposure, s.saturation = d.saturation, s.contrast = d.contrast;
    s.bounce_scale = d.bounce, s.bloom = d.bloom, s.bloom_from = 1.05F;
    const auto part = [](float v, int shift) {
        return static_cast<int>(std::lround(clamp01(v) * 255.F)) << shift;
    };
    w.shadow_color = part(d.shadow.x, 16) | part(d.shadow.y, 8) | part(d.shadow.z, 0);
}

void nightfall(Work &w, const Night &n) {
    constexpr float brighter = 4.2F, camera = 1.25F, seen = .42F;
    auto &s = w.scene;
    sun(s, n.azimuth, n.height, n.moon * brighter, n.zenith * brighter, n.horizon * brighter,
        .020F);
    s.exposure = n.exposure * camera, s.contrast = 1.14F, s.saturation = 1.08F;
    s.bounce_scale = n.bounce, s.bloom = n.bloom, s.bloom_from = n.bloom_from * camera;
    auto &d = s.dynamic_lighting;
    d.enabled = d.headlights = true;
    d.ground_exposure = seen;
    d.ambient = n.ambient * 1.2F, d.shade_ambient = n.shade * 1.3F, d.sky_color = n.sky * 1.2F;
    d.vehicle_exposure = n.vehicles, d.ground_dynamic_scale = n.ground;
    d.specular_strength = n.shine, d.headlight_scale = n.headlights;
    d.env_vehicle_scale = n.lamps_on_cars;
    w.shadow_color = 0x1d1c30;
}

// ---- roads ------------------------------------------------------------------

namespace {

// Newer tar in strips and squares with sealed edges, and stains of oil. `x` runs along the
// road, `y` to the left.
void repairs(float x, float y, Look &l) {
    struct Kind {
        float pitch, share, along, along_more, across, across_more, spread;
    };
    // Squares, long strips along the lanes, short ones across, and some from side to side.
    constexpr std::array<Kind, 5> kinds{{{.74F, .62F, .07F, .16F, .045F, .09F, .36F},
                                         {1.9F, .70F, .40F, .50F, .026F, .030F, .34F},
                                         {1.30F, .60F, .18F, .30F, .030F, .030F, .30F},
                                         {1.15F, .60F, .026F, .034F, .18F, .26F, .20F},
                                         {2.90F, .62F, .050F, .060F, .90F, .0F, .0F}}};
    for (std::size_t k = 0; k < kinds.size(); ++k) {
        const Kind &a = kinds[k];
        const auto seed = static_cast<std::uint32_t>(240 + k);
        const int cell = static_cast<int>(std::floor(x / a.pitch));
        if (hash(cell, 1, 0, seed) > a.share)
            continue;
        const float middle = (static_cast<float>(cell) + .5F) * a.pitch,
                    half =
                        std::min(a.along + a.along_more * hash(cell, 2, 0, seed), a.pitch * .48F),
                    at = a.spread * (2 * hash(cell, 3, 0, seed) - 1),
                    wide = a.across + a.across_more * hash(cell, 4, 0, seed),
                    lean = .10F * (hash(cell, 5, 0, seed) - .5F);
        const float in = std::min(half - std::abs(x - middle + lean * (y - at)),
                                  wide - std::abs(y - at - lean * (x - middle)));
        if (in > 0)
            l.color *= in < .0095F ? .30F : .60F + .22F * hash(cell, 6, 0, seed);
    }
    const float old = smooth(.55F, .68F, fbm(x * .55F, y * .9F, 3, 244));
    l.color *= 1 - .46F * old * smooth(.44F, .58F, fbm(x * 5.F, y * 8.F, 4, 245));
}

} // namespace

void pave_roads(Work &w, const Pavement &look) {
    auto &s = w.scene;
    auto &m = w.mesh();
    const auto &t = w.track;
    const auto tar = asphalt(
        {.color = look.tar, .patches = 0, .cracks = .12F, .marks = {.edge = 0, .centre = 0}});
    const int fascia = s.add(concrete(look.deck, .30F)),
              pier = s.add(concrete(look.deck * .95F, .40F));
    for (const auto &piece : t.roads) {
        const auto *road = &piece;
        const auto *track = &t;
        const int painted = s.add([=](const Hit &h, Look &l) {
            Hit at = h;
            // Roads that meet share one pavement: paint its inside once, its border once.
            if (track->roads.size() > 1) {
                V best = pavement(*road, h.p);
                for (const auto &other : track->roads) {
                    if (&other == road)
                        continue;
                    const V near = pavement(other, h.p);
                    if (inside_edge(near) > inside_edge(best))
                        best = near;
                }
                if (inside_edge(best) > -.2F)
                    at.t = best;
            }
            const float edge = inside_edge(at.t), x = at.t.x, y = at.t.y;
            if (edge < 0.F) {
                look.apron(h, l);
                return;
            }
            const int side = y > 0 ? 1 : 0;
            const bool kerb = look.kerbed >= 1.F || hash(static_cast<int>(std::floor(x / 6.5F)),
                                                         side, 0, 246) < look.kerbed;
            if (kerb && edge < .038F) {
                l.color = (fract(x / .105F) < .5F ? look.kerb : look.kerb_other) *
                          (.80F + .24F * noise(h.p * 52.F));
                return;
            }
            tar(at, l), repairs(x, y, l);
            const auto line = [&](float from) { return std::abs(edge - from) < .0075F; };
            if (line(.066F) || (look.two_lines && line(.094F)))
                l.color = mix(l.color, look.line,
                              .88F * smooth(.20F, .38F, fbm(x * 9.F, y * 9.F + 40.F, 3, 247)));
            // The lighting of the game damps the grain of level ground, but not that of a climb,
            // where a headlight would turn it into blotches.
            const float level = smooth(.955F, .992F, h.n.z);
            bump(l, h.p, .009F, look.grain * .0045F * (.15F + .85F * level),
                 [](V q) { return noise(q.x * 50.F, q.y * 50.F, 13); });
        });
        // A side road ends flush with the main road: a slab end would cast a shadow there.
        pave(m, piece, painted, {.thick = &piece == &t.route() ? .065F : 0.F});
        for (const auto &span : piece.level.spans()) {
            pave(m, piece, fascia,
                 {.from = span.from,
                  .to = span.to,
                  .lift = -.012F,
                  .beyond = .036F,
                  .thick = look.deck_thick});
            for (float at = span.from + .45F; at < span.to - .25F; at += look.pier_step)
                for (const float side : {-1.F, 1.F}) {
                    const auto q = piece.path.at(at).frame(side * .42F, -look.deck_thick);
                    bool clear = true;
                    for (const float x : {-.22F, 0.F, .22F})
                        for (const float y : {-.22F, 0.F, .22F})
                            for (const auto &f : t.floors(flat(q.at({x, y, 0}))))
                                clear &= f.z + .24F >= q.o.z;
                    if (clear)
                        m.use(pier).box(q, {-.12F, -.11F, -look.pier_depth}, {.12F, .11F, 0.F});
                }
        }
    }
}

Pavement volcanic_road() {
    Pavement look;
    look.line = {.66F, .44F, .045F}, look.two_lines = true, look.kerbed = .36F;
    look.apron = embers();
    look.deck = {.40F, .33F, .29F}, look.pier_step = 1.9F;
    return look;
}
Pavement snowy_road(float light) {
    Pavement look;
    look.tar = {.070F, .077F, .078F}, look.apron = rough_snow(light);
    look.deck = {.34F, .35F, .41F}, look.pier_step = 1.9F;
    return look;
}

void sign_roads(Work &w, const Signs &look) {
    auto &s = w.scene;
    auto &m = w.mesh();
    auto &t = w.track;
    const int pale =
        road_paint(s, look.arrow.value_or(look.paint), .12F, std::max(look.glow, .04F));
    const auto marks_for = [&](const Road &road, std::vector<Span> skip) {
        for (const auto &record : t.records) {
            const auto near = road.path.nearest(flat(record.p), 1.F, &record.p.z);
            if (near.distance < .8F)
                skip.push_back({near.s - .34F, near.s + .34F});
        }
        return Marks{.paint = look.paint,
                     .arrow = look.arrow,
                     .board = look.board,
                     .stripes = look.stripes,
                     .centre = look.centre,
                     .wear = look.wear,
                     .glow = look.glow,
                     .sharp = look.sharp,
                     .skip = std::move(skip)};
    };
    auto skip = look.skip;
    skip.push_back({t.start - 2.1F, t.start + .25F});
    const auto &road = t.route();
    const auto &path = road.path;
    for (const auto &b : t.branches) {
        const auto &cut = t.roads.at(b.road);
        const auto arrow = [&](const Road &on, float at, float side, P2 target) {
            const auto base = on.path.at(at);
            const auto heading = unit(mix(base.way, target, .5F));
            const auto point = [&](float x, float y) {
                const auto off = heading * x + left_of(heading) * y;
                return on.on(at + dot(off, base.way), side + dot(off, base.left()), .0055F);
            };
            m.use(pale);
            m.flat({point(-.22F, -.022F), point(.06F, -.022F), point(.06F, .022F),
                    point(-.22F, .022F)});
            m.flat({point(.045F, -.088F), point(.23F, 0.F), point(.045F, .088F)});
        };
        // Both lanes show where they lead, each on the side to which its road turns off.
        const auto before = path.at(b.leaves - 1.6F);
        const P2 ahead = path.at(b.leaves + 1.8F).way, aside = cut.path.at(1.8F).way;
        const float lane = before.width * .24F * (cross(ahead, aside) > 0 ? 1.F : -1.F);
        arrow(road, b.leaves - 1.6F, -lane, ahead), arrow(road, b.leaves - 1.6F, lane, aside);
        const float end = cut.path.length();
        const P2 out = path.at(b.returns + 1.6F).way;
        const auto shared = [](const Road &piece, const Road &other, float from, float sign) {
            for (float d = 0.F; d < 8.F; d += .1F)
                if (inside_edge(pavement(other, piece.path.at(from + d * sign).p)) < -.25F)
                    return d + .2F;
            return 8.F;
        };
        const float leave = shared(cut, road, 0.F, 1.F), meet = shared(cut, road, end, -1.F),
                    join = shared(road, cut, b.returns, -1.F);
        // Each road has its arrow where it still runs alone, and its dashes end before that.
        const float on_road = std::max(1.75F, join + .3F), on_cut = std::max(1.75F, meet + .3F);
        arrow(road, b.returns - on_road, 0.F, out), arrow(cut, end - on_cut, 0.F, out);
        skip.push_back({b.leaves - 1.15F, b.leaves + shared(road, cut, b.leaves, 1.F)});
        skip.push_back({b.returns - on_road - .4F, b.returns + 1.25F});
        auto marks = marks_for(cut, {{0.F, leave}, {end - on_cut - .4F, end}});
        marks.sharp = std::max(look.sharp, .5F);
        mark(w, cut, look.dark, marks);
    }
    mark(w, road, look.dark, marks_for(road, std::move(skip)));
    // The arch hangs over the road: the map of heights must not take it for a wall.
    classic::grid_marks(w, slim(w, look.rail), pale, slim(w, look.dark), slim(w, look.post), true);
    paint_records(w, true);
    if (w.scene.dynamic_lighting.enabled)
        for (const auto &record : t.records)
            if (record.thing == Thing::magma)
                w.scene.lights.push_back(
                    {record.p + V{0, 0, glow_height(w, record.p, .55F)}, fire * .20F, 1.7F, .16F});
}

void volcanic_signs(Work &w, const Land &land) {
    auto &s = w.scene;
    const int post = s.add(metal(rgb(0x5f4a44), .06F, .5F)),
              dark = s.add(plain(rgb(0x262223), .15F));
    sign_roads(w, {.paint = {.66F, .44F, .045F},
                   .board = {.86F, .66F, .05F},
                   .arrow = V{.74F, .74F, .71F},
                   .post = post,
                   .rail = post,
                   .pale = s.add(plain(rgb(0xd8d2c6), .06F)),
                   .dark = dark});
    way_signs(w, land, dark);
}
void snowy_signs(Work &w, const Land &land) {
    auto &s = w.scene;
    const int post = s.add(metal(rgb(0x7c8290), .10F, .45F)),
              dark = s.add(plain(rgb(0x23252b), .15F));
    sign_roads(w, {.paint = {.74F, .75F, .74F},
                   .board = {.74F, .05F, .04F},
                   .stripes = {.78F, .78F, .76F},
                   .post = post,
                   .rail = post,
                   .pale = s.add(plain(rgb(0xdadad8), .06F)),
                   .dark = dark});
    way_signs(w, land, dark);
}

// ---- barriers ---------------------------------------------------------------

std::vector<std::pair<int, Line3>> parts_of(const Line3 &line, const std::function<int(V)> &kind) {
    std::vector<std::pair<int, Line3>> parts;
    for (const V p : line.points) {
        const int now = kind(p);
        if (parts.empty() || parts.back().first != now) {
            if (!parts.empty())
                parts.back().second.points.push_back(p);
            parts.push_back({now, {}});
        }
        parts.back().second.points.push_back(p);
    }
    if (line.closed && parts.size() == 1)
        parts[0].second.closed = true;
    else if (line.closed && !line.points.empty())
        parts.back().second.points.push_back(line.points.front());
    return parts;
}

bool before_road(const Track &track, V place) {
    float best = 1e9F;
    P2 away;
    for (const Road &road : track.roads) {
        const V mid = road.path.at(road.path.nearest(flat(place), 2.F, &place.z).s).p;
        if (const float d = length(mid - place); d < best)
            best = d, away = flat(mid) - flat(place);
    }
    return away.y - away.x > .2F; // the viewer looks along -x, +y
}

int slim(Work &w, int material) {
    auto &all = w.scene.materials;
    all.push_back(all.at(static_cast<std::size_t>(material)));
    all.back().thin = true;
    return static_cast<int>(all.size()) - 1;
}

void curb_wall(Work &w, const Line3 &line, int concrete, float height, float front_height) {
    for (const auto &[front, part] :
         parts_of(line, [&](V p) { return before_road(w.track, p) ? 1 : 0; })) {
        const float top = front ? front_height : height;
        sweep(w.mesh().use(concrete), part,
              {{-.01F, -.1F},
               {-.01F, .025F},
               {.012F, top},
               {.045F, top},
               {.07F, .025F},
               {.07F, -.1F}},
              false);
    }
}

bool on_bridge(const Track &track, V place) {
    float best = 1e9F;
    bool bridge = false;
    for (const Road &road : track.roads) {
        const auto near = road.path.nearest(flat(place), 2.F, &place.z);
        const float d = length(road.path.at(near.s).p - place);
        if (d < best)
            best = d, bridge = road.level.at(near.s, road.path.length()) > .5F;
    }
    return bridge;
}

namespace {

// Whether a place on a barrier of the main road belongs to one of these stretches.
bool among(const Track &track, V place, const std::vector<Span> &spans) {
    const Road &road = track.route();
    const float around = road.path.length();
    const auto near = road.path.nearest(flat(place), 2.F, &place.z);
    if (length(road.path.at(near.s).p - place) > 1.6F)
        return false;
    return std::ranges::any_of(spans, [&](const Span &one) {
        const float in = near.s - one.from;
        return in - around * std::floor(in / around) < one.to - one.from;
    });
}

// The ground falls off behind this place.
bool above_deep_ground(const Track &track, const Land &land, V place) {
    float best = 1e9F;
    P2 away;
    for (const Road &road : track.roads) {
        const V mid = road.path.at(road.path.nearest(flat(place), 2.F, &place.z).s).p;
        if (const float d = length(mid - place); d < best)
            best = d, away = flat(place) - flat(mid);
    }
    return place.z - land.at(flat(place) + unit(away) * 1.3F) > .50F;
}

// Stretches shorter than this take the kind of the one before them.
std::vector<std::pair<int, Line3>> long_parts(const Line3 &line, float least,
                                              const std::function<int(V)> &kind) {
    std::vector<std::pair<int, Line3>> parts;
    for (auto &part : parts_of(line, kind)) {
        float run = 0;
        for (std::size_t i = 1; i < part.second.points.size(); ++i)
            run += length(part.second.points[i] - part.second.points[i - 1]);
        const bool joins = !parts.empty() && part.first <= 0 && parts.back().first <= 0 &&
                           (run < least || parts.back().first == part.first);
        if (!joins) {
            parts.push_back(std::move(part));
            continue;
        }
        auto &points = parts.back().second.points;
        points.insert(points.end(), part.second.points.begin() + 1, part.second.points.end());
    }
    return parts;
}

} // namespace

std::vector<std::pair<int, Line3>> guard_roads(Work &w, const Land &land, const Guards &k) {
    auto &m = w.mesh();
    std::vector<std::pair<int, Line3>> own;
    std::vector<Line3> boards;
    const int railing = slim(w, k.railing);
    constexpr float high = .078F, low = .052F;
    for (const auto &wall : classic::wall_lines(w.track))
        for (auto &[kind, line] : long_parts(wall, 1.3F, [&](V p) {
                 if (const int mine = k.own ? k.own(p) : 0)
                     return mine;
                 if (!k.stone.empty() && among(w.track, p, k.stone))
                     return -4;
                 if (on_bridge(w.track, p) || above_deep_ground(w.track, land, p))
                     return -1;
                 return before_road(w.track, p) ? -2 : -3;
             })) {
            if (line.points.size() < 2)
                continue;
            if (kind > 0) {
                own.emplace_back(kind, std::move(line));
            } else if (kind == -1) {
                kerb(m.use(k.low), line, k.low, .05F, .03F);
                const bool front = before_road(w.track, line.points[line.points.size() / 2]);
                const float top = front ? .095F : .135F;
                for (const float z :
                     k.bars ? std::vector{.045F, top} : std::vector{.045F, .075F, .105F, top})
                    if (z <= top) {
                        Line3 rod = line;
                        for (V &p : rod.points)
                            p.z += z;
                        m.use(railing);
                        for (std::size_t i = 0; i + 1 < rod.points.size(); ++i)
                            m.rod(rod.points[i], rod.points[i + 1], z == top ? .0075F : .0045F, 4);
                    }
                every(line, k.bars ? .055F : .16F, [&](const Frame &f, int) {
                    m.use(railing).rod(f.at({0, 0, .02F}), f.at({0, 0, top}),
                                       k.bars ? .0045F : .0065F, 4);
                });
            } else if (kind == -4) {
                kerb(m.use(k.low), line, k.low, .05F, .02F);
                const bool front = before_road(w.track, line.points[line.points.size() / 2]);
                stone_wall(m, line, k.stones, w.random, front ? .05F : .078F, .064F);
            } else if (kind == -2) {
                curb_wall(w, line, k.low, low, low);
                every(line, .36F, [&](const Frame &f, int) {
                    m.use(k.low).box(f, {-.020F, -.105F, -.12F}, {.020F, -.060F, low * .82F});
                });
            } else {
                curb_wall(w, line, k.wall, high, high);
                if (!k.boards)
                    continue;
                // Some of it stays bare, and where a board would hide a road behind it.
                Line3 run;
                float gone = 0;
                const auto flush = [&] {
                    if (run.points.size() > 1)
                        boards.push_back(run);
                    run.points.clear();
                };
                for (std::size_t i = 0; i < line.points.size(); ++i) {
                    const V p = line.points[i];
                    if (i)
                        gone += length(p - line.points[i - 1]);
                    if (std::fmod(gone, 7.F) > 5.9F || !clear_behind(land, p, high + .05F))
                        flush();
                    else
                        run.points.push_back(p + V{0, 0, high * .25F});
                }
                flush();
            }
        }
    // The boards stand in front of the wall, towards the road.
    for (Line3 &run : boards) {
        const Line3 from = run;
        for (std::size_t i = 0; i < run.points.size(); ++i) {
            const V a = from.points[i ? i - 1 : 0],
                    b = from.points[std::min(i + 1, run.points.size() - 1)];
            run.points[i] += lift(left_of(unit(flat(b - a))) * .020F, 0);
        }
    }
    if (!boards.empty())
        sponsor_hoarding(w, boards, .085F, .36F, k.glow);
    return own;
}

std::vector<std::pair<int, Line3>>
volcanic_guards(Work &w, const Land &land, std::vector<Span> stone, std::function<int(V)> own) {
    auto &s = w.scene;
    return guard_roads(w, land,
                       {.wall = s.add(concrete({.46F, .42F, .37F}, .4F)),
                        .low = s.add(concrete({.20F, .115F, .095F}, .4F)),
                        .railing = s.add(metal(rgb(0x7d8186), .12F, .45F)),
                        .stones = s.add(rock({.30F, .27F, .24F}, {.07F, .06F, .055F}, 2.2F)),
                        .stone = std::move(stone),
                        .own = std::move(own)});
}
std::vector<std::pair<int, Line3>> snowy_guards(Work &w, const Land &land, bool night,
                                                std::vector<Span> stone,
                                                std::function<int(V)> own) {
    auto &s = w.scene;
    return guard_roads(w, land,
                       {.wall = s.add(concrete({.33F, .33F, .36F}, .4F)),
                        .low = s.add(concrete({.16F, .165F, .25F}, .35F)),
                        .railing = s.add(metal(rgb(0x4a5670), .12F, .45F)),
                        .stones = s.add(rock({.27F, .28F, .32F}, {.07F, .075F, .095F}, 2.2F)),
                        .boards = true,
                        .bars = true,
                        .glow = night,
                        .stone = std::move(stone),
                        .own = std::move(own)});
}

void suspend(Work &w, const Road &road, float from, float to, int steel) {
    auto &m = w.mesh();
    m.use(slim(w, steel));
    constexpr float tall = .98F, low = .17F;
    for (const float at : {from, to}) {
        std::array<V, 2> top{};
        for (const int side : {0, 1}) {
            const float out = (side ? 1.F : -1.F) * (road.half(at, side ? 1 : -1) + .13F);
            const V foot = road.on(at, out);
            top[static_cast<std::size_t>(side)] = foot + V{0, 0, tall};
            m.beam(foot - V{0, 0, .25F}, foot + V{0, 0, tall + .04F}, .060F, .060F);
        }
        m.beam(top[0], top[1], .050F, .060F);
        m.beam(top[0] - V{0, 0, .17F}, top[1] - V{0, 0, .17F}, .035F, .045F);
    }
    // The cables hang between the portals and run down to the ground behind them.
    const float run = to - from;
    for (const int side : {1, -1}) {
        const auto place_ = [&](float a) {
            const float out = static_cast<float>(side) * (road.half(a, side) + .13F),
                        t = (a - from) / run;
            const float high = t < 0   ? tall * (1 + a - from) / 1.F
                               : t > 1 ? tall * (1 - (a - to))
                                       : mix(tall, low, 4 * t * (1 - t));
            return std::pair{road.on(a, out), std::max(0.F, high)};
        };
        V last;
        for (int i = 0; i <= 48; ++i) {
            const float a = mix(from - 1.F, to + 1.F, static_cast<float>(i) / 48);
            const auto [foot, high] = place_(a);
            const V now = foot + V{0, 0, high};
            if (i)
                m.rod(last, now, .011F, 5);
            last = now;
        }
        for (float a = from + .19F; a < to; a += .19F) {
            const auto [foot, high] = place_(a);
            m.rod(foot + V{0, 0, -.02F}, foot + V{0, 0, high}, .0038F, 3);
        }
    }
}

void ribs(Work &w, const Road &road, float from, float to, int concrete) {
    auto &m = w.mesh();
    m.use(slim(w, concrete));
    constexpr int parts = 14;
    constexpr float step = .58F;
    std::vector<V> last;
    for (float a = from; a <= to; a += step) {
        const auto at = road.path.at(a);
        const float half = road.half(a, 1) + .11F;
        std::vector<V> arch{road.on(a, half, -.10F)};
        for (int i = 0; i <= parts; ++i) {
            const float turn = pi * static_cast<float>(i) / parts;
            arch.push_back(at.p + lift(at.left() * (half * std::cos(turn)),
                                       .30F + .40F * std::pow(std::max(0.F, std::sin(turn)), .8F)));
        }
        arch.push_back(road.on(a, -half, -.10F));
        for (std::size_t i = 0; i + 1 < arch.size(); ++i)
            m.beam(arch[i], arch[i + 1], .075F, .050F);
        // Three beams along the top hold them together.
        std::vector<V> now;
        for (const int i : {3, parts / 2 + 1, parts - 1})
            now.push_back(arch[static_cast<std::size_t>(i)]);
        for (std::size_t i = 0; i < last.size(); ++i)
            m.beam(last[i], now[i], .038F, .030F);
        last = now;
    }
}

void gallery(Work &w, const Road &road, float from, float to, int concrete, V light) {
    ribs(w, road, from, to, concrete);
    auto &m = w.mesh();
    const int shell = slim(w, w.scene.add([](const Hit &h, Look &l) {
        // Sheets of steel with a wave every hand's breadth. They are dark, because the headlights
        // of a whole field meet on them and would turn a pale roof white.
        const float wave = std::sin(h.t.y * 2 * pi / .085F),
                    old = fbm(h.t.x * 2.2F, h.t.y * 1.1F, 4, 271);
        l.color = V{.15F, .155F, .15F} * ((.84F + .16F * wave) * (.74F + .46F * old));
        l.shine = .12F;
    }));
    m.use(shell);
    constexpr int parts = 14;
    const int steps = static_cast<int>((to - from) / .1F);
    std::uint32_t last = 0;
    for (int k = 0; k <= steps; ++k) {
        const float a = mix(from, to, static_cast<float>(k) / static_cast<float>(steps));
        const auto at = road.path.at(a);
        const float half = road.half(a, 1) + .09F;
        const auto first = static_cast<std::uint32_t>(m.vertices.size());
        for (int i = 0; i <= parts; ++i) {
            const float turn = pi * static_cast<float>(i) / parts, c = std::cos(turn),
                        up = std::max(0.F, std::sin(turn));
            m.vertex(at.p + lift(at.left() * (half * c), .29F + .385F * std::pow(up, .8F)),
                     unit(lift(at.left() * c, .25F + up)), {static_cast<float>(i) * .1F, a, 0});
        }
        if (k)
            for (std::uint32_t i = 0; i < parts; ++i)
                m.quad(last + i, first + i, first + i + 1, last + i + 1);
        last = first;
    }
    for (float a = from + .3F; a < to; a += .6F)
        w.scene.lights.push_back({road.path.at(a).p + V{0, 0, .52F}, light, 1.6F, .04F});
}

void way_signs(Work &w, const Land &land, int post) {
    auto &s = w.scene;
    auto &m = w.mesh();
    std::array<int, 2> face{};
    for (const int left : {0, 1})
        face[static_cast<std::size_t>(left)] = s.add([left](const Hit &h, Look &l) {
            // An arrow that turns off, white on green.
            const float x = left ? 1 - h.t.x : h.t.x, y = h.t.y;
            const bool shaft = (std::abs(x - .36F) < .05F && y > .18F && y < .62F) ||
                               (std::abs(y - .58F) < .08F && x > .32F && x < .66F),
                       head = x > .62F && x < .86F && std::abs(y - .58F) < (.86F - x) * 1.1F,
                       rim = std::min({x, 1 - x}) < .05F || std::min(y, 1 - y) < .08F;
            l.color = shaft || head || rim ? V{.72F, .74F, .70F} : V{.012F, .17F, .065F};
            l.glow = l.color * .07F;
        });
    const auto &road = w.track.route();
    for (const auto &bend : bends(road, .5F, .8F)) {
        const float at = bend.from - 1.5F;
        const auto mid = road.path.at(at);
        const int far = far_side(mid);
        const V foot = road.on(at, static_cast<float>(far) * (road.half(at, far) + .17F));
        if (!road.exists(at) || on_bridge(w.track, foot) || land.room(flat(foot)) < .40F ||
            land.gap(flat(foot)) < .10F)
            continue;
        const Frame f = place({foot.x, foot.y, land.at(flat(foot))}, uv_yaw);
        for (const float x : {-.05F, .05F})
            m.use(post).rod(f.at({x, .01F, -.05F}), f.at({x, .01F, .29F}), .006F, 4);
        const std::array<V, 4> corner{f.at({-.085F, 0, .20F}), f.at({.085F, 0, .20F}),
                                      f.at({.085F, 0, .31F}), f.at({-.085F, 0, .31F})};
        const std::array<V, 4> texture{V{0, 0, 0}, V{1, 0, 0}, V{1, 1, 0}, V{0, 1, 0}};
        m.use(face[bend.outside < 0 ? 1 : 0]).flat(corner, texture);
    }
}

// ---- lamps and boards ---------------------------------------------------------

namespace {

// Two lamps on posts for every place where a road passes below another one.
void underpass_lamps(Work &w, int post, int bulb, V color, float strength) {
    auto &m = w.mesh();
    const auto &t = w.track;
    constexpr float step = .05F;
    for (const auto &piece : t.roads) {
        const float whole = piece.path.length();
        float from = -1;
        for (float a = 0; a < whole; a += step) {
            const V p = piece.path.at(a).p;
            bool roof = false;
            for (const auto &f : t.floors(flat(p)))
                roof |= f.z > p.z + .35F;
            if (roof && from < 0)
                from = a;
            if (roof || from < 0)
                continue;
            const float middle = (from + a) / 2;
            for (const int edge : {1, -1}) {
                const auto side = static_cast<float>(edge);
                const auto f =
                    piece.path.at(middle).frame(side * (piece.half(middle, edge) + .07F));
                const V in = unit(f.at({0, -side, 0}) - f.o), top = f.at({0, 0, .31F});
                m.use(post).rod(f.at({0, 0, -.2F}), top, .012F, 6);
                m.use(bulb).rod(top + in * .01F, top + in * .07F - V{0, 0, .01F}, .016F, 8);
                w.scene.lights.push_back({top + in * .10F - V{0, 0, .03F}, color * strength, 2.3F,
                                          .03F, unit(in * .55F - V{0, 0, 1}), -.1F});
            }
            from = -1;
        }
    }
}

struct StreetLamps {
    float spacing{2.5F};
    int post{}, bulb{};
    V color{1, .78F, .48F};
    float strength{1.F}, height{.56F}, reach{4.2F};
    std::function<bool(const Road &, float)> dark{}; // stretches without lamps
};
void light_roads(Work &w, const Land &land, const StreetLamps &k) {
    const int post = slim(w, k.post);
    const auto &t = w.track;
    for (const auto &piece : t.roads) {
        const bool main = &piece == &t.route();
        const float whole = piece.path.length();
        const float from = main ? t.start + 1.4F : 2.4F,
                    to = main ? t.start + whole - 1.4F : whole - 2.4F;
        for (float a = from; a < to; a += k.spacing) {
            if (k.dark && k.dark(piece, a))
                continue;
            const auto mid = piece.path.at(a);
            const int far = far_side(mid);
            const auto side = static_cast<float>(far);
            const bool bridge = piece.level.at(a, whole) > .5F;
            // Boards with chevrons stand on the outside of sharp bends.
            if (!bridge && std::abs(mid.bend) > .32F && (mid.bend > 0.F ? -1 : 1) == far)
                continue;
            const auto edge = piece.on(a, side * (piece.half(a, far) + (bridge ? .045F : .085F)));
            const auto foot = flat(edge);
            bool crowded = false;
            if (main)
                for (const auto &b : t.branches)
                    crowded |= length(flat(mid.p - t.route().path.at(b.leaves).p)) < 2.4F ||
                               length(flat(mid.p - t.route().path.at(b.returns).p)) < 2.4F;
            if (crowded || !clear_behind(land, edge, k.height) ||
                (!bridge && land.gap(foot) < .045F))
                continue;
            lamp_post(w, edge, mid.yaw() - side * pi * .5F, post, k.bulb, k.color, k.strength,
                      k.height, k.reach);
        }
    }
}

} // namespace

void lamps(Work &w, const Land &land, V color, float strength, float spacing,
           std::function<bool(const Road &, float)> dark) {
    auto &s = w.scene;
    const int post = s.add(metal(rgb(0x40444c), .08F, .5F)), bulb = s.add(glowing(color, 2.2F));
    light_roads(w, land,
                {.spacing = spacing,
                 .post = post,
                 .bulb = bulb,
                 .color = color,
                 .strength = strength,
                 .dark = std::move(dark)});
    underpass_lamps(w, post, bulb, color, .25F + .35F * strength);
}

Plot::Plot(const Track &t, const Land &land) : land_(land) {
    for (const auto &road : t.roads)
        for (float s = 0; s < road.path.length(); s += .3F) {
            // With the rough ground beside the road, which may be wide on one side only.
            const float left = road.half(s, 1), right = road.half(s, -1);
            roads_.push_back(
                lift(to_uv(flat(road.on(s, (left - right) / 2))), (left + right) / 2 - .1F));
        }
}

bool Plot::free(P2 p, float radius) const {
    return std::ranges::none_of(
        taken_, [&](const auto &q) { return length(p - q.first) < q.second + radius; });
}

bool Plot::shown(P2 p, float height, float half) const {
    // The picture of a course ends about 1.4 u beside and 2.8 v above the edge of a road.
    const P2 foot = to_uv(p), top = foot + P2{0, height * 2.76F};
    bool low = false, high = false;
    for (const V &q : roads_) {
        if (std::abs(q.x - foot.x) > 1.22F + q.z - std::min(half, .5F))
            continue;
        low = low || std::abs(q.y - foot.y) < 3.3F, high = high || std::abs(q.y - top.y) < 3.2F;
        if (low && high)
            return true;
    }
    return false;
}

std::optional<Frame> Plot::find(const char *what, P2 wish, const Want &want) {
    const float around = std::max(want.size.x, want.size.y),
                wide = want.size.x * std::abs(std::cos(want.turn)) +
                       want.size.y * std::abs(std::sin(want.turn));
    for (int ring = 0; static_cast<float>(ring) * .08F <= want.reach; ++ring) {
        const int steps = ring ? 6 + 4 * ring : 1;
        for (int i = 0; i < steps; ++i) {
            const P2 off = polar(2 * pi * static_cast<float>(i) / static_cast<float>(steps),
                                 .08F * static_cast<float>(ring));
            const P2 q = wish + P2{off.x, off.y * 2}, p = uv(q.x, q.y);
            if (want.where && !want.where(q))
                continue;
            if (!free(p, around * .9F))
                continue;
            Frame f = land_.frame(p, uv_yaw + want.turn, 1, want.sink);
            const float rise = want.level ? *want.level - land_.at(p) : 0.F;
            if (want.level)
                f.o.z = *want.level;
            if (!classic::footprint_clear(land_, f, want.size.x, want.size.y, want.size.z + rise,
                                          want.margin) ||
                !shown(p, want.size.z, wide))
                continue;
            take(p, around);
            return f;
        }
    }
    if (*what)
        std::cerr << "no place for " << what << " near " << wish.x << ' ' << wish.y << '\n';
    return std::nullopt;
}

namespace {
void bare_tree(Mesh &m, const Frame &f, float height, int wood, Random &r) {
    m.use(wood);
    const std::function<void(V, V, float, float, int)> grow = [&](V foot, V way, float long_,
                                                                  float thick, int left) {
        const V end = foot + way * long_;
        m.rod(foot, end, thick, left > 1 ? 5 : 3, thick * .62F);
        if (!left)
            return;
        const int many = left > 1 ? 3 : 2;
        for (int i = 0; i < many; ++i) {
            const P2 out = polar(r(0, 2 * pi), r(.45F, .95F));
            grow(mix(foot, end, r(.55F, 1.F)), unit(way + lift(out, r(-.15F, .25F))),
                 long_ * r(.50F, .74F), thick * .56F, left - 1);
        }
    };
    grow(f.at({0, 0, -.03F}), unit(lift(polar(r(0, 2 * pi), .16F), 1)), height * .46F,
         .014F + .016F * height, 3);
}

void snowman(Mesh &m, const Frame &f, int white, int black, int carrot) {
    m.use(white).ball(f.moved({0, 0, .055F}), .070F, 12), m.ball(f.moved({0, 0, .145F}), .050F, 10),
        m.ball(f.moved({0, 0, .210F}), .034F, 10);
    m.use(black).cylinder(f.moved({0, 0, .232F}), .040F, .007F, 12),
        m.cylinder(f.moved({0, 0, .238F}), .025F, .042F, 12);
    for (const float x : {-.012F, .012F})
        m.ball(f.moved({x, -.031F, .217F}), .0055F, 6);
    for (const float z : {.135F, .160F})
        m.ball(f.moved({0, -.049F, z}), .0065F, 6);
    m.use(carrot).rod(f.at({0, -.030F, .208F}), f.at({.004F, -.072F, .203F}), .0075F, 6, .001F);
}

} // namespace

void burnt_ground(Work &w, const Land &land, Plot &plot, const std::function<bool(P2)> &here) {
    auto &s = w.scene;
    auto &m = w.mesh();
    auto &r = w.random;
    const int wood = slim(w, s.add(bark(rgb(0x6b4a34)))),
              stone = s.add(rock({.085F, .078F, .080F}, {.022F, .020F, .022F}, 1.5F));
    scatter(
        r, 9000, {-24, -24}, {24, 24}, .62F,
        [&](P2 p) {
            return here(to_uv(p)) && land.gap(p) > .28F && land.room(p) > .30F &&
                   plot.free(p, .10F) && plot.shown(p, .3F) &&
                   noise(p.x * .55F, p.y * .55F, 261) > .40F;
        },
        [&](P2 p) {
            bare_tree(m, land.frame(p), std::min(land.room(p) - .03F, r(.30F, .58F)), wood, r);
            plot.take(p, .08F);
        });
    scatter(
        r, 12000, {-24, -24}, {24, 24}, .30F,
        [&](P2 p) {
            return here(to_uv(p)) && land.gap(p) > .22F && plot.free(p, .05F) &&
                   noise(p.x * .8F, p.y * .8F, 262) > .62F;
        },
        [&](P2 p) {
            const float k = std::min(r(.03F, .13F), land.room(p) * .7F);
            if (k > .02F)
                boulder(m.use(stone), lift(p, land.at(p)), {k * 1.3F, k, k * .8F}, r, 7);
        });
}

void snowy_ground(Work &w, const Land &land, Plot &plot, float light,
                  const std::function<float(P2)> &rock, const std::function<bool(P2)> &here) {
    auto &s = w.scene;
    auto &m = w.mesh();
    auto &r = w.random;
    const Snow cap{.lit = V{.80F, .83F, .90F} * light,
                   .hollow = V{.52F, .58F, .78F} * light,
                   .strokes = .3F,
                   .seed = 14};
    const int stone = s.add(capped(rock_face(light), cap, .62F, .90F));
    // Broken rock lies at the foot of the cliffs.
    scatter(
        r, 9000, {-24, -24}, {24, 24}, .17F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            const float bare = rock ? rock(q) : 0.F;
            return bare > .30F && here(q) && land.gap(p) > .30F && plot.free(p, .06F) &&
                   noise(p.x * 1.1F, p.y * 1.1F, 53) > .55F;
        },
        [&](P2 p) {
            const float size = std::min(r(.04F, .15F), land.room(p) * .7F);
            if (size > .03F)
                boulder(m.use(stone), lift(p, land.at(p)), {size * 1.25F, size, size * .8F}, r, 8);
        });
    const int white = s.add(plain(V{.80F, .83F, .90F} * light, .05F)),
              black = s.add(plain(rgb(0x1c1c20), .1F)), carrot = s.add(gloss(rgb(0xd9641a), .04F));
    int many = 0;
    scatter(
        r, 1400, {-22, -22}, {22, 22}, 4.2F,
        [&](P2 p) {
            const P2 q = to_uv(p);
            const float g = land.gap(p);
            return many < 5 && here(q) && (!rock || rock(q) < .2F) && g > .26F && g < .9F &&
                   land.room(p) > .36F && plot.free(p, .12F) && plot.shown(p, .3F);
        },
        [&](P2 p) {
            snowman(m, land.frame(p, uv_yaw + r(-.5F, .5F)), white, black, carrot);
            plot.take(p, .12F), ++many;
        });
}

void posters(Work &w, Plot &plot, int post, std::initializer_list<Poster> list, bool lit) {
    for (const auto &a : list)
        if (const auto f = plot.find(a.brand, a.at, {.size = {.5F, .06F, .76F}, .margin = .26F}))
            billboard(w, f->o, a.brand, a.tag, rgb(a.back), rgb(a.band), rgb(0xf6f1e4), post, .96F,
                      .42F, .26F, uv_yaw + pi / 2, lit, a.theme);
}

// ---- bridges and lava ----------------------------------------------------------

namespace {
void arches(Mesh &m, const Land &land, const Road &road, float from, float to, float centre,
            float bay, int stone) {
    m.use(stone);
    constexpr float deck = .10F, crown = .07F, step = .05F;
    const float pier = .24F, r = (bay - pier) / 2;
    const auto under =
        [&](float s) { // how far below the road the masonry begins; below 0 to the ground
            float x = std::fmod(s - centre + bay * 50.5F, bay) - bay / 2;
            x = std::abs(x) / r;
            // Wide shoulders: a round arch is so low beside its middle that the height map
            // of the headlights takes it for a wall, and cuts the beams of cars below it.
            return x >= 1
                       ? -1.F
                       : deck + crown + std::min(r, .62F) * (1 - std::pow(1 - x * x * x * x, .25F));
        };
    const auto low = [&](float s, float side) {
        const V p = road.on(s, side);
        const float drop = under(s), ground = land.at(flat(p)) - .15F;
        return drop < 0 ? std::min(ground, p.z - deck)
                        : std::max(std::min(ground, p.z - deck), p.z - drop);
    };
    for (float a = from; a < to - step / 2; a += step) {
        const float b = std::min(to, a + step);
        for (const int edge : {1, -1}) {
            const auto side = static_cast<float>(edge);
            const float ha = side * (road.half(a, edge) + .045F),
                        hb = side * (road.half(b, edge) + .045F);
            V p = road.on(a, ha), q = road.on(b, hb), pl = p, ql = q;
            p.z -= deck * .6F, q.z -= deck * .6F, pl.z = low(a, ha), ql.z = low(b, hb);
            if (edge > 0)
                m.flat({q, p, pl, ql});
            else
                m.flat({p, q, ql, pl});
        }
        // The inside of the arch, from side to side.
        const float ha = road.half(a, 1) + .045F, hb = road.half(b, 1) + .045F,
                    ka = road.half(a, -1) + .045F, kb = road.half(b, -1) + .045F;
        V l = road.on(a, ha), n = road.on(b, hb), o = road.on(b, -kb), k = road.on(a, -ka);
        l.z = low(a, ha), n.z = low(b, hb), o.z = low(b, -kb), k.z = low(a, -ka);
        m.flat({l, n, o, k}), m.flat({k, o, n, l});
    }
}

} // namespace

std::function<int(V)> viaduct(Work &w, const Land &land, const Road &road, float from, float to,
                              float centre, float bay) {
    const int brick = w.scene.add([](const Hit &h, Look &l) {
        bricks({.36F, .078F, .034F}, {.62F, .30F, .19F}, .070F, .030F, .17F)(h, l);
        l.color *= .72F + .5F * fbm(h.p * 2.1F, 3, 275);
    });
    arches(w.mesh(), land, road, from, to, centre, bay, brick);
    for (const float side : {1.F, -1.F}) {
        Line3 line;
        for (float a = from - .25F; a <= to + .25F; a += .08F)
            line.points.push_back(road.on(a, side * (road.half(a, side > 0 ? 1 : -1) + .035F)));
        if (side < 0)
            std::ranges::reverse(line.points);
        sweep(w.mesh().use(brick), line,
              {{-.012F, -.16F}, {-.012F, .085F}, {.055F, .085F}, {.055F, -.16F}}, true);
    }
    return [&road, from, to](V p) {
        const auto near = road.path.nearest(flat(p), 2.F, &p.z);
        const bool here = near.distance < road.half(near.s, near.side > 0 ? 1 : -1) + .2F &&
                          std::abs(road.path.at(near.s).p.z - p.z) < .2F;
        return here && near.s > from - .25F && near.s < to + .25F ? 1 : 0;
    };
}

namespace {} // namespace
void glow_from(Work &w, V p, float strength, float reach) {
    w.scene.lights.push_back({p + V{0, 0, glow_height(w, p, 1.5F)}, fire * strength, reach, .3F});
}

} // namespace studio::elements
