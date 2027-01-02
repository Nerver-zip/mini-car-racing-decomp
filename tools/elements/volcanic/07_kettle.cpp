#include "../course.hpp"
#include "../terrain.hpp"

// A crater with a lake of lava in it. The rim is long and has the boosters. The bridge across the
// lake is short, and the melt has broken through it in three places.
namespace studio::elements {
namespace {

Course plan() {
    Course c({turn(11.75F, -7.28F, 4.1F, 1.3F), turn(11.75F, 5.83F, 5.02F, 1.18F),
              turn(2.63F, 5.83F, .9F, 1.18F), turn(2.63F, 1.15F, .85F, 1.18F),
              turn(-4.66F, 1.15F, .9F, 1.18F), turn(-4.66F, 8.68F, 1.1F, 1.18F),
              turn(-9.22F, 8.68F, 2.17F, 1.18F), turn(-9.22F, -7.28F, 3.19F, 1.32F)});
    c.decks(0.5F, {{3.5F, 0}, {7.52F, 0.5F}}, {{6.45F, 0.45F, 0.2F, 0.22F, 0.13F}});
    return c;
}

void layout(Work &w) {
    auto &t = w.track;
    t.theme = 9, t.extent = 18, t.laps = 2;
    t.fall = [](P2) { return -1.2F; };
    const Course c = plan();
    auto &road = circuit(w, "kettle", c, 7.26F);
    const Course over({turn(4.91F, -7.28F, 1.14F, 1.18F), turn(6.28F, -7.28F, 1.82F, 1.18F),
                       turn(7.88F, -3.64F, 2.51F, 1.18F), turn(7.88F, 2.18F, 2.51F, 1.18F),
                       turn(6.05F, 5.83F, 1.82F, 1.18F), turn(4.8F, 5.83F, 1.14F, 1.18F)},
                      false);
    auto &lane = fork(w, "bridge", over);
    lane.level.set(over.at(1.45F), over.at(3.55F), 1);
    for (const auto &[at, side] : {std::pair{1.55F, .24F}, {2.45F, -.24F}, {3.35F, .24F}})
        t.thing(lane, Thing::magma, over.at(at), side);
    t.thing(lane, Thing::brake, over.at(2.02F), .24F);
    t.boosters(road, c.at(.26F), 0, 3), t.boosters(road, c.at(.37F), 0, 1);
    verge(road, c, 0, .55F, 3.4F), verge(road, c, 1, .46F, 3.6F), verge(road, c, 5.5F, .44F, 3.0F);
    verge(road, c, 7, .46F, 2.8F);
    t.boosters(road, c.at(6.165F), 0, 3);
    t.thing(road, Thing::magma, c.at(4.48F), -.25F);
    checkpoints(t, c, {7.6F, 2.5F, 4, 5.5F, 6.8F});
}

void dress(Work &w) {
    auto &s = w.scene;
    const auto &t = w.track;
    // Late in the day: a low sun, and the kettle begins to light the road.
    daylight(w, {.azimuth = 52,
                 .height = 24,
                 .sun = {3.05F, 2.0F, 1.30F},
                 .zenith = rgb(0x4f4a70),
                 .horizon = rgb(0xb98468),
                 .contrast = 1.10F,
                 .bounce = .7F,
                 .shadow = {.07F, .055F, .08F}});
    const Ground ground(w, {.basins = {{.line = {{-5.20F, 1.60F, 1.70F},
                                                 {-4.20F, -2.20F, 2.30F},
                                                 {1.20F, -4.80F, 2.10F},
                                                 {5.20F, -6.60F, 1.70F},
                                                 {6.80F, -7.80F, 1.10F}}},
                                       {.line = {{8.90F, -3.60F, 0.55F}, {9.00F, -4.60F, 0.60F}}},
                                       {.line = {{-3.60F, 7.20F, 1.10F}, {-2.40F, 8.60F, 0.90F}}},
                                       {.line = {{6.20F, 6.20F, 1.50F}, {9.00F, 4.40F, 1.30F}}}},
                            .hills = .55F,
                            .seed = 421});
    ground.scorch(w, {.heat = .60F, .glow = .30F, .seed = 420}, .55F);
    const auto &land = ground.land();
    pave_roads(w, volcanic_road());
    const Course c = plan();
    volcanic_guards(w, land, {{c.at(2.2F), c.at(2.8F)}, {c.at(6.55F), c.at(6.9F)}});
    ribs(w, t.route(), c.at(6.66F), c.at(6.84F), s.add(concrete({.48F, .44F, .39F}, .4F)));

    Plot plot(t, land);
    volcanic_signs(w, land);
    posters(w, plot, s.add(metal(rgb(0x5f4a44), .06F, .5F)),
            {{{-8.6F, -5.2F}, "HOT BRICKS", "WARMED TYRES", 0x252a32, 0xd86220, AdTheme::tires},
             {{3.9F, 4.6F}, "OCTANA", "FULL BOIL", 0x1a2844, 0xd86220, AdTheme::fuel},
             {{1.0F, 1.9F}, "STOP-GT", "CARBON DISC", 0x252a32, 0xc82a22, AdTheme::brakes}});
    burnt_ground(w, land, plot, [&](P2 q) { return ground.shore(q) > .30F; });
}

const Register add{
    {7, "volcanic07", "Devil's Kettle", "Round the crater lake", "", 2, "", layout, dress, seat}};
} // namespace
} // namespace studio::elements
