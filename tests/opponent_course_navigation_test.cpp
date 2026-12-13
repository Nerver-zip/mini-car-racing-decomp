#include "mcr/simulation/opponent_course_navigation.hpp"

#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <span>
#include <vector>

namespace {

void write_u16(std::vector<std::byte>& bytes, std::size_t offset,
               std::uint16_t value) {
    bytes[offset] = static_cast<std::byte>(value & 0xffU);
    bytes[offset + 1U] = static_cast<std::byte>((value >> 8U) & 0xffU);
}

void write_u32(std::vector<std::byte>& bytes, std::size_t offset,
               std::uint32_t value) {
    for (std::size_t i = 0U; i < 4U; ++i) {
        bytes[offset + i] = static_cast<std::byte>((value >> (i * 8U)) & 0xffU);
    }
}

void write_float(std::vector<std::byte>& bytes, std::size_t offset,
                 float value) {
    write_u32(bytes, offset, std::bit_cast<std::uint32_t>(value));
}

void write_interactive(std::vector<std::byte>& bytes, std::size_t offset,
                       std::array<float, 6U> fields, std::uint16_t type,
                       std::int16_t layer) {
    for (std::size_t i = 0U; i < fields.size(); ++i) {
        write_float(bytes, offset + i * sizeof(float), fields[i]);
    }
    write_u16(bytes, offset + 24U, type);
    write_u16(bytes, offset + 26U,
              std::bit_cast<std::uint16_t>(layer));
}

bool near(float actual, float expected, float tolerance = 1.0e-6F) {
    return std::abs(actual - expected) <= tolerance;
}

bool navigation_data_is_built_from_route_segments() {
    constexpr std::size_t segment_offset = 0U;
    constexpr std::size_t interactive_offset = 60U;
    std::vector<std::byte> encoded(interactive_offset + 4U * 28U);

    // Segment line (1,2)..(5,8), sampled from t=0.25 to t=0.75.
    const std::array<float, 8U> route_fields{
        1.0F, 2.0F, 3.0F, 5.0F, 8.0F, 9.0F, 0.25F, 0.75F};
    for (std::size_t i = 0U; i < route_fields.size(); ++i) {
        write_float(encoded, segment_offset + i * sizeof(float), route_fields[i]);
    }
    write_u32(encoded, segment_offset + 32U, 0x12345678U);
    write_u16(encoded, segment_offset + 36U, 1U);
    encoded[segment_offset + 38U] = std::byte{1U};
    encoded[segment_offset + 0x28U] = std::byte{1U};
    encoded[segment_offset + 0x29U] = std::byte{2U};
    encoded[segment_offset + 0x2aU] = std::byte{1U};
    write_u16(encoded, segment_offset + 0x2cU, 4U);
    write_u16(encoded, segment_offset + 0x2eU,
              std::bit_cast<std::uint16_t>(std::int16_t{-1}));
    write_u16(encoded, segment_offset + 0x30U, 9U);
    write_u16(encoded, segment_offset + 0x32U,
              std::bit_cast<std::uint16_t>(std::int16_t{-2}));
    write_float(encoded, segment_offset + 0x34U, -0.125F);

    write_interactive(encoded, interactive_offset,
                      {1, 2, 3, 4, 5, 6}, 3U, 0);
    write_interactive(encoded, interactive_offset + 28U,
                      {7, 8, 9, 10, 11, 12}, 4U, 1);
    write_interactive(encoded, interactive_offset + 56U,
                      {13, 14, 15, 16, 17, 18}, 2U, 0);
    write_interactive(encoded, interactive_offset + 84U,
                      {19, 20, 21, 22, 23, 24}, 3U, 2);

    mcr::formats::AsphaltDuellCoursePayloadView course{};
    course.encoded = encoded;
    course.has_checkpoint_tail = true;
    course.checkpoint_segment_count = 1U;
    course.checkpoint_segments_offset = segment_offset;
    course.opaque_prefix_record_count = 4U;
    course.opaque_prefix_records_offset = interactive_offset;

    const auto result = mcr::simulation::build_opponent_course_navigation(course);
    if (result.navigation_vectors.size() != 1U) return false;
    const auto& vector = result.navigation_vectors.front();
    const float length = std::sqrt(13.0F);
    if (!near(vector.target_x, 2.0F) || !near(vector.target_y, 3.5F) ||
        !near(vector.length, length) ||
        !near(vector.direction_x, 2.0F / length) ||
        !near(vector.direction_y, 3.0F / length)) {
        return false;
    }
    if (result.links.size() != 1U) return false;
    const auto& links = result.links.front();
    if (links.checkpoint != 1 || links.forward_count != 2 ||
        links.backward_count != 1 || links.forward[0] != 4 ||
        links.forward[1] != -1 || links.backward[0] != 9 ||
        links.backward[1] != -2 || !links.flag ||
        !near(links.field_34, -0.125F)) {
        return false;
    }

    if (result.controller_objects.size() != 3U) return false;
    const std::array<std::uint16_t, 3U> expected_types{3U, 4U, 3U};
    const std::array<std::int16_t, 3U> expected_layers{0, 1, 2};
    for (std::size_t i = 0U; i < result.controller_objects.size(); ++i) {
        const auto& record = result.controller_objects[i].record;
        if (record.record_type != expected_types[i] ||
            record.layer != expected_layers[i]) {
            return false;
        }
    }
    return near(result.controller_objects[1].record.position.x, 7.0F);
}

bool assigns_bridge_layer_before_filtering() {
    using namespace mcr::simulation;
    const auto world = CourseCollisionWorld::from_triangles(
        {{-1, -1, 0}, {0, 1, 0}, {1, -1, 0}, {-1, -1, 1}, {0, 1, 1}, {1, -1, 1}},
        {{{0, 1, 2}, {}, -2}, {{3, 4, 5}, {}, 1}});
    std::vector<std::byte> encoded(4 * 28);
    write_interactive(encoded, 0, {0, 0, 1, 0, 0, 0}, 3, 0);
    write_interactive(encoded, 28, {0, 0, 3, 0, 0, 0}, 4, 0);
    write_interactive(encoded, 56, {3, 3, 1, 0, 0, 0}, 0, 0);
    write_interactive(encoded, 84, {0, 0, 1, 0, 0, 0}, 3, 7);
    mcr::formats::AsphaltDuellCoursePayloadView course{};
    course.encoded = encoded;
    course.opaque_prefix_record_count = 4;
    const auto nav = build_opponent_course_navigation(course, world);
    return nav.controller_objects.size() == 3 && nav.controller_objects[0].record.layer == 1 &&
           nav.controller_objects[1].record.layer == -2 && nav.controller_objects[2].record.layer == 7 &&
           course.interactive_record(0)->layer == 0;
}

bool malformed_route_span_fails_closed_without_losing_valid_objects() {
    std::vector<std::byte> encoded(28U);
    write_interactive(encoded, 0U, {1, 2, 3, 4, 5, 6}, 3U, 0);

    mcr::formats::AsphaltDuellCoursePayloadView course{};
    course.encoded = encoded;
    course.has_checkpoint_tail = true;
    course.checkpoint_segment_count = 1U;
    course.checkpoint_segments_offset = encoded.size();
    course.opaque_prefix_record_count = 1U;
    course.opaque_prefix_records_offset = 0U;

    const auto result = mcr::simulation::build_opponent_course_navigation(course);
    return result.navigation_vectors.empty() &&
           result.links.empty() &&
           result.controller_objects.size() == 1U &&
           result.controller_objects.front().record.record_type == 3U;
}

bool zero_length_keeps_original_undefined_direction_without_memory_errors() {
    std::vector<std::byte> encoded(60U);
    mcr::formats::AsphaltDuellCoursePayloadView course{};
    course.encoded = encoded;
    course.has_checkpoint_tail = true;
    course.checkpoint_segment_count = 1U;
    course.checkpoint_segments_offset = 0U;

    const auto result = mcr::simulation::build_opponent_course_navigation(course);
    if (result.navigation_vectors.size() != 1U || result.links.size() != 1U) {
        return false;
    }
    const auto& vector = result.navigation_vectors.front();
    // The x86 loader divides the zero-length vector by zero as well. Preserve
    // the resulting IEEE direction values while keeping the length finite.
    return vector.length == 0.0F && std::isnan(vector.direction_x) &&
           std::isnan(vector.direction_y);
}

} // namespace

int main() {
    if (!assigns_bridge_layer_before_filtering()) {
        std::cerr << "FAIL: interactive layer assignment and early return\n";
        return 1;
    }
    if (!navigation_data_is_built_from_route_segments()) {
        std::cerr << "FAIL: opponent route vectors and controller objects\n";
        return 1;
    }
    if (!malformed_route_span_fails_closed_without_losing_valid_objects()) {
        std::cerr << "FAIL: malformed opponent route span handling\n";
        return 1;
    }
    if (!zero_length_keeps_original_undefined_direction_without_memory_errors()) {
        std::cerr << "FAIL: zero-length opponent navigation vector\n";
        return 1;
    }
    std::cout << "opponent course navigation tests passed\n";
    return 0;
}
