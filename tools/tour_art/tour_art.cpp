// Renders the pictures of the Championship Tour: the Earth and one landscape
// per league. Everything here is computed from noise and a few curves; nothing
// is read from the original game. See README.md in this folder.
//
//   tour_art SCENE OUT.ppm [WIDTH HEIGHT SAMPLES]   render one scene
//   tour_art --places                               print where the signs are
//   tour_art --check [SCENE]                        find what covers a road
//   tour_art --pack OUT.bc1 SCENE.ppm...            compress for the game
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

struct V {
    float x{}, y{}, z{};
    V operator+(V o) const { return {x + o.x, y + o.y, z + o.z}; }
    V operator-(V o) const { return {x - o.x, y - o.y, z - o.z}; }
    V operator*(float k) const { return {x * k, y * k, z * k}; }
    V operator*(V o) const { return {x * o.x, y * o.y, z * o.z}; }
};
float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V unit(V a) { return a * (1.F / std::sqrt(dot(a, a))); }
float mix(float a, float b, float t) { return a + (b - a) * t; }
V mix(V a, V b, float t) { return a + (b - a) * t; }
float clamp01(float v) { return std::clamp(v, 0.F, 1.F); }
float smooth(float low, float high, float v) {
    const float t = clamp01((v - low) / (high - low));
    return t * t * (3.F - 2.F * t);
}
V rgb(int r, int g, int b) {
    const auto linear = [](int c) { return std::pow(static_cast<float>(c) / 255.F, 2.2F); };
    return {linear(r), linear(g), linear(b)};
}

// ---- Noise -----------------------------------------------------------------

std::uint32_t scramble(std::uint32_t v) {
    v ^= v >> 16U;
    v *= 0x7feb352dU;
    v ^= v >> 15U;
    v *= 0x846ca68bU;
    return v ^ (v >> 16U);
}
float random(int x, int y, std::uint32_t seed) {
    const auto v = scramble(static_cast<std::uint32_t>(x) * 0x9e3779b1U ^
                            scramble(static_cast<std::uint32_t>(y) + seed * 0x85ebca6bU));
    return static_cast<float>(v >> 8U) / 16777216.F;
}
// Gradient noise, about -1..1.
float noise(float x, float y, std::uint32_t seed) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
    const float u = x - fx, v = y - fy;
    const auto corner = [&](int cx, int cy) {
        static const auto turns = [] {
            std::array<std::array<float, 2>, 256> table{};
            for (std::size_t i = 0; i < table.size(); ++i) {
                const float a = static_cast<float>(i) * 6.2831853F / 256.F;
                table[i] = {std::cos(a), std::sin(a)};
            }
            return table;
        }();
        const auto &g = turns[static_cast<std::size_t>(random(ix + cx, iy + cy, seed) * 255.99F)];
        return g[0] * (u - static_cast<float>(cx)) + g[1] * (v - static_cast<float>(cy));
    };
    const auto ease = [](float t) { return t * t * t * (t * (t * 6.F - 15.F) + 10.F); };
    const float eu = ease(u), ev = ease(v);
    return 1.5F * mix(mix(corner(0, 0), corner(1, 0), eu), mix(corner(0, 1), corner(1, 1), eu), ev);
}
float fbm(float x, float y, int octaves, std::uint32_t seed, float gain = 0.5F) {
    float sum = 0.F, size = 1.F;
    for (int i = 0; i < octaves; ++i) {
        sum += size * noise(x, y, seed + static_cast<std::uint32_t>(i));
        size *= gain;
        const float nx = 1.62F * x - 1.18F * y; // turned, so octaves do not line up
        y = 1.18F * x + 1.62F * y;
        x = nx;
    }
    return sum;
}
// Sharp crests, 0..1.
float ridges(float x, float y, int octaves, std::uint32_t seed) {
    float sum = 0.F, size = 0.5F, weight = 1.F;
    for (int i = 0; i < octaves; ++i) {
        float n = 1.F - std::abs(noise(x, y, seed + static_cast<std::uint32_t>(i)));
        n *= n * weight;
        weight = clamp01(n * 2.F);
        sum += n * size;
        size *= 0.5F;
        const float nx = 1.7F * x - 1.05F * y;
        y = 1.05F * x + 1.7F * y;
        x = nx;
    }
    return sum;
}

// ---- Landscapes --------------------------------------------------------------

// The six worlds of the original's stages.
enum Kind { green, desert, lava, rock, ice, moon, kinds };

float crater_field(float x, float z, float size, std::uint32_t seed) {
    float h = 0.F;
    const int cx = static_cast<int>(std::floor(x / size)), cz = static_cast<int>(std::floor(z / size));
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            const int gx = cx + i, gz = cz + j;
            const float px = (static_cast<float>(gx) + random(gx, gz, seed)) * size;
            const float pz = (static_cast<float>(gz) + random(gx, gz, seed + 1)) * size;
            const float r = size * (0.12F + 0.32F * random(gx, gz, seed + 2));
            const float d = std::hypot(x - px, z - pz) / r;
            if (d > 1.7F) continue;
            const float bowl = d < 1.F ? (d * d - 1.F) * 0.42F : 0.F;
            const float rim = 0.22F * std::exp(-14.F * (d - 1.F) * (d - 1.F));
            h += r * (bowl + rim);
        }
    return h;
}

// Height of open country.
float country(Kind kind, float x, float z) {
    switch (kind) {
    case green: return 2.2F + 4.2F * fbm(x * 0.040F, z * 0.040F, 5, 11) + 2.6F * smooth(0.05F, 0.5F, fbm(x * .075F, z * .075F, 4, 14));
    case desert: return 2.4F + 3.4F * fbm(x * 0.045F + 9.F, z * 0.060F, 4, 31) + 5.F * smooth(0.55F, 0.95F, ridges(x * 0.035F, z * 0.035F, 3, 33));
    case lava: return 1.8F + 10.F * smooth(0.25F, 0.95F, ridges(x * 0.040F + 3.F, z * 0.040F, 6, 21)) + 0.7F * fbm(x * 0.3F, z * 0.3F, 4, 24);
    case rock: {
        // Meadows on shelves between cliffs.
        const float t = 13.F * smooth(0.22F, 0.85F, ridges(x * 0.026F + 1.7F, z * 0.026F + 5.F, 5, 41));
        const float shelf = std::floor(t / 3.6F) * 3.6F;
        return 1.6F + mix(t, shelf + 3.6F * smooth(0.55F, 0.95F, (t - shelf) / 3.6F), 0.8F) + 0.7F * fbm(x * 0.2F, z * 0.2F, 5, 44);
    }
    case ice: return 2.6F + 2.2F * fbm(x * 0.045F, z * 0.045F, 5, 61) + 12.F * smooth(0.42F, 0.95F, ridges(x * 0.030F + 0.6F, z * 0.030F + 2.F, 7, 64));
    case moon: return 2.F + 7.F * smooth(0.40F, 0.95F, ridges(x * 0.020F, z * 0.020F, 4, 81)) +
                      1.2F * fbm(x * 0.06F, z * 0.06F, 6, 84) + crater_field(x, z, 26.F, 87) +
                      crater_field(x, z, 9.F, 91) + crater_field(x, z, 3.4F, 95);
    default: return 0.F;
    }
}

// How readily rivers cut into each kind of country.
constexpr std::array<float, kinds> rivers{1.F, 0.45F, 1.F, 0.8F, 1.F, 0.F};

// Molten rock: dark crust drifting on yellow.
V molten(float x, float z) {
    const float n = fbm(x * 0.55F, z * 0.8F, 5, 151);
    return mix(mix(rgb(196, 44, 8), rgb(236, 112, 14), smooth(-0.35F, 0.12F, n)), rgb(255, 214, 72), smooth(0.12F, 0.62F, n));
}

