// Vectors, colours, random numbers and noise of the track studio.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace studio {

inline constexpr float pi = 3.14159265358979F;

struct V {
    float x{}, y{}, z{};
    constexpr V operator+(V o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr V operator-(V o) const { return {x - o.x, y - o.y, z - o.z}; }
    constexpr V operator-() const { return {-x, -y, -z}; }
    constexpr V operator*(float k) const { return {x * k, y * k, z * k}; }
    constexpr V operator*(V o) const { return {x * o.x, y * o.y, z * o.z}; }
    constexpr V operator/(float k) const { return *this * (1.F / k); }
    V &operator+=(V o) { return *this = *this + o; }
    V &operator*=(float k) { return *this = *this * k; }
    V &operator*=(V o) { return *this = *this * o; }
};
constexpr float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr V cross(V a, V b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(V a) { return std::sqrt(dot(a, a)); }
inline V unit(V a) {
    const float l = length(a);
    return l > 1e-12F ? a * (1.F / l) : V{0, 0, 1};
}

struct P2 {
    float x{}, y{};
    constexpr P2 operator+(P2 o) const { return {x + o.x, y + o.y}; }
    constexpr P2 operator-(P2 o) const { return {x - o.x, y - o.y}; }
    constexpr P2 operator*(float k) const { return {x * k, y * k}; }
};
constexpr float dot(P2 a, P2 b) { return a.x * b.x + a.y * b.y; }
constexpr float cross(P2 a, P2 b) { return a.x * b.y - a.y * b.x; }
inline float length(P2 a) { return std::hypot(a.x, a.y); }
inline P2 unit(P2 a) {
    const float l = length(a);
    return l > 1e-12F ? a * (1.F / l) : P2{1, 0};
}
constexpr P2 left_of(P2 a) { return {-a.y, a.x}; }
inline P2 polar(float angle, float radius = 1.F) {
    return {std::cos(angle) * radius, std::sin(angle) * radius};
}
constexpr V lift(P2 a, float z = 0.F) { return {a.x, a.y, z}; }
constexpr P2 flat(V a) { return {a.x, a.y}; }

constexpr float mix(float a, float b, float t) { return a + (b - a) * t; }
constexpr V mix(V a, V b, float t) { return a + (b - a) * t; }
constexpr P2 mix(P2 a, P2 b, float t) { return a + (b - a) * t; }
constexpr float clamp01(float v) { return v < 0.F ? 0.F : v > 1.F ? 1.F : v; }
constexpr float smooth(float low, float high, float v) {
    const float t = clamp01((v - low) / (high - low));
    return t * t * (3.F - 2.F * t);
}
inline float fract(float v) { return v - std::floor(v); }
inline float degrees(float v) { return v * pi / 180.F; }
// Distance to the nearest multiple of `step`.
inline float to_line(float v, float step) {
    const float f = fract(v / step + .5F) - .5F;
    return std::abs(f) * step;
}

// Colours are linear light. rgb() takes the usual display values.
inline V rgb(int hex) {
    const auto linear = [](int c) { return std::pow(static_cast<float>(c & 255) / 255.F, 2.2F); };
    return {linear(hex >> 16), linear(hex >> 8), linear(hex)};
}
inline float luminance(V c) { return .2126F * c.x + .7152F * c.y + .0722F * c.z; }
inline V hsv(float h, float s, float v) {
    const auto part = [&](float n) {
        const float k = std::fmod(n + h * 6.F, 6.F);
        return v - v * s * std::max(0.F, std::min({k, 4.F - k, 1.F}));
    };
    const V c{part(5), part(3), part(1)};
    return {std::pow(c.x, 2.2F), std::pow(c.y, 2.2F), std::pow(c.z, 2.2F)};
}

// ---- random numbers ---------------------------------------------------------

constexpr std::uint32_t scramble(std::uint32_t v) {
    v ^= v >> 16U;
    v *= 0x7feb352dU;
    v ^= v >> 15U;
    v *= 0x846ca68bU;
    return v ^ (v >> 16U);
}
constexpr float hash(int x, int y = 0, int z = 0, std::uint32_t seed = 0) {
    const auto v = scramble(static_cast<std::uint32_t>(x) * 0x9e3779b1U ^
                            scramble(static_cast<std::uint32_t>(y) * 0x85ebca6bU ^
                                     scramble(static_cast<std::uint32_t>(z) * 0xc2b2ae35U + seed)));
    return static_cast<float>(v >> 8U) / 16777216.F;
}

class Random {
  public:
    explicit Random(std::uint32_t seed) : state_(scramble(seed + 0x9e3779b9U) | 1U) {}
    float operator()() {
        state_ = state_ * 1664525U + 1013904223U;
        return static_cast<float>(scramble(state_) >> 8U) / 16777216.F;
    }
    float operator()(float low, float high) { return low + (high - low) * (*this)(); }
    int pick(int count) {
        return std::min(count - 1, static_cast<int>((*this)() * static_cast<float>(count)));
    }
    bool chance(float p) { return (*this)() < p; }

  private:
    std::uint32_t state_;
};

// ---- noise ------------------------------------------------------------------

// Smooth value noise from 0 to 1.
inline float noise(float x, float y, std::uint32_t seed = 0) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
    float u = x - fx, v = y - fy;
    u = u * u * u * (u * (u * 6 - 15) + 10), v = v * v * v * (v * (v * 6 - 15) + 10);
    return mix(mix(hash(ix, iy, 0, seed), hash(ix + 1, iy, 0, seed), u),
               mix(hash(ix, iy + 1, 0, seed), hash(ix + 1, iy + 1, 0, seed), u), v);
}
inline float noise(V p, std::uint32_t seed = 0) {
    const float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy), iz = static_cast<int>(fz);
    float u = p.x - fx, v = p.y - fy, w = p.z - fz;
    u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v), w = w * w * (3 - 2 * w);
    const auto layer = [&](int z) {
        return mix(mix(hash(ix, iy, z, seed), hash(ix + 1, iy, z, seed), u),
                   mix(hash(ix, iy + 1, z, seed), hash(ix + 1, iy + 1, z, seed), u), v);
    };
    return mix(layer(iz), layer(iz + 1), w);
}
// Several octaves, still about 0 to 1.
inline float fbm(float x, float y, int octaves = 5, std::uint32_t seed = 0, float gain = .5F) {
    float sum = 0, size = .5F, total = 0;
    for (int i = 0; i < octaves; ++i) {
        sum += size * noise(x, y, seed + static_cast<std::uint32_t>(i) * 71U), total += size;
        // Turning the octaves hides the lattice.
        const float t = x * 1.616F + y * 1.212F;
        y = -x * 1.212F + y * 1.616F + 17.3F, x = t, size *= gain;
    }
    return sum / total;
}
inline float fbm(V p, int octaves = 4, std::uint32_t seed = 0) {
    float sum = 0, size = .5F, total = 0;
    for (int i = 0; i < octaves; ++i) {
        sum += size * noise(p, seed + static_cast<std::uint32_t>(i) * 71U), total += size;
        p = V{p.y * 1.7F + p.z * 1.08F + 9.1F, p.z * 1.62F - p.x * 1.2F,
              p.x * 1.6F - p.y * 1.1F + 3.7F};
        size *= .5F;
    }
    return sum / total;
}
// Mountain ridges, 0 to 1.
inline float ridges(float x, float y, int octaves = 5, std::uint32_t seed = 0) {
    float sum = 0, size = .5F, total = 0, weight = 1;
    for (int i = 0; i < octaves; ++i) {
        float r =
            1.F - std::abs(noise(x, y, seed + static_cast<std::uint32_t>(i) * 71U) * 2.F - 1.F);
        r *= r * weight;
        weight = clamp01(r * 2.F);
        sum += r * size, total += size;
        const float t = x * 1.616F + y * 1.212F;
        y = -x * 1.212F + y * 1.616F + 11.9F, x = t, size *= .5F;
    }
    return sum / total;
}

