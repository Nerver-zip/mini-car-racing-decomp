#include "mcr/simulation/opponent_course_navigation.hpp"
#include "mcr/simulation/deterministic_math.hpp"

#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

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

} // namespace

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

        // Custom Track Studio courses leave the original 20-byte CPU link block
        // zeroed because Track Studio targets Time Trial. Synthesize a valid
        // forward/backward graph from segment geometry and remaining distance
        // only when every record has zero links (never triggers on original courses).
        const bool all_links_empty =
            result.links.size() >= 2U &&
            std::all_of(result.links.begin(), result.links.end(), [](const auto& link) {
                return link.forward_count == 0 && link.backward_count == 0 &&
                       link.forward[0] == 0 && link.backward[0] == 0;
            });
        if (all_links_empty) {
            struct SegInfo {
                double mx{}, my{}, mz{};
                std::uint32_t rem{};
                std::int16_t cp{};
            };
            std::vector<SegInfo> segs(result.links.size());
            std::uint32_t max_rem = 0U;
            std::size_t start_idx = 0U;
            for (std::size_t i = 0U; i < result.links.size(); ++i) {
                const auto seg = course.checkpoint_segment(i);
                const auto off = course.checkpoint_segments_offset + i * checkpoint_record_size;
                const auto rem = read_u32_le(course.encoded, off + 0x20U);
                segs[i] = {
                    0.5 * (static_cast<double>(seg->p0.x) + static_cast<double>(seg->p1.x)),
                    0.5 * (static_cast<double>(seg->p0.y) + static_cast<double>(seg->p1.y)),
                    0.5 * (static_cast<double>(seg->p0.z) + static_cast<double>(seg->p1.z)),
                    rem,
                    seg->checkpoint_index,
                };
                if (rem > max_rem) {
                    max_rem = rem;
                    start_idx = i;
                }
            }
            const auto dist2 = [&](std::size_t a, std::size_t b) {
                const double dx = segs[a].mx - segs[b].mx;
                const double dy = segs[a].my - segs[b].my;
                const double dz = segs[a].mz - segs[b].mz;
                return dx * dx + dy * dy + 4.0 * dz * dz;
            };
            const auto pick_neighbor = [&](std::size_t i, bool forward) -> std::int16_t {
                std::size_t best = forward ? start_idx : i;
                double best_score = std::numeric_limits<double>::infinity();
                const auto ri = segs[i].rem;
                for (std::size_t j = 0U; j < segs.size(); ++j) {
                    if (j == i) continue;
                    const auto rj = segs[j].rem;
                    const double d2 = dist2(i, j);
                    if (d2 > 16.0) continue; // ignore distant parallel branches
                    if (forward) {
                        // Normal forward progression decreases remaining distance;
                        // near the finish line (ri small), wrap back to high rem (start).
                        const bool step_down = rj < ri && (ri - rj) <= 350U;
                        const bool wrap_start = ri < 260U && rj + 350U > max_rem;
                        if (!step_down && !wrap_start) continue;
                        const double dr = step_down ? static_cast<double>(ri - rj)
                                                    : static_cast<double>(ri + (max_rem - rj));
                        const double score = d2 + 1e-4 * dr;
                        if (score < best_score) {
                            best_score = score;
                            best = j;
                        }
                    } else {
                        const bool step_up = rj > ri && (rj - ri) <= 350U;
                        const bool wrap_end = ri + 260U > max_rem && rj < 350U;
                        if (!step_up && !wrap_end) continue;
                        const double dr = step_up ? static_cast<double>(rj - ri)
                                                  : static_cast<double>((max_rem - ri) + rj);
                        const double score = d2 + 1e-4 * dr;
                        if (score < best_score) {
                            best_score = score;
                            best = j;
                        }
                    }
                }
                if (!std::isfinite(best_score)) {
                    // Fallback: closest segment in remaining-distance order.
                    for (std::size_t j = 0U; j < segs.size(); ++j) {
                        if (j == i) continue;
                        const double d2 = dist2(i, j);
                        if (d2 < best_score) {
                            best_score = d2;
                            best = j;
                        }
                    }
                }
                return static_cast<std::int16_t>(best);
            };
            for (std::size_t i = 0U; i < result.links.size(); ++i) {
                const auto fwd = pick_neighbor(i, true);
                const auto bwd = pick_neighbor(i, false);
                result.links[i].forward_count = 1;
                result.links[i].backward_count = 1;
                result.links[i].forward = {fwd, fwd};
                result.links[i].backward = {bwd, bwd};
            }
        }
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