// Colours as sampled from the original's stages: `steep` is 0 on level ground
// and 1 on a wall. `glow` is light of the ground's own.
V soil(Kind kind, float x, float y, float z, float steep, V &glow) {
    const float fine = fbm(x * 2.7F, z * 2.7F, 4, 101), wide = fbm(x * 0.10F, z * 0.10F, 4, 105);
    const float grain = fbm(x * 6.F, z * 6.F, 3, 109);
    const auto grass = [&](V dark, V light) { return mix(mix(dark, light, clamp01(0.5F + 0.9F * fine + 0.4F * wide)), dark * 0.6F, clamp01(0.5F * grain)); };
    switch (kind) {
    case green: {
        const V clay = mix(rgb(128, 92, 48), rgb(196, 146, 82), clamp01(0.5F + 1.2F * grain));
        const V c = mix(grass(rgb(48, 92, 26), rgb(86, 134, 42)), clay, smooth(0.06F, 0.20F, steep + 0.22F * wide + 0.10F * fine));
        return mix(rgb(206, 158, 78), c, smooth(0.35F, 0.95F, y));
    }
    case desert: {
        const V sand = mix(rgb(130, 111, 63), rgb(166, 144, 87), clamp01(0.5F + 0.9F * fine + 0.7F * grain));
        const V tufts = mix(sand, rgb(66, 70, 36), 0.85F * smooth(0.24F, 0.42F, fbm(x * 4.5F, z * 4.5F, 2, 131)));
        return mix(tufts, rgb(112, 94, 54), smooth(0.15F, 0.55F, steep));
    }
    case lava: {
        const V crust = mix(rgb(14, 14, 13), rgb(48, 40, 34), clamp01(0.5F + fine + 0.5F * grain));
        const float vein = ridges(x * 0.9F + 0.4F * wide, z * 2.1F, 4, 141);
        glow = molten(x * 2.F, z * 2.F) * (0.42F * smooth(0.66F, 0.90F, vein + 0.18F * wide));
        return crust;
    }
    case rock: {
        const V wall = mix(mix(rgb(36, 42, 36), rgb(92, 94, 88), clamp01(0.5F + 1.1F * fbm(x * .9F, z * .9F + 1.5F * y, 5, 121))),
                           rgb(150, 144, 130), 0.5F * smooth(0.25F, 0.6F, fine));
        const V meadow = mix(grass(rgb(46, 82, 24), rgb(82, 126, 40)), rgb(206, 158, 78), smooth(0.8F, 0.4F, y));
        return mix(meadow, wall, smooth(0.14F, 0.32F, steep + 0.12F * fine));
    }
    case ice: {
        const V snow = mix(rgb(134, 146, 174), rgb(186, 194, 214), clamp01(0.55F + 0.9F * fine + 0.5F * wide));
        const V wall = mix(rgb(24, 32, 44), rgb(108, 120, 142), clamp01(0.45F + 1.1F * fbm(x * .9F, z * .9F + 1.5F * y, 5, 125)));
        return mix(snow, wall, smooth(0.20F, 0.42F, steep + 0.16F * fine));
    }
    case moon: return mix(rgb(82, 82, 82), rgb(132, 131, 129), clamp01(0.5F + 0.7F * wide + 0.35F * fine)) *
                      (1.F - 0.15F * clamp01(grain));
    default: return {};
    }
}

struct Point { float x, z; };

// A smooth closed-form road through its control points.
Point along(const std::vector<Point> &p, float t) {
    const int last = static_cast<int>(p.size()) - 1;
    const int i = std::clamp(static_cast<int>(std::floor(t)), 0, last - 1);
    const float u = std::clamp(t - static_cast<float>(i), 0.F, 1.F);
    const auto at = [&](int n) { return p[static_cast<std::size_t>(std::clamp(n, 0, last))]; };
    const auto a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
    const auto spline = [u](float w, float x, float y, float z) {
        return 0.5F * (2.F * x + u * (y - w + u * (2.F * w - 5.F * x + 4.F * y - z + u * (3.F * (x - y) + z - w))));
    };
    return {spline(a.x, b.x, c.x, d.x), spline(a.z, b.z, c.z, d.z)};
}

#include "landmarks.inc"

// Country around a stage: its middle and how far it reaches.
struct Region { Kind kind; float x, z, wide, deep; };

// Water, or lava, in a hollow; with a reach it also runs that far to the front
// and to the back as a river.
struct Bed { float x, z, wide, deep, front{}, back{}, turn{}; };
enum Shape { volcano, cliff, crater };
struct Hill { Shape shape; float x, z, radius, high; };

struct Scene {
    std::string name;
    float west{}, near{}, size{128.F}; // the square of ground
    std::vector<Point> road;        // control points
    std::vector<float> stops;       // positions on the road, in control points
    float road_half{0.9F};
    float water{-100.F};
    V eye{}, target{};
    float lens{1.6F};               // focal length for a half height of one
    // From the right, as in the original's stages.
    V sun{unit({0.74F, 0.58F, 0.18F})};
    V sunlight{1.22F, 1.15F, 1.00F}, skylight{0.32F, 0.36F, 0.45F};
    V zenith{}, horizon{}, cloud{}, haze{};
    float haze_depth{260.F};
    std::array<Point, 5> signs{};   // one above each stage, in 640x480 pixels
    bool space{};
    std::vector<Region> regions;
    std::vector<Point> way;         // the road again, roughly
    float elsewhere{};              // where in the endless noise the land lies
    std::vector<Landmark> marks;    // those on the road first
    std::vector<Bed> beds;
    std::vector<Hill> hills;
};

