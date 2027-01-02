#include "../course.hpp"
#include "../terrain.hpp"

// Wide sweepers that swing both ways below a glacier. At the far end the road parts: the short
// way holds the inside of the bend past two ice traps, the long way round has the boosters.
namespace studio::elements {
namespace {

Course plan() {
    Course c({turn(-10.08F, -3.94F, 2.91F, 1.32F), turn(-10.08F, 11.74F, 1.35F, 1.32F),
              turn(-0.68F, 11.74F, 3.58F, 1.24F), turn(-0.68F, 4.01F, 1.1F, 1.24F),
              turn(10.08F, 4.01F, 3.02F, 1.24F), turn(10.08F, -7.19F, 3.36F, 1.24F),
              turn(0.67F, -7.19F, 3.36F, 1.24F), turn(-2.58F, -3.94F, 1.6F, 1.24F)});
    c.decks(0, {{0.72F, 0.72F}, {3.47F, 0, Bend::drop}});
    return c;
}

void layout(Work &w) {
    auto &t = w.track;
    t.theme = 1, t.extent = 18, t.laps = 2;
    t.fall = [](P2) { return -1.2F; };
    const Course c = plan();
    auto &road = circuit(w, "meadow", c, 0.42F);
    const Course outer({turn(10.08F, 1.30F, 1.12F, 1.24F), turn(10.08F, 0.30F, 2.20F, 1.24F),
                        turn(11.70F, -1.32F, 2.20F, 1.24F), turn(11.70F, -8.70F, 3.40F, 1.30F),
                        turn(5.04F, -8.70F, 2.69F, 1.24F), turn(3.53F, -7.19F, 2.69F, 1.24F),
                        turn(2.12F, -7.19F, 1.12F, 1.24F)},
                       false);
    auto &lane = fork(w, "lane", outer);
    bridge(road, c, 7.55F, 1.5F);
    t.boosters(lane, outer.at(2.25F), 0, 3);
    verge(lane, outer, 3, .60F, 3.8F);
    verge(road, c, 1, .50F, 2.8F), verge(road, c, 2, .42F, 2.6F), verge(road, c, 0, .40F, 2.4F);
    t.thing(road, Thing::ice, c.at(4.55F), .28F), t.thing(road, Thing::ice, c.at(5.42F), .26F);
    t.thing(road, Thing::oil, c.at(3.14F), -.30F);
    checkpoints(t, c, {1, 2.5F, 3.1F, 6.5F, 7.6F});
}

// ---- scenery

// Cliffs only far behind the lake: this is open land.
float cliffs(P2 q) {
    return std::max(smooth(7.2F, 8.8F, q.x) * smooth(4.F, 6.F, q.y),
                    smooth(-6.4F, -8.4F, q.x) * smooth(7.F, 9.F, q.y));
}

void dress(Work &w) {
    auto &s = w.scene;
    const auto &t = w.track;
    daylight(w, {.azimuth = 34,
                 .height = 43,
                 .sun = {2.4F, 2.2F, 1.9F},
                 .zenith = rgb(0x6a80c0),
                 .horizon = rgb(0xb4bede),
                 .exposure = .78F,
                 .contrast = 1.12F});
    const Ground ground(w, {.basins = {{.line = {{-1.60F, 6.40F, 1.90F}, {0.60F, 9.40F, 2.40F}}},
                                       {.line = {{1.20F, -1.40F, 1.50F}, {2.60F, -4.60F, 2.30F}}},
                                       {.line = {{-9.60F, -1.60F, 1.40F},
                                                 {-6.90F, 1.30F, 1.15F},
                                                 {-4.00F, 3.00F, 1.20F},
                                                 {-1.60F, 6.40F, 1.40F}}}},
                            .hills = .50F,
                            .waves = 1.F,
                            .patches = 1.F,
                            .seed = 310});
    ground.snow(w, .6F);
    const auto &land = ground.land();
    pave_roads(w, snowy_road(.6F));
    const Course c = plan();
    snowy_guards(w, land, false, {{c.at(2.35F), c.at(2.9F)}, {c.at(5.3F), c.at(5.75F)}});
    const int orange = s.add(gloss(rgb(0xb4491f), .05F));
    suspend(w, t.route(), c.at(7.55F) - 1.25F, c.at(7.55F) + 1.25F, orange);

    Plot plot(t, land);
    snowy_signs(w, land);
    posters(w, plot, s.add(metal(rgb(0x7c8290), .10F, .45F)),
            {{{-3.2F, 11.9F}, "GRIPPA", "SNOW COMPOUND", 0x1d3f6b, 0xe8e4d8, AdTheme::tires},
             {{-0.6F, -7.6F}, "FIZZO!", "ICE COLD", 0xb61e22, 0xf2d268, AdTheme::soda},
             {{7.2F, 4.6F}, "BASSLINE", "LOUD AND CLEAR", 0x14284c, 0x2fb0aa, AdTheme::stereo}});
    snowy_ground(w, land, plot, .6F, cliffs, [&](P2 q) { return ground.shore(q) > .35F; });
}

const Register add{
    {1, "glacial01", "Firn Meadow", "Below the glacier", "", 1, "", layout, dress, seat}};
} // namespace
} // namespace studio::elements
