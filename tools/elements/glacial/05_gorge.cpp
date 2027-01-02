#include "../course.hpp"
#include "../terrain.hpp"

#include <algorithm>
#include <functional>

// The road jumps over itself three times at night: every bridge is a steep hump, and a fast car
// flies across it while others pass below.
namespace studio::elements {
namespace {

Course plan() {
    Course c({turn(-6.1F, -11.26F, 1.9F, 1.24F), turn(-6.1F, 11.14F, 1.9F, 1.1F),
              turn(-0.06F, 11.14F, 2.13F, 1.1F), turn(-0.06F, 0.17F, 1.05F, 1.1F),
              turn(11.82F, 0.17F, 1.2F, 1.1F), turn(11.82F, 5.54F, 1.9F, 1.1F),
              turn(-11.26F, 5.54F, 2.91F, 1.1F), turn(-11.26F, -3.64F, 1.2F, 1.1F),
              turn(-2.52F, -3.64F, 3.36F, 1.1F), turn(1.06F, -6.1F, 3.36F, 1.1F),
              turn(5.99F, -6.1F, 1.05F, 1.1F), turn(5.99F, -11.26F, 1.9F, 1.3F)});
    c.decks(0, {}, {{0.34F, 0.68F, 1.1F}, {0.76F, 0.68F, 1.1F}, {2.49F, 0.68F, 1.1F}});
    return c;
}

void layout(Work &w) {
    auto &t = w.track;
    t.theme = 1, t.extent = 18, t.laps = 2;
    t.fall = [](P2) { return -1.2F; };
    const Course c = plan();
    auto &road = circuit(w, "gorge", c, 11.4F);
    bridge(road, c, .335F, 1.0F), bridge(road, c, .755F, 1.0F), bridge(road, c, 2.49F, 1.0F);
    t.boosters(road, c.at(.125F), 0, 3);
    t.boosters(road, c.at(5.28F), .25F, 1);
    verge(road, c, 1.5F, .44F, 3.2F), verge(road, c, 4.5F, .50F, 3.4F),
        verge(road, c, 6, .52F, 3.0F);
    verge(road, c, 7, .40F, 2.2F), verge(road, c, 10.5F, .42F, 3.0F);
    t.thing(road, Thing::ice, c.at(3.3F), -.24F), t.thing(road, Thing::ice, c.at(5.62F), .24F);
    t.thing(road, Thing::ice, c.at(8.5F), .22F), t.thing(road, Thing::ice, c.at(5.72F), -.24F);
    t.thing(road, Thing::glue, c.at(3.62F), .24F);
    checkpoints(t, c, {1, 3, 4.5F, 6, 7.2F, 9.5F, 11});
}

// ---- scenery

// The gorge follows the road that leaps over itself.
float cliffs(P2 q) {
    return std::max({smooth(8.6F, 10.4F, q.y - .3F * q.x) * smooth(3.F, 1.F, q.x),
                     smooth(-4.6F, -6.4F, q.y + q.x * .2F) * smooth(0.F, 2.F, q.x),
                     smooth(6.2F, 8.F, q.x) * smooth(2.F, 4.F, q.y),
                     smooth(-6.6F, -8.4F, q.x) * smooth(1.6F, -.4F, q.y - 1.F + .2F * q.x)});
}

void dress(Work &w) {
    auto &s = w.scene;
    const auto &t = w.track;
    nightfall(w, {.azimuth = 58,
                  .height = 39,
                  .moon = {.090F, .100F, .165F},
                  .zenith = {.026F, .028F, .074F},
                  .horizon = {.044F, .040F, .090F},
                  .exposure = 1.06F,
                  .bounce = .30F,
                  .bloom = .30F,
                  .ambient = {.125F, .13F, .225F},
                  .shade = {.036F, .040F, .088F},
                  .sky = {.20F, .20F, .38F},
                  .ground = .92F,
                  .headlights = 1.05F});
    const Ground ground(
        w,
        {.basins =
             {{.line = {{-8.40F, -4.60F, 1.00F}, {-5.80F, -7.80F, 1.15F}, {-4.20F, -8.60F, 0.90F}}},
              {.line = {{4.20F, 0.30F, 1.00F}, {6.60F, -1.80F, 1.15F}, {8.90F, -4.60F, 1.10F}}},
              {.line = {{-7.60F, 6.60F, 0.90F}, {-5.00F, 8.40F, 1.00F}}},
              {.line = {{-3.40F, 2.60F, 1.30F}, {-1.60F, -0.60F, 1.20F}, {-0.80F, -3.80F, 1.40F}}}},
         .rock = cliffs,
         .hills = .7F,
         .patches = .7F,
         .seed = 350});
    ground.snow(w, .6F);
    const auto &land = ground.land();
    pave_roads(w, snowy_road(.6F));
    const Course c = plan();
    const auto &road = t.route();
    std::vector<std::function<int(V)>> walls;
    for (const float at : {.335F, .755F, 2.49F})
        walls.push_back(viaduct(w, land, road, c.at(at) - 1.F, c.at(at) + 1.F, c.at(at), 2.F));
    snowy_guards(w, land, true, {{c.at(6.3F), c.at(6.7F)}}, [&](V p) {
        return std::ranges::any_of(walls, [&](const auto &wall) { return wall(p) != 0; }) ? 1 : 0;
    });

    Plot plot(t, land);
    snowy_signs(w, land);
    lamps(w, land, {.95F, .80F, .62F}, .52F, 2.7F);
    posters(w, plot, s.add(metal(rgb(0x7c8290), .10F, .45F)),
            {{{-9.6F, -8.0F}, "ZAPPER", "SPARKS IN THE COLD", 0x1d3f6b, 0xe8d24a, AdTheme::spark},
             {{2.2F, -4.0F}, "OILCO", "THIN AT MINUS 40", 0x8c1c1c, 0xe8c23a, AdTheme::oil},
             {{1.2F, 10.0F}, "FIZZO!", "ICE COLD", 0xb61e22, 0xf2d268, AdTheme::soda}},
            true);
    snowy_ground(w, land, plot, .6F, cliffs, [&](P2 q) { return ground.shore(q) > .35F; });
}

const Register add{{5, "glacial05", "Humpback Gorge", "Three leaps over the road", "", 5, "",
                    layout, dress, seat}};
} // namespace
} // namespace studio::elements
