#include "../course.hpp"
#include "../terrain.hpp"

// The last stage: a net of roads over a burning rift at night. A boosted leap, a dive below two
// bridges, and one long straight high over everything that came before.
namespace studio::elements {
namespace {

Course plan() {
    Course c({turn(-5.67F, -4.21F, 1.71F, 1.06F), turn(-5.67F, 10.04F, 2.28F, 1.08F),
              turn(0.03F, 10.04F, 1.48F, 1.08F), turn(0.03F, 4.91F, 1.48F, 1.08F),
              turn(8.01F, 4.91F, 2.28F, 1.08F), turn(8.01F, -7.63F, 2.17F, 1.08F),
              turn(3.45F, -7.63F, 2.17F, 1.08F), turn(3.45F, 8.9F, 2.51F, 1.08F),
              turn(12.57F, 8.9F, 3.08F, 1.08F), turn(12.57F, -0.1F, 2.51F, 1.08F),
              turn(-11.94F, -0.1F, 2.74F, 1.08F), turn(-11.94F, -9.34F, 2.74F, 1.3F),
              turn(-1.56F, -9.34F, 1.82F, 1.24F), turn(-1.56F, -4.21F, 1.71F, 1.08F)});
    c.decks(0,
            {{4.72F, 0.66F},
             {6.23F, 0},
             {6.61F, 0.68F},
             {7.5F, 1.4F},
             {9.24F, 1.75F},
             {9.57F, 0.7F, Bend::leap},
             {10.5F, 0}},
            {{0.62F, 0.4F, 0.3F}});
    return c;
}

void layout(Work &w) {
    auto &t = w.track;
    t.theme = 9, t.extent = 18, t.laps = 1;
    t.fall = [](P2) { return -1.2F; };
    const Course c = plan();
    auto &road = circuit(w, "rift", c, 11.47F);
    bridge(road, c, 9.27F, 5.2F), bridge(road, c, 9.75F), bridge(road, c, 6.78F);
    bridge(road, c, 9.57F, 2.1F); // over the rift itself
    t.boosters(road, c.at(9.41F), 0, 3);
    verge(road, c, 1, .40F, 2.4F), verge(road, c, 4, .40F, 2.4F), verge(road, c, 5.5F, .44F, 3.2F);
    verge(road, c, 8, .56F, 3.2F), verge(road, c, 9, .42F, 2.4F), verge(road, c, 11, .48F, 2.8F);
    t.thing(road, Thing::magma, c.at(2.5F), .23F), t.thing(road, Thing::magma, c.at(5.5F), .24F);
    t.thing(road, Thing::magma, c.at(8.5F), .24F), t.thing(road, Thing::magma, c.at(12.5F), .23F);
    checkpoints(t, c, {1, 3, 4.6F, 5.9F, 7.1F, 9, 10, 13});
}

void dress(Work &w) {
    auto &s = w.scene;
    const auto &t = w.track;
    nightfall(w, {.azimuth = 48,
                  .height = 36,
                  .moon = {.110F, .115F, .175F},
                  .zenith = {.040F, .026F, .045F},
                  .horizon = {.120F, .052F, .045F},
                  .exposure = 1.16F,
                  .bounce = .42F,
                  .bloom = .34F,
                  .ambient = {.155F, .128F, .160F},
                  .shade = {.05F, .035F, .05F},
                  .sky = {.30F, .17F, .17F},
                  .ground = 1.3F,
                  .lamps_on_cars = 1.9F});
    const Ground ground(
        w,
        {.basins =
             {{.line = {{2.60F, 6.40F, 0.80F},
                        {1.90F, 3.60F, 1.25F},
                        {-0.30F, 0.40F, 1.20F},
                        {-2.00F, -2.40F, 1.20F},
                        {-3.40F, -5.40F, 1.40F}}},
              {.line = {{10.40F, -0.60F, 1.00F}, {11.20F, -2.80F, 1.10F}, {9.80F, -5.00F, 1.00F}}},
              {.line = {{-11.00F, 3.00F, 1.20F}, {-9.00F, 0.20F, 1.30F}, {-7.60F, -1.80F, 0.90F}}},
              {.line = {{1.20F, -7.40F, 0.45F}, {2.60F, -5.80F, 0.45F}}, .deep = 0.35F},
              {.line = {{-2.80F, 9.00F, 1.10F}, {-6.00F, 8.80F, 1.00F}}}},
         .hills = .75F,
         .seed = 451});
    ground.scorch(w, {.heat = .65F, .glow = .60F, .seed = 450}, .55F);
    const auto &land = ground.land();
    pave_roads(w, volcanic_road());
    volcanic_guards(w, land);
    const Course c = plan();
    const int orange = s.add(gloss(rgb(0xb4491f), .05F));
    suspend(w, t.route(), c.at(9.57F) - 1.9F, c.at(9.57F) + 1.9F, orange);

    Plot plot(t, land);
    volcanic_signs(w, land);
    lamps(w, land, {1.F, .74F, .44F}, 1.0F, 2.7F, [&ground](const Road &piece, float a) {
        // Where lava lights the road there are no lamps.
        return ground.shore(to_uv(flat(piece.path.at(a).p))) < 1.F;
    });
    posters(w, plot, s.add(metal(rgb(0x5f4a44), .06F, .5F)),
            {{{4.9F, 8.6F}, "STOP-GT", "RED HOT DISC", 0x252a32, 0xc82a22, AdTheme::brakes},
             {{-11.9F, -4.0F}, "OCTANA", "LAST STAGE", 0x1a2844, 0xd86220, AdTheme::fuel},
             {{5.0F, -9.6F}, "FIZZO!", "COOL DOWN", 0x12605f, 0xf2d268, AdTheme::soda}},
            true);
    burnt_ground(w, land, plot, [&](P2 q) { return ground.shore(q) > .30F; });
}

const Register add{
    {10, "volcanic10", "Scorpion Rift", "Net of bridges", "", 5, "", layout, dress, seat}};
} // namespace
} // namespace studio::elements
