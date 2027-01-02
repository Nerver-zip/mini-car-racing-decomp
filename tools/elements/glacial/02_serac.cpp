#include "../course.hpp"
#include "../terrain.hpp"

// A long climb in three steps with boosters at the foot, then down a staircase: every short
// straight between the bends drops a level, and the last one passes below the way up.
namespace studio::elements {
namespace {

Course plan() {
    Course c({turn(9.13F, 7.6F, 2.07F, 1.28F), turn(-9.27F, 7.6F, 1.84F, 1.14F),
              turn(-9.27F, 1.85F, 1.32F, 1.14F), turn(-3.64F, 1.85F, 1.32F, 1.14F),
              turn(-3.64F, -3.78F, 1.32F, 1.14F), turn(2, -3.78F, 1.32F, 1.14F),
              turn(2, -12.41F, 2.07F, 1.14F), turn(-4.33F, -12.41F, 2.07F, 1.14F),
              turn(-4.33F, -8.15F, 2.07F, 1.14F), turn(9.13F, -8.15F, 2.53F, 1.32F)});
    c.decks(0.7F, {{0.3F, 1.3F, Bend::crisp},
                   {0.53F, 1.9F, Bend::crisp},
                   {0.76F, 2.5F, Bend::crisp},
                   {1.52F, 1.9F, Bend::drop},
                   {2.5F, 1.3F, Bend::drop},
                   {3.5F, 0.7F, Bend::drop},
                   {4.5F, 0, Bend::drop},
                   {6.5F, 0.7F, Bend::crisp}});
    return c;
}

void layout(Work &w) {
    auto &t = w.track;
    t.theme = 1, t.extent = 18, t.laps = 2;
    t.fall = [](P2) { return -1.2F; };
    const Course c = plan();
    auto &road = circuit(w, "serac", c, 9.5F);
    bridge(road, c, 8.47F);
    t.boosters(road, c.at(.125F), 0, 3);
    verge(road, c, 1, .36F, 2.2F), verge(road, c, 6.5F, .50F, 3.2F), verge(road, c, 9, .48F, 2.6F);
    verge(road, c, 0, .40F, 2.4F);
    t.thing(road, Thing::ice, c.at(3.02F), -.24F), t.thing(road, Thing::ice, c.at(5.2F), .26F);
    t.thing(road, Thing::ice, c.at(8.1F), -.26F);
    checkpoints(t, c, {.95F, 2, 4, 6, 7.6F, 9});
}

// ---- scenery

// Cliffs beside the steps of the climb and below the top.
float cliffs(P2 q) {
    return std::max({smooth(1.8F, 3.8F, q.x + .7F * q.y - 7.F),
                     smooth(-5.4F, -7.4F, q.x) * smooth(2.F, 4.F, q.y),
                     smooth(-8.F, -10.5F, q.y) * smooth(-2.F, -4.F, q.x)});
}

void dress(Work &w) {
    auto &s = w.scene;
    const auto &t = w.track;
    daylight(w, {.azimuth = 32,
                 .height = 40,
                 .sun = {2.3F, 2.15F, 1.95F},
                 .zenith = rgb(0x5f74b8),
                 .horizon = rgb(0xaab4dc),
                 .exposure = .80F,
                 .contrast = 1.12F});
    const Ground ground(
        w, {.basins =
                {{.line = {{-15.20F, -1.50F, 1.90F}, {-12.90F, 2.60F, 1.70F}}},
                 {.line = {{6.20F, -2.80F, 1.70F}, {4.10F, 1.40F, 2.10F}, {3.20F, 4.20F, 1.50F}}},
                 {.line = {{-8.10F, -6.00F, 0.75F}, {-8.50F, -5.60F, 0.70F}}, .deep = 0.30F}},
            .rock = cliffs,
            .hills = .6F,
            .seed = 210});
    ground.snow(w, .6F);
    const auto &land = ground.land();
    pave_roads(w, snowy_road(.6F));
    const Course c = plan();
    snowy_guards(w, land, false, {{c.at(1.3F), c.at(1.7F)}, {c.at(5.3F), c.at(5.75F)}});
    ribs(w, t.route(), c.at(9.60F), c.at(9.80F), s.add(concrete({.44F, .44F, .49F}, .3F)));

    Plot plot(t, land);
    snowy_signs(w, land);
    posters(w, plot, s.add(metal(rgb(0x7c8290), .10F, .45F)),
            {{{-7.4F, 9.6F}, "GRIPPA", "SNOW COMPOUND", 0x1d3f6b, 0xe8e4d8, AdTheme::tires},
             {{1.6F, -5.6F}, "BASSLINE", "LOUD AND CLEAR", 0x14284c, 0x2fb0aa, AdTheme::stereo},
             {{7.9F, -6.6F}, "FIZZO!", "ICE COLD", 0xb61e22, 0xf2d268, AdTheme::soda}});
    snowy_ground(w, land, plot, .6F, cliffs, [&](P2 q) { return ground.shore(q) > .35F; });
}

const Register add{
    {2, "glacial02", "Serac Steps", "Up and down the icefall", "", 2, "", layout, dress, seat}};
} // namespace
} // namespace studio::elements
