#include "mcr/simulation/course_segment_crossing.hpp"

namespace mcr::simulation {

std::optional<CourseSegmentCrossing> course_segment_crossing(
    CoursePoint2D segment_start, CoursePoint2D segment_end,
    CoursePoint2D probe_start, CoursePoint2D probe_end) noexcept {
    const float sx = segment_end.x - segment_start.x;
    const float sy = segment_end.y - segment_start.y;
    const float qx = probe_end.x - probe_start.x;
    const float qy = probe_end.y - probe_start.y;
    const float det = sx * qy - sy * qx;
    if (det == 0.0F) return std::nullopt;
    const float inv = 1.0F / det;
    const float wx = probe_start.x - segment_start.x;
    const float wy = probe_start.y - segment_start.y;
    const float u = (wx * qy - wy * qx) * inv;
    if (u < 0.0F || u > 1.0F) return std::nullopt;
    const float v = -(((segment_start.x - probe_start.x) * sy -
                       (segment_start.y - probe_start.y) * sx)) * inv;
    if (v < 0.0F || v > 1.0F) return std::nullopt;
    return CourseSegmentCrossing{u, !((sx * wy - sy * wx) > 0.0F)};
}

}  // namespace mcr::simulation
