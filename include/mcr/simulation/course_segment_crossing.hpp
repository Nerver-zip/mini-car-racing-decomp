#pragma once

#include <optional>

namespace mcr::simulation {

struct CoursePoint2D {
    float x{};
    float y{};
};

struct CourseSegmentCrossing {
    float segment_fraction{};
    // The Time Trial checkpoint caller uses this side of the line separately.
    bool crossing_flag{};
};

// FUN_0040edc0 / FUN_0040c9f0: intersect a swept vehicle probe with a course
// segment. Both endpoints are inclusive; parallel/collinear paths do not cross.
// This geometric test alone does not decide whether the vehicle is a carrier.
[[nodiscard]] std::optional<CourseSegmentCrossing> course_segment_crossing(
    CoursePoint2D segment_start, CoursePoint2D segment_end,
    CoursePoint2D probe_start, CoursePoint2D probe_end) noexcept;

}  // namespace mcr::simulation
