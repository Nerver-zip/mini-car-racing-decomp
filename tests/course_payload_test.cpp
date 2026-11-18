#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/render/free_camera.hpp"
#include "mcr/render/track_world_mesh.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <variant>
#include <vector>

namespace {

using mcr::formats::AsphaltDuellCourseErrorCode;
using mcr::formats::AsphaltDuellCourseParseResult;
using mcr::formats::AsphaltDuellCoursePayloadView;
using mcr::formats::decode_asphalt_duell_course_payload;
using mcr::render::TrackWorldMeshErrorCode;
using mcr::render::TrackWorldMeshResult;
using mcr::render::prepare_track_world_mesh;

constexpr std::size_t tile_map_cells_offset = 0x1000U;
constexpr std::size_t tile_map_bounds_offset = 0x1100U;
constexpr std::size_t tile_pattern_offset = 0x2100U;

void write_u16(std::vector<std::byte>& bytes, std::size_t offset,
               std::uint16_t value) {
    bytes[offset] = static_cast<std::byte>(value & 0xffU);
    bytes[offset + 1U] = static_cast<std::byte>((value >> 8U) & 0xffU);
}

void write_u32(std::vector<std::byte>& bytes, std::size_t offset,
               std::uint32_t value) {
    for (std::size_t i = 0; i < sizeof(value); ++i) {
        bytes[offset + i] =
            static_cast<std::byte>((value >> (8U * i)) & 0xffU);
    }
}

void write_float(std::vector<std::byte>& bytes, std::size_t offset,
                 float value) {
    write_u32(bytes, offset, std::bit_cast<std::uint32_t>(value));
}

[[nodiscard]] std::vector<std::byte> make_course() {
    constexpr std::size_t pointer_table = 0x200U;
    constexpr std::size_t geometry_base = 0x280U;
    constexpr std::size_t table_end = pointer_table + 4U;
    constexpr std::size_t grid_dimension_offset = geometry_base + 0x104U;
    constexpr std::size_t height_samples_offset = grid_dimension_offset + 4U;
    constexpr std::size_t metadata_offset = height_samples_offset + 4U * 4U;
    constexpr std::size_t aligned_metadata_offset = metadata_offset + 41U * 4U;
    constexpr std::size_t geometry_words_offset = aligned_metadata_offset;
    constexpr std::size_t vertices_offset = geometry_words_offset + 5U * 4U;
    constexpr std::size_t face_count_offset = vertices_offset + 3U * 12U;
    constexpr std::size_t faces_offset = face_count_offset + 4U;
    std::vector<std::byte> bytes(tile_pattern_offset + 4U);

    write_u32(bytes, 12U, static_cast<std::uint32_t>(tile_map_cells_offset));
    write_u32(bytes, 16U, static_cast<std::uint32_t>(tile_map_bounds_offset));
    write_u32(bytes, 20U, static_cast<std::uint32_t>(pointer_table));
    write_u32(bytes, 24U, 1U);
    write_u32(bytes, 28U, 32U);
    write_u32(bytes, pointer_table, 0xffffffffU);
    const auto relative = static_cast<std::int32_t>(
        geometry_base - (table_end - 0xf8U));
    write_u32(bytes, table_end + 4U, std::bit_cast<std::uint32_t>(relative));

    for (std::size_t slot = 0;
         slot < mcr::formats::asphalt_duell_course_start_slot_count; ++slot) {
        const auto xyz_offset = geometry_base + slot * 12U;
        write_float(bytes, xyz_offset, static_cast<float>(slot) + 0.25F);
        write_float(bytes, xyz_offset + 4U, -static_cast<float>(slot) - 0.5F);
        write_float(bytes, xyz_offset + 8U, static_cast<float>(slot) * 0.1F);
        write_float(bytes, geometry_base + 0xc0U + slot * 4U,
                    static_cast<float>(slot) * 0.125F);
    }

    write_u32(bytes, geometry_base + 0x100U, 0U);
    write_u32(bytes, grid_dimension_offset, 2U);
    write_float(bytes, height_samples_offset, 0.0F);
    write_float(bytes, height_samples_offset + 4U, 0.25F);
    write_float(bytes, height_samples_offset + 8U, 0.5F);
    write_float(bytes, height_samples_offset + 12U, 1.0F);
    for (std::size_t i = 0; i < 41U; ++i) {
        write_u32(bytes, metadata_offset + i * 4U,
                  static_cast<std::uint32_t>(0xdead0000U + i));
    }
    write_u32(bytes, geometry_words_offset, 0x7202U);
    write_u32(bytes, geometry_words_offset + 4U, 32U);
    write_float(bytes, geometry_words_offset + 8U, 0.9375F);
    write_float(bytes, geometry_words_offset + 12U, 15.0F);
    write_u32(bytes, geometry_words_offset + 16U, 3U);

    write_float(bytes, vertices_offset, 0.0F);
    write_float(bytes, vertices_offset + 4U, 0.0F);
    write_float(bytes, vertices_offset + 8U, 0.0F);
    write_float(bytes, vertices_offset + 12U, 1.0F);
    write_float(bytes, vertices_offset + 16U, 0.0F);
    write_float(bytes, vertices_offset + 20U, 0.0F);
    write_float(bytes, vertices_offset + 24U, 0.0F);
    write_float(bytes, vertices_offset + 28U, 1.0F);
    write_float(bytes, vertices_offset + 32U, 1.0F);

    write_u32(bytes, face_count_offset, 1U);
    write_u16(bytes, faces_offset, 0U);
    write_u16(bytes, faces_offset + 2U, 1U);
    write_u16(bytes, faces_offset + 4U, 2U);
    write_u16(bytes, faces_offset + 6U, 0xffffU);
    for (std::size_t i = 8U; i < 28U; ++i) {
        bytes[faces_offset + i] = static_cast<std::byte>(0xa0U + i);
    }

    for (std::size_t row = 0;
         row < mcr::formats::asphalt_duell_course_tile_map_row_count; ++row) {
        write_u32(bytes, tile_map_bounds_offset + row * 4U, 0xffffffffU);
    }
    constexpr std::size_t mapped_row = 120U;
    write_u32(bytes, tile_map_bounds_offset + mapped_row * 4U, 321U);
    write_u32(bytes, tile_map_bounds_offset + 0x800U + mapped_row * 4U,
              322U);
    write_u32(bytes, tile_map_cells_offset,
              static_cast<std::uint32_t>(tile_pattern_offset));
    write_u32(bytes, tile_map_cells_offset + 4U, 0xffffffffU);
    bytes[tile_pattern_offset] = std::byte{0x00};
    bytes[tile_pattern_offset + 1U] = std::byte{0xaa};
    bytes[tile_pattern_offset + 2U] = std::byte{0xbb};
    bytes[tile_pattern_offset + 3U] = std::byte{0xcc};
    return bytes;
}

[[nodiscard]] bool has_parse_error(const AsphaltDuellCourseParseResult& result,
                                   AsphaltDuellCourseErrorCode code) {
    const auto* error = std::get_if<mcr::formats::AsphaltDuellCourseError>(&result);
    return error != nullptr && error->code == code;
}

int test_course_terrain_ray_intersection() {
    mcr::render::TrackWorldMesh mesh;
    const auto make_vertex = [](std::array<float, 3> position) {
        mcr::render::TrackRenderVertex vertex;
        vertex.position = position;
        return vertex;
    };
    mesh.terrain_vertices = {
        make_vertex({-1.0F, -1.0F, 0.0F}),
        make_vertex({1.0F, -1.0F, 0.0F}),
        make_vertex({-1.0F, 1.0F, 0.0F}),
        make_vertex({1.0F, 1.0F, 0.0F}),
        make_vertex({-1.0F, -1.0F, -1.0F}),
        make_vertex({1.0F, -1.0F, -1.0F}),
        make_vertex({-1.0F, 1.0F, -1.0F}),
        make_vertex({1.0F, 1.0F, -1.0F}),
    };
    mesh.terrain_indices = {0U, 1U, 3U, 0U, 3U, 2U,
                            4U, 5U, 7U, 4U, 7U, 6U};
    mesh.triangle_vertices = {
        make_vertex({-2.0F, -2.0F, 1.0F}),
        make_vertex({2.0F, -2.0F, 1.0F}),
        make_vertex({0.0F, 2.0F, 1.0F}),
    };

    const auto hit = mcr::render::intersect_course_terrain_ray(
        mesh, {0.25, -0.25, 2.0}, {0.0, 0.0, -1.0});
    if (!hit || std::abs((*hit)[0] - 0.25) > 1.0e-9 ||
        std::abs((*hit)[1] + 0.25) > 1.0e-9 ||
        std::abs((*hit)[2]) > 1.0e-9) {
        return 31;
    }
    if (mcr::render::intersect_course_terrain_ray(
            mesh, {2.0, 0.0, 2.0}, {0.0, 0.0, -1.0}) ||
        mcr::render::intersect_course_terrain_ray(
            mesh, {0.25, -0.25, 2.0}, {0.0, 0.0, 1.0})) {
        return 32;
    }
    const auto heightfield_hit = mcr::render::intersect_course_surface_ray(
        mesh, {0.0, 0.0, 2.0}, {0.0, 0.0, -1.0}, false);
    const auto face_hit = mcr::render::intersect_course_surface_ray(
        mesh, {0.0, 0.0, 2.0}, {0.0, 0.0, -1.0}, true);
    if (!heightfield_hit ||
        heightfield_hit->surface != mcr::render::CourseSurfaceKind::heightfield ||
        std::abs(heightfield_hit->position[2]) > 1.0e-9 || !face_hit ||
        face_hit->surface != mcr::render::CourseSurfaceKind::course_faces ||
        std::abs(face_hit->position[2] - 1.0) > 1.0e-9) {
        return 34;
    }
    const auto terrain_only_hit = mcr::render::intersect_course_surface_ray(
        mesh, {-0.75, 0.75, 2.0}, {0.0, 0.0, -1.0}, true);
    if (!terrain_only_hit ||
        terrain_only_hit->surface != mcr::render::CourseSurfaceKind::heightfield ||
        std::abs(terrain_only_hit->position[2]) > 1.0e-9) {
        return 36;
    }
    if (mcr::render::intersect_course_surface_ray(
            mesh, {3.0, 0.0, 2.0}, {0.0, 0.0, -1.0}, true) ||
        mcr::render::intersect_course_surface_ray(
            mesh, {0.0, 0.0, 2.0}, {0.0, 0.0, 1.0}, true)) {
        return 35;
    }
    return 0;
}

} // namespace

