// The Earth and the Moon, seen from space. The coasts were drawn by hand as
// a few points of longitude and latitude; noise makes them ragged.

struct Spot { float lon, lat; };
constexpr float radian = 0.01745329F;

const std::vector<std::vector<Spot>> &coasts() {
    static const std::vector<std::vector<Spot>> land{
        // North America
        {{-168, 65.6F}, {-163, 67}, {-166, 68.5F}, {-156, 71.3F}, {-141, 69.7F}, {-128, 70}, {-115, 68}, {-95, 68},
         {-94, 72}, {-85, 69.5F}, {-82, 67}, {-87, 64}, {-94, 61}, {-94, 58.5F}, {-88, 56.5F}, {-82, 55}, {-80, 51.5F},
         {-79, 54}, {-77, 57}, {-78, 62}, {-73, 62.3F}, {-69, 59}, {-65, 60}, {-61, 56}, {-56, 52.5F}, {-60, 50},
         {-66, 50}, {-65, 48.5F}, {-61, 46}, {-66, 44}, {-70, 43.5F}, {-70, 41.6F}, {-74, 40.5F}, {-76, 37}, {-76, 35},
         {-81, 31.5F}, {-80, 26.5F}, {-81, 25.2F}, {-82.8F, 28}, {-84, 30}, {-89, 30}, {-94, 29.5F}, {-97.3F, 27},
         {-97.5F, 22}, {-95, 18.5F}, {-91, 18.5F}, {-90.3F, 21}, {-87, 21.4F}, {-88, 16}, {-83.5F, 15}, {-83.5F, 11},
         {-81.5F, 9}, {-79.5F, 9.5F}, {-77.3F, 8}, {-78, 7}, {-80.3F, 7.2F}, {-83, 8.2F}, {-86, 11}, {-87.5F, 13},
         {-92, 14.5F}, {-95, 16}, {-101, 17.5F}, {-105.5F, 20}, {-105.5F, 23}, {-109, 26}, {-113, 31}, {-114.7F, 31.5F},
         {-111, 26}, {-109.5F, 23}, {-112, 25}, {-115, 30}, {-117.3F, 33}, {-121, 35}, {-124, 40}, {-124, 47},
         {-123, 49}, {-128, 51}, {-131, 55}, {-135, 58.5F}, {-140, 60}, {-147, 61}, {-152, 59.5F}, {-157, 57},
         {-163, 55}, {-158, 58.5F}, {-162, 59}, {-165, 61.5F}, {-161, 64}},
        {{-61, 66.5F}, {-68, 63}, {-78, 65}, {-73, 68}, {-88, 70}, {-88, 73.5F}, {-80, 73.7F}, {-68, 70}}, // Baffin
        {{-117, 69}, {-102, 69}, {-105, 73}, {-118, 73}},
        {{-125, 72}, {-116, 73}, {-122, 76}},
        {{-90, 76.5F}, {-78, 76.5F}, {-62, 82.5F}, {-90, 81.5F}},
        {{-44, 60}, {-51, 64}, {-54, 69}, {-58, 75.5F}, {-70, 76}, {-65, 81}, {-33, 83.5F}, {-18, 80}, {-20, 74},
         {-23, 70}, {-36, 65.5F}, {-42, 61}}, // Greenland
        {{-24.5F, 65.6F}, {-22.5F, 63.8F}, {-18.5F, 63.2F}, {-13.5F, 65}, {-16, 66.7F}, {-22, 66.6F}}, // Iceland
        {{-85, 22}, {-82, 23.2F}, {-77, 21}, {-74.2F, 20.2F}, {-78, 19.9F}},
        {{-74, 18.3F}, {-73, 19.9F}, {-68.5F, 18.6F}, {-71, 18}},
        {{-59, 47.6F}, {-53, 46.7F}, {-53.5F, 49}, {-56, 51.6F}},
        // South America
        {{-77.3F, 8}, {-75, 11}, {-71.5F, 12.4F}, {-68, 11}, {-62, 10.7F}, {-60, 8.5F}, {-52, 5}, {-50, 0.5F},
         {-44, -2.5F}, {-40, -2.8F}, {-35.2F, -5.5F}, {-35, -9}, {-39, -13}, {-39.5F, -18}, {-41, -22}, {-45, -23.5F},
         {-48.5F, -26}, {-48.7F, -28.5F}, {-53, -33.5F}, {-57, -35}, {-57.5F, -38}, {-62, -39}, {-65, -41},
         {-65.5F, -45}, {-67.5F, -46}, {-65.8F, -48}, {-69, -51}, {-68.5F, -52.5F}, {-65.2F, -54.8F}, {-70, -55.4F},
         {-74.5F, -52}, {-75.5F, -47}, {-73.5F, -41.5F}, {-73.5F, -37}, {-71.5F, -32}, {-70.2F, -20}, {-71.5F, -17.5F},
         {-76, -14}, {-79.5F, -7.5F}, {-81.2F, -5}, {-80, -2.5F}, {-80, 0.8F}, {-77.5F, 4}, {-78, 7}},
        // Africa
        {{-6, 35.8F}, {-2, 35}, {10, 37.2F}, {11, 34}, {15.5F, 32.3F}, {20, 31}, {20, 32.8F}, {25, 31.7F}, {32, 31.3F},
         {33.5F, 28}, {37, 21}, {39.5F, 15.5F}, {43, 11.8F}, {51, 11.8F}, {48, 5}, {42, -1.5F}, {39, -6.5F},
         {40.5F, -14.5F}, {35, -20}, {35.5F, -24}, {32.5F, -27.5F}, {28, -33}, {20, -34.8F}, {18, -33}, {15, -27},
         {14.3F, -22}, {11.8F, -17}, {13.7F, -11}, {12.2F, -5.5F}, {9, -1}, {9.5F, 4}, {4.5F, 6.3F}, {-2, 4.8F},
         {-7.7F, 4.4F}, {-13, 8.5F}, {-16.8F, 13}, {-17.4F, 14.7F}, {-16.2F, 19.5F}, {-17, 21}, {-13, 27.7F}, {-9.8F, 30},
         {-9.2F, 32.5F}},
        {{49.3F, -12}, {50.4F, -15.8F}, {47, -25}, {44, -25}, {43.5F, -21.5F}, {44.5F, -16.2F}}, // Madagascar
        // Europe and Asia
        {{-9, 37}, {-9.3F, 39}, {-9, 43.2F}, {-1.5F, 43.4F}, {-1.2F, 46}, {-4.6F, 48.4F}, {1.6F, 50.2F}, {4, 52},
         {8, 53.7F}, {8.2F, 57}, {10.5F, 57.6F}, {11, 54.3F}, {19, 54.4F}, {21.5F, 57.5F}, {24, 57.2F}, {23.5F, 59.2F},
         {30, 60}, {22, 60.2F}, {21.5F, 63}, {25.3F, 65}, {22, 65.8F}, {17.5F, 61.5F}, {18.5F, 60}, {16.5F, 56.5F},
         {13, 55.5F}, {11, 59}, {7.5F, 58}, {5, 60.5F}, {6, 62.5F}, {13, 66}, {19, 70}, {28, 71}, {41, 67.5F},
         {33, 66.5F}, {38, 64.5F}, {44, 66}, {45, 68}, {60, 69}, {68, 68.5F}, {67, 72.5F}, {73, 71.5F}, {80, 72.5F},
         {104, 77.7F}, {114, 73.5F}, {130, 71}, {150, 71.5F}, {179, 69}, {179, 63}, {163, 60}, {162, 56}, {156.5F, 51.2F},
         {156, 57.5F}, {142, 59}, {135, 54.7F}, {141, 52.5F}, {135, 43.5F}, {129, 35.3F}, {118, 39}, {122, 30},
         {110, 20.5F}, {109, 12}, {105, 8.7F}, {100.5F, 13.5F}, {103.5F, 1.5F}, {98.5F, 9}, {94.3F, 16}, {91, 22.5F},
         {87, 21}, {80.2F, 15.5F}, {77.5F, 8}, {73, 19}, {70, 21}, {66.5F, 25.3F}, {57, 27}, {50, 30}, {48, 30},
         {51, 25.5F}, {54, 24.2F}, {56.3F, 26}, {59.8F, 22.5F}, {55, 17.5F}, {45, 12.8F}, {43, 13}, {39, 21}, {35, 28},
         {34.3F, 31.3F}, {36, 36.5F}, {30, 36.3F}, {27, 38}, {26.5F, 40.2F}, {29, 41.2F}, {35, 42}, {41.5F, 41.5F},
         {37, 45}, {39, 47.2F}, {35, 46}, {33, 44.5F}, {30.5F, 46.4F}, {28, 43}, {28.5F, 41.3F}, {26, 40.7F},
         {23, 40.3F}, {24, 38}, {22.5F, 36.5F}, {19.5F, 41}, {13.8F, 45.2F}, {12.4F, 44}, {18.3F, 40.2F}, {16, 38},
         {15.5F, 40}, {10.5F, 43}, {8.5F, 44.3F}, {3.3F, 43}, {0, 39.5F}, {-2, 36.8F}, {-5.5F, 36}},
        {{-5.5F, 50}, {1.4F, 51.3F}, {0.3F, 53}, {-2, 56}, {-3, 58.6F}, {-5.5F, 58}, {-4.8F, 54.5F}, {-4.5F, 52}},
        {{-10, 51.7F}, {-6.3F, 52.2F}, {-6, 54.8F}, {-8.3F, 55.2F}, {-10, 54}},
        {{12, 79}, {20, 77}, {27, 80}, {18, 80.3F}},
        {{52, 71}, {57, 70.7F}, {68, 76.8F}, {60, 76}},
        {{12.4F, 38}, {15.6F, 38.3F}, {15, 36.6F}},
        {{8.4F, 39}, {9.8F, 39.2F}, {9.4F, 43}, {8.5F, 42.3F}},
        {{-179, -90}, {179, -90}, {179, -70}, {60, -67}, {0, -70}, {-60, -64}, {-75, -72}, {-179, -76}}};
    return land;
}