std::array<float, kinds> weights(const Scene &scene, float x, float z) {
    // Roll the borders so that no region ends in a straight line.
    const float wx = x + 9.F * fbm(x * 0.045F, z * 0.045F, 3, 501), wz = z + 9.F * fbm(x * 0.045F, z * 0.045F, 3, 505);
    std::array<float, kinds> w{};
    for (const auto &r : scene.regions) {
        const float d = std::pow((wx - r.x) / r.wide, 2.F) + std::pow((wz - r.z) / r.deep, 2.F);
        w[r.kind] += std::exp(-3.F * d) + 1e-5F / (0.01F + d * d);
    }
    float sum = 0.F;
    for (const auto v : w) sum += v;
    for (auto &v : w) v /= sum;
    return w;
}
float raw(const Scene &scene, float x, float z) {
    const auto w = weights(scene, x, z);
    // Every league has its own hills and rivers.
    const float u = x + scene.elsewhere;
    float h = 0.F;
    for (int k = 0; k < kinds; ++k)
        if (w[static_cast<std::size_t>(k)] > 0.002F)
            h += w[static_cast<std::size_t>(k)] * country(static_cast<Kind>(k), u, z);
    // Low ground around the stages and the road, open hills outside, and
    // mountains at the end of the view.
    float open = 1e9F;
    for (const auto &r : scene.regions) open = std::min(open, std::hypot((x - r.x) / r.wide, (z - r.z) / r.deep));
    for (const auto &p : scene.way) open = std::min(open, std::hypot(x - p.x, z - p.z) / 11.F);
    h = mix(1.4F + 0.22F * (h - 1.4F), h, smooth(0.75F, 1.5F, open + 0.2F * noise(u * 0.05F, z * 0.05F, 521)));
    const float far = smooth(80.F, 200.F, z + 18.F * noise(u * 0.017F, 0.5F, 523));
    const float range = scene.space ? 3.F + 16.F * ridges(u * 0.0118F, z * 0.0118F, 4, 525) : 4.F + 33.F * ridges(u * 0.0118F, z * 0.0118F, 5, 525);
    h += far * range * smooth(200.F, 165.F, std::abs(x)) * smooth(262.F, 235.F, z);
    for (const auto &hill : scene.hills) {
        const float d = std::hypot(x - hill.x, z - hill.z) / hill.radius;
        if (d > 1.6F) continue;
        const float rough = fbm(x * 0.22F, z * 0.22F, 5, 541);
        switch (hill.shape) {
        case volcano: {
            const float cone = std::pow(clamp01(1.F - d), 1.4F) * (1.F + 0.10F * rough), rim = std::pow(1.F - 0.17F, 1.4F);
            h += hill.high * (d < 0.17F ? rim - 0.12F * smooth(0.17F, 0.10F, d) : cone);
            break;
        }
        case cliff: {
            const float t = clamp01(1.25F - d + 0.55F * rough);
            h += hill.high * (0.45F * smooth(0.10F, 0.24F, t) + 0.55F * smooth(0.52F, 0.64F, t));
            break;
        }
        case crater:
            h += hill.high * (0.40F * std::exp(-16.F * (d - 1.F) * (d - 1.F)) * (1.F + 0.6F * rough) - smooth(1.F, 0.45F, d));
            break;
        }
    }
    if (scene.space) return h;
    // Rivers follow the line where a slow noise is zero; lakes fill its basins.
    float wet = 0.F;
    for (int k = 0; k < kinds; ++k) wet += w[static_cast<std::size_t>(k)] * rivers[static_cast<std::size_t>(k)];
    const float course = std::abs(fbm(u * 0.020F + 4.F, z * 0.020F, 3, 531)), basin = fbm(u * 0.026F, z * 0.026F, 3, 535);
    float bed = std::max(smooth(0.075F, 0.03F, course), smooth(0.42F, 0.60F, basin)) * wet * (1.F - far);
    // None of them near the sights, which have their own.
    bed *= smooth(0.55F, 1.1F, open);
    for (const auto &lake : scene.beds) {
        const V p = turned({x - lake.x, 0, z - lake.z}, lake.turn);
        const float shore = 0.35F * fbm(x * 0.12F, z * 0.12F, 4, 545);
        bed = std::max(bed, smooth(1.15F, 0.75F, std::hypot(p.x / lake.wide, p.z / lake.deep) + shore));
        if (lake.front + lake.back <= 0.F) continue;
        // Straight below the bridge, winding from there on.
        const float free = smooth(2.F, 16.F, std::abs(p.z));
        const float bend = p.x + free * (9.F * noise(0.055F * p.z + lake.x, 0.5F, 547) + 3.F * shore), wide = lake.wide * (1.F - 0.38F * free);
        const float run = smooth(1.F, 0.8F, p.z < 0.F ? -p.z / lake.front : p.z / lake.back);
        bed = std::max(bed, run * smooth(1.F, 0.45F, std::abs(bend) / wide));
    }
    return mix(h, -2.2F, smooth(0.25F, 0.75F, bed));
}

// Where a place is in the measure of a landmark on the road: x along the road,
// z beside it, and as y how far the landmark decides about the road there.
V on_road(const Landmark &mark, Point p) {
    if (!carried(mark.what)) return {};
    const V at = turned({p.x - mark.x, 0, p.z - mark.z}, mark.turn);
    const float half = extent(mark.what).along * mark.size;
    return {at.x, smooth(half + 15.F, half, std::abs(at.x)) * smooth(12.F, 6.F, std::abs(at.z)), at.z};
}

// The circuit over the ground, densely sampled, on an even gradient. The last
// point is the first one again.
constexpr int road_steps = 6000;
std::vector<V> road_line(const Scene &scene) {
    const int reach = 160;
    std::vector<V> line;
    for (int n = 0; n < road_steps; ++n) {
        auto p = along(scene.road, mix(scene.stops.front(), scene.stops.back(), static_cast<float>(n) / road_steps));
        // Straight where it crosses a bridge or runs through the ribs.
        for (const auto &mark : scene.marks)
            if (const V at = on_road(mark, p); at.y > 0.F) {
                const V back = turned({at.x, 0, at.z * (1.F - at.y)}, -mark.turn);
                p = {mark.x + back.x, mark.z + back.z};
            }
        line.push_back({p.x, std::max(raw(scene, p.x, p.z), scene.water + 0.7F), p.z});
    }
    const auto around = [](int n) { return static_cast<std::size_t>((n + road_steps) % road_steps); };
    for (int pass = 0; pass < 4; ++pass) {
        const auto before = line;
        double sum = 0.;
        for (int n = -reach; n < reach; ++n) sum += static_cast<double>(before[around(n)].y);
        for (int n = 0; n < road_steps; ++n) {
            sum += static_cast<double>(before[around(n + reach)].y);
            line[around(n)].y = static_cast<float>(sum / (2 * reach + 1));
            sum -= static_cast<double>(before[around(n - reach)].y);
        }
    }
    for (const auto &mark : scene.marks) {
        if (!carried(mark.what)) continue;
        float level = 0.F, near = 1e9F;
        for (const auto &p : line)
            if (const float d = std::hypot(p.x - mark.x, p.z - mark.z); d < near) near = d, level = p.y;
        level = std::max(level, scene.water + clearance(mark.what) * mark.size);
        for (auto &p : line) p.y = mix(p.y, level, std::max(0.F, on_road(mark, {p.x, p.z}).y));
    }
    line.push_back(line.front());
    return line;
}

struct Land {
    static inline int cells = 5120; // on each side; drafts have fewer
    const Scene &scene;
    std::vector<Landmark> marks; // standing on the ground
    float cell;
    std::vector<float> height, road_distance, road_length, blurred;
    std::vector<float> sight; // how high the land may be without hiding the road
    std::vector<std::uint8_t> tree;
    std::vector<V> line; // the road, densely sampled
    std::vector<float> line_length;
    float top{};
    // Highest point of every block of 32 and of 8 cells, to cross open air.
    std::array<std::vector<float>, 2> peaks;
    static constexpr std::array<int, 2> block{32, 8};

    explicit Land(const Scene &s) : scene(s), marks(s.marks), cell(s.size / static_cast<float>(cells)) {
        const auto count = static_cast<std::size_t>(cells) * static_cast<std::size_t>(cells);
        height.resize(count);
        road_distance.assign(count, 1e6F);
        road_length.assign(count, 0.F);
        tree.assign(count, 0);
        rows([&](int j) {
            for (int i = 0; i < cells; ++i) height[index(i, j)] = raw(scene, x_of(i), z_of(j));
        });
        lay_road();
        settle();
        keep_sight();
        plant();
        for (const auto h : height) top = std::max(top, h);
        for (std::size_t level = 0; level < block.size(); ++level) {
            const int side = cells / block[level];
            peaks[level].assign(static_cast<std::size_t>(side) * static_cast<std::size_t>(side), -1e6F);
            // One cell more on each side, because samples are interpolated.
            for (int j = 0; j < cells; ++j)
                for (int i = 0; i < cells; ++i)
                    for (const int b : {(j - 1) / block[level], std::min(side - 1, (j + 1) / block[level])})
                        for (const int a : {(i - 1) / block[level], std::min(side - 1, (i + 1) / block[level])}) {
                            auto &peak = peaks[level][static_cast<std::size_t>(b * side + a)];
                            peak = std::max({peak, height[index(i, j)], scene.water});
                        }
        }
        blur();
    }
    static std::size_t index(int i, int j) {
        return static_cast<std::size_t>(j) * static_cast<std::size_t>(cells) + static_cast<std::size_t>(i);
    }
    float x_of(int i) const { return scene.west + (static_cast<float>(i) + 0.5F) * cell; }
    float z_of(int j) const { return scene.near + (static_cast<float>(j) + 0.5F) * cell; }
    int column(float x) const { return static_cast<int>((x - scene.west) / cell); }
    int row(float z) const { return static_cast<int>((z - scene.near) / cell); }
    static void rows(const std::function<void(int)> &work, int count = Land::cells) {
        std::atomic<int> next{0};
        std::vector<std::thread> pool;
        for (unsigned n = 0; n < std::max(1U, std::thread::hardware_concurrency()); ++n)
            pool.emplace_back([&] { for (int j; (j = next++) < count;) work(j); });
        for (auto &thread : pool) thread.join();
    }
    float sample(const std::vector<float> &field, float x, float z) const {
        const float u = std::clamp((x - scene.west) / cell - 0.5F, 0.F, static_cast<float>(cells) - 1.01F);
        const float v = std::clamp((z - scene.near) / cell - 0.5F, 0.F, static_cast<float>(cells) - 1.01F);
        const int i = static_cast<int>(u), j = static_cast<int>(v);
        const float a = u - static_cast<float>(i), b = v - static_cast<float>(j);
        return mix(mix(field[index(i, j)], field[index(i + 1, j)], a),
                   mix(field[index(i, j + 1)], field[index(i + 1, j + 1)], a), b);
    }

