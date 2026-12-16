// MCR-17: the race sample grid per "Car Graphics" level, the Time Trial
// override, level-0 placement, and direct (unresolved) level-0 writes.
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/render/sample_grid.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <set>
#include <vector>

namespace {
using namespace mcr::render;

static_assert(SampleGrid::for_level(0U) == SampleGrid{1, 1});
static_assert(SampleGrid::for_level(1U) == SampleGrid{2, 1});
static_assert(SampleGrid::for_level(2U) == SampleGrid{2, 2});
static_assert(kNormalSamples.level() == 0 && kGoodSamples.level() == 1 &&
              kExcellentSamples.level() == 2);
static_assert(!kNormalSamples.resolved() && kGoodSamples.resolved() &&
              kExcellentSamples.resolved());
// FUN_0041ed10 0x41eedd..0x41eeee: only the Time Trial lifts Normal to Good.
static_assert(race_view_car_graphics(0U, true) == 1U);
static_assert(race_view_car_graphics(1U, true) == 1U);
static_assert(race_view_car_graphics(2U, true) == 2U);
static_assert(race_view_car_graphics(0U, false) == 0U);
static_assert(race_view_car_graphics(1U, false) == 1U);
static_assert(race_view_car_graphics(2U, false) == 2U);

bool check(bool ok, const char *what) {
    if (!ok) std::cerr << "FAIL: " << what << '\n';
    return ok;
}

NativePickerProjection projection(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h) {
    NativePickerProjection p;
    p.samples = kNormalSamples;
    p.bounds = {x, y, w, h};
    p.vertices = {{0, 0, 0}, {w * 65536, 0, static_cast<std::int16_t>(h)}};
    return p;
}

bool placement() {
    bool ok = true;
    // Placement moves the origin only; vertices stay relative and unclipped.
    auto p = projection(-5, 3, 10, 4);
    const auto same = [](const auto &a, const auto &b) {
        return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](auto u, auto v) {
            return u.x_16_16 == v.x_16_16 && u.z_16_16 == v.z_16_16 && u.y == v.y;
        });
    };
    const auto vertices = p.vertices;
    ok &= check(apply_native_main_viewport_mode0(p, 20, 10, 2, 1) &&
                    p.bounds.x_origin == -3 && p.bounds.y_origin == 4 && p.bounds.width == 10 &&
                    p.bounds.height == 4 && same(p.vertices, vertices),
                "level 0 places without clipping");
    // 0x41571a..0x41576f reject order and signed edges.
    const auto accepts = [](std::int32_t x, std::int32_t y) {
        auto q = projection(x, y, 10, 4);
        return apply_native_main_viewport_mode0(q, 20, 10, 0, 0);
    };
    ok &= check(accepts(-10, 0) && !accepts(-11, 0), "level 0 keeps x + w == 0, rejects -1");
    ok &= check(accepts(0, -4) && !accepts(0, -5), "level 0 keeps y + h == 0, rejects -1");
    ok &= check(accepts(19, 0) && !accepts(20, 0), "level 0 rejects x at the viewport width");
    ok &= check(accepts(0, 9) && !accepts(0, 10), "level 0 rejects y at the viewport height");
    return ok;
}

bool matrix_rows() {
    std::array<float, 16U> good{};
    for (std::size_t i = 0; i < good.size(); ++i) good[i] = static_cast<float>(i + 1U) * 0.75F;
    bool ok = true;
    for (const auto grid : {kNormalSamples, kGoodSamples, kExcellentSamples}) {
        auto scaled = good;
        scale_race_sample_rows(scaled, grid);
        for (std::size_t i = 0; i < good.size(); ++i) {
            const float factor = i < 4U   ? (grid.horizontal == 1 ? 0.5F : 1.0F)
                                 : i < 8U ? static_cast<float>(grid.vertical)
                                          : 1.0F;
            ok &= check(scaled[i] == good[i] * factor, "rows scale exactly to the grid");
        }
    }
    return ok;
}

bool visibility_lookup() {
    NativeVisibilityRuns runs;
    runs.rows = {{{0, 7, 4}, {8, 15, 0}}};
    bool ok = true;
    // Level 0 spans stay in pixels; levels 1 and 2 double both endpoints
    // (0x413815..0x413831). The right endpoint is inclusive.
    ok &= check(native_visibility_sample_code(runs, 0, 7, 0, 1) == 4U &&
                    native_visibility_sample_code(runs, 0, 8, 0, 1) == 0U,
                "level 0 visibility uses pixel endpoints");
    ok &= check(native_visibility_sample_code(runs, 0, 14, 0, 2) == 4U &&
                    native_visibility_sample_code(runs, 0, 15, 0, 2) == 0U &&
                    native_visibility_mode1_code(runs, 0, 15, 0) == 0U,
                "levels 1 and 2 use doubled endpoints");
    ok &= check(!native_visibility_sample_code(runs, 0, 16, 0, 1) &&
                    !native_visibility_sample_code(runs, 0, 0, 1, 1),
                "no run past the row or below the rows");
    return ok;
}