// Seas inside the outlines above.
const std::vector<std::vector<Spot>> &inland() {
    static const std::vector<std::vector<Spot>> seas{
        {{47, 45}, {53, 46}, {51, 41}, {54, 37}, {49.5F, 37.5F}, {49.5F, 41}, {47.5F, 43}},
        {{-88, 42}, {-88, 45}, {-85, 46}, {-80.5F, 45.5F}, {-82.5F, 43}, {-85, 45}, {-86.5F, 42.5F}},
        {{-92, 46.8F}, {-88, 48.7F}, {-84.7F, 46.6F}},
        {{31.7F, 0.5F}, {34, 0.3F}, {33, -2.6F}, {31.8F, -2}}};
    return seas;
}

float inside(const std::vector<std::vector<Spot>> &shapes, float lon, float lat) {
    for (const auto &shape : shapes) {
        bool in = false;
        for (std::size_t i = 0, j = shape.size() - 1; i < shape.size(); j = i++)
            if ((shape[i].lat > lat) != (shape[j].lat > lat) &&
                lon < (shape[j].lon - shape[i].lon) * (lat - shape[i].lat) / (shape[j].lat - shape[i].lat) + shape[i].lon)
                in = !in;
        if (in) return 1.F;
    }
    return 0.F;
}

float hump(Spot at, float lon, float lat, float width, float height) {
    const float x = (lon - at.lon) / width, y = (lat - at.lat) / height;
    return std::exp(-(x * x + y * y));
}