int main() {
    if (test_course_terrain_ray_intersection() != 0) return 33;
    const auto bytes = make_course();
    const auto parsed = decode_asphalt_duell_course_payload(bytes);
    const auto* course = std::get_if<AsphaltDuellCoursePayloadView>(&parsed);
    if (course == nullptr || course->header_words[5] != 0x200U ||
        course->height_grid_dimension != 2U || course->opaque_prefix_record_count != 0U ||
        course->height_sample(1U, 1U) != 1.0F || course->height_sample(2U, 0U) ||
        course->world_half_extent() != 15.0F || course->face_grid_dimension() != 32U ||
        course->face_grid_cell_size() != 0.9375F || course->vertex_count != 3U ||
        course->face_count != 1U) {
        return 1;
    }
    const auto start0 = course->start_slot(0U);
    const auto start7 = course->start_slot(7U);
    if (course->start_grid_offset != 0x280U || !start0 || !start7 ||
        start0->position.x != 0.25F || start0->position.y != -0.5F ||
        start0->position.z != 0.0F || start0->yaw != 0.0F ||
        start7->position.x != 7.25F || start7->position.y != -7.5F ||
        start7->position.z != 0.7F || start7->yaw != 0.875F ||
        course->start_slot(mcr::formats::asphalt_duell_course_start_slot_count)) {
        return 37;
    }
    const auto row = course->tile_map_row(120U);
    const auto pattern = course->tile_pattern(120U, 321);
    if (course->tile_map_cell_count != 2U || !row || !row->has_cells() ||
        row->minimum_column != 321 || row->maximum_column != 322 ||
        row->cell_count != 2U || !pattern ||
        pattern->resource_offset != 0x2100U ||
        pattern->encoded.size() != 4U || pattern->encoded[1] != std::byte{0xaa} ||
        course->tile_pattern(120U, 322) || course->tile_pattern(119U, 321) ||
        course->tile_map_row(mcr::formats::asphalt_duell_course_tile_map_row_count)) {
        return 2;
    }
    if (course->metadata_words.front() != 0xdead0000U ||
        course->geometry_words[0] != 0x7202U) {
        return 3;
    }
    const auto vertex = course->vertex(2U);
    const auto face = course->face(0U);
    if (!vertex || vertex->x != 0.0F || vertex->y != 1.0F || vertex->z != 1.0F ||
        course->vertex(3U) || !face ||
        face->index_words != std::array<std::int16_t, 4>{0, 1, 2, -1} ||
        face->opaque_fields.size() != 20U || face->opaque_fields.front() != std::byte{0xa8}) {
        return 4;
    }

    const auto prepared = prepare_track_world_mesh(*course);
    const auto* world = std::get_if<mcr::render::TrackWorldMesh>(&prepared);
    if (world == nullptr) return 5;
    const auto generated_saddle_center =
        mcr::render::sample_course_terrain_height(*world, {-7.5, -7.5});
    const auto generated_saddle_off_center =
        mcr::render::sample_course_terrain_height(*world, {-11.25, -3.75});
    if (world->terrain_vertices.size() != 25U ||
        world->terrain_indices.size() != 96U ||
        !std::equal(world->terrain_indices.begin(),
                    world->terrain_indices.begin() + 6,
                    std::array<std::uint32_t, 6>{0, 1, 6, 0, 6, 5}.begin()) ||
        world->terrain_triangle_count != 32U || world->triangle_vertices.size() != 3U ||
        world->minimum_elevation != 0.0F || world->maximum_elevation != 1.0F ||
        world->minimum[0] != -15.0 || world->maximum[0] != 1.0 ||
        world->terrain_vertices[12U].position !=
            std::array<float, 3>{-7.5F, -7.5F, 0.4375F} ||
        world->terrain_vertices[16U].position !=
            std::array<float, 3>{-11.25F, -3.75F, 0.484375F} ||
        !generated_saddle_center ||
        std::abs(*generated_saddle_center - 0.4375) > 1.0e-9 ||
        !generated_saddle_off_center ||
        std::abs(*generated_saddle_off_center - 0.484375) > 1.0e-9) {
        return 5;
    }

    mcr::render::TrackWorldMesh overlay_world;
    overlay_world.terrain_vertices.resize(4U);
    overlay_world.terrain_vertices[0U].position = {0.0F, 0.0F, 0.0F};
    overlay_world.terrain_vertices[1U].position = {1.0F, 0.0F, 0.0F};
    overlay_world.terrain_vertices[2U].position = {0.0F, 1.0F, 0.0F};
    overlay_world.terrain_vertices[3U].position = {1.0F, 1.0F, 0.0F};
    for (auto& terrain_vertex : overlay_world.terrain_vertices) {
        terrain_vertex.color = {0.25F, 0.25F, 0.25F};
    }
    overlay_world.triangle_vertices.resize(3U);
    overlay_world.triangle_vertices[0U].position = {0.5F, 0.5F, 0.0F};
    overlay_world.triangle_vertices[1U].position = {1.5F, 0.5F, 0.0F};
    overlay_world.triangle_vertices[2U].position = {0.5F, 1.5F, 0.0F};
    mcr::render::AsphaltDuellCourseTileMapOverview tile_overview;
    tile_overview.width = 2U;
    tile_overview.height = 2U;
    tile_overview.pixels = {0xf800U, 0x07e0U, 0x001fU, 0xffffU};
    tile_overview.tile_cell_coverage = {1U, 1U, 0U, 1U};
    tile_overview.referenced_tile_cells = 3U;
    tile_overview.empty_pattern_reference_cells = 1U;
    const auto overlay_stats = mcr::render::apply_course_tile_map_projection(
        overlay_world, tile_overview);
    if (!overlay_stats || overlay_stats->vertices_with_tile_data != 3U ||
        overlay_stats->vertices_without_tile_data != 1U ||
        overlay_world.terrain_vertices[0U].course_tile_color !=
            std::array<float, 3>{1.0F, 0.0F, 0.0F} ||
        overlay_world.terrain_vertices[1U].course_tile_color !=
            std::array<float, 3>{0.0F, 1.0F, 0.0F} ||
        overlay_world.terrain_vertices[0U].course_tile_coverage != 1.0F ||
        overlay_world.terrain_vertices[2U].course_tile_coverage != 0.0F ||
        overlay_world.terrain_vertices[0U].course_tile_uv !=
            std::array<float, 2>{0.0F, 0.0F} ||
        overlay_world.terrain_vertices[3U].course_tile_uv !=
            std::array<float, 2>{1.0F, 1.0F} ||
        overlay_world.terrain_vertices[2U].course_tile_texture_coverage != 1.0F ||
        overlay_world.terrain_vertices[3U].course_tile_color !=
            std::array<float, 3>{1.0F, 1.0F, 1.0F} ||
        overlay_stats->face_vertices_with_tile_texture != 0U ||
        overlay_world.triangle_vertices[0U].course_tile_texture_coverage != 0.0F) {
        return 18;
    }
    auto affine_overview = tile_overview;
    affine_overview.minimum_column = 10;
    affine_overview.minimum_row = 20U;
    affine_overview.tile_texture_width = 32U;
    affine_overview.tile_texture_height = 32U;
    affine_overview.tile_texture_pixels_per_cell = 16U;
    affine_overview.tile_texture_pixels.assign(32U * 32U, 0x7befU);
    mcr::render::CourseTileWorldProjection affine_projection;
    affine_projection.world_center = {0.5, 0.5};
    affine_projection.texture_center = {16.0, 16.0};
    affine_projection.world_to_texture = {8.0, 0.0, 0.0, 8.0};
    affine_projection.alignment_f1 = 0.9;
    auto affine_world = overlay_world;
    const auto affine_overlay_stats =
        mcr::render::apply_course_tile_map_projection(
            affine_world, affine_overview, &affine_projection);
    if (!affine_overlay_stats ||
        affine_overlay_stats->vertices_with_tile_data != 3U ||
        affine_overlay_stats->vertices_without_tile_data != 1U ||
        affine_world.terrain_vertices[0U].course_tile_uv !=
            std::array<float, 2>{0.375F, 0.375F} ||
        affine_world.terrain_vertices[1U].course_tile_uv !=
            std::array<float, 2>{0.625F, 0.375F} ||
        affine_world.terrain_vertices[2U].course_tile_uv !=
            std::array<float, 2>{0.375F, 0.625F} ||
        affine_world.terrain_vertices[3U].course_tile_uv !=
            std::array<float, 2>{0.625F, 0.625F} ||
        affine_world.terrain_vertices[2U].course_tile_texture_coverage != 1.0F ||
        affine_overlay_stats->face_vertices_with_tile_texture != 3U ||
        affine_overlay_stats->face_vertices_without_tile_texture != 0U ||
        affine_world.triangle_vertices[0U].course_tile_uv !=
            std::array<float, 2>{0.5F, 0.5F} ||
        affine_world.triangle_vertices[1U].course_tile_uv !=
            std::array<float, 2>{0.75F, 0.5F} ||
        affine_world.triangle_vertices[2U].course_tile_uv !=
            std::array<float, 2>{0.5F, 0.75F} ||
        affine_world.triangle_vertices[1U].course_tile_texture_coverage != 1.0F) {
        return 25;
    }
    const auto affine_camera_pose =
        mcr::render::make_inferred_course_free_camera_pose(
            affine_world, affine_overview, {168, 328}, 16U, 16U,
            &affine_projection);
    const auto affine_raster_camera = affine_camera_pose
        ? mcr::render::make_inferred_course_raster_camera_position(
              affine_world, affine_overview,
              {(*affine_camera_pose)[0], (*affine_camera_pose)[1],
               (*affine_camera_pose)[2]},
              16U, 16U, &affine_projection)
        : std::nullopt;
    if (!affine_camera_pose ||
        std::abs((*affine_camera_pose)[0] - 0.5) > 1.0e-9 ||
        std::abs((*affine_camera_pose)[1] - 0.5) > 1.0e-9 ||
        std::abs((*affine_camera_pose)[2] - 8.0) > 1.0e-9 ||
        !affine_raster_camera || (*affine_raster_camera)[0] != 168 ||
        (*affine_raster_camera)[1] != 328) {
        return 26;
    }

    mcr::render::TrackWorldMesh heading_world;
    const auto make_heading_vertex = [](std::array<float, 3> position) {
        mcr::render::TrackRenderVertex vertex;
        vertex.position = position;
        return vertex;
    };
    heading_world.terrain_vertices = {
        make_heading_vertex({-1.0F, -1.0F, 0.0F}),
        make_heading_vertex({1.0F, -1.0F, 0.0F}),
        make_heading_vertex({-1.0F, 1.0F, 0.0F}),
        make_heading_vertex({1.0F, 1.0F, 0.0F}),
    };
    for (const auto center_x : {-1.0F, -0.5F, 0.0F, 0.5F, 1.0F}) {
        heading_world.triangle_vertices.push_back(
            make_heading_vertex({center_x - 0.2F, -0.1F, 0.0F}));
        heading_world.triangle_vertices.push_back(
            make_heading_vertex({center_x + 0.2F, -0.1F, 0.0F}));
        heading_world.triangle_vertices.push_back(
            make_heading_vertex({center_x, 0.2F, 0.0F}));
    }
    mcr::render::AsphaltDuellCourseTileMapOverview heading_overview;
    heading_overview.width = 3U;
    heading_overview.height = 2U;
    heading_overview.tile_texture_width = 48U;
    heading_overview.tile_texture_height = 32U;
    heading_overview.tile_texture_pixels_per_cell = 16U;
    heading_overview.pixels.assign(6U, 0U);
    heading_overview.tile_cell_coverage.assign(6U, 1U);
    mcr::render::CourseTileWorldProjection heading_projection;
    heading_projection.world_center = {0.0, 0.0};
    heading_projection.texture_center = {16.0, 16.0};
    heading_projection.world_to_texture = {8.0, 0.0, 0.0, 8.0};
    heading_projection.alignment_f1 = 0.9;
    const auto road_aligned_pose =
        mcr::render::make_inferred_course_free_camera_pose(
            heading_world, heading_overview, {8, 8}, 16U, 16U,
            &heading_projection);
    const auto map_axis_pose =
        mcr::render::make_inferred_course_free_camera_pose(
            heading_world, heading_overview, {8, 8}, 16U, 16U,
            &heading_projection, mcr::render::CourseFreeCameraPreset::survey,
            false);
    if (!road_aligned_pose || !map_axis_pose) return 37;
    if (std::abs((*road_aligned_pose)[0]) > 1.0e-9 ||
        std::abs((*road_aligned_pose)[1]) > 1.0e-9) return 38;
    if (std::abs((*road_aligned_pose)[3]) > 1.0e-6) return 39;
    if (std::abs((*map_axis_pose)[3] - 90.0) > 1.0e-6) return 40;

    mcr::render::TrackWorldMesh fit_mesh;
    const auto fit_vertex = [](float x, float y) {
        mcr::render::TrackRenderVertex vertex;
        vertex.position = {x, y, 0.0F};
        return vertex;
    };
    fit_mesh.triangle_vertices = {
        fit_vertex(-2.0F, -1.0F), fit_vertex(2.0F, -1.0F),
        fit_vertex(2.0F, 1.0F), fit_vertex(-2.0F, -1.0F),
        fit_vertex(2.0F, 1.0F), fit_vertex(-2.0F, 1.0F),
    };
    mcr::render::AsphaltDuellCourseTileMapOverview fit_overview;
    fit_overview.width = 32U;
    fit_overview.height = 16U;
    fit_overview.tile_texture_width = 512U;
    fit_overview.tile_texture_height = 256U;
    fit_overview.tile_texture_pixels_per_cell = 16U;
    fit_overview.tile_texture_pixels.assign(512U * 256U, 0x0000U);
    for (std::size_t y = 11U * 8U; y < 21U * 8U; ++y) {
        for (std::size_t x = 12U * 8U; x < 52U * 8U; ++x) {
            fit_overview.tile_texture_pixels[y * 512U + x] = 0x7befU;
        }
    }
    const auto estimated_projection =
        mcr::render::estimate_course_tile_world_projection(
            fit_mesh, fit_overview);
    if (!estimated_projection ||
        estimated_projection->alignment_f1 < 0.8 ||
        std::abs(estimated_projection->world_center[0]) > 0.1 ||
        std::abs(estimated_projection->world_center[1]) > 0.1) {
        return 27;
    }
    auto dark_asphalt_overview = fit_overview;
    std::fill(dark_asphalt_overview.tile_texture_pixels.begin(),
              dark_asphalt_overview.tile_texture_pixels.end(), 0x0000U);
    for (std::size_t y = 11U * 8U; y < 21U * 8U; ++y) {
        for (std::size_t x = 12U * 8U; x < 52U * 8U; ++x) {
            dark_asphalt_overview.tile_texture_pixels[y * 512U + x] =
                0x2965U;
        }
    }
    const auto dark_asphalt_projection =
        mcr::render::estimate_course_tile_world_projection(
            fit_mesh, dark_asphalt_overview);
    if (!dark_asphalt_projection ||
        dark_asphalt_projection->alignment_f1 < 0.8 ||
        std::abs(dark_asphalt_projection->world_center[0]) > 0.1 ||
        std::abs(dark_asphalt_projection->world_center[1]) > 0.1) {
        return 28;
    }
    const auto inferred_camera_pose =
        mcr::render::make_inferred_course_free_camera_pose(
            overlay_world, tile_overview, {0, 0}, 16U, 16U);
    if (!inferred_camera_pose ||
        std::abs((*inferred_camera_pose)[0] - 0.25) > 1.0e-9 ||
        std::abs((*inferred_camera_pose)[1] - 0.25) > 1.0e-9 ||
        std::abs((*inferred_camera_pose)[2] - 8.0) > 1.0e-9 ||
        (*inferred_camera_pose)[3] != 0.0 ||
        (*inferred_camera_pose)[4] != -52.0 ||
        mcr::render::make_inferred_course_free_camera_pose(
            overlay_world, tile_overview, {1024, 1024}, 16U, 16U) ||
        mcr::render::make_inferred_course_free_camera_pose(
            overlay_world, tile_overview, {0, 16}, 16U, 16U)) {
        return 19;
    }
    const auto low_angle_camera_pose =
        mcr::render::make_inferred_course_free_camera_pose(
            overlay_world, tile_overview, {0, 0}, 16U, 16U, nullptr,
            mcr::render::CourseFreeCameraPreset::low_angle);
    if (!low_angle_camera_pose ||
        std::abs((*low_angle_camera_pose)[0] - 0.25) > 1.0e-9 ||
        std::abs((*low_angle_camera_pose)[1] - 0.25) > 1.0e-9 ||
        std::abs((*low_angle_camera_pose)[2] - 2.5) > 1.0e-9 ||
        (*low_angle_camera_pose)[3] != 0.0 ||
        (*low_angle_camera_pose)[4] != -34.0) {
        return 29;
    }
    auto raised_course_world = overlay_world;
    raised_course_world.triangle_vertices[0U].position = {-1.0F, -1.0F, 3.0F};
    raised_course_world.triangle_vertices[1U].position = {2.0F, -1.0F, 3.0F};
    raised_course_world.triangle_vertices[2U].position = {-1.0F, 2.0F, 3.0F};
    const auto raised_low_angle_pose =
        mcr::render::make_inferred_course_free_camera_pose(
            raised_course_world, tile_overview, {0, 0}, 16U, 16U, nullptr,
            mcr::render::CourseFreeCameraPreset::low_angle);
    const auto raised_survey_pose =
        mcr::render::make_inferred_course_free_camera_pose(
            raised_course_world, tile_overview, {0, 0}, 16U, 16U);
    const auto terrain_only_low_angle_pose =
        mcr::render::make_inferred_course_free_camera_pose(
            raised_course_world, tile_overview, {0, 0}, 16U, 16U, nullptr,
            mcr::render::CourseFreeCameraPreset::low_angle, false);
    if (!raised_low_angle_pose ||
        std::abs((*raised_low_angle_pose)[2] - 5.5) > 1.0e-9 ||
        !raised_survey_pose ||
        std::abs((*raised_survey_pose)[2] - 11.0) > 1.0e-9 ||
        !terrain_only_low_angle_pose ||
        std::abs((*terrain_only_low_angle_pose)[2] - 2.5) > 1.0e-9) {
        return 40;
    }
    auto sloped_world = overlay_world;
    sloped_world.terrain_vertices[0U].position[2] = 0.0F;
    sloped_world.terrain_vertices[1U].position[2] = 1.0F;
    sloped_world.terrain_vertices[2U].position[2] = 2.0F;
    sloped_world.terrain_vertices[3U].position[2] = 3.0F;
    const auto terrain_sample =
        mcr::render::sample_course_terrain_height(sloped_world, {0.25, 0.75});
    if (!terrain_sample || std::abs(*terrain_sample - 1.75) > 1.0e-9 ||
        mcr::render::sample_course_terrain_height(sloped_world, {-0.01, 0.5}) ||
        mcr::render::sample_course_terrain_height(
            sloped_world, {std::numeric_limits<double>::infinity(), 0.5})) {
        return 30;
    }
    auto saddle_world = overlay_world;
    saddle_world.terrain_vertices[0U].position[2] = 0.0F;
    saddle_world.terrain_vertices[1U].position[2] = 0.0F;
    saddle_world.terrain_vertices[2U].position[2] = 0.0F;
    saddle_world.terrain_vertices[3U].position[2] = 2.0F;
    const auto lower_triangle_sample =
        mcr::render::sample_course_terrain_height(saddle_world, {0.25, 0.75});
    const auto upper_triangle_sample =
        mcr::render::sample_course_terrain_height(saddle_world, {0.75, 0.25});
    const auto shared_diagonal_sample =
        mcr::render::sample_course_terrain_height(saddle_world, {0.5, 0.5});
    if (!lower_triangle_sample ||
        std::abs(*lower_triangle_sample - 0.5) > 1.0e-9 ||
        !upper_triangle_sample ||
        std::abs(*upper_triangle_sample - 0.5) > 1.0e-9 ||
        !shared_diagonal_sample ||
        std::abs(*shared_diagonal_sample - 1.0) > 1.0e-9) {
        return 37;
    }
    const auto make_surface_vertex = [](std::array<float, 3> position) {
        mcr::render::TrackRenderVertex vertex;
        vertex.position = position;
        return vertex;
    };
    saddle_world.triangle_vertices = {
        make_surface_vertex({0.0F, 0.0F, 1.0F}),
        make_surface_vertex({0.5F, 0.0F, 1.0F}),
        make_surface_vertex({0.0F, 1.0F, 1.0F}),
    };
    const auto terrain_only_surface =
        mcr::render::sample_course_surface_height(
            saddle_world, {0.25, 0.25}, false);
    const auto face_surface = mcr::render::sample_course_surface_height(
        saddle_world, {0.25, 0.25}, true);
    const auto heightfield_fallback =
        mcr::render::sample_course_surface_height(
            saddle_world, {0.75, 0.25}, true);
    if (!terrain_only_surface ||
        std::abs(*terrain_only_surface - 0.5) > 1.0e-9 ||
        !face_surface || std::abs(*face_surface - 1.0) > 1.0e-9 ||
        !heightfield_fallback ||
        std::abs(*heightfield_fallback - 0.5) > 1.0e-9) {
        return 38;
    }
    mcr::render::AsphaltDuellCourseTileMapOverview landscape_overview;
    landscape_overview.width = 2U;
    landscape_overview.height = 1U;
    landscape_overview.pixels = {0xf800U, 0x07e0U};
    landscape_overview.tile_cell_coverage = {1U, 1U};
    const auto landscape_camera_pose =
        mcr::render::make_inferred_course_free_camera_pose(
            overlay_world, landscape_overview, {0, 0}, 16U, 16U);
    if (!landscape_camera_pose ||
        std::abs((*landscape_camera_pose)[0] - 0.25) > 1.0e-9 ||
        std::abs((*landscape_camera_pose)[1] - 0.5) > 1.0e-9 ||
        std::abs((*landscape_camera_pose)[2] - 8.0) > 1.0e-9 ||
        (*landscape_camera_pose)[3] != 90.0 ||
        (*landscape_camera_pose)[4] != -75.0) {
        return 23;
    }
    mcr::render::AsphaltDuellCourseTileMapOverview portrait_overview;
    portrait_overview.width = 1U;
    portrait_overview.height = 2U;
    portrait_overview.pixels = {0xf800U, 0x07e0U};
    portrait_overview.tile_cell_coverage = {1U, 1U};
    const auto portrait_camera_pose =
        mcr::render::make_inferred_course_free_camera_pose(
            overlay_world, portrait_overview, {0, 0}, 16U, 16U);
    if (!portrait_camera_pose ||
        (*portrait_camera_pose)[3] != 0.0 ||
        (*portrait_camera_pose)[4] != -75.0) {
        return 24;
    }
    tile_overview.minimum_column = 10;
    tile_overview.minimum_row = 20U;
    tile_overview.pixels[2U] =
        mcr::render::asphalt_duell_overview_empty_reference_pixel;
    const auto map_surface_stats =
        mcr::render::apply_course_tile_map_grid_surface(
            overlay_world, tile_overview);
    if (!map_surface_stats || map_surface_stats->cells != 4U ||
        map_surface_stats->referenced_cells != 3U ||
        map_surface_stats->empty_reference_cells != 1U ||
        overlay_world.course_map_vertices.size() != 16U ||
        overlay_world.course_map_indices !=
            std::vector<std::uint32_t>{0U, 1U, 2U, 0U, 2U, 3U,
                                       4U, 5U, 6U, 4U, 6U, 7U,
                                       8U, 9U, 10U, 8U, 10U, 11U,
                                       12U, 13U, 14U, 12U, 14U, 15U} ||
        overlay_world.course_map_vertices[0U].position !=
            std::array<float, 3>{-1.0F, 1.0F, 0.0F} ||
        overlay_world.course_map_vertices[0U].course_tile_uv !=
            std::array<float, 2>{0.0F, 0.0F} ||
        overlay_world.course_map_vertices[2U].course_tile_uv !=
            std::array<float, 2>{0.5F, 0.5F} ||
        overlay_world.course_map_vertices[8U].course_tile_color !=
            std::array<float, 3>{1.0F, 0.0F, 1.0F}) {
        return 20;
    }
    const auto map_camera_pose =
        mcr::render::make_course_tile_map_camera_pose(
            tile_overview, {168, 328}, 16U, 16U);
    if (!map_camera_pose ||
        std::abs((*map_camera_pose)[0] - 0.0) > 1.0e-9 ||
        std::abs((*map_camera_pose)[1] - 0.0) > 1.0e-9 ||
        std::abs((*map_camera_pose)[2] - std::sqrt(3.0) / 2.0) > 1.0e-9 ||
        (*map_camera_pose)[3] != 90.0 || (*map_camera_pose)[4] != -90.0 ||
        mcr::render::make_course_tile_map_camera_pose(
            tile_overview, {1024, 1024}, 16U, 16U)) {
        return 21;
    }
    const auto shifted_origin_pose =
        mcr::render::make_inferred_course_free_camera_pose(
            overlay_world, tile_overview, {168, 328}, 16U, 16U);
    const auto inferred_raster_camera = shifted_origin_pose
        ? mcr::render::make_inferred_course_raster_camera_position(
              overlay_world, tile_overview,
              {(*shifted_origin_pose)[0], (*shifted_origin_pose)[1],
               (*shifted_origin_pose)[2]},
              16U, 16U)
        : std::nullopt;
    if (!inferred_raster_camera || (*inferred_raster_camera)[0] != 168 ||
        (*inferred_raster_camera)[1] != 328 ||
        mcr::render::make_inferred_course_raster_camera_position(
            overlay_world, tile_overview,
            {std::numeric_limits<double>::infinity(), 0.5, 8.0}, 16U, 16U)) {
        return 22;
    }

    auto bad_header = bytes;
    bad_header.resize(12U);
    if (!has_parse_error(decode_asphalt_duell_course_payload(bad_header),
                         AsphaltDuellCourseErrorCode::truncated_header)) {
        return 6;
    }
    auto bad_table = bytes;
    write_u32(bad_table, 20U, std::numeric_limits<std::uint32_t>::max());
    if (!has_parse_error(decode_asphalt_duell_course_payload(bad_table),
                         AsphaltDuellCourseErrorCode::invalid_pointer_table)) {
        return 7;
    }
    auto bad_relative = bytes;
    write_u32(bad_relative, 0x208U, 0x7fffffffU);
    if (!has_parse_error(decode_asphalt_duell_course_payload(bad_relative),
                         AsphaltDuellCourseErrorCode::invalid_geometry_relative_offset)) {
        return 8;
    }

    auto bad_map_bounds = bytes;
    write_u32(bad_map_bounds, 16U, std::numeric_limits<std::uint32_t>::max());
    if (!has_parse_error(
            decode_asphalt_duell_course_payload(bad_map_bounds),
            AsphaltDuellCourseErrorCode::invalid_course_tile_map_bounds)) {
        return 9;
    }
    auto short_map_cells = bytes;
    write_u32(short_map_cells,
              tile_map_bounds_offset + 120U * 4U, 321U);
    write_u32(short_map_cells,
              tile_map_bounds_offset + 0x800U + 120U * 4U,
              0x7fffffffU);
    if (!has_parse_error(
            decode_asphalt_duell_course_payload(short_map_cells),
            AsphaltDuellCourseErrorCode::truncated_course_tile_map_cells)) {
        return 10;
    }
    auto bad_tile_pattern = bytes;
    write_u32(bad_tile_pattern, tile_map_cells_offset, 0x3000U);
    if (!has_parse_error(
            decode_asphalt_duell_course_payload(bad_tile_pattern),
            AsphaltDuellCourseErrorCode::
                course_tile_pattern_offset_out_of_bounds)) {
        return 11;
    }
    auto bad_indices = bytes;
    write_u16(bad_indices, course->faces_offset, 3U);
    if (!has_parse_error(decode_asphalt_duell_course_payload(bad_indices),
                         AsphaltDuellCourseErrorCode::face_index_out_of_range)) {
        return 8;
    }
    auto non_finite_height = bytes;
    write_u32(non_finite_height, course->height_samples_offset,
              std::bit_cast<std::uint32_t>(std::numeric_limits<float>::quiet_NaN()));
    const auto non_finite_parse = decode_asphalt_duell_course_payload(non_finite_height);
    const auto* non_finite_course =
        std::get_if<AsphaltDuellCoursePayloadView>(&non_finite_parse);
    if (non_finite_course == nullptr) return 12;
    const auto non_finite_mesh = prepare_track_world_mesh(*non_finite_course);
    const auto* mesh_error = std::get_if<mcr::render::TrackWorldMeshError>(&non_finite_mesh);
    if (mesh_error == nullptr ||
        mesh_error->code != TrackWorldMeshErrorCode::non_finite_height_sample) {
        return 13;
    }

    mcr::render::FreeCamera camera;
    camera.reset();
    const auto initial_position = camera.position();
    camera.move(1.0F, 0.0F, 0.0F, 1.0F, false);
    const auto moved_position = camera.position();
    if (initial_position == moved_position || moved_position[1] <= initial_position[1]) {
        return 14;
    }
    camera.set_pose({0.0, 0.0, 10.0}, 90.0, -90.0);
    camera.move(1.0F, 0.0F, 0.0F, 0.1F, false, true);
    const auto map_forward_position = camera.position();
    camera.move(0.0F, 1.0F, 0.0F, 0.1F, false, true);
    const auto map_right_position = camera.position();
    if (std::abs(map_forward_position[0]) > 1.0e-6 ||
        std::abs(map_forward_position[1] - 0.6) > 1.0e-6 ||
        std::abs(map_forward_position[2] - 10.0) > 1.0e-6 ||
        std::abs(map_right_position[0] - 0.6) > 1.0e-6 ||
        std::abs(map_right_position[1] - 0.6) > 1.0e-6) {
        return 22;
    }
    camera.look(10.0F, -10000.0F);
    if (camera.pitch_degrees() != 89.0) return 15;
    const auto matrices = camera.matrices(1280, 800);
    for (const auto value : matrices.view) {
        if (!std::isfinite(value)) return 16;
    }
    camera.set_pose({0.0, 0.0, 0.0}, 0.0, 0.0);
    const auto center_ray =
        camera.ray_direction_for_pixel(49.5, 49.5, 100, 100);
    const auto right_ray =
        camera.ray_direction_for_pixel(99.5, 49.5, 100, 100);
    const auto upper_ray =
        camera.ray_direction_for_pixel(49.5, 0.0, 100, 100);
    if (!center_ray || std::abs((*center_ray)[0] - 1.0) > 1.0e-9 ||
        std::abs((*center_ray)[1]) > 1.0e-9 ||
        std::abs((*center_ray)[2]) > 1.0e-9 || !right_ray ||
        (*right_ray)[1] >= 0.0 || !upper_ray || (*upper_ray)[2] <= 0.0) {
        return 34;
    }
    if (camera.ray_direction_for_pixel(-1.0, 50.0, 100, 100) ||
        camera.ray_direction_for_pixel(
            50.0, 50.0, 0, 100)) {
        return 35;
    }
    camera.set_pose({0.0, 0.0, 0.0}, 90.0, -30.0);
    const auto yawed_center_ray =
        camera.ray_direction_for_pixel(49.5, 49.5, 100, 100);
    const auto yawed_upper_ray =
        camera.ray_direction_for_pixel(49.5, 0.0, 100, 100);
    if (!yawed_center_ray || !yawed_upper_ray ||
        std::abs((*yawed_center_ray)[0]) > 1.0e-9 ||
        (*yawed_center_ray)[1] <= 0.0 || (*yawed_center_ray)[2] >= 0.0 ||
        std::abs((*yawed_upper_ray)[0]) > 1.0e-9 ||
        (*yawed_upper_ray)[1] <= (*yawed_center_ray)[1] ||
        (*yawed_upper_ray)[2] <= (*yawed_center_ray)[2]) {
        return 36;
    }
    camera.reset();
    if (camera.position() != initial_position || camera.yaw_degrees() != 90.0 ||
        camera.pitch_degrees() != -32.0) {
        return 17;
    }

    // Full course tail decode: minimap slice, interactive prefix record, face grid, checkpoint tail.
    {
        std::vector<std::byte> full_bytes(0x5000U);
        constexpr std::size_t ptr_tbl = 0x100U;
        constexpr std::size_t tbl_end = ptr_tbl + 4U;
        constexpr std::size_t gbase = 0x220U;
        constexpr std::size_t rec_off = gbase + 0x104U;
        constexpr std::size_t hdim_off = rec_off + 28U;
        constexpr std::size_t hsamp_off = hdim_off + 4U;
        constexpr std::size_t meta_off = hsamp_off + 4U * 4U;
        constexpr std::size_t gwords_off = meta_off + 41U * 4U;
        constexpr std::size_t verts_off = gwords_off + 5U * 4U;
        constexpr std::size_t fcnt_off = verts_off + 3U * 12U;
        constexpr std::size_t faces_off = fcnt_off + 4U;
        constexpr std::size_t fg_off = faces_off + 28U;
        constexpr std::size_t fg_tot_off = fg_off + 1U * 6U;
        constexpr std::size_t fg_idx_off = fg_tot_off + 4U;
        constexpr std::size_t cp_off = (fg_idx_off + 2U + 3U) & ~std::size_t{3U};
        constexpr std::size_t cpg_off = cp_off + 12U + 60U;
        constexpr std::size_t cpg_tot_off = cpg_off + 1U * 6U;
        constexpr std::size_t cpg_idx_off = cpg_tot_off + 4U;
        constexpr std::size_t cells_off = (cpg_idx_off + 2U + 3U) & ~std::size_t{3U};
        constexpr std::size_t bounds_off = cells_off + 16U;

        write_u32(full_bytes, 12U, static_cast<std::uint32_t>(cells_off));
        write_u32(full_bytes, 16U, static_cast<std::uint32_t>(bounds_off));
        write_u32(full_bytes, 20U, static_cast<std::uint32_t>(ptr_tbl));
        write_u32(full_bytes, 24U, 1U);
        write_u32(full_bytes, 28U, 1U);
        write_u32(full_bytes, ptr_tbl, 0xffffffffU);
        const auto rel = static_cast<std::int32_t>(gbase - (tbl_end - 0xf8U));
        write_u32(full_bytes, tbl_end + 4U, std::bit_cast<std::uint32_t>(rel));
        write_float(full_bytes, tbl_end + 8U, 5.125F);
        full_bytes[tbl_end + 12U] = std::byte{0x9b};
        full_bytes[tbl_end + 13U] = std::byte{0x00};

        write_u32(full_bytes, gbase + 0x100U, 1U);
        write_float(full_bytes, rec_off + 0U, 1.5F);
        write_float(full_bytes, rec_off + 4U, -2.5F);
        write_float(full_bytes, rec_off + 12U, 1.0F);
        write_u16(full_bytes, rec_off + 24U, 3U); // Green booster
        write_u16(full_bytes, rec_off + 26U, 0U);

        write_u32(full_bytes, hdim_off, 2U);
        write_u32(full_bytes, meta_off + 2U * 4U, 2U);  // gantry count
        write_float(full_bytes, meta_off + 3U * 4U, 4.0F);
        write_u32(full_bytes, meta_off + 40U * 4U, 9U); // theme 9

        write_u32(full_bytes, gwords_off + 4U, 1U); // 1x1 spatial grid
        write_float(full_bytes, gwords_off + 8U, 20.0F);
        write_float(full_bytes, gwords_off + 12U, 10.0F);
        write_u32(full_bytes, gwords_off + 16U, 3U);

        write_float(full_bytes, verts_off + 12U, 1.0F);
        write_float(full_bytes, verts_off + 28U, 1.0F);
        write_u32(full_bytes, fcnt_off, 1U);
        write_u16(full_bytes, faces_off + 0U, 0U);
        write_u16(full_bytes, faces_off + 2U, 1U);
        write_u16(full_bytes, faces_off + 4U, 2U);
        write_u16(full_bytes, faces_off + 6U, 0xffffU);

        write_u32(full_bytes, fg_off, 0U);
        write_u16(full_bytes, fg_off + 4U, 1U);
        write_u32(full_bytes, fg_tot_off, 1U);
        write_u16(full_bytes, fg_idx_off, 0U);

        write_u32(full_bytes, cp_off + 4U, 1U); // 1 required checkpoint
        write_u32(full_bytes, cp_off + 8U, 1U); // 1 segment
        write_float(full_bytes, cp_off + 12U + 0U, -1.0F);
        write_float(full_bytes, cp_off + 12U + 12U, 1.0F);
        write_float(full_bytes, cp_off + 12U + 24U, 0.25F);
        write_float(full_bytes, cp_off + 12U + 28U, 0.75F);
        write_u16(full_bytes, cp_off + 12U + 36U, 1U);
        full_bytes[cp_off + 12U + 38U] = std::byte{2U}; // start/finish
        write_u32(full_bytes, cpg_off, 0U);
        write_u16(full_bytes, cpg_off + 4U, 1U);
        write_u32(full_bytes, cpg_tot_off, 1U);
        write_u16(full_bytes, cpg_idx_off, 0U);

        for (std::size_t row = 0;
             row < mcr::formats::asphalt_duell_course_tile_map_row_count; ++row) {
            write_u32(full_bytes, bounds_off + row * 4U, 0xffffffffU);
        }

        const auto parsed_full = decode_asphalt_duell_course_payload(full_bytes);
        const auto* full_course =
            std::get_if<AsphaltDuellCoursePayloadView>(&parsed_full);
        if (full_course == nullptr ||
            full_course->minimap_world_scale() != 5.125F ||
            full_course->minimap_rle_bytes().empty() ||
            full_course->course_theme() != 9U ||
            full_course->gantry_light_count() != 2U ||
            !full_course->gantry_light_set(0U) ||
            full_course->gantry_light_set(0U)->red.x != 4.0F ||
            !full_course->interactive_record(0U) ||
            full_course->interactive_record(0U)->record_type != 3U ||
            !full_course->has_face_grid ||
            full_course->face_grid_ref_index(0U) != 0U ||
            !full_course->has_checkpoint_tail ||
            full_course->required_checkpoints != 1U ||
            !full_course->checkpoint_segment(0U) ||
            full_course->checkpoint_segment(0U)->kind != 2U ||
            full_course->checkpoint_grid_ref_index(0U) != 0U) {
            return 39;
        }
    }
    return 0;
}
