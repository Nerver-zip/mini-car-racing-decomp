// The league pictures: one circuit road through five regions, and in every
// region the country and the sights of the stage that is driven there.

// Which world each stage of the original is in, from its own pictures.
constexpr std::array<std::array<Kind, 5>, 8> worlds{{
    {green, desert, desert, green, desert},
    {lava, green, desert, rock, lava},
    {desert, rock, desert, ice, green},
    {ice, green, ice, rock, rock},
    {desert, ice, green, ice, lava},
    {ice, ice, lava, green, green},
    {lava, ice, ice, desert, rock},
    {moon, moon, moon, moon, moon},
}};

// What one remembers of each stage, drawn anew: places are pixels from the
// middle of its part of the 640x480 picture, or along the road for what the
// road crosses. Stages without anything remarkable have open country.
struct Sights {
    struct Thing { Sight what; float x{}, y{}, turn{}, size{0.8F}; };
    struct Lake { float x, y, wide, deep; bool river{}; };
    struct Rise { Shape shape; float x, y, radius, high; };
    std::vector<Thing> things;
    std::vector<Lake> lakes;
    std::vector<Rise> rises;
};
using Stages = std::array<Sights, 5>;

const std::array<Stages, 8> &sights() {
    static const std::array<Stages, 8> all{{
        // League A: the red bridge, the ribs over the desert road, the canyon
        // with its arch, the lighthouse on the coast, the old mission.
        Stages{{{{{suspension_bridge, 14}}, {{6, 0, 60, 16, true}}, {}},
                {{{gantries, -46}, {water_tower, 48, 16, 0.4F, 0.95F}}, {}, {}},
                {{{arch_bridge, -26}}, {{-18, 4, 44, 14, true}}, {}},
                {{{lighthouse, 52, 10, 0, 1.15F}, {palms, -46, 14, 0.3F, 1.F}, {palms, 84, 20, -0.5F, 0.9F}, {boat, 4, 26, 0.5F, 0.9F}},
                 {{2, 24, 48, 13}}, {}},
                {{{mission, 0, 16, -0.25F, 1.05F}}, {}, {}}}},
        // League B: a volcano, the round tower at the lake, the desert, cliffs, lava lakes.
        Stages{{{{}, {}, {{volcano, 54, 12, 13, 14}}},
                {{{viaduct}, {stone_tower, 42, 14, 0, 1.F}}, {{-6, 6, 46, 14, true}}, {}},
                {{{water_tower, 48, 14, 0.3F, 0.95F}, {shed, -14, 24, 0.35F, 1.2F}}, {}, {}},
                {{}, {}, {{cliff, 0, 8, 17, 9}}},
                {{}, {{-30, 20, 40, 10}, {46, 6, 30, 9}}, {}}}},
        // League C: the village, the tunnel under the ruin, the mission, the
        // bridge at the waterfall, the ribs in the woods.
        Stages{{{{{shed, -32, 14, 0.35F, 0.95F}, {shed, -6, -4, -0.3F, 0.95F}, {shed, 12, 28, -0.25F, 0.95F}, {water_tower, 50, 16, 0.2F, 0.95F}}, {}, {}},
                {{{tunnel, 50}, {ruin, -50, 12, 0, 1.F}}, {}, {{cliff, -50, 10, 11, 4}}},
                {{{mission, -20, 18, -0.25F, 0.9F}, {water_tower, 50, 18, 0.5F, 0.85F}}, {}, {}},
                {{{suspension_bridge}}, {{0, 8, 40, 12, true}}, {{cliff, 10, -16, 12, 7}}},
                {{{gantries, 40}}, {{-10, 10, 40, 12}}, {}}}},
        // League D: ribs in the snow, the tropical coast, the frozen sea, the
        // cabin, the wooded cliffs.
        Stages{{{{{gantries, 45}}, {{0, 4, 46, 13}}, {}},
                {{{suspension_bridge}, {lighthouse, 56, 10, 0, 1.05F}, {palms, -58, 14, 0.2F, 0.95F}, {boat, -4, 16, -0.5F, 0.9F}},
                 {{-4, 8, 58, 15, true}}, {}},
                {{}, {{8, 14, 62, 15}}, {}},
                {{{cabin, 0, 18, 0.35F, 1.2F}}, {}, {{cliff, 50, 2, 9, 5}}},
                {{}, {}, {{cliff, -6, 8, 15, 9}}}}},
        // League E: the oasis, the ice lake, the two towers in the woods, the
        // tunnel in the snow, lava.
        Stages{{{{{suspension_bridge, 14}, {palms, 48, 12, 0.3F, 0.95F}}, {{-6, 8, 44, 14, true}}, {}},
                {{}, {{-4, 14, 56, 14}}, {}},
                {{{stone_tower, -58, 12, 0, 1.F}, {ruin, 46, 14, 0, 1.F}}, {}, {}},
                {{{tunnel, 48}, {gantries, -52}}, {}, {}},
                {{}, {{4, 16, 56, 12}}, {{volcano, 58, 4, 11, 13}}}}},
        // League F: ice cliffs, the bridge over the fjord, the bridge over
        // the lava, the brick bridge below the ruin, the harbour.
        Stages{{{{}, {{0, 26, 34, 9}}, {{cliff, 0, 0, 14, 8}}},
                {{{suspension_bridge}}, {{0, 4, 66, 16, true}}, {}},
                {{{suspension_bridge, -26}}, {{-16, 6, 60, 15, true}}, {}},
                {{{brick_bridge}, {ruin, 44, 12, 0, 1.05F}}, {{-8, 6, 40, 13, true}}, {}},
                {{{suspension_bridge}, {boat, 2, 14, 0.4F, 1.1F}, {boat, -52, 12, -0.6F, 1.1F}, {palms, 58, 16, 0.4F, 0.95F}},
                 {{-2, 8, 58, 15, true}}, {}}}},
        // League G: the tunnel in the lava, snow, the brick bridge over the
        // icy river, the white house, the brick bridge in the rocks.
        Stages{{{{{tunnel, 48}}, {}, {{volcano, 54, 12, 13, 14}}},
                {{}, {}, {{cliff, 4, 4, 13, 7}}},
                {{{brick_bridge, -30}}, {{-20, 6, 46, 13, true}}, {}},
                {{{mission, 0, 16, 0.35F, 0.95F}}, {}, {}},
                {{{brick_bridge}, {ruin, -40, 10, 0, 1.F}}, {{8, 6, 34, 12, true}}, {{cliff, 44, 6, 9, 5}}}}},
        // The Moon: its landing ships, a great crater, and a base.
        Stages{{{{{ship, 0, 22, -0.4F, 1.15F}}, {}, {}},
                {{{dome, 34, 22, 0.2F, 0.9F}}, {}, {{crater, -38, 10, 9, 4.5F}}},
                {{{dish, -56, 16, 0, 1.05F}, {dome, 10, 24, -0.15F, 0.85F}}, {}, {}},
                {{{ship, -30, 14, 0.2F, 1.15F}, {ship, 30, 24, -0.1F, 1.15F}}, {}, {}},
                {{{ship, 4, 18, 0.5F, 1.2F}}, {}, {{crater, 56, 4, 6, 2}}}}},
    }};
    return all;
}

