#include "../course.hpp"
#include "../terrain.hpp"

// Two loops on a ridge at night, and between them a straight of rollers that runs downhill: five
// crests in a row, which unload a car just when it wants to brake.
namespace studio::elements {
namespace {

Course plan() {
    Course c({turn(-4.53F, -3.86F, 2.46F, 1.18F), turn(-0.05F, 0.62F, 1.3F, 1.14F),
              turn(11.6F, 0.62F, 1.1F, 1.14F), turn(11.6F, 5.55F, 1.5F, 1.14F),
              turn(4.43F, 5.55F, 1.1F, 1.14F), turn(4.43F, -3.64F, 1.34F, 1.14F),
              turn(9.81F, -3.64F, 1.15F, 1.14F), turn(9.81F, -8.34F, 2.13F, 1.24F),
              turn(-6.54F, -8.34F, 1.9F, 1.24F), turn(-6.54F, 6.8F, 1.15F, 1.14F),
              turn(-9.7F, 6.8F, 1.1F, 1.14F), turn(-9.7F, 2.6F, 1.F, 1.14F),
              turn(-13.49F, 2.6F, 1.4F, 1.14F), turn(-13.49F, -3.86F, 2.46F, 1.32F)});
    c.decks(0.7F, {{1.215F, 0},
                   {1.74F, 0.7F},
                   {7.19F, 0.46F, Bend::roll},
                   {next, 0.68F, Bend::roll},
                   {next, 0.24F, Bend::roll},
                   {next, 0.46F, Bend::roll},
                   {next, 0, Bend::roll},
                   {12.47F, 0.7F}});
    return c;
}

void layout(Work &w) {
    auto &t = w.track;
    t.theme = 9, t.extent = 18, t.laps = 2;
    t.fall = [](P2) { return -1.2F; };
    const Course c = plan();
    auto &road = circuit(w, "anvil", c, 13.47F);
    bridge(road, c, 13.84F, 1.9F), bridge(road, c, 4.52F);
    t.boosters(road, c.at(8.49F), 0, 3), t.boosters(road, c.at(.30F), 0, 1);
    verge(road, c, 2.5F, .46F, 3.2F), verge(road, c, 7, .40F, 2.2F), verge(road, c, 8, .44F, 2.2F);
    verge(road, c, 9.5F, .50F, 3.0F), verge(road, c, 13, .44F, 2.4F);
    t.thing(road, Thing::magma, c.at(.55F), .25F), t.thing(road, Thing::magma, c.at(3.5F), .26F);
    t.thing(road, Thing::magma, c.at(11.5F), -.26F);
    checkpoints(t, c, {1, 2.5F, 4, 6, 8, 9.5F, 11.5F, 13});
}

void dress(Work &w) {
    auto &s = w.scene;
    const auto &t = w.track;
    nightfall(w, {.azimuth = 58,
                  .height = 38,
                  .moon = {.13F, .145F, .20F},
                  .zenith = {.035F, .038F, .07F},
                  .horizon = {.10F, .07F, .08F},
                  .exposure = 1.16F,
                  .bounce = .42F,
                  .bloom = .34F,
                  .ambient = {.13F, .125F, .17F},
                  .shade = {.045F, .04F, .06F},
                  .sky = {.22F, .18F, .22F},
                  .ground = 1.3F,
                  .lamps_on_cars = 1.9F});
    const Ground ground(w,
                        {.basins = {{.line = {{-5.80F, -2.40F, 1.30F},
                                              {-3.00F, -3.60F, 1.90F},
                                              {-0.60F, -6.40F, 1.60F}}},
                                    {.line = {{-7.40F, 7.00F, 1.20F}, {-5.60F, 8.80F, 1.50F}}},
                                    {.line = {{7.00F, -2.80F, 0.80F}, {8.80F, -4.50F, 0.85F}}},
                                    {.line = {{-4.60F, -10.60F, 1.30F}, {-7.20F, -7.80F, 1.20F}}}},
                         .hills = .75F,
                         .seed = 431});
    ground.scorch(w, {.heat = .55F, .glow = .55F, .seed = 430}, .55F);
    const auto &land = ground.land();
    auto asphalt = volcanic_road();
    asphalt.grain =
        .25F; // headlights graze the crests of the rollers and would turn them to gravel
    pave_roads(w, asphalt);
    const Course c = plan();
    volcanic_guards(w, land, {{c.at(4.35F), c.at(4.7F)}, {c.at(7.25F), c.at(7.7F)}});
    ribs(w, t.route(), c.at(8.62F), c.at(8.84F), s.add(concrete({.48F, .44F, .39F}, .4F)));

    Plot plot(t, land);
    volcanic_signs(w, land);
    lamps(w, land, {1.F, .66F, .32F}, 1.0F, 2.7F, [&ground](const Road &piece, float a) {
        // Where lava lights the road there are no lamps. It does not reach up to a high bridge.
        const V p = piece.path.at(a).p;
        return p.z < .5F && ground.shore(to_uv(flat(p))) < 1.F;
    });
    posters(w, plot, s.add(metal(rgb(0x5f4a44), .06F, .5F)),
            {{{-0.4F, 3.6F}, "OCTANA", "BURNS CLEAN", 0x1a2844, 0xd86220, AdTheme::fuel},
             {{5.4F, -8.8F}, "GRIPPA", "HOT COMPOUND", 0x5a2a16, 0xe6be32, AdTheme::tires},
             {{-3.0F, -7.6F}, "ZAPPER", "WHITE HOT", 0x252a32, 0xe8d24a, AdTheme::spark}},
            true);
    burnt_ground(w, land, plot, [&](P2 q) { return ground.shore(q) > .30F; });
}

const Register add{
    {8, "volcanic08", "Anvil Ridge", "Rollers down the ridge", "", 3, "", layout, dress, seat}};
} // namespace
} // namespace studio::elements