bool mesh_alignment() {
    const std::array<std::array<std::int32_t, 3>, 2> vertices{{{{-256, -128, 3}}, {{256, 256, -2}}}};
    const std::array<std::int32_t, 12> matrix{{256, 0, 0, 0, 0, 256, 0, 0, 0, 0, 256, 0}};
    const auto normal = project_original_weapon_mesh_mode1(vertices, matrix, kNormalSamples);
    const auto good = project_original_weapon_mesh_mode1(vertices, matrix, kGoodSamples);
    const auto excellent = project_original_weapon_mesh_mode1(vertices, matrix, kExcellentSamples);
    // Odd x moves left unless level 0, odd y moves up only at level 2
    // (0x413d12..0x413d4a).
    return check(normal && good && excellent &&
                     normal->bounds_origin == std::array<std::int32_t, 2>{-1, -1} &&
                     good->bounds_origin == std::array<std::int32_t, 2>{-2, -1} &&
                     excellent->bounds_origin == std::array<std::int32_t, 2>{-2, -2} &&
                     normal->vertices[0][0] == 0 && good->vertices[0][0] == 65536 &&
                     excellent->vertices[1][1] == 65536,
                 "mesh origin alignment follows the level");
}

constexpr std::uint16_t kBackground = 0x1234U;
constexpr int kSize = 24;

struct Drawn {
    bool ok{};
    std::vector<std::uint16_t> pixels;
};

Drawn draw(SampleGrid grid, std::array<std::uint8_t, 3> color, std::array<std::int32_t, 2> origin,
           const NativeVisibilityRuns *runs = nullptr, std::uint16_t mask = 0U) {
    const std::array<std::array<std::int32_t, 3>, 3> vertices{
        {{{0, 0, 0}}, {{4096, 0, 0}}, {{0, -4096, 0}}}};
    OriginalWeaponMeshFace face;
    face.vertices = {0, 2, 1, 0}; // facing the orientation z row
    face.corner_count = 3;
    face.color = color;
    const std::array faces{face};
    const std::array<std::int32_t, 12> matrix{{256, 0, 0, 0, 0, 256, 0, 0, 0, 0, 256, 0}};
    Drawn result;
    result.pixels.assign(kSize * kSize, kBackground);
    result.ok = rasterize_original_flat_weapon_mesh_mode1(
        result.pixels, kSize, kSize, vertices, faces, matrix, matrix, {0, 0, 0}, origin, runs, 0,
        mask, grid);
    return result;
}

std::set<std::uint16_t> values(const Drawn &drawn) {
    return {drawn.pixels.begin(), drawn.pixels.end()};
}

bool direct_writes() {
    bool ok = true;
    // Level 0 has no resolve: a pixel is the background or the face colour,
    // never a mix. Good averages the horizontal pair along the hypotenuse.
    const auto normal = draw(kNormalSamples, {200, 40, 40}, {2, 2});
    const auto good = draw(kGoodSamples, {200, 40, 40}, {2, 2});
    ok &= check(normal.ok && values(normal).size() == 2U, "level 0 writes one unmixed colour");
    ok &= check(good.ok && values(good).size() > 2U, "level 1 resolves edge pixels");
    // Zero (black) samples: lit mesh faces never produce one; the level-0
    // composite writes them (sample_bounds_test).
    // Clipped at the target edges, wholly outside draws nothing.
    const auto clipped = draw(kNormalSamples, {200, 40, 40}, {-4, -4});
    ok &= check(clipped.ok && clipped.pixels[0] != kBackground, "level 0 clips at the top left");
    const auto outside = draw(kNormalSamples, {200, 40, 40}, {kSize, 2});
    ok &= check(outside.ok && values(outside) == std::set<std::uint16_t>{kBackground},
                "level 0 draws nothing right of the target");
    return ok;
}

bool masking() {
    // Rows of runs from the top: x 0..9 carry code 4, 10..23 code 0.
    NativeVisibilityRuns runs;
    runs.rows.assign(kSize, {{0, 9, 4}, {10, 23, 0}});
    const auto normal = draw(kNormalSamples, {200, 40, 40}, {2, 2}, &runs, 4U);
    bool ok = check(normal.ok, "masked level 0 draw");
    bool hidden = true, shown = false;
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            const auto pixel = normal.pixels[static_cast<std::size_t>(y * kSize + x)];
            if (x <= 9) hidden &= pixel == kBackground;
            else shown |= pixel != kBackground;
        }
    }
    return ok && check(hidden && shown, "level 0 masks up to the inclusive run endpoint");
}
} // namespace

int main() {
    const bool ok = placement() & matrix_rows() & visibility_lookup() & mesh_alignment() &
                    direct_writes() & masking();
    return ok ? 0 : 1;
}