float ranges(float lon, float lat) {
    static const std::vector<std::vector<Spot>> chains{
        {{-155, 62}, {-140, 61}, {-126, 55}, {-116, 48}, {-108, 38}, {-105, 26}, {-97, 17}, {-90, 15}, {-84, 10}},
        {{-74, 9}, {-78, -2}, {-75, -13}, {-67, -21}, {-70, -33}, {-73, -50}},
        {{6, 44.5F}, {10, 46.6F}, {14, 47}}, {{7, 60}, {14, 65}, {19, 69}}, {{-8, 31}, {8, 35.5F}},
        {{38, 11}, {37, -3}, {29, -10}}, {{40, 43}, {50, 33}, {70, 36}, {95, 29}}, {{-42, 62}, {-30, 70}},
        {{-73, 45}, {-83, 35.5F}}};
    float most = 0.F;
    for (const auto &chain : chains)
        for (std::size_t i = 0; i + 1 < chain.size(); ++i) {
            const float ax = chain[i].lon, ay = chain[i].lat, bx = chain[i + 1].lon - ax, by = chain[i + 1].lat - ay;
            const float t = clamp01(((lon - ax) * bx + (lat - ay) * by) / (bx * bx + by * by));
            const float x = (lon - ax - t * bx) * std::cos(lat * radian), y = lat - ay - t * by;
            most = std::max(most, std::exp(-(x * x + y * y) / 11.F));
        }
    return most;
}

