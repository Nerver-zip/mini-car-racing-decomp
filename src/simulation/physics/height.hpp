#pragma once

#include "numeric.hpp"

#include "mcr/formats/asphalt_duell_course.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

namespace mcr::simulation::physics {

enum class HeightQuery { car, projectile };

// FUN_00409ee0 and FUN_00412430 both store the crossings as binary32.
// The car also spills the weights at 0x409fcd, 0x409fe4 and 0x40a041.
// The projectile retains them on the x87 stack through the interpolation.
[[nodiscard]] inline long double triangle_height(
    HeightQuery query, float px, float py,
    const formats::AsphaltDuellCoursePoint& v0,
    const formats::AsphaltDuellCoursePoint& v1,
    const formats::AsphaltDuellCoursePoint& v2) noexcept {
    const auto weight = [query](long double value) -> long double {
        return query == HeightQuery::car ? store_x87_float(value) : value;
    };
    const std::array<const formats::AsphaltDuellCoursePoint*, 3U> verts{&v0, &v1, &v2};
    std::array<float, 3U> cross_x{};
    std::array<float, 3U> cross_z{};
    std::size_t count = 0;
    // At a horizontal edge the previous weight survives. Use zero for
    // an initial horizontal edge (the original still has a pointer word).
    long double t = 0;
    for (std::size_t k = 0; k < verts.size(); ++k) {
        const auto& a = *verts[k];
        const auto& b = *verts[(k + 1U) % verts.size()];
        if (!(py >= std::min(a.y, b.y) && py <= std::max(a.y, b.y))) continue;
        if (a.y != b.y)
            t = weight((static_cast<long double>(py) - a.y) / (static_cast<long double>(b.y) - a.y));
        const auto complement = weight(1.0L - t);
        cross_x[count] = store_x87_float(t * b.x + complement * a.x);
        cross_z[count] = store_x87_float(complement * a.z + t * b.z);
        ++count;
    }
    if (count == 2) {
        const auto u = weight((static_cast<long double>(px) - cross_x[0]) /
                              (static_cast<long double>(cross_x[1]) - cross_x[0]));
        return (1.0L - u) * cross_z[0] + cross_z[1] * u;
    }
    long double sum = 0;
    for (std::size_t i = 0; i < count; ++i)
        sum = weight(cross_z[i] / static_cast<long double>(count) + sum);
    return sum;
}

} // namespace mcr::simulation::physics
