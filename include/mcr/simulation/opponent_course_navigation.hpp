#pragma once

#include "mcr/formats/asphalt_duell_course.hpp"

#include <array>
#include <cstdint>
#include <cstddef>
#include <vector>

namespace mcr::simulation {

// The compact record built by FUN_0044cc50 for each 60-byte course route
// segment and consumed by FUN_00403870. Values are stored as binary32 in the
// original owner table. The vector points from the sampled route position
// toward the segment's t1 endpoint.
struct OpponentNavigationVector {
    float target_x{};
    float target_y{};
    float direction_x{};
    float direction_y{};
    float length{};
};

// Decision-relevant fields read directly from each 60-byte course record by
// FUN_00403870. The names retain field roles without assigning a stronger
// meaning than the observed reads establish.
struct OpponentCourseRouteLinks {
    std::int16_t checkpoint{}; // record +0x24
    std::int8_t forward_count{}; // record +0x29
    std::int8_t backward_count{}; // record +0x2a
    std::array<std::int16_t, 2U> forward{}; // record +0x2c and +0x2e
    std::array<std::int16_t, 2U> backward{}; // record +0x30 and +0x32
    bool flag{}; // record +0x28, tested for nonzero
    float field_34{}; // record +0x34, used as a float by the controller
};

// FUN_0044cc50 copies interactive records of type 3 or 4 into the list at
// course +0x3f20. FUN_00403870 installs that list at controller +0x20c, and
// its count at +0x210. The assigned layer comes from FUN_00421d70 before that copy.
struct OpponentCourseObject {
    formats::AsphaltDuellCourseInteractiveRecord record;
};

struct OpponentCourseNavigation {
    // Index-aligned with the course's 60-byte checkpoint/route records.
    // The raw records remain available from AsphaltDuellCoursePayloadView.
    std::vector<OpponentNavigationVector> navigation_vectors;

    // Same index order as navigation_vectors. These fields cover the route
    // graph and controller reads used alongside the +0x158 vector table.
    std::vector<OpponentCourseRouteLinks> links;

    // Type 3 and 4 interactive prefix records, in source order, matching the
    // list at controller +0x20c and its count at +0x210.
    std::vector<OpponentCourseObject> controller_objects;
    // Setup samples alternating words from the original records at 0x404af8.
    std::vector<std::byte> route_records;
};

class CourseCollisionWorld;

// Track Studio, the course tool of this port, leaves the 20-byte CPU link block of every
// record zeroed. The original courses bring their links.
[[nodiscard]] bool made_by_track_studio(
    const formats::AsphaltDuellCoursePayloadView& course) noexcept;

[[nodiscard]] OpponentCourseNavigation build_opponent_course_navigation(
    const formats::AsphaltDuellCoursePayloadView& course, const CourseCollisionWorld& world);

// Reproduces the derived route table at course +0x3f70 and the filtered object
// list at course +0x3f20 from an already decoded course resource. The returned
// vectors are portable simulation data and do not retain the resource span.
[[nodiscard]] OpponentCourseNavigation build_opponent_course_navigation(
    const formats::AsphaltDuellCoursePayloadView& course);

} // namespace mcr::simulation
