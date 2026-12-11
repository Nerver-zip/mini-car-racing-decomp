// MCR-13 triangle containment precision (asset-free). The original's two ground
// queries test a point against a triangle with three edge cross products <= 0, but
// the arithmetic differs: FUN_00412190 (projectile ground) keeps every x87
// intermediate on the stack (53-bit, D-28), while FUN_0040a0a0 (car ground) stores
// the edge components and the cross product as float. The native used float for
// everything, so a point just outside an edge could read as inside when its cross
// product rounded to 0. Evidence: analysis/evidence/MCR-13-LAYERED-TERRAIN.md
// section 2.
//
// The pinned case is a float-representable point on the hypotenuse of canonical
// course 10 face (vertices 8, 9, 10). The point is outside the triangle by about
// 2.4e-8 in double. The projectile query (53-bit) rejects it; the car query, which
// stores the edge component as float, rounds the cross product to 0 and accepts it.
// A float evaluation of all edges also accepts it, which is the old native behaviour.
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstddef>
#include <iostream>
#include <string>

using namespace mcr::simulation;

namespace {

using Point = mcr::formats::AsphaltDuellCoursePoint;

// The float32 evaluation the native used before this change (for the discrimination
// check only; not used by the native code).
bool float_model_inside(float px, float py, const Point& v0, const Point& v1, const Point& v2) {
    const std::array<Point, 3> verts{v0, v1, v2};
    int count = 0;
    for (std::size_t i = 0; i < 3U; ++i) {
        const auto& a = verts[i];
        const auto& b = verts[(i + 1U) % 3U];
        const float dx = b.x - a.x;
        const float dy = b.y - a.y;
        const float cross = (py - a.y) * dx - (px - a.x) * dy;
        if (cross <= 0.0F) ++count;
    }
    return count == 3;
}

} // namespace

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const std::string& label) {
        if (!ok) {
            std::cerr << "FAIL: " << label << "\n";
            ++failures;
        }
    };

    // Course 10 face (8, 9, 10) hypotenuse from vertex 9 to vertex 10 (float32 values).
    const Point v8{-3.4889636039733887F, -0.045143891125917435F, 1.0F};
    const Point v9{-3.4889636039733887F, 3.554856061935425F, 1.0F};
    const Point v10{-2.4889636039733887F, -0.045143891125917435F, 1.0F};
    const float px = -2.9889636039733887F;
    const float py = 1.7548561096191406F;

    // The float model reads this point as inside; the 53-bit model does not.
    check(float_model_inside(px, py, v8, v9, v10), "float model reads the pinned point as inside");
    check(!original_projectile_point_in_triangle_2d(px, py, v8, v9, v10),
          "projectile containment rejects the pinned point (53-bit cross > 0 on the hypotenuse)");
    // The car query stores dy = float(v10.y - v9.y) = -3.5999999046 (exact -3.5999999531),
    // so its hypotenuse cross product rounds to 0.0 and the point reads as inside. The
    // two original routines differ here, and the native follows each one's x86 model.
    check(original_car_point_in_triangle_2d(px, py, v8, v9, v10),
          "car containment accepts the pinned point (float-stored edge component rounds the cross to 0)");

    // Clear interior and exterior points agree with the expected classification.
    check(original_projectile_point_in_triangle_2d(-3.2F, 1.2F, v8, v9, v10),
          "projectile containment accepts an interior point");
    check(original_car_point_in_triangle_2d(-3.2F, 1.2F, v8, v9, v10),
          "car containment accepts an interior point");
    check(!original_projectile_point_in_triangle_2d(-2.0F, 1.2F, v8, v9, v10),
          "projectile containment rejects a point beyond the hypotenuse");
    check(!original_car_point_in_triangle_2d(-2.0F, 1.2F, v8, v9, v10),
          "car containment rejects a point beyond the hypotenuse");

    if (failures == 0) std::cout << "PASS: triangle containment precision (projectile 53-bit, car float store)\n";
    return failures == 0 ? 0 : 1;
}
