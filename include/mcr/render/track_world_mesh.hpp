#pragma once

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/render/asphalt_duell_course_tile_map_renderer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

namespace mcr::render {

struct TrackRenderVertex {
    std::array<float, 3> position{};
    std::array<float, 3> color{};
    std::array<float, 3> normal{};
    std::array<float, 3> course_tile_color{};
    float course_tile_coverage{};
};

struct TrackWorldMesh {
    std::vector<TrackRenderVertex> terrain_vertices;
    std::vector<std::uint32_t> terrain_indices;
    std::vector<TrackRenderVertex> triangle_vertices;
    std::array<TrackRenderVertex, 6> world_axes{};
    std::array<double, 3> minimum{};
    std::array<double, 3> maximum{};
    float minimum_elevation{};
    float maximum_elevation{};
    std::size_t terrain_triangle_count{};
};

enum class TrackWorldMeshErrorCode {
    missing_height_sample,
    non_finite_height_sample,
    missing_vertex,
    non_finite_vertex,
    missing_face,
};

struct TrackWorldMeshError {
    TrackWorldMeshErrorCode code{};
    std::size_t index{};
};

using TrackWorldMeshResult =
    std::variant<TrackWorldMesh, TrackWorldMeshError>;

struct CourseTileTerrainOverlayStats {
    std::size_t vertices_with_tile_data{};
    std::size_t vertices_without_tile_data{};
};

// Builds a diagnostic 3D view of the decoded height field and triangle records.
// Terrain color encodes elevation for inspection; it is not a recovered game
// palette or material assignment.
[[nodiscard]] TrackWorldMeshResult prepare_track_world_mesh(
    const formats::AsphaltDuellCoursePayloadView& payload);

// Maps averaged source tile colors onto the heightfield, preserving the
// overview aspect ratio and centering it in the terrain bounds. This is an
// inferred visualization mapping, not the original game's material path.
[[nodiscard]] std::optional<CourseTileTerrainOverlayStats>
apply_course_tile_map_average_colors(
    TrackWorldMesh& mesh,
    const AsphaltDuellCourseTileMapOverview& overview) noexcept;

} // namespace mcr::render
