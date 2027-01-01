#include "mcr/simulation/opponent_course_navigation.hpp"
#include "mcr/simulation/deterministic_math.hpp"

#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mcr::simulation {
namespace {

constexpr std::size_t checkpoint_record_size = 60U;
constexpr std::size_t interactive_record_size = 28U;

[[nodiscard]] float as_binary32(double value) noexcept {
    return static_cast<float>(value);
}

[[nodiscard]] OpponentNavigationVector make_navigation_vector(
    const formats::AsphaltDuellCourseCheckpointSegment& segment) noexcept {
    // FUN_0044cc50 first spills each endpoint difference to binary32, then
    // computes the t0 point and t0..t1 vector in x87 precision. Its temporary
    // point/vector values are also spilled to binary32 before length and unit
    // direction are calculated.
    const auto dx = as_binary32(static_cast<double>(segment.p1.x) -
                                static_cast<double>(segment.p0.x));
    const auto dy = as_binary32(static_cast<double>(segment.p1.y) -
                                static_cast<double>(segment.p0.y));

    const auto target_x_product = static_cast<double>(dx) * segment.t0;
    const auto target_y_product = static_cast<double>(dy) * segment.t0;
    const auto target_x = as_binary32(
        static_cast<double>(segment.p0.x) + target_x_product);
    const auto target_y = as_binary32(
        static_cast<double>(segment.p0.y) + target_y_product);

    const auto t_span = static_cast<double>(segment.t1) - segment.t0;
    const auto segment_x = as_binary32(static_cast<double>(dx) * t_span);
    const auto segment_y = as_binary32(static_cast<double>(dy) * t_span);

    const auto x_squared = static_cast<double>(segment_x) * segment_x;
    const auto y_squared = static_cast<double>(segment_y) * segment_y;
    const auto length = as_binary32(dmath::sqrt(x_squared + y_squared));
    const auto direction_x = as_binary32(
        static_cast<double>(segment_x) / static_cast<double>(length));
    const auto direction_y = as_binary32(
        static_cast<double>(segment_y) / static_cast<double>(length));

    return {target_x, target_y, direction_x, direction_y, length};
}

[[nodiscard]] bool range_fits(std::size_t size, std::size_t offset,
                              std::size_t count,
                              std::size_t stride) noexcept {
    return offset <= size &&
           (stride == 0U || count <= (size - offset) / stride);
}

[[nodiscard]] std::uint16_t read_u16_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    return static_cast<std::uint16_t>(
        std::to_integer<std::uint8_t>(bytes[offset]) |
        (static_cast<std::uint16_t>(
             std::to_integer<std::uint8_t>(bytes[offset + 1U]))
         << 8U));
}

[[nodiscard]] std::uint32_t read_u32_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    std::uint32_t value{};
    for (std::size_t i = 0U; i < 4U; ++i) {
        value |= static_cast<std::uint32_t>(
                     std::to_integer<std::uint8_t>(bytes[offset + i]))
                 << (i * 8U);
    }
    return value;
}

[[nodiscard]] std::int16_t read_i16_le(std::span<const std::byte> bytes,
                                       std::size_t offset) noexcept {
    return std::bit_cast<std::int16_t>(read_u16_le(bytes, offset));
}

[[nodiscard]] OpponentCourseRouteLinks read_route_links(
    const formats::AsphaltDuellCoursePayloadView& course,
    std::size_t record_index,
    std::int16_t checkpoint) noexcept {
    const auto offset = course.checkpoint_segments_offset +
                        record_index * checkpoint_record_size;
    const auto field_28 = std::to_integer<std::uint8_t>(
        course.encoded[offset + 0x28U]);
    const auto field_29 = std::to_integer<std::uint8_t>(
        course.encoded[offset + 0x29U]);
    const auto field_2a = std::to_integer<std::uint8_t>(
        course.encoded[offset + 0x2aU]);
    const auto field_34 = std::bit_cast<float>(
        read_u32_le(course.encoded, offset + 0x34U));
    return {
        checkpoint,
        std::bit_cast<std::int8_t>(field_29),
        std::bit_cast<std::int8_t>(field_2a),
        {read_i16_le(course.encoded, offset + 0x2cU),
         read_i16_le(course.encoded, offset + 0x2eU)},
        {read_i16_le(course.encoded, offset + 0x30U),
         read_i16_le(course.encoded, offset + 0x32U)},
        field_28 != 0U,
        field_34,
    };
}