// The seven leagues, each at a place that has the scenery of its stages.
constexpr std::array<Spot, 7> tour_spots{{
    {-114.F, 34.F}, // A: green coast and desert: California
    {-87.F, 13.F},  // B: volcanoes, forest, cliffs: Central America
    {-70.F, -31.F}, // C: desert, mountains, ice: the southern Andes
    {36.F, -4.F},   // D: snow above a tropical coast: East Africa
    {13.F, 42.F},   // E: desert, glaciers and a volcano: the Mediterranean
    {-19.F, 65.F},  // F: ice, lava, meadows: Iceland
    {-150.F, 63.F}, // G: volcanoes, glaciers, dunes, cliffs: Alaska
}};

float volcanic(float lon, float lat) {
    float sum = 0.F;
    for (const Spot at : {Spot{-88.F, 13.8F}, {-84.5F, 10.6F}, {15.F, 37.6F}, {-17.F, 64.6F}, {-157.F, 58.8F}, {-146.F, 62.F}, {30.F, -1.5F}})
        sum += hump(at, lon, lat, 3.0F / std::cos(lat * radian), 2.1F);
    return clamp01(sum);
}

// The ground at a place: colour, height for the shading, and own light.
struct Country { V colour, glow; float height; bool sea; };
Country geography(float lon, float lat) {
    const float k = std::cos(std::min(std::abs(lat), 75.F) * radian);
    const float x = lon * k, y = lat;
    const float ragged_lon = lon + (1.3F * fbm(x * 0.22F, y * 0.22F, 5, 701)) / k, ragged_lat = lat + 1.0F * fbm(x * 0.22F, y * 0.22F, 5, 711);
    const float fine = fbm(x * 0.9F, y * 0.9F, 5, 721), wide = fbm(x * 0.10F, y * 0.10F, 4, 731);
    if (inside(coasts(), ragged_lon, ragged_lat) < 0.5F || inside(inland(), ragged_lon, ragged_lat) > 0.5F) {
        // Shallow water is lighter.
        float shelf = 0.F;
        for (int n = 0; n < 8; ++n) {
            const float a = static_cast<float>(n) * 0.785398F;
            shelf += 0.125F * inside(coasts(), ragged_lon + 2.6F * std::cos(a) / k, ragged_lat + 2.6F * std::sin(a));
        }
        const V deep = mix(rgb(12, 34, 92), rgb(24, 58, 128), clamp01(0.5F + 0.6F * wide));
        V c = mix(deep, rgb(54, 116, 168), 0.75F * shelf);
        c = mix(c, rgb(196, 210, 232), smooth(74.F, 84.F, lat + 5.F * wide + 3.F * fine)); // pack ice
        return {c, {}, 0.F, true};
    }
    float dry = 0.F;
    dry += hump({8, 23}, lon, lat, 30, 8.5F) + hump({30, 24}, lon, lat, 14, 8) + hump({47, 24}, lon, lat, 11, 9);
    dry += hump({-109, 31}, lon, lat, 9, 7.5F) + hump({-69, -23}, lon, lat, 4.5F, 9) + hump({-68, -44}, lon, lat, 5, 8);
    dry += 0.9F * hump({19, -24}, lon, lat, 8, 7) + hump({62, 42}, lon, lat, 14, 6) + hump({100, 43}, lon, lat, 16, 5) + 0.7F * hump({-3, 38.5F}, lon, lat, 4, 2.5F);
    dry += 0.45F * hump({45, 6}, lon, lat, 7, 8);
    const float rough = ridges(x * 0.22F, y * 0.22F, 6, 741);
    const float peak = ranges(lon, lat) * (0.45F + rough);
    const float cold = smooth(58.F, 76.F, lat + 7.F * wide + 3.F * fine) + smooth(63.F, 70.F, lat) * smooth(-62.F, -52.F, lon) * smooth(-10.F, -26.F, lon) +
                       smooth(58.F, 61.F, lat) * smooth(-56.F, -51.F, lon) * smooth(-26.F, -36.F, lon) + smooth(-58.F, -66.F, lat);
    const V lush = mix(rgb(26, 72, 22), rgb(66, 112, 34), clamp01(0.5F + fine));
    const V mild = mix(rgb(58, 98, 34), rgb(116, 126, 58), clamp01(0.5F + fine + 0.4F * wide));
    const V taiga = mix(rgb(44, 66, 40), rgb(94, 92, 64), clamp01(0.5F + fine));
    V c = mix(lush, mild, smooth(12.F, 32.F, std::abs(lat) + 6.F * wide));
    c = mix(c, taiga, smooth(48.F, 60.F, lat));
    c = mix(c, mix(rgb(178, 146, 82), rgb(216, 184, 118), clamp01(0.5F + fine)), smooth(0.32F, 0.62F, dry + 0.22F * fine));
    c = mix(c, mix(rgb(74, 68, 58), rgb(128, 116, 98), clamp01(0.5F + fine)), smooth(0.42F, 0.75F, peak));
    const float snowline = 1.25F - 0.0085F * std::abs(lat);
    c = mix(c, rgb(232, 238, 250), clamp01(smooth(0.35F, 0.75F, cold + 0.25F * fine) + smooth(snowline, snowline + 0.14F, peak)));
    const float fire = smooth(0.30F, 0.60F, volcanic(lon, lat) + 0.25F * fine);
    c = mix(c, rgb(30, 25, 22), fire);
    const V glow = rgb(255, 104, 16) * (1.1F * fire * smooth(0.60F, 0.82F, ridges(x * 0.55F, y * 0.55F, 4, 751)));
    return {c, glow, 0.9F * peak + 0.22F * rough, false};
}