    void lay_road() {
        line = road_line(scene);
        for (std::size_t n = 0; n < line.size(); ++n)
            line_length.push_back(n == 0 ? 0.F : line_length.back() + std::hypot(line[n].x - line[n - 1].x, line[n].z - line[n - 1].z));
        const float bank = scene.road_half * 5.F;
        std::vector<float> level(height.size(), 0.F);
        for (std::size_t n = 0; n < line.size(); ++n) {
            const auto &p = line[n];
            // A bridge has a deck of its own.
            if (std::ranges::any_of(marks, [&](const Landmark &mark) {
                    return bridges(mark.what) && on_road(mark, {p.x, p.z}).y >= 1.F;
                }))
                continue;
            const int r = static_cast<int>(bank / cell) + 1;
            const int ci = column(p.x), cj = row(p.z);
            // Neighbouring samples overlap widely, so every third is enough far out.
            for (int j = std::max(0, cj - r); j <= std::min(cells - 1, cj + r); ++j)
                for (int i = std::max(0, ci - r); i <= std::min(cells - 1, ci + r); ++i) {
                    const float d = std::hypot(x_of(i) - p.x, z_of(j) - p.z);
                    const auto at = index(i, j);
                    if (d < road_distance[at]) {
                        road_distance[at] = d;
                        road_length[at] = line_length[n];
                        level[at] = p.y;
                    }
                }
        }
        for (std::size_t at = 0; at < height.size(); ++at) {
            const float d = road_distance[at];
            if (d < bank)
                height[at] = mix(level[at], height[at], smooth(scene.road_half * 1.5F, bank, d));
        }
    }

    // No hill covers a bridge.
    void clear_deck(const Landmark &mark) {
        const float half = extent(mark.what).along * mark.size, side = 2.2F * mark.size;
        const int r = static_cast<int>((half + 2.F) / cell), ci = column(mark.x), cj = row(mark.z);
        for (int j = std::max(0, cj - r); j <= std::min(cells - 1, cj + r); ++j)
            for (int i = std::max(0, ci - r); i <= std::min(cells - 1, ci + r); ++i) {
                const V p = turned({x_of(i) - mark.x, 0, z_of(j) - mark.z}, mark.turn);
                if (std::abs(p.x) > half + 0.5F) continue;
                auto &h = height[index(i, j)];
                h = std::min(h, mark.y - 0.22F + 0.7F * std::max(0.F, std::abs(p.z) - side));
            }
    }

    // Level ground for every landmark.
    void settle() {
        for (auto &mark : marks) {
            const auto around = extent(mark.what);
            if (carried(mark.what)) {
                float near = 1e9F;
                for (const auto &p : line)
                    if (const float d = std::hypot(p.x - mark.x, p.z - mark.z); d < near) near = d, mark.y = p.y;
                if (bridges(mark.what)) clear_deck(mark);
                continue;
            }
            if (around.along <= 0.F) { // afloat
                mark.y = scene.water;
                continue;
            }
            mark.y = std::max(sample(height, mark.x, mark.z), scene.water + 0.8F);
            const float reach = (std::max(around.along, around.across) + 5.F) * mark.size;
            const int r = static_cast<int>(reach / cell) + 1, ci = column(mark.x), cj = row(mark.z);
            for (int j = std::max(0, cj - r); j <= std::min(cells - 1, cj + r); ++j)
                for (int i = std::max(0, ci - r); i <= std::min(cells - 1, ci + r); ++i) {
                    const V p = turned({x_of(i) - mark.x, 0, z_of(j) - mark.z}, mark.turn) * (1.F / mark.size);
                    const float out = std::hypot(std::max(0.F, std::abs(p.x) - around.along), std::max(0.F, std::abs(p.z) - around.across));
                    auto &h = height[index(i, j)];
                    // The road keeps its banks.
                    const float free = smooth(scene.road_half * 1.9F, scene.road_half * 5.F, road_distance[index(i, j)]);
                    h = mix(h, mark.y, free * smooth(4.5F, 0.3F, out));
                }
        }
    }
    bool occupied(float x, float z) const {
        return std::ranges::any_of(marks, [&](const Landmark &mark) {
            const auto around = extent(mark.what);
            const V p = turned({x - mark.x, 0, z - mark.z}, mark.turn) * (1.F / mark.size);
            return std::abs(p.x) < around.along + 1.2F && std::abs(p.z) < around.across + 1.2F;
        });
    }

    // The road is what a league is about: no hill stands between it and the
    // viewer. plant() keeps the trees out of the way in the same manner.
    void keep_sight() {
        sight.assign(height.size(), 1e6F);
        for (std::size_t n = 0; n < line.size(); n += 3)
            for (const float beside : {-road_edge, -0.5F * road_edge, 0.F, 0.5F * road_edge, road_edge}) {
                const V p = across_road(n, beside);
                const V way = scene.eye - p;
                const float far = std::hypot(way.x, way.z), climb = way.y / far;
                for (float t = 0.F; t * climb < 40.F && t < far; t += 0.7F * cell) {
                    const int i = column(p.x + way.x * t / far), j = row(p.z + way.z * t / far);
                    if (i < 0 || j < 0 || i >= cells || j >= cells) break;
                    auto &limit = sight[index(i, j)];
                    limit = std::min(limit, p.y + climb * t);
                }
            }
        for (int j = 0; j < cells; ++j)
            for (int i = 0; i < cells; ++i) {
                const auto at = index(i, j);
                if (sight[at] > 1e5F || road_distance[at] < scene.road_half * 1.9F) continue;
                // Below the limit by an uneven amount, or the edge of the road
                // would show as a cut through the hill.
                const float below = 0.35F + 0.5F * std::abs(fbm(x_of(i) * 0.5F, z_of(j) * 0.5F, 4, 551));
                height[at] = std::min(height[at], sight[at] - below * smooth(scene.road_half * 1.9F, scene.road_half * 3.5F, road_distance[at]));
            }
    }
    static constexpr float road_edge = 1.35F; // with its kerbs, in halves of the road
    // A place on the road: `beside` its middle, in halves of the road.
    V across_road(std::size_t n, float beside) const {
        const V a = line[n == 0 ? line.size() - 2 : n - 1], b = line[n + 1 < line.size() ? n + 1 : 1];
        const V along = unit(V{b.x - a.x, 0, b.z - a.z});
        return line[n] + V{-along.z, 0, along.x} * (beside * scene.road_half);
    }

