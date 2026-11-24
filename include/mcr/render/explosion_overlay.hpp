#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mcr::render {

// Native approximation of the original destruction effect, modelled from a dense
// pre-HUD frame sequence of a false start (course 0, model 2; destroyed at
// sim tick 36, frames 34..199, ignored `analysis/raw/qa-harness/fs-dense/`):
//   age 0..4    white-yellow flash with a ~45 px radial glow, car gone;
//   age 4..14   elongated pale fireball shrinking to ~22 px;
//   age 14..100 growing rough orange fireball (22 -> 58 px) rising slowly, with
//               four black tire discs and a dark body box flying out;
//   age 100..150 dark red smoke clusters; yellow panel quads tumble and land;
//   age 150..    thin yellow fragments and tires rest on the road until respawn.
// This is a 2D sprite approximation driven by the tick age. The original
// destroyed pass FUN_0040d380 (called from 0x420512) spawns a 26-slot particle
// ring through FUN_00410460; FUN_004103a0 integrates it (pos += vel/120,
// vel_z -= 1/120, ground kill in FUN_004106a0) and FUN_004106e0 submits the
// sprites. The fire/banner art remains a fitted approximation (the exact fire
// sprite resource was not located); see analysis/evidence/
// MCR-11-1-HUD-FULL-FRAME.md. FUN_0040c840 only reports health < 0.

namespace detail {

[[nodiscard]] inline double hash01(std::uint32_t x) noexcept {
    x ^= x >> 16U; x *= 0x7feb352dU; x ^= x >> 15U; x *= 0x846ca68bU; x ^= x >> 16U;
    return static_cast<double>(x & 0xffffffU) / static_cast<double>(0x1000000U);
}

inline void blend(std::vector<std::uint16_t>& px, std::size_t w, std::size_t h,
                  long x, long y, double r, double g, double b, double a) {
    if (a <= 0.0 || x < 0 || y < 0 || static_cast<std::size_t>(x) >= w ||
        static_cast<std::size_t>(y) >= h) {
        return;
    }
    auto& p = px[static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x)];
    const double dr = ((p >> 11) & 31U) * 255.0 / 31.0;
    const double dg = ((p >> 5) & 63U) * 255.0 / 63.0;
    const double db = (p & 31U) * 255.0 / 31.0;
    a = std::min(1.0, a);
    const auto q = [&](double s, double d) { return std::clamp(s * a + d * (1.0 - a), 0.0, 255.0); };
    const auto R = static_cast<std::uint32_t>(q(r, dr));
    const auto G = static_cast<std::uint32_t>(q(g, dg));
    const auto B = static_cast<std::uint32_t>(q(b, db));
    p = static_cast<std::uint16_t>(((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3));
}

// Rough radial blob: radius modulated by angular noise, colour ramp core->edge.
inline void blob(std::vector<std::uint16_t>& px, std::size_t w, std::size_t h,
                 double cx, double cy, double rx, double ry, double yaw, double alpha,
                 const double core[3], const double edge[3], std::uint32_t seed,
                 double roughness) {
    const double reach = std::max(rx, ry) * 1.3 + 2.0;
    const double c = std::cos(yaw);
    const double s = std::sin(yaw);
    for (long y = static_cast<long>(cy - reach); y <= static_cast<long>(cy + reach); ++y) {
        for (long x = static_cast<long>(cx - reach); x <= static_cast<long>(cx + reach); ++x) {
            const double dx = x - cx;
            const double dy = y - cy;
            const double u = (dx * c + dy * s) / rx;
            const double v = (-dx * s + dy * c) / ry;
            double d = std::sqrt(u * u + v * v);
            const double ang = std::atan2(v, u);
            // Smoothly interpolated angular noise (8 lobes) for a lumpy outline.
            const double lobe = (ang + 3.2) * (8.0 / 6.4);
            const auto b0 = static_cast<std::uint32_t>(lobe);
            const double f = lobe - std::floor(lobe);
            const double n = hash01(seed + b0) * (1.0 - f) + hash01(seed + b0 + 1U) * f;
            d *= 1.0 + roughness * (n - 0.5);
            if (d >= 1.0) continue;
            const double t = d;  // 0 core .. 1 edge
            const double a = alpha * (1.0 - t * t);
            const double col[3] = {core[0] + (edge[0] - core[0]) * t,
                                   core[1] + (edge[1] - core[1]) * t,
                                   core[2] + (edge[2] - core[2]) * t};
            blend(px, w, h, x, y, col[0], col[1], col[2], a);
        }
    }
}

inline void quad(std::vector<std::uint16_t>& px, std::size_t w, std::size_t h, double cx,
                 double cy, double hw, double hh, double angle, double r, double g,
                 double b) {
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    const double reach = std::max(hw, hh) * 1.5 + 1.0;
    for (long y = static_cast<long>(cy - reach); y <= static_cast<long>(cy + reach); ++y) {
        for (long x = static_cast<long>(cx - reach); x <= static_cast<long>(cx + reach); ++x) {
            const double dx = x - cx;
            const double dy = y - cy;
            if (std::abs(dx * c + dy * s) <= hw && std::abs(-dx * s + dy * c) <= hh) {
                blend(px, w, h, x, y, r, g, b, 1.0);
            }
        }
    }
}

} // namespace detail

