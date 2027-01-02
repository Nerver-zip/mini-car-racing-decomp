#include "../course.hpp"
#include "../terrain.hpp"

// Wide and fast round a stream of lava. The long bridge crosses it and the road below, and ends in
// a drop: boosted cars leave the ground and land before a broad bend.
namespace studio::elements {
namespace {

Course plan() {
    Course c({turn(2.19F, 3.25F, 1.15F, 1.26F), turn(-8.57F, 3.25F, 1.3F, 1.26F),
              turn(-8.57F, -2.2F, 1.F, 1.2F), turn(-11.4F, -2.2F, 1.2F, 1.2F),
              turn(-11.4F, -7.27F, 1.4F, 1.26F), turn(-3.64F, -7.27F, 2.46F, 1.26F),
              turn(-3.64F, 7.73F, 2.46F, 1.32F), turn(10.30F, 7.73F, 2.69F, 1.32F),
              turn(10.30F, -3.91F, 3.02F, 1.32F), turn(2.19F, -3.91F, 1.5F, 1.26F)});
    // Over a lip behind the bridge, and far down.
    c.decks(0, {{4.5F, 0.80F}},
            {{.at = 6.30F, .high = .30F, .top = .1F, .up = .28F, .down = .30F, .below = .80F}});
    return c;
}

void layout(Work &w) {
    auto &t = w.track;
    t.theme = 9, t.extent = 18, t.laps = 2;
    t.fall = [](P2) { return -1.2F; };
    const Course c = plan();
    auto &road = circuit(w, "cinder", c, 7.45F);
    bridge(road, c, 5.60F, 3.3F);
    t.boosters(road, c.at(5.40F), 0, 3);
    verge(road, c, 4, .60F, 3.0F), verge(road, c, 7, .62F, 3.0F), verge(road, c, 8.5F, .50F, 3.4F);
    verge(road, c, 1, .42F, 2.4F);
    t.thing(road, Thing::magma, c.at(3.5F), .28F), t.thing(road, Thing::magma, c.at(.34F), -.30F);
    checkpoints(t, c, {9, .3F, 1.25F, 3.5F, 5.9F, 7});
}

void dress(Work &w) {
    auto &s = w.scene;
    const auto &t = w.track;
    daylight(w, {.azimuth = 28,
                 .height = 40,
                 .sun = {2.4F, 2.15F, 1.85F},
                 .zenith = rgb(0x66748e),
                 .horizon = rgb(0xb4aca6),
                 .contrast = 1.10F,
                 .bounce = .7F,
                 .shadow = {.08F, .07F, .08F}});
    const Ground ground(w, {.basins = {{.line = {{-7.70F, 2.30F, 0.75F},
                                                 {-5.60F, 3.30F, 0.95F},
                                                 {-3.20F, 1.90F, 0.85F},
                                                 {-1.50F, 0.40F, 1.00F},
                                                 {-2.30F, -2.40F, 1.35F},
                                                 {-4.60F, -4.60F, 1.60F}}},
                                       {.line = {{5.00F, -2.60F, 1.50F}, {6.20F, 1.40F, 1.50F}}},
                                       {.line = {{-10.60F, 5.20F, 1.20F}, {-8.80F, 7.40F, 1.30F}}}},
                            .hills = .6F,
                            .seed = 411});
    ground.scorch(w, {.heat = .55F, .glow = .30F, .seed = 410}, .55F);
    const auto &land = ground.land();
    pave_roads(w, volcanic_road());
    const Course c = plan();
    volcanic_guards(w, land, {{c.at(.25F), c.at(.62F)}, {c.at(7.25F), c.at(7.65F)}});
    const int orange = s.add(gloss(rgb(0xb4491f), .05F));
    suspend(w, t.route(), c.at(5.37F), c.at(5.57F), orange);

    Plot plot(t, land);
    volcanic_signs(w, land);
    posters(w, plot, s.add(metal(rgb(0x5f4a44), .06F, .5F)),
            {{{-0.6F, -5.2F}, "OCTANA", "FULL BOIL", 0x1a2844, 0xd86220, AdTheme::fuel},
             {{3.9F, 3.8F}, "GRIPPA", "HOT COMPOUND", 0x5a2a16, 0xe6be32, AdTheme::tires},
             {{6.6F, -5.6F}, "FIZZO!", "COOL DOWN", 0x12605f, 0xf2d268, AdTheme::soda}});
    burnt_ground(w, land, plot, [&](P2 q) { return ground.shore(q) > .30F; });
}

const Register add{
    {6, "volcanic06", "Cinder Drop", "Over the lava stream", "", 1, "", layout, dress, seat}};
} // namespace
} // namespace studio::elements