    // Bushy trees in groups, and cacti standing alone in the sand.
    void plant() {
        const float spacing = 0.95F;
        const int grid = static_cast<int>(scene.size / spacing);
        const auto ground = height;
        for (int gz = 0; gz < grid; ++gz)
            for (int gx = 0; gx < grid; ++gx) {
                const float x = scene.west + (static_cast<float>(gx) + random(gx, gz, 201)) * spacing;
                const float z = scene.near + (static_cast<float>(gz) + random(gx, gz, 202)) * spacing;
                const int i = column(x), j = row(z);
                if (i < 16 || j < 16 || i >= cells - 16 || j >= cells - 16) continue;
                const float h = ground[index(i, j)];
                if (h < scene.water + 0.5F || road_distance[index(i, j)] < scene.road_half * 1.9F + 0.6F) continue;
                const float steep = std::hypot(ground[index(i + 6, j)] - ground[index(i - 6, j)],
                                               ground[index(i, j + 6)] - ground[index(i, j - 6)]) / (12.F * cell);
                if (steep > 0.75F || h > 14.F || occupied(x, z)) continue;
                const auto w = weights(scene, x, z);
                const float group = smooth(0.0F, 0.32F, fbm(x * 0.085F, z * 0.085F, 3, 205));
                const float leafy = (w[green] * 0.80F + w[rock] * 0.95F) * group, cacti = w[desert] * 0.020F;
                if (random(gx, gz, 203) > leafy + cacti) continue;
                const bool cactus = random(gx, gz, 204) * (leafy + cacti) < cacti;
                const float r = (cactus ? 0.24F : 0.74F) * (0.75F + 0.6F * random(gx, gz, 206));
                const float tall = r * (cactus ? 7.F : 1.9F);
                if (h + tall + r > sight[index(i, j)]) continue;
                const int reach = static_cast<int>(r / cell) + 1;
                for (int b = -reach; b <= reach; ++b)
                    for (int a = -reach; a <= reach; ++a) {
                        if (i + a < 0 || j + b < 0 || i + a >= cells || j + b >= cells) continue;
                        const float lump = 0.20F * noise(static_cast<float>(i + a) * cell * 4.F, static_cast<float>(j + b) * cell * 4.F, 207);
                        const float d = std::hypot(static_cast<float>(a), static_cast<float>(b)) * cell / r + lump;
                        if (d >= 1.F) continue;
                        const float up = h + tall * (cactus ? 1.F : 0.25F + 0.75F * std::sqrt(1.F - d * d));
                        const auto at = index(i + a, j + b);
                        if (up > height[at]) {
                            height[at] = up;
                            tree[at] = static_cast<std::uint8_t>((cactus ? 128 : 1) + static_cast<int>(random(gx, gz, 208) * 100.F));
                        }
                    }
            }
    }

    // Hollows lie darker than crests.
    void blur() {
        blurred = height;
        std::vector<float> pass(height.size());
        const int reach = 14;
        for (int turn = 0; turn < 2; ++turn) {
            rows([&](int j) {
                float sum = 0.F;
                for (int i = -reach; i <= reach; ++i) sum += blurred[index(std::clamp(i, 0, cells - 1), j)];
                for (int i = 0; i < cells; ++i) {
                    pass[index(i, j)] = sum / (2 * reach + 1);
                    sum += blurred[index(std::min(cells - 1, i + reach + 1), j)] - blurred[index(std::max(0, i - reach), j)];
                }
            });
            rows([&](int i) {
                float sum = 0.F;
                for (int j = -reach; j <= reach; ++j) sum += pass[index(i, std::clamp(j, 0, cells - 1))];
                for (int j = 0; j < cells; ++j) {
                    blurred[index(i, j)] = sum / (2 * reach + 1);
                    sum += pass[index(i, std::min(cells - 1, j + reach + 1))] - pass[index(i, std::max(0, j - reach))];
                }
            });
        }
    }
};

#include "globe.inc"

struct Camera {
    V eye, forward, right, up;
    float lens;
    explicit Camera(const Scene &s) : eye(s.eye), forward(unit(s.target - s.eye)), lens(s.lens) {
        right = unit(cross({0, 1, 0}, forward));
        up = cross(forward, right);
    }
    // u: -4/3..4/3 to the right, v: -1..1 upwards.
    V ray(float u, float v) const { return unit(forward * lens + right * u + up * v); }
    // The place on level ground that shows at a point of the 640x480 picture.
    Point ground(float x, float y, float height = 1.F) const {
        const V d = ray((x - 320.F) / 240.F, (240.F - y) / 240.F);
        const float t = (height - eye.y) / d.y;
        return {eye.x + d.x * t, eye.z + d.z * t};
    }
    std::array<float, 2> project(V p) const { // in 640x480 pixels
        const V d = p - eye;
        const float depth = dot(d, forward);
        return {320.F + 240.F * lens * dot(d, right) / depth, 240.F - 240.F * lens * dot(d, up) / depth};
    }
};

V sky(const Scene &s, V dir) {
    if (s.space) {
        const Camera camera(s);
        const float depth = dot(dir, camera.forward);
        const float x = 320.F + 240.F * s.lens * dot(dir, camera.right) / depth, y = 240.F - 240.F * s.lens * dot(dir, camera.up) / depth;
        return ball(lunar_earth, x, y, stars(x, y), 0.6F, [](float u, float v) { return earth(lunar_view, u, v); });
    }
    const float up = std::max(dir.y, 0.F);
    V c = mix(s.horizon, s.zenith, std::pow(clamp01(up * 2.4F), 0.7F));
    // Streaky high clouds on a flat layer, stretched as in the original's skies.
    const float reach = 1.F / (up + 0.09F);
    const float cx = dir.x * reach, cz = dir.z * reach;
    const float body = fbm(cx * 0.55F + 2.F, cz * 1.5F, 6, 311, 0.56F) + 0.45F * fbm(cx * 0.2F, cz * 0.45F, 3, 317);
    return mix(c, s.cloud, 0.94F * smooth(-0.12F, 0.50F, body) * smooth(0.02F, 0.08F, up));
}

struct Hit { float t; bool water; };

Hit march(const Land &land, V from, V dir, float limit, float first = 0.05F) {
    const auto &s = land.scene;
    float t = first;
    if (dir.y < 0.F && from.y > land.top) t = std::max(t, (land.top - from.y) / dir.y);
    float before = t;
    for (int n = 0; n < 900 && t < limit; ++n) {
        const V p = from + dir * t;
        if (p.y > land.top + 0.1F && dir.y >= 0.F) return {-1.F, false};
        const float x = p.x - s.west, z = p.z - s.near;
        if (x < 0.F || z > s.size || x > s.size || (z < 0.F && dir.z <= 0.F)) return {-1.F, false};
        if (z >= 0.F) {
            bool open = false;
            for (std::size_t level = 0; level < Land::block.size() && !open; ++level) {
                const int side = Land::cells / Land::block[level];
                const float wide = land.cell * static_cast<float>(Land::block[level]);
                const int i = std::min(side - 1, static_cast<int>(x / wide)), j = std::min(side - 1, static_cast<int>(z / wide));
                const float peak = land.peaks[level][static_cast<std::size_t>(j * side + i)];
                if (p.y <= peak) continue;
                float leave = 1e9F;
                if (dir.x > 1e-6F) leave = std::min(leave, (static_cast<float>(i + 1) * wide - x) / dir.x);
                if (dir.x < -1e-6F) leave = std::min(leave, (static_cast<float>(i) * wide - x) / dir.x);
                if (dir.z > 1e-6F) leave = std::min(leave, (static_cast<float>(j + 1) * wide - z) / dir.z);
                if (dir.z < -1e-6F) leave = std::min(leave, (static_cast<float>(j) * wide - z) / dir.z);
                if (dir.y < 0.F) leave = std::min(leave, (peak - p.y) / dir.y);
                before = t;
                t += leave + 1e-3F;
                open = true;
            }
            if (open) continue;
            const float ground = land.sample(land.height, p.x, p.z);
            if (p.y < std::max(ground, s.water)) {
                float a = before, b = t;
                for (int k = 0; k < 10; ++k) {
                    const float m = 0.5F * (a + b);
                    const V q = from + dir * m;
                    (q.y < std::max(land.sample(land.height, q.x, q.z), s.water) ? b : a) = m;
                }
                const V q = from + dir * b;
                return {b, land.sample(land.height, q.x, q.z) < s.water};
            }
            before = t;
            t += std::max(0.012F + 0.0009F * t, 0.22F * (p.y - std::max(ground, s.water)));
        } else {
            before = t;
            t += 0.3F;
        }
    }
    return {-1.F, false};
}

