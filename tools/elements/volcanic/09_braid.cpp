#include "../course.hpp"
#include "../terrain.hpp"

// Two strands of road wind round each other like a rope, at night: a slalom on the upper strand, a
// drop, and the same slalom back below it.
namespace studio::elements {
namespace {

Course plan() {
    Course c({turn(-12.19F, -5.66F, 1.2F, 1.3F), turn(0.93F, -5.66F, 1.68F, 1.16F),
              turn(0.93F, 0.64F, 1.68F, 1.06F), turn(7.23F, 0.64F, 1.68F, 1.06F),
              turn(7.23F, 10.62F, 1.1F, 1.08F), turn(10.13F, 10.62F, 1.1F, 1.08F),
              turn(10.13F, 4.04F, 1.68F, 1.06F), turn(3.83F, 4.04F, 1.68F, 1.06F),
              turn(3.83F, -2.26F, 1.68F, 1.06F), turn(-2.47F, -2.26F, 1.68F, 1.06F),
              turn(-2.47F, -8.56F, 1.1F, 1.14F), turn(-12.19F, -8.56F, 1.45F, 1.24F)});
    c.decks(0, {{0.54F, 0.66F}, {3.66F, 0, Bend::drop}});
    return c;
}

void layout(Work &w) {
    auto &t = w.track;
    t.theme = 9, t.extent = 18, t.laps = 2;
    t.fall = [](P2) { return -1.2F; };
    const Course c = plan();
    auto &road = circuit(w, "braid", c, 0.33F);
    const Course outer({turn(-3.62F, -8.56F, 1.05F, 1.06F), turn(-4.67F, -8.56F, 1.68F, 1.06F),
                        turn(-6.25F, -10.87F, 1.68F, 1.06F), turn(-8.66F, -10.87F, 1.68F, 1.06F),
                        turn(-10.1F, -8.56F, 1.58F, 1.06F), turn(-11.1F, -8.56F, 1.0F, 1.06F)},
                       false);
    for (const float at : {.78F, 1.54F, 2.49F, 3.34F})
        bridge(road, c, at, 1.45F);
    auto &lane = fork(w, "lane", outer);
    verge(lane, outer, 3, .36F, 2.F);
    t.thing(road, Thing::magma, c.at(10.45F), .24F),
        t.thing(road, Thing::magma, c.at(10.62F), -.24F);
    t.boosters(road, c.at(.42F), 0, 3);
    verge(road, c, 4.5F, .44F, 3.0F), verge(road, c, 7, .34F, 1.9F), verge(road, c, 9, .34F, 1.9F);
    verge(road, c, 11.5F, .40F, 2.8F);
    t.thing(road, Thing::magma, c.at(8.02F), .22F), t.thing(road, Thing::magma, c.at(5.5F), .24F);
    checkpoints(t, c, {1, 3, 4.5F, 6, 8, 10});
}

void dress(Work &w) {
    auto &s = w.scene;
    const auto &t = w.track;
    nightfall(w, {.azimuth = 52,
                  .height = 41,
                  .moon = {.128F, .130F, .152F},
                  .zenith = {.033F, .032F, .046F},
                  .horizon = {.078F, .048F, .044F},
                  .exposure = 1.16F,
                  .bounce = .42F,
                  .bloom = .34F,
                  .ambient = {.152F, .144F, .164F},
                  .shade = {.046F, .040F, .050F},
                  .sky = {.25F, .20F, .23F},
                  .ground = 1.3F,
                  .lamps_on_cars = 1.9F});
    const Ground ground(
        w, {.basins = {{.line = {{-3.33F, -2.40F, 0.40F}, {-3.30F, -2.30F, 0.40F}}, .deep = 0.30F},
                       {.line = {{1.12F, -2.40F, 0.40F}, {1.15F, -2.30F, 0.40F}}, .deep = 0.30F},
                       {.line = {{5.58F, -2.40F, 0.40F}, {5.60F, -2.30F, 0.40F}}, .deep = 0.30F},
                       {.line = {{-11.60F, 1.50F, 0.50F}, {-9.00F, -1.00F, 0.52F}}, .deep = 0.35F},
                       {.line = {{11.90F, 0.20F, 0.50F}, {10.40F, -1.80F, 0.50F}}, .deep = 0.35F},
                       {.line = {{-4.60F, 1.70F, 1.00F},
                                 {-1.20F, 2.00F, 1.30F},
                                 {4.00F, 1.90F, 1.20F},
                                 {7.40F, 1.60F, 0.80F}}},
                       {.line = {{-3.60F, -6.90F, 1.10F},
                                 {2.60F, -6.90F, 1.30F},
                                 {7.40F, -6.60F, 1.00F}}}},
            .hills = .5F,
            .seed = 441});
    ground.scorch(w, {.heat = .50F, .glow = .50F, .seed = 440}, .55F);
    const auto &land = ground.land();
    pave_roads(w, volcanic_road());
    const int wall = s.add(rock({.20F, .17F, .15F}, {.05F, .042F, .038F}, 2.2F));
    // Field stones along the braid, as beside the lava of the original.
    for (const auto &[kind, line] : volcanic_guards(w, land, {}, [&](V p) {
             const P2 q = to_uv(flat(p));
             return std::abs(q.x - 1.1F) < 6.6F && !on_bridge(t, p) ? 1 : 0;
         }))
        stone_wall(w.mesh(), line, wall, w.random,
                   before_road(t, line.points[line.points.size() / 2]) ? .05F : .075F, .085F);

    Plot plot(t, land);
    volcanic_signs(w, land);
    lamps(w, land, {1.F, .80F, .55F}, .95F, 2.9F, [&ground](const Road &piece, float a) {
        // Where lava lights the road there are no lamps. It does not reach up to a high bridge.
        const V p = piece.path.at(a).p;
        return p.z < .5F && ground.shore(to_uv(flat(p))) < 1.F;
    });
    posters(w, plot, s.add(metal(rgb(0x5f4a44), .06F, .5F)),
            {{{-11.2F, -5.6F}, "KRONOMAT", "EVERY SECOND", 0x1f3b2a, 0xd8c070, AdTheme::chrono},
             {{9.0F, 2.8F}, "OILCO", "THICK AND HOT", 0x8c1c1c, 0xe8c23a, AdTheme::oil}},
            true);
    burnt_ground(w, land, plot, [&](P2 q) { return ground.shore(q) > .30F; });
}

const Register add{{9, "volcanic09", "Obsidian Braid", "Two strands, four crossings", "", 4, "",
                    layout, dress, seat}};
} // namespace
} // namespace studio::elements
