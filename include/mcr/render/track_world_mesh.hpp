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
    std::array<float, 2> course_tile_uv{};
    float course_tile_texture_coverage{};
};

struct TrackWorldMesh {
    std::vector<TrackRenderVertex> terrain_vertices;
    std::vector<std::uint32_t> terrain_indices;
    // The source course tile map as a flat grid. Coordinates are direct DAT
    // map-cell units; they do not claim alignment with the heightfield.
    std::vector<TrackRenderVertex> course_map_vertices;
    std::vector<std::uint32_t> course_map_indices;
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
    std::size_t face_vertices_with_tile_texture{};
    std::size_t face_vertices_without_tile_texture{};
};

struct CourseTileMapSurfaceStats {
    std::size_t cells{};
    std::size_t referenced_cells{};
    std::size_t empty_reference_cells{};
    std::size_t unpopulated_cells{};
};

// Affine map from reconstructed course-face XY coordinates into the decoded
// tile texture. The fit is inferred by aligning the indexed face surface with
// low-saturation road pixels; it is not an original engine UV transform.
struct CourseTileWorldProjection {
    std::array<double, 2> world_center{};
    std::array<double, 2> texture_center{};
    // Row-major 2x2 matrix: texture pixels = M * (world_xy - world_center)
    // + texture_center.
    std::array<double, 4> world_to_texture{};
    double alignment_f1{};
};

enum class CourseFreeCameraPreset {
    survey,
    low_angle,
};

inline constexpr double course_low_angle_camera_clearance = 2.5;

// Builds a diagnostic 3D view of the decoded height field and triangle records.
// Terrain color encodes elevation for inspection; it is not a recovered game
// palette or material assignment.
[[nodiscard]] TrackWorldMeshResult prepare_track_world_mesh(
    const formats::AsphaltDuellCoursePayloadView& payload);

// Estimates the per-course affine texture placement from the indexed faces
// and decoded gray road pixels. Returns no transform when the evidence is too
// weak or the face/map data cannot be registered.
[[nodiscard]] std::optional<CourseTileWorldProjection>
estimate_course_tile_world_projection(
    const TrackWorldMesh& mesh,
    const AsphaltDuellCourseTileMapOverview& overview);

// Maps source tile pixels onto the heightfield with per-vertex UVs and keeps
// averaged colors as a bounded-size fallback. When provided, the world
// projection is the inferred face-to-road affine fit; otherwise placement is
// centered and aspect-preserving within terrain bounds.
[[nodiscard]] std::optional<CourseTileTerrainOverlayStats>
apply_course_tile_map_projection(
    TrackWorldMesh& mesh,
    const AsphaltDuellCourseTileMapOverview& overview,
    const CourseTileWorldProjection* world_projection = nullptr) noexcept;

// Builds a directly navigable flat surface in source DAT tile-grid units.
// This preserves the tile map's own coordinates and makes no heightfield
// transform or original 3D-world claim.
[[nodiscard]] std::optional<CourseTileMapSurfaceStats>
apply_course_tile_map_grid_surface(
    TrackWorldMesh& mesh,
    const AsphaltDuellCourseTileMapOverview& overview);

// Samples the exact piecewise-planar surface of the rendered terrain triangles
// in native viewer coordinates. Returns no value outside the grid or for
// malformed/non-finite samples.
[[nodiscard]] std::optional<double> sample_course_terrain_height(
    const TrackWorldMesh& mesh,
    std::array<double, 2> world_position) noexcept;

enum class CourseSurfaceKind : std::uint8_t {
    heightfield,
    course_faces,
};

struct CourseSurfaceHit {
    std::array<double, 3> position{};
    CourseSurfaceKind surface{};
};

// Returns the nearest nonnegative intersection between a ray and the exact
// heightfield triangles used by the native track renderer.
[[nodiscard]] std::optional<std::array<double, 3>>
intersect_course_terrain_ray(
    const TrackWorldMesh& mesh, std::array<double, 3> ray_origin,
    std::array<double, 3> ray_direction) noexcept;

// Returns the nearest forward ray hit on the rendered heightfield and, when
// enabled, the diagnostic DAT course-face surface. The face surface has no
// claimed original draw role.
[[nodiscard]] std::optional<CourseSurfaceHit>
intersect_course_surface_ray(
    const TrackWorldMesh& mesh, std::array<double, 3> ray_origin,
    std::array<double, 3> ray_direction,
    bool include_course_faces) noexcept;

// Samples the upper surface at a world XY position. When enabled, visible DAT
// course faces participate alongside the rendered heightfield triangles.
[[nodiscard]] std::optional<double> sample_course_surface_height(
    const TrackWorldMesh& mesh, std::array<double, 2> world_position,
    bool include_course_faces) noexcept;

// Places a top-down camera over the source-grid location at the center of a
// raster viewport. One world unit equals one map cell.
[[nodiscard]] std::optional<std::array<double, 5>>
make_course_tile_map_camera_pose(
    const AsphaltDuellCourseTileMapOverview& overview,
    std::array<std::int32_t, 2> raster_camera_pixels,
    std::size_t viewport_width, std::size_t viewport_height) noexcept;

// Places the free camera over the center of a source-raster viewport after
// applying the same inferred tile-map projection used by the heightfield
// texture. Camera height uses the terrain and, when enabled, the course faces.
// Presets select clearance and pitch. When visible DAT faces provide a stable
// local direction, the reset heading follows their nearby triangle centers;
// otherwise it uses the map-axis heuristic. Neither pose is a recovered game
// camera.
[[nodiscard]] std::optional<std::array<double, 5>>
make_inferred_course_free_camera_pose(
    const TrackWorldMesh& mesh,
    const AsphaltDuellCourseTileMapOverview& overview,
    std::array<std::int32_t, 2> raster_camera_pixels,
    std::size_t viewport_width, std::size_t viewport_height,
    const CourseTileWorldProjection* world_projection = nullptr,
    CourseFreeCameraPreset preset = CourseFreeCameraPreset::survey,
    bool include_course_faces = true) noexcept;

// Maps the inferred heightfield-projection camera position back to the
// source-raster camera used to render its tile-map location.
[[nodiscard]] std::optional<std::array<std::int32_t, 2>>
make_inferred_course_raster_camera_position(
    const TrackWorldMesh& mesh,
    const AsphaltDuellCourseTileMapOverview& overview,
    std::array<double, 3> camera_position,
    std::size_t viewport_width, std::size_t viewport_height,
    const CourseTileWorldProjection* world_projection = nullptr) noexcept;

} // namespace mcr::render