Scene league(const char *name, std::size_t number) {
    Scene s;
    s.name = name;
    s.elsewhere = 700.F * static_cast<float>(number);
    s.zenith = rgb(38, 90, 184);
    s.horizon = rgb(160, 198, 240);
    s.cloud = rgb(250, 252, 255);
    s.haze = rgb(140, 168, 208);
    s.west = -200;
    s.near = -50;
    s.size = 400;
    s.eye = {0, 49, -69};
    s.target = {0, 0, 14.4F};
    s.lens = 1.55F;
    s.haze_depth = 238.F;
    s.road_half = 1.05F;
    s.water = 0.F;
    // Three stages in front, two behind. Every league shifts them a little.
    const auto seed = static_cast<int>(number);
    const auto shift = [seed](int n, float size) { return size * (2.F * random(seed, n, 901) - 1.F); };
    struct Slot { float x, y, width, height; };
    const std::array<Slot, 5> slots{{{120.F + shift(0, 3.F), 343.F + shift(1, 4.F), 196.F, 108.F},
                                    {320.F + shift(2, 6.F), 350.F + shift(3, 4.F), 200.F, 108.F},
                                    {520.F + shift(4, 3.F), 343.F + shift(5, 4.F), 196.F, 108.F},
                                    {476.F + shift(6, 10.F), 212.F + shift(7, 4.F), 190.F, 92.F},
                                    {258.F + shift(8, 10.F), 216.F + shift(9, 4.F), 190.F, 92.F}}};
    const Camera camera(s);
    for (std::size_t i = 0; i < slots.size(); ++i) {
        const auto &slot = slots[i];
        s.signs[i] = {slot.x, slot.y - 0.5F * slot.height - 3.F};
        const auto middle = camera.ground(slot.x, slot.y), left = camera.ground(slot.x - slot.width / 2, slot.y),
                   front = camera.ground(slot.x, slot.y + slot.height / 2), back = camera.ground(slot.x, slot.y - slot.height / 2);
        s.regions.push_back({worlds[number][i], middle.x, 0.5F * (front.z + back.z), 1.12F * (middle.x - left.x), 0.62F * (back.z - front.z)});
    }
    // The circuit runs past the front of every stage and back to the first one.
    const auto stop = [&](std::size_t i) {
        return camera.ground(slots[i].x, slots[i].y + 0.5F * slots[i].height - 1.F);
    };
    const auto at = [&](float x, float y) { return camera.ground(x, y); };
    s.road = {at(20, 330), stop(0), stop(1), stop(2), at(616, 346), at(606, 282), stop(3), stop(4), at(84, 274),
              at(20, 330), stop(0), stop(1)};
    s.stops = {1, 2, 3, 6, 7, 10};
    for (int n = 0; n < 60; ++n) s.way.push_back(along(s.road, mix(s.stops.front(), s.stops.back(), static_cast<float>(n) / 60.F)));
    for (std::size_t i = 0; i < slots.size(); ++i) {
        const auto &stage = sights()[number][i];
        const auto place = [&](float x, float y) { return camera.ground(slots[i].x + x, slots[i].y + y); };
        // Things in the distance are a little larger than they should be.
        const float larger = i < 3 ? 1.F : 1.25F;
        for (const auto &thing : stage.things) {
            if (!carried(thing.what)) {
                const auto at = place(thing.x, thing.y);
                s.marks.push_back({thing.what, at.x, at.z, thing.turn, larger * thing.size});
                continue;
            }
            const float t = s.stops[i] + thing.x / 200.F, step = 0.02F;
            const auto at = along(s.road, t), before = along(s.road, t - step), after = along(s.road, t + step);
            // A little straighter than the road, so that it does not climb.
            float turn = std::atan2(after.z - before.z, after.x - before.x);
            if (i < 3) turn *= 0.5F;
            s.marks.push_back({thing.what, at.x, at.z, turn, 0.68F});
            if (!bridges(thing.what)) continue;
            // The river below the bridge comes from the lake behind it.
            for (const auto &lake : stage.lakes)
                if (lake.river) {
                    const float ahead = std::hypot(place(lake.x, lake.y).x - at.x, place(lake.x, lake.y).z - at.z);
                    s.beds.push_back({at.x, at.z, thing.what == suspension_bridge ? 8.F : thing.what == brick_bridge ? 7.F : 6.5F, 2.F, i < 3 ? 60.F : 9.F, ahead + 4.F, 0.F});
                }
        }
        for (const auto &lake : stage.lakes) {
            const auto at = place(lake.x, lake.y), side = place(lake.x + lake.wide, lake.y), back = place(lake.x, lake.y - lake.deep);
            s.beds.push_back({at.x, at.z, side.x - at.x, back.z - at.z});
        }
        for (const auto &rise : stage.rises) {
            const auto at = place(rise.x, rise.y);
            s.hills.push_back({rise.shape, at.x, at.z, larger * rise.radius, larger * rise.high});
        }
    }
    if (number == 7) {
        s.space = true;
        s.water = -100.F;
        s.sunlight = {1.9F, 1.88F, 1.84F};
        s.skylight = {0.05F, 0.055F, 0.075F};
    }
    return s;
}

std::vector<Scene> scenes() {
    std::vector<Scene> all;
    for (const char *name : {"league-a", "league-b", "league-c", "league-d", "league-e", "league-f", "league-g", "moon"})
        all.push_back(league(name, all.size()));
    return all;
}
