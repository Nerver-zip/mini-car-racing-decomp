#include "mcr/app/course_viewer_navigation.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>

namespace {

int fail(const char* message) {
    std::cerr << "FAIL: " << message << '\n';
    return 1;
}

int test_confirmed_liga_stages() {
    for (std::size_t resource_id = 0U;
         resource_id < mcr::app::confirmed_liga_stage_count; ++resource_id) {
        const auto stage = mcr::app::confirmed_course_stage(resource_id);
        const auto expected_liga = static_cast<char>('A' + resource_id / 5U);
        const auto expected_stage = static_cast<std::uint8_t>(resource_id % 5U + 1U);
        if (!stage || stage->liga != expected_liga ||
            stage->stage != expected_stage) {
            return fail("resources 0-34 should map to five ordered stages in Liga A-G");
        }
    }
    for (const auto resource_id : std::array<std::size_t, 4U>{35U, 39U, 41U, 50U}) {
        if (mcr::app::confirmed_course_stage(resource_id)) {
            return fail("unverified candidates must not receive a Liga A-G stage label");
        }
        if (mcr::app::is_confirmed_liga_course_resource(resource_id)) {
            return fail("the viewer must stay within verified Liga A-G resources");
        }
    }
    return 0;
}

int test_confirmed_stage_navigation() {
    using mcr::app::adjacent_confirmed_liga_course_resource;
    if (adjacent_confirmed_liga_course_resource(0U, false) ||
        adjacent_confirmed_liga_course_resource(34U, true)) {
        return fail("stage browsing must stop at A1 and G5");
    }
    if (adjacent_confirmed_liga_course_resource(0U, true) != 1U ||
        adjacent_confirmed_liga_course_resource(4U, true) != 5U ||
        adjacent_confirmed_liga_course_resource(34U, false) != 33U ||
        adjacent_confirmed_liga_course_resource(35U, true)) {
        return fail("stage browsing should follow the confirmed A-G resource order only");
    }
    return 0;
}

int test_observed_camera_presets() {
    constexpr std::array<mcr::app::CourseRasterCameraPreset, 3U> expected{{
        {5143, 1925, true}, {5751, 2261, true}, {5914, 1463, true}}};
    for (std::size_t resource_id = 0U; resource_id < expected.size(); ++resource_id) {
        const auto actual = mcr::app::course_raster_camera_preset(resource_id);
        if (actual.position() != expected[resource_id].position() || !actual.observed) {
            return fail("resources 0-2 should use their captured camera states");
        }
    }
    const auto fallback = mcr::app::course_raster_camera_preset(3U);
    if (fallback.position() != std::array<std::int32_t, 2U>{5143, 1925} ||
        fallback.observed) {
        return fail("unobserved resources should retain the marked fallback camera");
    }
    return 0;
}

} // namespace

int main() {
    if (test_confirmed_liga_stages() != 0) return 1;
    if (test_confirmed_stage_navigation() != 0) return 1;
    return test_observed_camera_presets();
}