// Links every piece of a Track Studio course to the next and the previous one of its
// road. The record's distance left to the finish gives the order, and it is written in
// hundredths of a unit. So the next piece is the one with the shortest step down that
// is not farther away than that step: this keeps a car on its own arm of a fork, on
// its own side of a hairpin, and on its way across a jump, where no pieces are.
void link_pieces_by_distance(const formats::AsphaltDuellCoursePayloadView& course,
                             std::vector<OpponentCourseRouteLinks>& links) {
    struct Piece {
        double x{}, y{}, z{};
        std::uint32_t left{};
    };
    std::vector<Piece> pieces;
    pieces.reserve(links.size());
    std::uint32_t lap = 0U;
    for (std::size_t i = 0U; i < links.size(); ++i) {
        const auto segment = course.checkpoint_segment(i);
        const auto left = read_u32_le(course.encoded, course.checkpoint_segments_offset +
                                                          i * checkpoint_record_size + 0x20U);
        pieces.push_back({0.5 * (static_cast<double>(segment->p0.x) + segment->p1.x),
                          0.5 * (static_cast<double>(segment->p0.y) + segment->p1.y),
                          0.5 * (static_cast<double>(segment->p0.z) + segment->p1.z), left});
        lap = std::max(lap, left);
    }
    if (lap == 0U) return;

    // Distance to drive from one piece to another, over the finish line if needed.
    const auto drive = [&](const Piece& from, const Piece& to) {
        return static_cast<std::uint32_t>((std::uint64_t{from.left} + lap - to.left) % lap);
    };
    const auto within = [](const Piece& a, const Piece& b, std::uint32_t step) {
        const double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
        const double reach = 0.01 * step * 1.05 + 0.1;
        return dx * dx + dy * dy + dz * dz <= reach * reach;
    };
    const auto neighbour = [&](std::size_t i, bool forward) {
        std::size_t best = i, any = i;
        std::uint32_t best_step = lap, any_step = lap;
        for (std::size_t j = 0U; j < pieces.size(); ++j) {
            const auto step = forward ? drive(pieces[i], pieces[j]) : drive(pieces[j], pieces[i]);
            if (j == i || step == 0U) continue;
            if (step < any_step) any_step = step, any = j;
            if (step < best_step && within(pieces[i], pieces[j], step)) best_step = step, best = j;
        }
        return static_cast<std::int16_t>(best != i ? best : any);
    };
    for (std::size_t i = 0U; i < links.size(); ++i) {
        const auto next = neighbour(i, true), previous = neighbour(i, false);
        links[i].forward_count = links[i].backward_count = 1;
        links[i].forward = {next, next};
        links[i].backward = {previous, previous};
    }
}

} // namespace

bool made_by_track_studio(const formats::AsphaltDuellCoursePayloadView& course) noexcept {
    if (!course.has_checkpoint_tail || course.checkpoint_segment_count < 2U ||
        !range_fits(course.encoded.size(), course.checkpoint_segments_offset,
                    course.checkpoint_segment_count, checkpoint_record_size))
        return false;
    for (std::size_t i = 0U; i < course.checkpoint_segment_count; ++i) {
        const auto link = read_route_links(course, i, 0);
        if (link.forward_count != 0 || link.backward_count != 0 || link.forward[0] != 0 ||
            link.backward[0] != 0)
            return false;
    }
    return true;
}

OpponentCourseNavigation build_opponent_course_navigation(
    const formats::AsphaltDuellCoursePayloadView& course) {
    return build_opponent_course_navigation(course, CourseCollisionWorld::from_course_payload(course));
}

OpponentCourseNavigation build_opponent_course_navigation(
    const formats::AsphaltDuellCoursePayloadView& course, const CourseCollisionWorld& world) {
    OpponentCourseNavigation result;

    if (course.has_checkpoint_tail &&
        range_fits(course.encoded.size(), course.checkpoint_segments_offset,
                   course.checkpoint_segment_count, checkpoint_record_size)) {
        const auto records = course.encoded.subspan(course.checkpoint_segments_offset,
                                                    course.checkpoint_segment_count * checkpoint_record_size);
        result.route_records.assign(records.begin(), records.end());
        result.navigation_vectors.reserve(course.checkpoint_segment_count);
        result.links.reserve(course.checkpoint_segment_count);
        for (std::size_t i = 0U; i < course.checkpoint_segment_count; ++i) {
            const auto segment = course.checkpoint_segment(i);
            if (!segment) {
                result.navigation_vectors.clear();
                result.links.clear();
                break;
            }
            result.navigation_vectors.push_back(make_navigation_vector(*segment));
            result.links.push_back(read_route_links(
                course, i, segment->checkpoint_index));
        }

        if (!result.links.empty() && made_by_track_studio(course))
            link_pieces_by_distance(course, result.links);
    }

    if (range_fits(course.encoded.size(), course.opaque_prefix_records_offset,
                   course.opaque_prefix_record_count,
                   interactive_record_size)) {
        bool assigning_layers = true;
        result.controller_objects.reserve(course.opaque_prefix_record_count);
        for (std::size_t i = 0U; i < course.opaque_prefix_record_count; ++i) {
            auto record = course.interactive_record(i);
            if (!record) {
                result.controller_objects.clear();
                break;
            }
            // 0x41e69f precedes 0x41e6b5. A failed query returns from the
            // assignment pass (0x421f02), leaving all remaining layers intact.
            if (assigning_layers) {
                const auto layer = world.interactive_layer(record->position);
                if (layer) record->layer = *layer;
                else assigning_layers = false;
            }
            if (record->record_type == 3U || record->record_type == 4U) {
                result.controller_objects.push_back({*record});
            }
        }
    }

    return result;
}

} // namespace mcr::simulation
