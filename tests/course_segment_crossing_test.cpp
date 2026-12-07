#include "mcr/simulation/course_segment_crossing.hpp"

#include <iostream>

using mcr::simulation::course_segment_crossing;
using mcr::simulation::CoursePoint2D;

int main() {
    int failures = 0;
    const auto check = [&](bool condition, const char* message) {
        if (!condition) {
            std::cerr << message << "\n";
            ++failures;
        }
    };
    constexpr CoursePoint2D a{0.0F, -1.0F};
    constexpr CoursePoint2D b{0.0F, 1.0F};
    const auto forward = course_segment_crossing(a, b, {-1.0F, 0.0F}, {1.0F, 0.0F});
    const auto reverse = course_segment_crossing(a, b, {1.0F, 0.0F}, {-1.0F, 0.0F});
    check(forward && reverse, "crossing accepted in both directions");
    check(forward && reverse && forward->crossing_flag != reverse->crossing_flag,
          "crossing sides differ");
    check(forward && forward->segment_fraction == 0.5F, "midpoint fraction");
    check(!course_segment_crossing(a, b, {1.0F, -1.0F}, {1.0F, 1.0F}), "parallel");
    check(!course_segment_crossing(a, b, {0.0F, -2.0F}, {0.0F, 2.0F}), "collinear");
    check(!course_segment_crossing(a, b, {-1.0F, 2.0F}, {1.0F, 2.0F}), "outside target");
    check(!course_segment_crossing(a, b, {-2.0F, 0.0F}, {-1.0F, 0.0F}), "outside sweep");
    check(course_segment_crossing(a, b, {-1.0F, -1.0F}, {1.0F, -1.0F}).has_value(), "target start inclusive");
    check(course_segment_crossing(a, b, {-1.0F, 1.0F}, {1.0F, 1.0F}).has_value(), "target end inclusive");
    check(course_segment_crossing(a, b, {0.0F, 0.0F}, {1.0F, 0.0F}).has_value(), "sweep start inclusive");
    check(course_segment_crossing(a, b, {-1.0F, 0.0F}, {0.0F, 0.0F}).has_value(), "sweep end inclusive");
    return failures == 0 ? 0 : 1;
}