float clouds(float lon, float lat) {
    const float k = std::cos(lat * radian), x = lon * k, y = lat;
    const float bend = fbm(x * 0.045F, y * 0.045F, 3, 761);
    float n = fbm(x * 0.050F + 1.1F * bend, y * 0.090F + 0.9F * bend, 7, 771, 0.58F) + 0.16F * std::cos(y * 0.105F);
    for (const auto at : tour_spots) n -= 0.42F * hump(at, lon, lat, 15.F, 11.F);
    return smooth(0.06F, 0.62F, n);
}

// The place on the ball that the middle of the picture shows.
struct View { Spot middle; float widest; };
constexpr View tour_view{{-50.F, 20.F}, 97.F}, lunar_view{{15.F, 12.F}, 90.F};

// A ball drawn so that places near its edge stay readable: areas keep their
// size, and a little more than one half of the ball shows.
Spot unproject(const View &view, float x, float y) {
    const float r = std::hypot(x, y);
    const float c = 2.F * std::asin(std::min(1.F, r * std::sin(0.5F * view.widest * radian)));
    if (r < 1e-6F) return view.middle;
    const float s0 = std::sin(view.middle.lat * radian), c0 = std::cos(view.middle.lat * radian);
    const float lat = std::asin(std::clamp(std::cos(c) * s0 + y * std::sin(c) * c0 / r, -1.F, 1.F));
    float lon = view.middle.lon + std::atan2(x * std::sin(c), r * c0 * std::cos(c) - y * s0 * std::sin(c)) / radian;
    if (lon < -180.F) lon += 360.F;
    if (lon > 180.F) lon -= 360.F;
    return {lon, lat / radian};
}
std::array<float, 2> project(const View &view, Spot at) {
    const float d = (at.lon - view.middle.lon) * radian, lat = at.lat * radian, l0 = view.middle.lat * radian;
    const float cosine = std::sin(l0) * std::sin(lat) + std::cos(l0) * std::cos(lat) * std::cos(d);
    const float k = std::sqrt(1.F / std::max(1e-6F, 2.F * (1.F + cosine))) / std::sin(0.5F * view.widest * radian);
    return {k * std::cos(lat) * std::sin(d), k * (std::cos(l0) * std::sin(lat) - std::sin(l0) * std::cos(lat) * std::cos(d))};
}

