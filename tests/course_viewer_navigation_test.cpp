#include "mcr/app/course_viewer_navigation.hpp"
#include "mcr/render/course_minimap_layout.hpp"
#include "mcr/render/liga_stage_selector.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <vector>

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

int test_liga_stage_selector_hit_mapping() {
    for (const auto viewport :
         std::array<std::array<int, 2U>, 2U>{{{1280, 800}, {256, 260}}}) {
        const auto layout = mcr::render::liga_stage_selector_layout(
            viewport[0], viewport[1]);
        if (layout.width <= 0 || layout.height <= 0) {
            return fail("the Liga selector should fit ordinary and compact viewports");
        }
        for (std::size_t resource = 0U;
             resource < mcr::app::confirmed_liga_stage_count; ++resource) {
            const auto row = resource / mcr::app::stages_per_liga;
            const auto column = resource % mcr::app::stages_per_liga;
            const auto x = layout.x +
                (54.0 + static_cast<double>(column) * 38.0 + 17.0) *
                    layout.scale;
            const auto y = layout.y +
                (58.0 + static_cast<double>(row) * 25.0 + 10.0) *
                    layout.scale;
            if (mcr::render::liga_stage_selector_resource_at(layout, x, y) !=
                resource) {
                return fail("each selector button should map to its A-G resource in order");
            }
        }
        const auto gap_x = layout.x + (54.0 + 35.0) * layout.scale;
        const auto first_row_y = layout.y + (58.0 + 10.0) * layout.scale;
        if (mcr::render::liga_stage_selector_resource_at(layout, gap_x,
                                                          first_row_y) ||
            mcr::render::liga_stage_selector_resource_at(
                layout, layout.x + 20.0 * layout.scale,
                layout.y + 20.0 * layout.scale)) {
            return fail("selector gutters and headings should not select a stage");
        }
    }
    if (mcr::render::liga_stage_selector_layout(0, 0).contains(0.0, 0.0)) {
        return fail("an invalid viewport must not produce an interactive selector");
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
    if (fallback.position() != std::array<std::int32_t, 2U>{0, 0} ||
        fallback.observed) {
        return fail("unobserved resources must not inherit a game's camera state");
    }
    return 0;
}

int test_map_content_navigation_start() {
    std::vector<std::byte> encoded(16U);
    const auto write_u32 = [&encoded](std::size_t offset, std::uint32_t value) {
        for (std::size_t byte = 0U; byte < 4U; ++byte) {
            encoded[offset + byte] = static_cast<std::byte>(
                (value >> (byte * 8U)) & 0xffU);
        }
    };
    write_u32(0U, 8U);
    write_u32(4U, 0xffffffffU);
    write_u32(8U, 12U);
    write_u32(12U, 4U);

    mcr::formats::AsphaltDuellCoursePayloadView course;
    course.encoded = encoded;
    course.tile_map_rows[10U] = {3, 6, 0U, 4U};
    const auto center = mcr::app::course_raster_best_covered_viewport(
        course, 640U, 460U);
    if (!center || *center != std::array<std::int32_t, 2U>{-240, -62}) {
        return fail("unobserved course starts should center the best-covered viewport");
    }
    const auto start = mcr::app::course_raster_start(3U, course, 640U, 460U);
    if (start.position != *center ||
        start.source != mcr::app::CourseRasterStartSource::
                            tile_coverage_navigation_start) {
        return fail("derived navigation starts should be labeled as DAT-derived");
    }
    const auto observed = mcr::app::course_raster_start(0U, course, 640U, 460U);
    if (observed.position != std::array<std::int32_t, 2U>{5143, 1925} ||
        observed.source != mcr::app::CourseRasterStartSource::observed_game_camera) {
        return fail("captured original cameras should take precedence over map centers");
    }

    write_u32(0U, 0xffffffffU);
    write_u32(8U, 0xffffffffU);
    write_u32(12U, 0xffffffffU);
    if (mcr::app::course_raster_best_covered_viewport(course, 640U, 460U)) {
        return fail("maps without referenced cells must not claim a content center");
    }
    return 0;
}

int test_navigation_start_avoids_empty_map_centroid() {
    constexpr std::size_t cells_per_row = 40U;
    constexpr std::size_t rows_per_patch = 29U;
    constexpr std::size_t cells_per_patch = cells_per_row * rows_per_patch;
    std::vector<std::byte> encoded(cells_per_patch * 2U * sizeof(std::uint32_t));
    mcr::formats::AsphaltDuellCoursePayloadView course;
    course.encoded = encoded;

    for (std::size_t patch = 0U; patch < 2U; ++patch) {
        const auto first_row = patch == 0U ? 100U : 300U;
        const auto first_column = patch == 0U ? 100 : 300;
        const auto first_cell = patch * cells_per_patch;
        for (std::size_t row_offset = 0U; row_offset < rows_per_patch;
             ++row_offset) {
            course.tile_map_rows[first_row + row_offset] = {
                first_column,
                first_column + static_cast<std::int32_t>(cells_per_row - 1U),
                (first_cell + row_offset * cells_per_row) *
                    sizeof(std::uint32_t),
                cells_per_row};
        }
    }

    const auto start = mcr::app::course_raster_best_covered_viewport(
        course, 640U, 460U);
    if (!start || *start != std::array<std::int32_t, 2U>{1600, 1602}) {
        return fail("navigation should select a tile-covered patch when the map centroid is empty");
    }
    return 0;
}

int test_raster_zoom_preserves_center() {
    mcr::app::CourseRasterView view{1000, 2000, 1.0};
    view.set_zoom(2.0, 640U, 460U);
    if (view.zoom != 2.0 || view.camera_x != 1160 || view.camera_y != 2115 ||
        view.extent(640U, 460U) != std::array<std::size_t, 2U>{320U, 230U}) {
        return fail("zooming in should retain the course point at the viewport center");
    }
    view.set_zoom(0.5, 640U, 460U);
    if (view.zoom != 0.5 || view.camera_x != 680 || view.camera_y != 1770 ||
        view.extent(640U, 460U) != std::array<std::size_t, 2U>{1280U, 920U}) {
        return fail("zooming out should preserve the same centered course point");
    }
    view.set_zoom(100.0, 640U, 460U);
    if (view.zoom != mcr::app::maximum_course_raster_zoom ||
        view.extent(640U, 460U) != std::array<std::size_t, 2U>{160U, 115U}) {
        return fail("course raster zoom should be clamped to its supported range");
    }
    return 0;
}

int test_overview_cell_recenters_detail_view() {
    mcr::app::CourseRasterView view{1000, 2000, 1.0};
    auto centered = mcr::app::course_raster_camera_for_overview_cell(
        5, 10U, 100U, 50U, 20U, 7U, view, 640U, 460U);
    if (!centered || *centered != std::array<std::int32_t, 2U>{88, 50}) {
        return fail("clicking an overview cell should center that course tile");
    }
    view.zoom = 2.0;
    centered = mcr::app::course_raster_camera_for_overview_cell(
        5, 10U, 100U, 50U, 20U, 7U, view, 640U, 460U);
    if (!centered || *centered != std::array<std::int32_t, 2U>{248, 165}) {
        return fail("overview recentering should preserve the selected zoom");
    }
    if (mcr::app::course_raster_camera_for_overview_cell(
            5, 10U, 100U, 50U, 100U, 7U, view, 640U, 460U) ||
        mcr::app::course_raster_camera_for_overview_cell(
            5, 510U, 100U, 50U, 20U, 7U, view, 640U, 460U)) {
        return fail("overview clicks outside map cells must be rejected");
    }
    return 0;
}

int test_overview_marker_tracks_raster_camera() {
    const auto marker = mcr::app::course_overview_marker_for_raster_camera(
        -232, 658, 640U, 460U, -5, 50U, 20U, 10U);
    if (!marker || std::abs((*marker)[0] - 0.525F) > 0.0001F ||
        std::abs((*marker)[1] - 0.55F) > 0.0001F) {
        return fail("the mini-map marker should follow the raster-linked camera center");
    }
    if (mcr::app::course_overview_marker_for_raster_camera(
            -10000, 658, 640U, 460U, -5, 50U, 20U, 10U) ||
        mcr::app::course_overview_marker_for_raster_camera(
            0, 0, 0U, 460U, -5, 50U, 20U, 10U)) {
        return fail("the mini-map should omit a marker outside valid map bounds");
    }
    return 0;
}

int test_minimap_pointer_selects_map_cell() {
    const auto rect = mcr::render::course_minimap_layout(1280, 800, 324U, 85U);
    if (!rect || rect->x != 984 || rect->y != 16 || rect->width != 280 ||
        rect->height != 73) {
        return fail("the course mini-map should preserve its map aspect in the window");
    }
    const auto top_left = mcr::render::course_minimap_cell_from_pointer(
        *rect, 324U, 85U, rect->x, rect->y);
    const auto middle = mcr::render::course_minimap_cell_from_pointer(
        *rect, 324U, 85U, rect->x + rect->width / 2,
        rect->y + rect->height / 2);
    if (!top_left || *top_left != std::array<std::size_t, 2U>{0U, 0U} ||
        !middle || *middle != std::array<std::size_t, 2U>{162U, 41U}) {
        return fail("mini-map clicks should identify the matching source tile cell");
    }
    if (mcr::render::course_minimap_cell_from_pointer(
            *rect, 324U, 85U, rect->x + rect->width, rect->y) ||
        mcr::render::course_minimap_cell_from_pointer(
            *rect, 324U, 85U, rect->x, rect->y - 1) ||
        mcr::render::course_minimap_cell_from_pointer(
            *rect, 0U, 85U, rect->x, rect->y)) {
        return fail("clicks outside the mini-map or an empty map must be rejected");
    }
    return 0;
}

int test_raster_drag_maps_screen_motion() {
    double remainder{};
    auto delta = mcr::app::course_raster_camera_delta_for_drag(
        30.0, 2.0, remainder);
    if (delta != -15 || remainder != 0.0) {
        return fail("dragging right should pan the course image right by 15 pixels");
    }
    delta = mcr::app::course_raster_camera_delta_for_drag(
        2.5, 4.0, remainder);
    if (delta != 0 || remainder != -0.625) {
        return fail("subpixel drag movement should be retained between events");
    }
    delta = mcr::app::course_raster_camera_delta_for_drag(
        2.5, 4.0, remainder);
    if (delta != -1 || remainder != -0.25) {
        return fail("retained drag movement should eventually pan one course pixel");
    }
    if (mcr::app::course_raster_camera_delta_for_drag(
            10.0, 0.0, remainder) != 0 || remainder != -0.25) {
        return fail("invalid drag scale should not alter the camera or remainder");
    }
    return 0;
}

} // namespace

int main() {
    if (test_confirmed_liga_stages() != 0) return 1;
    if (test_confirmed_stage_navigation() != 0) return 1;
    if (test_liga_stage_selector_hit_mapping() != 0) return 1;
    if (test_observed_camera_presets() != 0) return 1;
    if (test_map_content_navigation_start() != 0) return 1;
    if (test_navigation_start_avoids_empty_map_centroid() != 0) return 1;
    if (test_raster_zoom_preserves_center() != 0) return 1;
    if (test_overview_cell_recenters_detail_view() != 0) return 1;
    if (test_overview_marker_tracks_raster_camera() != 0) return 1;
    if (test_minimap_pointer_selects_map_cell() != 0) return 1;
    return test_raster_drag_maps_screen_motion();
}
