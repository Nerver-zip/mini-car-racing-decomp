#include "../course.hpp"
#include "../terrain.hpp"

// A square spiral at night. The road winds inwards, drops a level, and leaves below the bridge that
// it came in on. The way back is a narrow ribbon through deep snow.
namespace studio::elements {
namespace {

Course plan() {
    Course c({turn(-9.34F, -7.77F, 2.02F, 1.3F), turn(8.13F, -7.77F, 2.58F, 1.3F),
              turn(8.13F, -2.28F, .95F, 1.1F), turn(11.27F, -2.28F, 1.05F, 1.1F),
              turn(11.27F, 6.23F, 2.69F, 1.1F), turn(0.96F, 6.23F, 2.13F, 1.15F),
              turn(0.96F, -5.3F, 1.05F, 1.1F), turn(4.77F, -5.3F, 1.3F, 1.1F),
              turn(4.77F, 1.42F, 1.1F, 1.1F), turn(-5.08F, 1.42F, 1.F, 1.1F),
              turn(-5.08F, 6.23F, 1.15F, 1.08F), turn(-9.34F, 6.23F, 1.5F, 1.08F)});
    c.decks(0.7F, {{3.55F, 1.28F}, {5.83F, 0.62F}, {8.41F, 0, Bend::drop}, {11.62F, 0.7F}});
    return c;
}

void layout(Work &w) {
    auto &t = w.track;
    t.theme = 1, t.extent = 18, t.laps = 2;
    t.fall = [](P2) { return -1.2F; };
    const Course c = plan();
    auto &road = circuit(w, "whiteout", c, 0.45F);
    const Course pond({turn(9.25F, 6.23F, 1.12F, 1.1F), turn(8.02F, 6.23F, 1.79F, 1.1F),
                       turn(6.56F, 8.7F, 1.79F, 1.1F), turn(5.11F, 8.7F, 1.79F, 1.1F),
                       turn(3.65F, 6.23F, 1.79F, 1.1F), turn(2.42F, 6.23F, 1.12F, 1.1F)},
                      false);
    bridge(road, c, 5.53F, 2.7F);
    auto &lane = fork(w, "lane", pond);
    verge(lane, pond, 3, .40F, 2.F);
    t.thing(road, Thing::ice, c.at(4.42F), .24F), t.thing(road, Thing::ice, c.at(4.62F), -.24F);
    t.boosters(road, c.at(3.20F), 0, 3);
    // Deep snow on both sides of the ribbon.
    road.extra_left.set(c.at(11.16F), c.at(11.90F), .42F, .8F);
    road.extra_right.set(c.at(11.16F), c.at(11.90F), .42F, .8F);
    verge(road, c, 1, .46F, 2.6F), verge(road, c, 6.5F, .36F, 2.6F),
        verge(road, c, 10.5F, .40F, 2.8F);
    t.thing(road, Thing::ice, c.at(7.5F), .24F), t.thing(road, Thing::glue, c.at(9.5F), -.24F);
    checkpoints(t, c, {1.5F, 3.2F, 5.2F, 7, 9, 10.8F, 11.95F});
}

// ---- scenery

// A wall of rock behind the spiral, and one below the long straight.
float cliffs(P2 q) {
    return std::max(smooth(4.F, 5.6F, q.y) * smooth(2.F, 4.F, q.x), smooth(-9.4F, -11.F, q.y));
}

void dress(Work &w) {
    auto &s = w.scene;
    const auto &t = w.track;
    nightfall(w, {.azimuth = 50,
                  .height = 42,
                  .moon = {.105F, .125F, .175F},
                  .zenith = {.022F, .034F, .070F},
                  .horizon = {.034F, .050F, .095F},
                  .exposure = 1.02F,
                  .bounce = .30F,
                  .bloom = .30F,
                  .ambient = {.125F, .15F, .225F},
                  .shade = {.035F, .05F, .09F},
                  .sky = {.18F, .23F, .36F},
                  .ground = .95F,
                  .headlights = 1.05F});
    const Ground ground(
        w, {.basins = {{.line = {{-6.60F, 1.60F, 1.70F}, {-4.60F, -1.80F, 1.90F}}},
                       {.line = {{-0.20F, -4.70F, 0.42F}, {1.90F, -2.80F, 0.42F}}, .deep = 0.30F},
                       {.line = {{7.20F, -4.20F, 1.70F}, {6.20F, -1.60F, 1.20F}}}},
            .rock = cliffs,
            .hills = .6F,
            .seed = 330});
    ground.snow(w, .6F);
    const auto &land = ground.land();
    pave_roads(w, snowy_road(.6F));
    const Course c = plan();
    snowy_guards(w, land, true, {{c.at(.55F), c.at(.85F)}, {c.at(8.25F), c.at(8.75F)}});
    gallery(w, t.route(), c.at(.63F), c.at(.735F), s.add(concrete({.40F, .41F, .46F}, .3F)),
            {.50F, .46F, .36F});

    Plot plot(t, land);
    snowy_signs(w, land);
    lamps(w, land, {.78F, .88F, 1.F}, .50F, 2.6F, [](const Road &piece, float a) {
        // No lamps on the ribbon in deep snow.
        const P2 q = to_uv(flat(piece.path.at(a).p));
        return q.x < -4.F && q.y > 2.F;
    });
    posters(w, plot, s.add(metal(rgb(0x7c8290), .10F, .45F)),
            {{{-9.4F, 7.4F}, "KRONOMAT", "EVERY SECOND", 0x1f3b2a, 0xd8c070, AdTheme::chrono},
             {{-3.4F, -5.0F}, "GRIPPA", "SNOW COMPOUND", 0x1d3f6b, 0xe8e4d8, AdTheme::tires}},
            true);
    snowy_ground(w, land, plot, .6F, cliffs, [&](P2 q) { return ground.shore(q) > .35F; });
}

const Register add{
    {3, "glacial03", "Whiteout Coil", "Snowed-in spiral", "", 3, "", layout, dress, seat}};
} // namespace
} // namespace studio::elements
