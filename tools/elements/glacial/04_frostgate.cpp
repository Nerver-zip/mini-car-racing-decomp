#include "../course.hpp"
#include "../terrain.hpp"

// A mountain road at night. Three long hairpins climb the slope, and behind the summit one straight
// plunges down in three drops, below all three of them.
namespace studio::elements {
namespace {

Course plan() {
    Course c({turn(-9.47F, -4.23F, 2.18F, 1.12F), turn(7.21F, -4.23F, 1.05F, 1.2F),
              turn(7.21F, 0.02F, 1.5F, 1.2F), turn(-7.17F, 0.02F, 1.05F, 1.2F),
              turn(-7.17F, 4.28F, 1.5F, 1.2F), turn(8.36F, 4.28F, 2.76F, 1.12F),
              turn(8.36F, 14.6F, 2.76F, 1.12F), turn(-0.27F, 14.6F, 2.53F, 1.32F),
              turn(-0.27F, -9.41F, 2.76F, 1.3F), turn(-9.47F, -9.41F, 1.5F, 1.3F)});
    c.decks(0, {{0.34F, 0.65F},
                {2.3F, 1.3F},
                {4.27F, 1.95F},
                {7.267F, 0.65F, Bend::drop},
                {7.642F, 0, Bend::drop}});
    return c;
}

void layout(Work &w) {
    auto &t = w.track;
    t.theme = 1, t.extent = 18, t.laps = 1;
    t.fall = [](P2) { return -1.2F; };
    const Course c = plan();
    auto &road = circuit(w, "frostgate", c, 8.58F);
    // Long enough to look below them from the south, where the camera stands.
    bridge(road, c, .613F, 2.3F), bridge(road, c, 2.449F, 2.3F), bridge(road, c, 4.513F, 2.3F);
    t.boosters(road, c.at(.16F), 0, 3), t.boosters(road, c.at(2.19F), 0, 1);
    t.boosters(road, c.at(4.14F), 0, 1);
    verge(road, c, 1.5F, .44F, 3.2F), verge(road, c, 3.5F, .44F, 3.2F);
    verge(road, c, 5.5F, .50F, 3.6F), verge(road, c, 8.05F, .50F, 2.8F);
    verge(road, c, 9.5F, .44F, 3.0F);
    t.thing(road, Thing::ice, c.at(1.5F), .26F), t.thing(road, Thing::ice, c.at(4.75F), -.26F);
    t.thing(road, Thing::ice, c.at(6.5F), .26F), t.thing(road, Thing::oil, c.at(2.8F), .26F);
    checkpoints(t, c, {1, 2.9F, 3.5F, 5, 6.6F, 7.9F});
}

// ---- scenery

// The pass: rock on all sides, and below every bridge.
float cliffs(P2 q) {
    return std::max({smooth(2.4F, 4.4F, q.y - .55F * q.x + 1.F) * smooth(1.F, -1.F, q.x),
                     smooth(-2.6F, -4.4F, q.y - .5F * q.x + 2.4F) * smooth(1.F, 3.F, q.x),
                     smooth(7.6F, 9.F, q.y), smooth(-6.6F, -8.F, q.y),
                     .75F * smooth(1.9F, .8F, std::abs(q.x - q.y + .6F))});
}

void dress(Work &w) {
    auto &s = w.scene;
    const auto &t = w.track;
    nightfall(w, {.azimuth = 44,
                  .height = 36,
                  .moon = {.105F, .128F, .180F},
                  .zenith = {.018F, .030F, .072F},
                  .horizon = {.028F, .044F, .095F},
                  .exposure = 1.04F,
                  .bounce = .30F,
                  .bloom = .30F,
                  .ambient = {.115F, .145F, .23F},
                  .shade = {.032F, .047F, .09F},
                  .sky = {.17F, .22F, .37F},
                  .ground = .95F,
                  .headlights = 1.1F});
    const Ground ground(
        w,
        {.basins = {{.line = {{-9.60F, 0.20F, 1.10F}, {-7.00F, -2.60F, 1.15F}}},
                    {.line = {{8.90F, 1.00F, 1.10F}, {9.90F, 2.80F, 1.30F}, {7.60F, 4.60F, 0.90F}}},
                    {.line = {{-1.40F, 4.90F, 0.45F}, {0.20F, 3.30F, 0.40F}}, .deep = 0.55F},
                    {.line = {{1.60F, -5.00F, 0.40F}, {3.00F, -3.90F, 0.45F}}, .deep = 0.35F}},
         .rock = cliffs,
         .hills = .8F,
         .patches = .5F,
         .seed = 340});
    ground.snow(w, .6F);
    const auto &land = ground.land();
    pave_roads(w, snowy_road(.6F));
    const Course c = plan();
    snowy_guards(w, land, true, {{c.at(.48F), c.at(.75F)}, {c.at(5.3F), c.at(5.7F)}});
    const int orange = s.add(gloss(rgb(0xb4491f), .05F));
    suspend(w, t.route(), c.at(4.44F) - 1.2F, c.at(4.44F) + 1.2F, orange);

    Plot plot(t, land);
    snowy_signs(w, land);
    lamps(w, land, {1.F, .74F, .42F}, .56F, 2.5F);
    posters(w, plot, s.add(metal(rgb(0x7c8290), .10F, .45F)),
            {{{4.0F, 0.9F}, "OCTANA", "COLD START", 0x1a2844, 0xd86220, AdTheme::fuel},
             {{5.2F, 6.4F}, "STOP-GT", "CARBON DISC", 0x252a32, 0xc82a22, AdTheme::brakes}},
            true);
    snowy_ground(w, land, plot, .6F, cliffs, [&](P2 q) { return ground.shore(q) > .35F; });
}

const Register add{{4, "glacial04", "Frostgate Pass", "Three hairpins, one plunge", "", 4, "",
                    layout, dress, seat}};
} // namespace
} // namespace studio::elements