const V globe_sun = unit({0.50F, 0.42F, 0.78F});

// x and y run from -1 to 1 over the ball.
V earth(const View &view, float x, float y) {
    const auto at = unproject(view, x, y);
    const auto here = geography(at.lon, at.lat);
    const V n{x, y, std::sqrt(std::max(0.F, 1.F - x * x - y * y))};
    V bumped = n;
    if (!here.sea) {
        const float e = 0.35F;
        const float dx = geography(at.lon + e, at.lat).height - here.height, dy = geography(at.lon, at.lat + e).height - here.height;
        bumped = unit(n + V{-dx, -dy, 0.F} * 1.5F);
    }
    const float day = 0.16F + 1.22F * smooth(-0.25F, 0.95F, dot(n, globe_sun)) ;
    const float relief = here.sea ? 1.F : std::clamp(1.F + 1.4F * (dot(bumped, globe_sun) - dot(n, globe_sun)), 0.35F, 1.7F);
    V c = here.colour * (day * relief);
    if (here.sea) c = c + V{1.F, 0.95F, 0.85F} * (0.20F * std::pow(clamp01(dot(n, unit(globe_sun + V{0, 0, 1}))), 26.F));
    const float cover = clouds(at.lon, at.lat), shadow = clouds(at.lon + 1.2F, at.lat + 0.9F);
    c = c * (1.F - 0.35F * shadow) + here.glow * (1.F - cover);
    c = mix(c, V{0.93F, 0.95F, 1.F} * day, 0.90F * cover);
    // Air: a blue veil that thickens towards the edge.
    const float edge = std::pow(1.F - n.z, 2.6F);
    return mix(c, V{0.20F, 0.42F, 0.95F} * day, 0.62F * edge);
}