// The nearest landmark on a ray.
struct Struck { float t; const Landmark *mark; };
Struck strike(const Land &land, V from, V dir, float limit) {
    Struck first{limit, nullptr};
    for (const auto &mark : land.marks)
        if (const float t = strike(mark, from, dir, first.t); t >= 0.F && t < first.t) first = {t, &mark};
    return first;
}
bool in_sun(const Land &land, V p) {
    return march(land, p + V{0, 0.03F, 0}, land.scene.sun, 60.F, 0.04F).t < 0.F && strike(land, p, land.scene.sun, 60.F).mark == nullptr;
}

V shade(const Landmark &mark, const Land &land, V p) {
    const auto &s = land.scene;
    V n;
    const V colour = surface(mark, p, n);
    const float facing = std::max(0.F, dot(n, s.sun));
    const float lit = facing > 0.F && in_sun(land, p + n * 0.06F) ? facing : 0.F;
    const V away = turned(p + n * (0.8F * mark.size) - V{mark.x, mark.y, mark.z}, mark.turn) * (1.F / mark.size);
    const float open = (0.62F + 0.38F * n.y) * (0.45F + 0.55F * clamp01(solid(mark.what, away).d / 0.8F));
    // The side towards the viewer faces away from the sun, so the ground's
    // own light matters more than on the land.
    const V bounce = s.space ? V{0.10F, 0.10F, 0.10F} : V{0.34F, 0.31F, 0.26F};
    return colour * (s.sunlight * lit + (s.skylight + bounce) * open);
}

V shade(const Land &land, V p, float distance) {
    const auto &s = land.scene;
    const float e = std::max(land.cell * 1.2F, distance * 0.0009F);
    V n = unit({land.sample(land.height, p.x - e, p.z) - land.sample(land.height, p.x + e, p.z), 2.F * e,
                land.sample(land.height, p.x, p.z - e) - land.sample(land.height, p.x, p.z + e)});
    const int i = std::clamp(land.column(p.x), 0, Land::cells - 1);
    const int j = std::clamp(land.row(p.z), 0, Land::cells - 1);
    const auto at = Land::index(i, j);
    const float steep = 1.F - n.y;
    V colour{}, glow{};
    const auto kind = land.tree[at];
    const float d = land.road_distance[at], half = s.road_half;
    if (kind != 0) {
        const float pick = static_cast<float>(kind & 127) / 100.F;
        const float leaf = fbm(p.x * 14.F, p.z * 14.F, 3, 401);
        // A few of the original's trees have turned brown.
        colour = kind >= 128 ? rgb(34, 74, 28)
                             : mix(pick > 0.86F ? rgb(116, 92, 28) : mix(rgb(44, 74, 24), rgb(66, 98, 32), pick),
                                   rgb(22, 40, 14), clamp01(0.45F - 0.9F * leaf));
        n = unit(n + V{leaf * 0.7F, 0.25F, fbm(p.x * 14.F, p.z * 14.F, 3, 405) * 0.7F});
    } else if (d < half * 1.22F) {
        const float length = land.road_length[at];
        const float worn = fbm(p.x * 6.F, p.z * 6.F, 3, 411);
        colour = mix(rgb(74, 75, 80), rgb(98, 99, 104), clamp01(0.5F + worn));
        if (d > half) {
            const bool red = static_cast<int>(std::floor(length / (half * 0.85F))) % 2 == 0;
            colour = red ? rgb(206, 26, 18) : rgb(236, 236, 232);
        } else if (d > half * 0.86F && d < half * 0.94F) {
            colour = rgb(226, 226, 222);
        } else if (d < half * 0.055F && std::fmod(length, half * 2.4F) < half * 1.2F) {
            colour = rgb(214, 214, 208);
        }
        n = {0.F, 1.F, 0.F};
    } else {
        const auto w = weights(s, p.x, p.z);
        // Borders between two kinds of country are frayed, not blended.
        const float fray = 0.55F * fbm(p.x * 0.7F, p.z * 0.7F, 4, 421);
        std::array<float, kinds> hard{};
        float sum = 0.F;
        for (std::size_t k = 0; k < hard.size(); ++k) {
            const float side = (k & 1U) != 0U ? fray : -fray;
            hard[k] = w[k] <= 0.002F ? 0.F : std::pow(std::max(0.F, w[k] * (1.F + side)), 5.F);
            sum += hard[k];
        }
        for (std::size_t k = 0; k < hard.size(); ++k)
            if (hard[k] > 0.004F * sum) {
                V light{};
                colour = colour + soil(static_cast<Kind>(k), p.x, p.y, p.z, steep, light) * (hard[k] / sum);
                glow = glow + light * (hard[k] / sum);
            }
        // Gravel beside the track.
        if (!s.space) {
            const V gravel = mix(rgb(150, 130, 98), rgb(112, 96, 72), clamp01(0.5F + fbm(p.x * 6.F, p.z * 6.F, 3, 431)));
            colour = mix(gravel, colour, smooth(half * 1.25F, half * 1.7F, d + 0.25F * fbm(p.x * 2.F, p.z * 2.F, 3, 433)));
            // Wet shore.
            colour = mix(colour * 0.45F, colour, smooth(0.F, 0.35F, p.y - s.water));
            glow = glow * smooth(half * 1.5F, half * 2.F, d);
        }
        for (const auto &hill : s.hills)
            if (hill.shape == volcano) {
                // The crater, and a stream that runs down to the front. It has
                // cooled on the slope: its rounded end never reaches the road.
                const float x = p.x - hill.x, z = p.z - hill.z, out = std::hypot(x, z) / hill.radius;
                const float side = std::abs(x + 0.09F * hill.radius * std::sin(9.F * out) + 0.4F * fbm(p.x, p.z, 3, 471)) / hill.radius;
                const float end = std::clamp((0.54F + 0.05F * noise(p.x * 1.3F, 0.5F, 477) - out) / 0.24F, 0.F, 1.F);
                const float wide = (0.045F + 0.030F * smooth(0.28F, 0.44F, out)) * std::sqrt(1.F - (1.F - end) * (1.F - end));
                const float hot = std::max(smooth(0.17F, 0.14F, out), z < 0.F ? smooth(wide, 0.6F * wide - 1e-4F, side) : 0.F);
                glow = mix(glow, molten(p.x * 1.5F, p.z * 1.5F), hot);
                // Ash on its sides.
                const V ash = mix(rgb(70, 56, 50), rgb(134, 112, 98), clamp01(0.5F + 0.9F * fbm(p.x * 1.2F, p.z * 1.2F, 4, 473)));
                colour = mix(colour, ash, 0.9F * smooth(0.95F, 0.6F, out)) * (1.F - hot);
                glow = out < 0.9F && hot <= 0.F ? glow * smooth(0.6F, 0.9F, out) : glow;
            }
        const float bump = s.space ? 0.22F : 0.55F;
        n = unit(n + V{bump * fbm(p.x * 5.F, p.z * 5.F, 3, 441), 0.F, bump * fbm(p.x * 5.F, p.z * 5.F, 3, 445)});
    }
    const float facing = std::max(0.F, dot(n, s.sun));
    float lit = 0.F;
    if (facing > 0.F && in_sun(land, p)) lit = facing;
    const float hollow = std::clamp(1.F + 0.55F * (p.y - land.sample(land.blurred, p.x, p.z)), 0.45F, 1.25F);
    const float open = 0.55F + 0.45F * n.y;
    return colour * (s.sunlight * lit + s.skylight * (open * hollow)) + glow;
}