// The two nearest feature points of a jittered grid.
struct Cells {
    float near{}, second{};
    int id{};
    P2 centre{};
    [[nodiscard]] float edge() const { return second - near; }
};
inline Cells cells(float x, float y, std::uint32_t seed = 0, float jitter = 1.F) {
    Cells result{9, 9, 0, {}};
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    for (int cy = iy - 1; cy <= iy + 1; ++cy)
        for (int cx = ix - 1; cx <= ix + 1; ++cx) {
            const float px = static_cast<float>(cx) + .5F + (hash(cx, cy, 1, seed) - .5F) * jitter;
            const float py = static_cast<float>(cy) + .5F + (hash(cx, cy, 2, seed) - .5F) * jitter;
            const float d = std::hypot(px - x, py - y);
            if (d < result.near) {
                result.second = result.near, result.near = d;
                result.id = static_cast<int>(hash(cx, cy, 3, seed) * 1e6F),
                result.centre = {px, py};
            } else if (d < result.second) {
                result.second = d;
            }
        }
    return result;
}

// ---- distances --------------------------------------------------------------

inline float to_segment(P2 p, P2 a, P2 b, float *along = nullptr) {
    const P2 d = b - a;
    const float t = clamp01(dot(p - a, d) / std::max(dot(d, d), 1e-12F));
    if (along) *along = t;
    return length(p - (a + d * t));
}
inline float to_box(P2 p, P2 centre, P2 half, float angle = 0.F) {
    const P2 d = p - centre;
    const float c = std::cos(angle), s = std::sin(angle);
    const float x = std::abs(d.x * c + d.y * s) - half.x, y = std::abs(d.y * c - d.x * s) - half.y;
    return std::hypot(std::max(x, 0.F), std::max(y, 0.F)) + std::min(std::max(x, y), 0.F);
}
inline bool inside(P2 p, std::span<const P2> outline) {
    bool in = false;
    for (std::size_t i = 0, j = outline.size() - 1; i < outline.size(); j = i++)
        if ((outline[i].y > p.y) != (outline[j].y > p.y) &&
            p.x < (outline[j].x - outline[i].x) * (p.y - outline[i].y) /
                          (outline[j].y - outline[i].y) +
                      outline[i].x)
            in = !in;
    return in;
}

// Runs `work(i)` for 0 <= i < count on all processors.
void parallel(int count, const std::function<void(int)> &work);

} // namespace studio