V lunar(float x, float y) {
    const float z = std::sqrt(std::max(0.F, 1.F - x * x - y * y));
    const float u = std::atan2(x, z) * 2.2F, v = std::asin(std::clamp(y, -1.F, 1.F)) * 2.2F;
    float tone = 0.62F - 0.30F * smooth(-0.05F, 0.35F, fbm(u * 1.0F + 1.F, v * 1.0F + 3.F, 5, 341));
    tone += 0.10F * fbm(u * 5.F, v * 5.F, 4, 347);
    const auto crater = [&](float cx, float cy, float r) {
        const float d = std::hypot(x - cx, y - cy) / r;
        if (d < 1.F) tone -= 0.10F * (1.F - d);
        tone += 0.20F * std::exp(-30.F * (d - 1.F) * (d - 1.F));
    };
    crater(0.28F, -0.55F, 0.13F);
    crater(-0.42F, -0.30F, 0.09F);
    crater(0.46F, 0.22F, 0.10F);
    crater(-0.15F, 0.58F, 0.08F);
    crater(0.05F, -0.12F, 0.06F);
    crater(-0.55F, 0.25F, 0.07F);
    return V{1.F, 0.98F, 0.94F} * (tone * (0.05F + 1.15F * smooth(-0.15F, 1.F, dot({x, y, z}, globe_sun))));
}

struct Disc { float x, y, radius; }; // in 640x480 pixels
constexpr Disc map_earth{262.F, 241.F, 186.F}, map_moon{54.F, 62.F, 41.F}, lunar_earth{278.F, 60.F, 36.F};

V stars(float x, float y) { // in 640x480 pixels
    V c = rgb(2, 2, 6);
    const int i = static_cast<int>(x * 2.F), j = static_cast<int>(y * 2.F);
    const float star = random(i, j, 301);
    if (star > 0.9982F) c = c + mix(V{1.F, 0.86F, 0.7F}, V{0.75F, 0.85F, 1.F}, random(i, j, 302)) * (std::pow((star - 0.9982F) * 555.F, 2.F) * 0.9F + 0.06F);
    return c;
}

// One of the two balls with its soft edge, over what is behind it.
template <typename Surface> V ball(const Disc &disc, float px, float py, V behind, float air, const Surface &surface) {
    const float x = (px - disc.x) / disc.radius, y = (disc.y - py) / disc.radius, r = std::hypot(x, y);
    if (r < 1.F) return surface(x, y);
    const float sunny = 0.35F + 0.65F * smooth(-0.9F, 0.8F, dot(unit({x, y, 0.2F}), globe_sun));
    return behind + V{0.12F, 0.34F, 0.95F} * (air * sunny * std::exp(-(r - 1.F) * disc.radius / 3.6F));
}

V globes(float px, float py) {
    V c = stars(px, py);
    c = ball(map_moon, px, py, c, 0.F, lunar);
    return ball(map_earth, px, py, c, 0.75F, [](float x, float y) { return earth(tour_view, x, y); });
}

// The tour: 10 points from league to league, the shortest way over the ball.
std::vector<std::array<float, 2>> globe_route() {
    const auto vector_of = [](Spot s) {
        return V{std::cos(s.lat * radian) * std::cos(s.lon * radian), std::cos(s.lat * radian) * std::sin(s.lon * radian), std::sin(s.lat * radian)};
    };
    std::vector<std::array<float, 2>> points;
    for (std::size_t leg = 0; leg + 1 < tour_spots.size(); ++leg) {
        const V a = vector_of(tour_spots[leg]), b = vector_of(tour_spots[leg + 1]);
        const float angle = std::acos(std::clamp(dot(a, b), -1.F, 1.F));
        for (int n = 0; n < 10; ++n) {
            const float t = static_cast<float>(n) / 10.F;
            const V p = a * (std::sin((1.F - t) * angle) / std::sin(angle)) + b * (std::sin(t * angle) / std::sin(angle));
            points.push_back(project(tour_view, {std::atan2(p.y, p.x) / radian, std::asin(std::clamp(p.z, -1.F, 1.F)) / radian}));
        }
    }
    points.push_back(project(tour_view, tour_spots.back()));
    for (auto &p : points) p = {map_earth.x + p[0] * map_earth.radius, map_earth.y - p[1] * map_earth.radius};
    return points;
}