V trace(const Land &land, V from, V dir, int depth = 0) {
    const auto &s = land.scene;
    auto hit = march(land, from, dir, 400.F);
    const auto struck = strike(land, from, dir, hit.t < 0.F ? 400.F : hit.t);
    if (struck.mark) hit = {struck.t, false};
    // Past the end of the land lies mist.
    if (hit.t < 0.F) return dir.y < 0.F && !s.space ? mix(s.haze, s.horizon, smooth(-0.16F, 0.F, dir.y)) : sky(s, dir);
    const V p = from + dir * hit.t;
    V c;
    if (hit.water) {
        const auto w = weights(s, p.x, p.z);
        if (w[lava] > 0.5F + 0.25F * fbm(p.x * 0.7F, p.z * 0.7F, 3, 461)) {
            c = molten(p.x, p.z);
        } else {
            const float calm = 0.05F;
            const V n = unit({calm * fbm(p.x * 1.1F, p.z * 2.6F, 4, 451), 1.F, calm * fbm(p.x * 1.1F, p.z * 2.6F, 4, 455)});
            const V back = dir - n * (2.F * dot(dir, n));
            const float bounce = 0.10F + 0.65F * std::pow(1.F - clamp01(-dot(dir, n)), 3.F);
            const float deep = clamp01((s.water - land.sample(land.height, p.x, p.z)) * 0.8F);
            const V body = mix(mix(rgb(70, 104, 150), rgb(40, 62, 116), deep), rgb(34, 50, 98), w[ice]) *
                           (1.F + 0.5F * fbm(p.x * 0.8F, p.z * 1.9F, 4, 457));
            c = mix(body, depth == 0 ? trace(land, p + V{0, 0.02F, 0}, unit({back.x, std::abs(back.y), back.z}), 1) : s.horizon, bounce);
        }
    } else {
        c = struck.mark ? shade(*struck.mark, land, p) : shade(land, p, hit.t);
    }
    if (s.space) return c;
    const float far = 1.F - std::exp(-std::pow(hit.t / s.haze_depth, 2.2F));
    return mix(c, s.haze, clamp01(far));
}

#include "scenes.inc"

std::uint8_t display(float v, float grain) {
    // A little contrast, as in the original's rendered backgrounds.
    v = std::pow(clamp01(v), 1.F / 2.2F);
    v = clamp01(v + 0.10F * (v - 0.5F) * 4.F * v * (1.F - v) + grain);
    return static_cast<std::uint8_t>(v * 255.F + 0.5F);
}

// `colour` gives the light at a point of the 640x480 picture.
template <typename Colour> void render(const Colour &colour, const char *path, int width, int height, int samples) {
    std::vector<std::uint8_t> out(static_cast<std::size_t>(width * height) * 3U);
    Land::rows([&](int y) {
        for (int x = 0; x < width; ++x) {
            V sum{};
            for (int b = 0; b < samples; ++b)
                for (int a = 0; a < samples; ++a) {
                    const float px = (static_cast<float>(x) + (static_cast<float>(a) + 0.5F) / static_cast<float>(samples)) / static_cast<float>(width);
                    const float py = (static_cast<float>(y) + (static_cast<float>(b) + 0.5F) / static_cast<float>(samples)) / static_cast<float>(height);
                    const V c = colour(640.F * px, 480.F * py);
                    sum = sum + V{clamp01(c.x), clamp01(c.y), clamp01(c.z)};
                }
            const float k = 1.F / static_cast<float>(samples * samples);
            const auto at = static_cast<std::size_t>(y * width + x) * 3U;
            // Fine grain hides the steps that 16-bit colour makes in the sky.
            const float grain = 0.022F * (random(x, y, 601) - 0.5F);
            out[at] = display(sum.x * k, grain);
            out[at + 1] = display(sum.y * k, grain);
            out[at + 2] = display(sum.z * k, grain);
        }
    }, height);
    std::FILE *file = std::fopen(path, "wb");
    if (!file) std::exit(1);
    std::fprintf(file, "P6\n%d %d\n255\n", width, height);
    std::fwrite(out.data(), 1, out.size(), file);
    std::fclose(file);
}

int picture(const std::string &name, const char *path, int width, int height, int samples) {
    if (name == "map") return render(globes, path, width, height, samples), 0;
    for (const auto &scene : scenes()) {
        if (scene.name != name) continue;
        const Land land(scene);
        const Camera camera(scene);
        render([&](float x, float y) { return trace(land, camera.eye, camera.ray((x - 320.F) / 240.F, (240.F - y) / 240.F)); },
               path, width, height, samples);
        return 0;
    }
    return 2;
}

// Looks at every place of the roads as the viewer does. Only a bridge and the
// ribs that the road runs through may be in the way, and no building or ship
// may throw its shadow on the road. Prints what does, and returns 1 then.
int check(const std::string &only) {
    static constexpr std::array<const char *, 17> names{"suspension bridge", "arch bridge", "viaduct", "brick bridge", "ribs", "water tower",
                                                        "shed", "lighthouse", "palms", "mission", "stone tower", "ruin", "cabin", "boat",
                                                        "ship", "dome", "dish"};
    bool clean = true;
    for (const auto &scene : scenes()) {
        if (!only.empty() && scene.name != only) continue;
        const Land land(scene);
        const Camera camera(scene);
        std::array<std::array<int, names.size() + 1>, 2> found{};
        std::array<std::array<std::array<float, 2>, names.size() + 1>, 2> where{};
        std::atomic<int> looked{0};
        std::mutex guard;
        const int step = 4;
        Land::rows([&](int row) {
            const auto n = static_cast<std::size_t>(row * step);
            for (const float beside : {-1.2F, -0.6F, 0.F, 0.6F, 1.2F}) {
                V p = land.across_road(n, beside);
                bool deck = false;
                for (const auto &mark : land.marks)
                    if (bridges(mark.what) && on_road(mark, {p.x, p.z}).y >= 1.F) deck = true, p.y = mark.y + 0.25F * mark.size;
                if (!deck) p.y = std::max(p.y, land.sample(land.height, p.x, p.z));
                p.y += 0.05F;
                const V way = p - camera.eye;
                const float far = std::sqrt(dot(way, way));
                const auto note = [&](std::size_t kind, std::size_t what) {
                    const std::lock_guard lock(guard);
                    if (found[kind][what]++ == 0) where[kind][what] = camera.project(p);
                };
                ++looked;
                const auto hides = [](const Landmark &mark) { return !carried(mark.what); };
                const float ground = march(land, camera.eye, unit(way), far - 0.12F).t;
                if (ground >= 0.F && ground < far - 0.12F && !deck) note(0, names.size());
                for (const auto &mark : land.marks) {
                    if (!hides(mark)) continue;
                    if (strike(mark, camera.eye, unit(way), far) >= 0.F) note(0, static_cast<std::size_t>(mark.what));
                    if (strike(mark, p, scene.sun, 60.F) >= 0.F) note(1, static_cast<std::size_t>(mark.what));
                }
            }
        }, road_steps / step);
        std::printf("%s: %d places on the road\n", scene.name.c_str(), looked.load());
        for (std::size_t kind = 0; kind < found.size(); ++kind)
            for (std::size_t what = 0; what < found[kind].size(); ++what)
                if (found[kind][what] > 0) {
                    clean = false;
                    std::printf("  %d %s by %s, first at %.0f,%.0f\n", found[kind][what], kind == 0 ? "hidden" : "in the shadow",
                                what < names.size() ? names[what] : "the land", static_cast<double>(where[kind][what][0]),
                                static_cast<double>(where[kind][what][1]));
                }
    }
    return clean ? 0 : 1;
}