// `age` = ticks since the destroyed pass; (cx, cy) = car centre in raster pixels;
// `yaw_screen` = car heading in raster space.
inline void draw_explosion(std::vector<std::uint16_t>& px, std::size_t w, std::size_t h,
                           double cx, double cy, double yaw_screen, int age) {
    if (age < 0 || age > 400) return;
    const double t = age;
    // Glow / flash.
    if (age < 14) {
        const double core[3] = {255, 255, 245};
        const double edge[3] = {255, 215, 70};
        const double glow = age < 4 ? 46.0 : 46.0 - (age - 4) * 2.4;
        const double glow_alpha = age < 4 ? 0.55 : std::max(0.0, 0.55 - (age - 4) * 0.055);
        const double glow_col[3] = {255, 210, 80};
        const double glow_edge[3] = {255, 170, 30};
        detail::blob(px, w, h, cx, cy, glow, glow, 0.0, glow_alpha, glow_col, glow_edge, 11U, 0.0);
        const double r = age < 4 ? 20.0 : 20.0 - (age - 4) * 0.6;
        detail::blob(px, w, h, cx, cy, r * (age < 4 ? 1.0 : 1.4), r, yaw_screen, 1.0, core, edge, 21U, 0.1);
    }
    // Rough orange fireball.
    if (age >= 4 && age < 150) {
        const double rise = age > 14 ? (age - 14) * 0.18 : 0.0;
        const double radius = age < 14 ? 22.0 + (14 - age) * 0.4 : 22.0 + (age - 14) * 0.42;
        const double fade = age < 100 ? 1.0 : std::max(0.0, 1.0 - (age - 100) / 50.0);
        const double core[3] = {255, 215, 120};
        const double edge[3] = {205, 80, 15};
        detail::blob(px, w, h, cx - rise * 0.5, cy - rise, radius * 1.2, radius * 0.9,
                     yaw_screen, 0.95 * fade, core, edge, 31U, 0.5);
    }
    // Smoke.
    if (age >= 70 && age < 190) {
        const double fade = age < 140 ? 1.0 : std::max(0.0, 1.0 - (age - 140) / 50.0);
        const double core[3] = {170, 40, 20};
        const double edge[3] = {60, 15, 10};
        const double grow = 14.0 + (age - 70) * 0.25;
        detail::blob(px, w, h, cx - 22.0, cy + 24.0, grow, grow * 0.8, 0.4, 0.8 * fade, core, edge, 41U, 0.6);
        detail::blob(px, w, h, cx + 6.0, cy - 30.0 - (age - 70) * 0.1, grow * 0.9, grow * 0.8,
                     0.2, 0.7 * fade, core, edge, 51U, 0.6);
    }
    // Debris: four black tire discs and five yellow panels on ballistic arcs.
    const double gravity = 0.04;
    for (int k = 0; k < 9; ++k) {
        const bool tire = k < 4;
        const double ang = yaw_screen + k * 0.7 + detail::hash01(100U + k) * 0.5;
        const double speed = tire ? 0.9 + 0.5 * detail::hash01(200U + k)
                                  : 0.6 + 0.9 * detail::hash01(300U + k);
        const double vup = tire ? 1.2 + 0.8 * detail::hash01(400U + k) : 1.5 + 0.9 * detail::hash01(500U + k);
        const double start = tire ? 6.0 : 4.0;
        if (t < start) continue;
        const double tt = std::min(t - start, tire ? 90.0 : 80.0);  // lands, then rests
        const double height = std::max(0.0, vup * tt - 0.5 * gravity * 2.0 * tt * tt);
        const double gx = cx + std::cos(ang) * speed * tt;
        const double gy = cy + std::sin(ang) * speed * tt * 0.55 - height;
        if (tire) {
            detail::quad(px, w, h, gx, gy, 3.5, 3.5, 0.0, 15, 15, 15);
        } else {
            const double flat = height <= 0.0 ? 0.35 : 1.0;  // lies flat on the road
            detail::quad(px, w, h, gx, gy, 8.0, 5.0 * flat, ang + tt * 0.18, 235, 215, 25);
        }
    }
    // Dark scorch decal on the road.
    if (age >= 40 && age < 400) {
        const double a = std::min(0.5, (age - 40) * 0.02);
        const double core[3] = {70, 20, 15};
        const double edge[3] = {40, 25, 25};
        detail::blob(px, w, h, cx + 4.0, cy + 10.0, 26.0, 12.0, yaw_screen, a * 0.7, core, edge, 61U, 0.4);
    }
}

} // namespace mcr::render
