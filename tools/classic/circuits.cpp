#include "circuits.hpp"

#include <cmath>
#include <initializer_list>
#include <utility>
#include <vector>

namespace studio::classic {
// The car samples a triangle by cutting its edges at the car's world Y.
// Exactly on a vertex row the sampler can average three edge heights.
// Put each rolling circuit on a gentle hillside with a single height on
// each such row. Turning across the hill gives a natural change in camber.
float height(int number, float s, float y) {
    if (number == 2) {
        // Climb from the grid to the east bridge. Descend along the rim,
        // then thread beneath both decks on the floor of the canyon.
        // Change profiles only on the shared flat landings.
        if (s < 15)
            return .23F + .24F * smooth(-.25F, 7.6F, y);
        if (s < 34)
            return .47F - .39F * smooth(10.F, 16.2F, y);
        if (s < 74)
            return -.08F + .16F * smooth(-5.F, 6.F, y);
        // Climb two steps around the southern bowl. The upper shelf
        // leads back over the west bridge, then down to the grid.
        if (s < 126) {
            const float shelf = s < 99 ? -.08F + .46F * smooth(-15.3F, -5.65F, y) : .38F;
            return shelf + .19F * smooth(-4.85F, 2.4F, y);
        }
        return .38F - .15F * smooth(-8.65F, -2.85F, y);
    }
    if (number != 3)
        return (number == 1 ? .012F : number == 4 ? -.014F : .022F) * y;
    // Three Viaducts revisits the same location at two heights. The west
    // ramp climbs to the three decks. Descend in two stages, with a shelf
    // at the bottom of the last diamond, then pass under C, B and A.
    if (s < 22 || s > 89)
        return 0;
    if (s < 60)
        return .50F * smooth(-16.F, -6.4F, y);
    if (s < 80.5F)
        return .13F + .37F * smooth(2.43F, 8.35F, y);
    return .13F * (1.F - smooth(2.41F, 5.62F, y));
}

// Refine the studio's linear cross sections after tessellation. The same
// profile drives the visible asphalt, including the wide recovery areas.
void fit_surface(Track &track, int number) {
    const auto fit = [&](V &p) {
        const auto sample = track.route().path.nearest(flat(p), 2, &p.z);
        const float z = height(number, sample.s, p.y);
        if (std::abs(p.z - z) > .016F)
            throw std::runtime_error("surface left the intended deck");
        p.z = z;
    };
    for (auto &p : track.vertices)
        fit(p);
    for (auto &wall : track.walls)
        for (auto &p : wall.points)
            fit(p);
    for (auto &record : track.records)
        fit(record.p);
    for (auto &line : track.lines) {
        fit(line.a);
        fit(line.b);
    }
}

namespace {
constexpr P2 orchard_oil{389, 349};

// Coordinates on the 2048 x 1489 reference. Each list begins at ST.
struct Circuit {
    Track &t;
    Map map;
    Road &r;
    Path trace(int number, std::initializer_list<P2> dots) const {
        std::vector<Knot> knots;
        for (auto [x, y] : dots) {
            const auto p = map.point(x, y);
            knots.push_back({p.x, p.y, 0, map.width});
        }
        const auto ink = Path::smooth(knots, true);
        // Ease steering into the small hook apexes while preserving the straights.
        std::vector<Knot> ribbon;
        for (float s = 0; s < ink.length(); s += .04F) {
            V p{};
            float total = 0;
            for (int i = -30; i <= 30; ++i) {
                const float u = .1F * static_cast<float>(i);
                const float weight = std::exp(-.5F * u * u);
                p += ink.at(s + .43F * u).p * weight;
                total += weight;
            }
            p = p / total;
            p.z = height(number, s, p.y);
            // Flare the orchard descent into the passing lane alongside the slick.
            float width = map.width;
            if (number == 1) {
                const float d = length(flat(p) - map.point(orchard_oil.x, orchard_oil.y));
                width += .16F * (1.F - smooth(.85F, 3.8F, d));
            }
            ribbon.push_back({p.x, p.y, p.z, width});
        }
        const auto path = Path::points(std::move(ribbon), true);
        return number == 2 || number == 3 ? path : path.graded({.upright = 0.F});
    }
    Circuit(Work &w, int number, std::initializer_list<P2> dots)
        : t(w.track), map(maps[number - 1]), r(t.road("circuit", trace(number, dots))) {
        if (number == 2 || number == 3) {
            // Follow the same gradient across the width of the bridge ramps.
            // The studio uses these slopes when choosing its mesh density.
            constexpr float d = .10F;
            const float first_ramp = number == 2 ? 0.F : 20.F;
            for (float s = first_ramp; s < r.path.length(); s += d) {
                const auto a = r.path.at(s);
                const auto y = a.p.y;
                const auto dz =
                    (height(number, s, y + .008F) - height(number, s, y - .008F)) / .016F;
                if (std::abs(dz) > 1e-5F)
                    r.bank.set(s, s + d, dz * a.left().y, d);
            }
        }
        t.extent = number == 4 ? 23 : 21;
        // Keep compact circuits at two laps and long 130-180 u circuits at one lap
        // so every race lands in the snappy 30-75 s Asphalt Duell window.
        t.laps = (number == 1 || number == 5) ? 2 : 1;
        t.route_minimap = true;
        t.fall = [](P2) { return -1.6F; };
        t.start = at(dots.begin()->x, dots.begin()->y);
        r.extra_left.base(.11F);
        r.extra_right.base(.11F);
        w.margin_x = 465;
    }
    float at(float x, float y) const { return r.path.where(map.point(x, y)); }
    void bridge(float x, float y) const {
        const float z = .51F;
        const float s = r.path.nearest(map.point(x, y), 2, &z).s;
        r.level.set(s - 1.68F, s + 1.68F, 1);
    }
    void gates(std::initializer_list<P2> list) const {
        for (auto p : list)
            t.checkpoints.push_back(at(p.x, p.y));
    }
    void pocket(float x, float y, int side, float radius, float width) const {
        const float s = at(x, y);
        (side > 0 ? r.extra_left : r.extra_right).set(s - radius, s + radius, width, 1.35F);
    }
};

void orchard(Work &w) {
    Circuit c(w, 1,
              {{339, 205}, {408, 143}, {452, 118}, {484, 124}, {517, 153}, {520, 167}, {510, 183},
               {448, 235}, {402, 279}, {390, 319}, {389, 401}, {392, 468}, {412, 492}, {471, 527},
               {499, 560}, {502, 601}, {481, 635}, {436, 661}, {386, 663}, {346, 644}, {325, 608},
               {330, 566}, {348, 520}, {334, 491}, {278, 446}, {214, 380}, {163, 349}, {87, 345},
               {48, 340},  {27, 312},  {26, 254},  {38, 185},  {59, 156},  {111, 154}, {155, 164},
               {178, 196}, {187, 256}, {209, 278}, {248, 281}, {278, 264}});
    c.gates({{461, 117}, {390, 330}, {498, 584}, {328, 576}, {167, 350}, {55, 158}, {215, 280}});
    c.pocket(412, 664, 1, 2.2F, .84F);
    c.pocket(29, 242, 1, 2, .76F);
    // Grass on both sides lets the car scrub speed before the lower bulb.
    c.pocket(390, 395, -1, 3.12F, 1.20F);
    c.pocket(389, 389, 1, 2.43F, 1.33F);
    c.pocket(195, 269, -1, 1.4F, .25F);
    c.t.thing(c.r, Thing::oil, c.at(orchard_oil.x, orchard_oil.y), -.49F);
}

void mesa(Work &w) {
    // New alignment on the desert panel, retaining the sketched start.
    Circuit c(w, 2,
              {{793, 278},    {857, 214},  {903, 173},    {934, 164},  {971, 179},  {1032, 240},
               {1111, 319},   {1143, 334}, {1177, 323},   {1185, 291}, {1170, 231}, {1184, 161},
               {1173, 124},   {1143, 114}, {1112, 154},   {1088, 184}, {1060, 212}, {1032, 240},
               {969, 303},    {926, 342},  {891, 344},    {857, 322},  {828, 328},  {818, 355},
               {821, 375},    {812, 402},  {792, 421.5F}, {756, 444},  {708, 474},  {664, 501.5F},
               {645, 514.5F}, {623, 545},  {634, 589},    {663, 627},  {699, 655},  {726, 660},
               {748, 656},    {780, 648},  {820, 638},    {864, 627},  {908, 616},  {938, 611},
               {992, 631},    {1060, 632}, {1118, 574},   {1128, 520}, {1107, 468}, {1064, 445},
               {1008, 445},   {967, 455},  {917, 497},    {863, 543},  {818, 570},  {777, 566},
               {708, 474},    {661, 398},  {658, 366},    {684, 337},  {711, 332},  {743, 326}});
    c.bridge(1032, 240);
    c.bridge(708, 474);
    c.gates({{934, 164},
             {1143, 334},
             {1143, 114},
             {926, 342},
             {812, 399},
             {640, 596},
             {872, 625},
             {1128, 520},
             {967, 455},
             {818, 570},
             {658, 366}});
    c.pocket(936, 164, 1, 1.85F, .50F);
    c.pocket(1146, 333, -1, 1.7F, .61F);
    c.pocket(1177, 135, -1, 1.85F, .62F);
    c.pocket(909, 344, 1, 1.45F, .50F);
    c.pocket(834, 327, -1, 1.72F, .72F);
    // Let a driver hold the throttle under both decks and straighten
    // up on the far side before the next braking zone.
    for (int side : {-1, 1}) {
        c.pocket(1006, 266, side, .96F, .43F);
        c.pocket(676, 494, side, 1.08F, .68F);
    }
    c.pocket(626, 551, -1, 1.85F, .76F);
    c.pocket(738, 658, -1, 3.F, .88F);
    c.pocket(904, 617, 1, 2.48F, .49F);
    c.pocket(1128, 519, -1, 2.6F, .84F);
    c.pocket(841, 560, 1, 1.82F, .55F);
    c.pocket(657, 382, 1, 1.56F, .59F);
    // Leave a passing lane on the right. Three-pad V-cluster on the
    // straight climb gives clear speed feel with room to settle before the bend.
    c.t.boosters(c.r, c.at(790, 645.5F), .12F, 3);
    c.t.thing(c.r, Thing::glue, c.at(892, 518), -.33F);
}

void viaduct(Work &w) {
    // The pen leaves two three-way joins. Double back inside the second
    // ribbon to connect them, threading below the first west bridge.
    Circuit c(w, 3, {{1764, 616}, {1590, 617}, {1450, 616}, {1401, 610}, {1383, 588}, {1380, 513},
                     {1379, 424}, {1381, 372}, {1405, 348}, {1451, 336}, {1500, 351}, {1559, 358},
                     {1593, 337}, {1642, 288}, {1683, 284}, {1749, 305}, {1779, 332}, {1835, 387},
                     {1837, 412}, {1799, 454}, {1761, 496}, {1760, 519}, {1791, 546}, {1820, 551},
                     {1851, 531}, {1856, 505}, {1834, 482}, {1799, 454}, {1749, 407}, {1746, 386},
                     {1759, 364}, {1779, 332}, {1796, 305}, {1804, 282}, {1796, 263}, {1771, 248},
                     {1745, 243}, {1666, 216}, {1634, 218}, {1590, 252}, {1561, 271}, {1520, 267},
                     {1493, 277}, {1474, 300}, {1462, 319}, {1451, 336}, {1440, 355}, {1440, 373},
                     {1462, 392}, {1552, 399}, {1596, 384}, {1653, 325}, {1688, 325}, {1713, 352},
                     {1711, 403}, {1743, 456}, {1726, 504}, {1734, 544}, {1772, 572}, {1809, 579},
                     {1823, 585}, {1828, 598}, {1822, 611}, {1808, 616}});
    // A narrow gravel band beyond the kerbs keeps passing room through the
    // two diamonds. Allow a little more at the outside of the last turn.
    c.r.extra_left.base(.12F);
    c.r.extra_right.base(.12F);
    c.pocket(1782, 540, -1, 1.3F, .21F);
    c.pocket(1838, 486, -1, .85F, .21F);
    c.pocket(1811, 615, 1, 1.72F, .33F);
    c.gates({{1445, 616},
             {1380, 431},
             {1555, 358},
             {1671, 283},
             {1837, 399},
             {1810, 550},
             {1745, 391},
             {1638, 218},
             {1526, 400},
             {1722, 505}});
    c.bridge(1451, 336);
    c.bridge(1779, 332);
    c.bridge(1799, 454);
    // Keep the lower passes straight under the painted spans. Their
    // silhouettes extend beyond the true crossing in the racing camera.
    // Let a driver run wide while setting up for the first visible bend.
    c.pocket(1446, 346, 1, 1.25F, .47F);
    c.pocket(1440, 365, -1, 1.76F, .6F);
    c.pocket(1767, 429, -1, 1.25F, .45F);
    c.pocket(1767, 429, 1, 1.25F, .46F);
    c.pocket(1796, 300, -1, 2.90F, .55F);
    c.pocket(1775, 574, -1, 1.33F, .27F);
    // Smooth tapered gravel verge on the west straight (avoids a boxy cutout).
    {
        const float s = c.at(1381, 479);
        c.r.extra_right.set(s - 3.6F, s + 3.6F, .52F, 2.2F);
    }
    c.pocket(1512, 617, -1, 3, .48F);
    c.t.boosters(c.r, c.at(1680, 616), -.18F, 3);
}

void switchback(Work &w) {
    Circuit c(w, 4, {{468, 785},  {497, 790},  {515, 811},  {518, 851},  {498, 890},  {460, 906},
                     {425, 897},  {403, 903},  {399, 923},  {415, 940},  {458, 946},  {545, 941},
                     {580, 950},  {589, 974},  {563, 1009}, {522, 1036}, {461, 1061}, {436, 1079},
                     {437, 1098}, {454, 1108}, {515, 1103}, {556, 1115}, {582, 1143}, {584, 1174},
                     {561, 1200}, {520, 1213}, {466, 1202}, {437, 1172}, {417, 1163}, {398, 1176},
                     {398, 1197}, {416, 1215}, {448, 1232}, {456, 1259}, {435, 1290}, {402, 1304},
                     {348, 1289}, {320, 1256}, {310, 1216}, {286, 1194}, {262, 1201}, {215, 1232},
                     {155, 1240}, {104, 1223}, {70, 1170},  {64, 1102},  {84, 1048},  {129, 1021},
                     {184, 1030}, {243, 1046}, {269, 1032}, {274, 991},  {253, 924},  {250, 872},
                     {278, 849},  {319, 848},  {355, 852},  {395, 819},  {432, 794}});
    c.gates({{515, 851},
             {458, 946},
             {553, 1016},
             {515, 1103},
             {518, 1213},
             {445, 1231},
             {316, 1240},
             {168, 1237},
             {93, 1040},
             {273, 996},
             {305, 848}});
    // Keep the narrow centre island clear while giving the long cars room.
    c.pocket(402, 924, -1, 1.04F, .36F);
    c.pocket(583, 986, 1, .85F, .24F);
    c.pocket(450, 1106, -1, 1.15F, .35F);
    c.pocket(398, 1186, -1, 1.2F, .28F);
    c.pocket(451, 1270, 1, 1.6F, .32F);
    c.pocket(274, 1014, -1, 1.3F, .4F);
    c.pocket(65, 1120, 1, 3.6F, .77F);
    c.pocket(163, 1239, 1, 2, .48F);
    c.t.thing(c.r, Thing::glue, c.at(67, 1106), .35F);
}

void sunset_basin(Work &w) {
    Circuit c(w, 5, {{779, 1008}, {841, 883},  {882, 841},  {970, 801},   {1040, 777}, {1083, 792},
                     {1121, 846}, {1129, 908}, {1110, 949}, {1042, 1022}, {952, 1110}, {915, 1173},
                     {875, 1271}, {862, 1293}, {840, 1300}, {767, 1302},  {736, 1299}, {714, 1283},
                     {708, 1262}, {711, 1184}, {738, 1106}});
    c.gates({{901, 830}, {1127, 897}, {964, 1097}, {853, 1290}, {714, 1170}});
    c.pocket(751, 1299, 1, 1.8F, .72F);
    c.pocket(1096, 804, 1, 3, .6F);
    // Allow space on both sides for a slide on the descending straight,
    // plus a three-pad boost strip on the fast upper desert straight.
    c.pocket(1014, 1051, 1, 3.35F, 1.10F);
    c.pocket(1011, 1054, -1, 3.15F, 1.05F);
    c.t.boosters(c.r, c.at(935, 816), 0.F, 3);
    c.t.thing(c.r, Thing::oil, c.at(1051, 1013), .48F);
}

// Oil and glue contacts test a point against the car's ellipse. After
// painting one spill, cover its length and width with overlapping points.
// Lateral spacing stays below the narrowest car's width (0.0905).
void cover_spills(Track &track, int number) {
    const auto count = track.records.size();
    for (std::size_t i = 0; i < count; ++i) {
        const auto center = track.records[i];
        if (center.thing != Thing::oil && center.thing != Thing::glue)
            continue;
        const auto way = flat(center.way);
        for (auto reach : {way * .07F, left_of(way) * .08F}) {
            for (float sign : {-1.F, 1.F}) {
                auto point = center;
                point.p += lift(reach * sign);
                const auto at = track.route().path.nearest(flat(point.p), 2, &point.p.z);
                point.p.z = height(number, at.s, point.p.y);
                track.records.push_back(point);
            }
        }
    }
}

template <int N> void dress(Work &w) {
    scenery(w, N);
    cover_spills(w.track, N);
}
const Register one{{1, "classic01", "Orchard Park", "Country", "", 2, "", orchard, dress<1>}};
const Register two{{2, "classic02", "Red Mesa", "Desert", "", 3, "", mesa, dress<2>}};
const Register three{{3, "classic03", "Three Viaducts", "Mountains", "", 4, "", viaduct, dress<3>}};
const Register four{{4, "classic04", "Fir Hollow", "Mountains", "", 5, "", switchback, dress<4>}};
const Register five{
    {5, "classic05", "Sunset Basin", "High desert", "", 2, "", sunset_basin, dress<5>}};
} // namespace
} // namespace studio::classic
