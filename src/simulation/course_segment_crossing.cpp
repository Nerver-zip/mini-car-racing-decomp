#include "mcr/simulation/course_segment_crossing.hpp"

namespace mcr::simulation {

std::optional<CourseSegmentCrossing> course_segment_crossing(
    CoursePoint2D segment_start, CoursePoint2D segment_end,
    CoursePoint2D probe_start, CoursePoint2D probe_end) noexcept {
    const float sx = segment_end.x - segment_start.x;
    const float sy = segment_end.y - segment_start.y;
    const float qx = probe_end.x - probe_start.x;
    const float qy = probe_end.y - probe_start.y;
    // 0x40ca99..ce and 0x40ee1b..4c store the determinant and its
    // reciprocal as DWORDs. The two products have no intervening store.
    const auto cross = [](double ax, double ay, double bx, double by) {
        return ax * by - ay * bx;
    };
    const float det = static_cast<float>(cross(sx, sy, qx, qy));
    if (det == 0.0F) return std::nullopt;
    const float inv = 1.0F / det;
    const float wx = probe_start.x - segment_start.x;
    const float wy = probe_start.y - segment_start.y;
    const float u = static_cast<float>(cross(wx, wy, qx, qy) * inv);  // 0x40cb00
    if (u < 0.0F || u > 1.0F) return std::nullopt;
    // 0x40cb2e..4e recomputes these differences without the earlier
    // float stores. A one-ulp error can admit an endpoint on the wrong tick.
    const float v = static_cast<float>(cross(double(probe_start.x) - segment_start.x,
                                             double(probe_start.y) - segment_start.y, sx, sy) * inv);
    if (v < 0.0F || v > 1.0F) return std::nullopt;
    const float side = static_cast<float>(cross(sx, sy, wx, wy));
    return CourseSegmentCrossing{u, !(side > 0.0F)};
}

}  // namespace mcr::simulation