// places.json of the asset package, in 640x480 pixels.
void places() {
    const auto pair = [](float x, float y) {
        std::printf("[%.1f, %.1f]", static_cast<double>(x), static_cast<double>(y));
    };
    std::printf("{\n \"route\": [");
    const auto route = globe_route();
    for (std::size_t n = 0; n < route.size(); ++n) {
        std::printf(n == 0 ? "\n  " : n % 5 == 0 ? ",\n  " : ", ");
        pair(route[n][0], route[n][1]);
    }
    std::printf("\n ],\n \"stages\": [");
    bool first = true;
    for (const auto &scene : scenes()) {
        std::printf("%s\n  [", std::exchange(first, false) ? "" : ",");
        for (std::size_t n = 0; n < scene.signs.size(); ++n) {
            if (n != 0) std::printf(", ");
            pair(scene.signs[n].x, scene.signs[n].z);
        }
        std::printf("]");
    }
    std::printf("\n ]\n}\n");
}

// ---- Texture blocks ------------------------------------------------------------

std::uint16_t pack565(V c) {
    const auto part = [](float v, int top) { return static_cast<int>(clamp01(v) * static_cast<float>(top) + 0.5F); };
    return static_cast<std::uint16_t>(part(c.x, 31) << 11 | part(c.y, 63) << 5 | part(c.z, 31));
}
V unpack565(std::uint16_t c) {
    return {static_cast<float>(c >> 11) / 31.F, static_cast<float>(c >> 5 & 63) / 63.F, static_cast<float>(c & 31) / 31.F};
}

// Four-colour BC1: fit a line through the 16 colours, then refine its ends.
void encode(const std::array<V, 16> &pixels, std::uint8_t *out) {
    V mean{};
    for (const auto &p : pixels) mean = mean + p * (1.F / 16.F);
    V axis{0.5F, 0.7F, 0.4F};
    for (int turn = 0; turn < 6; ++turn) {
        V next{};
        for (const auto &p : pixels) next = next + (p - mean) * dot(p - mean, axis);
        if (dot(next, next) < 1e-12F) break;
        axis = unit(next);
    }
    float low = 1e9F, high = -1e9F;
    for (const auto &p : pixels) {
        const float at = dot(p - mean, axis);
        low = std::min(low, at), high = std::max(high, at);
    }
    V a = mean + axis * (high * 0.94F), b = mean + axis * (low * 0.94F);
    float best = 1e9F;
    for (int turn = 0; turn < 4; ++turn) {
        auto ca = pack565(a), cb = pack565(b);
        if (ca < cb) std::swap(ca, cb), std::swap(a, b);
        if (ca == cb) {
            if (cb > 0) --cb;
            else ++ca;
        }
        const V qa = unpack565(ca), qb = unpack565(cb);
        const std::array<V, 4> table{qa, qb, mix(qa, qb, 1.F / 3.F), mix(qa, qb, 2.F / 3.F)};
        constexpr std::array<float, 4> share{1.F, 0.F, 2.F / 3.F, 1.F / 3.F};
        std::uint32_t bits = 0;
        float error = 0.F, aa = 0.F, ab = 0.F, bb = 0.F;
        V ax{}, bx{};
        for (std::size_t n = 0; n < pixels.size(); ++n) {
            std::size_t pick = 0;
            float least = 1e9F;
            for (std::size_t k = 0; k < table.size(); ++k) {
                const V d = pixels[n] - table[k];
                if (const float e = dot(d, d); e < least) least = e, pick = k;
            }
            error += least;
            bits |= static_cast<std::uint32_t>(pick) << (2U * n);
            const float s = share[pick], r = 1.F - s;
            aa += s * s, ab += s * r, bb += r * r;
            ax = ax + pixels[n] * s, bx = bx + pixels[n] * r;
        }
        if (error < best) {
            best = error;
            const std::array<std::uint32_t, 2> words{static_cast<std::uint32_t>(ca) | static_cast<std::uint32_t>(cb) << 16U, bits};
            for (std::size_t n = 0; n < 8; ++n) out[n] = static_cast<std::uint8_t>(words[n / 4] >> (8U * (n % 4)));
        }
        const float det = aa * bb - ab * ab;
        if (std::abs(det) < 1e-6F) break;
        a = (ax * bb - bx * ab) * (1.F / det);
        b = (bx * aa - ax * ab) * (1.F / det);
    }
}

int pack(int argc, char **argv) {
    std::FILE *out = std::fopen(argv[2], "wb");
    if (!out) return 1;
    for (int n = 3; n < argc; ++n) {
        std::FILE *in = std::fopen(argv[n], "rb");
        int width = 0, height = 0;
        if (!in || std::fscanf(in, "P6 %d %d 255", &width, &height) != 2 || std::fgetc(in) == EOF) return 1;
        std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width * height) * 3U);
        if (std::fread(pixels.data(), 1, pixels.size(), in) != pixels.size()) return 1;
        std::fclose(in);
        std::vector<std::uint8_t> blocks(static_cast<std::size_t>(width * height) / 2U);
        Land::rows([&](int row) {
            for (int column = 0; column < width / 4; ++column) {
                std::array<V, 16> block{};
                for (std::size_t k = 0; k < block.size(); ++k) {
                    const auto at = static_cast<std::size_t>((row * 4 + static_cast<int>(k) / 4) * width + column * 4 + static_cast<int>(k) % 4) * 3U;
                    block[k] = V{static_cast<float>(pixels[at]), static_cast<float>(pixels[at + 1]), static_cast<float>(pixels[at + 2])} * (1.F / 255.F);
                }
                encode(block, &blocks[static_cast<std::size_t>(row * (width / 4) + column) * 8U]);
            }
        }, height / 4);
        std::fwrite(blocks.data(), 1, blocks.size(), out);
    }
    return std::fclose(out);
}

} // namespace

int main(int argc, char **argv) {
    const std::string first = argc > 1 ? argv[1] : "";
    if (first == "--places") {
        places();
        return 0;
    }
    if (first == "--pack" && argc > 3) return pack(argc, argv);
    if (first == "--check") {
        Land::cells = 2048;
        return check(argc > 2 ? argv[2] : "");
    }
    if (argc == 3 && picture(first, argv[2], 1280, 960, 2) == 0) return 0;
    Land::cells = argc == 6 && std::atoi(argv[3]) <= 640 ? 2048 : 4096;
    if (argc == 6 && picture(first, argv[2], std::atoi(argv[3]), std::atoi(argv[4]), std::atoi(argv[5])) == 0) return 0;
    std::fprintf(stderr, "usage: tour_art SCENE OUT.ppm [WIDTH HEIGHT SAMPLES]\n"
                         "       tour_art --places > places.json\n"
                         "       tour_art --check [SCENE]\n"
                         "       tour_art --pack OUT.bc1 SCENE.ppm...\n");
    return 2;
}
