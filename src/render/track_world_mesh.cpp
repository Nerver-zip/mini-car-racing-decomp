#include "mcr/render/track_world_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace mcr::render {
namespace {

using Vec3 = std::array<float, 3>;
// Approximate the recovered bilinear height-query surface in the native view;
// the original terrain draw tessellation has not been established.
constexpr std::size_t terrain_cell_subdivisions = 4U;

[[nodiscard]] Vec3 normalize(Vec3 value) noexcept {
    const auto length = std::sqrt(value[0] * value[0] + value[1] * value[1] +
                                  value[2] * value[2]);
    if (!std::isfinite(length) || length <= 1.0e-12F) return {0.0F, 0.0F, 1.0F};
    for (auto& component : value) component /= length;
    return value;
}

[[nodiscard]] Vec3 face_normal(const Vec3& a, const Vec3& b,
                               const Vec3& c) noexcept {
    const Vec3 ab{b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const Vec3 ac{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    return normalize({ab[1] * ac[2] - ab[2] * ac[1],
                      ab[2] * ac[0] - ab[0] * ac[2],
                      ab[0] * ac[1] - ab[1] * ac[0]});
}

[[nodiscard]] std::optional<double> local_course_face_heading_degrees(
    const TrackWorldMesh& mesh, std::array<double, 2> world_position,
    double fallback_heading_degrees) noexcept {
    if (mesh.triangle_vertices.size() % 3U != 0U ||
        !std::isfinite(world_position[0]) ||
        !std::isfinite(world_position[1]) ||
        !std::isfinite(fallback_heading_degrees)) {
        return std::nullopt;
    }

    constexpr double search_radius_squared = 2.25;
    double sum_weight{};
    double sum_x{};
    double sum_y{};
    double sum_xx{};
    double sum_xy{};
    double sum_yy{};
    std::size_t nearby_faces{};
    for (std::size_t index = 0U; index < mesh.triangle_vertices.size();
         index += 3U) {
        const auto& first = mesh.triangle_vertices[index].position;
        const auto& second = mesh.triangle_vertices[index + 1U].position;
        const auto& third = mesh.triangle_vertices[index + 2U].position;
        const auto center_x =
            (static_cast<double>(first[0]) + second[0] + third[0]) / 3.0;
        const auto center_y =
            (static_cast<double>(first[1]) + second[1] + third[1]) / 3.0;
        const auto delta_x = center_x - world_position[0];
        const auto delta_y = center_y - world_position[1];
        const auto distance_squared = delta_x * delta_x + delta_y * delta_y;
        if (!std::isfinite(center_x) || !std::isfinite(center_y) ||
            !std::isfinite(distance_squared) ||
            distance_squared > search_radius_squared) {
            continue;
        }

        const auto edge_one_x =
            static_cast<double>(second[0]) - first[0];
        const auto edge_one_y =
            static_cast<double>(second[1]) - first[1];
        const auto edge_two_x =
            static_cast<double>(third[0]) - first[0];
        const auto edge_two_y =
            static_cast<double>(third[1]) - first[1];
        const auto area = std::abs(edge_one_x * edge_two_y -
                                   edge_one_y * edge_two_x) * 0.5;
        if (!std::isfinite(area) || area <= 1.0e-9) continue;

        const auto weight = area / (0.25 + distance_squared);
        sum_weight += weight;
        sum_x += weight * center_x;
        sum_y += weight * center_y;
        sum_xx += weight * center_x * center_x;
        sum_xy += weight * center_x * center_y;
        sum_yy += weight * center_y * center_y;
        ++nearby_faces;
    }
    if (nearby_faces < 3U || !std::isfinite(sum_weight) ||
        sum_weight <= 0.0) {
        return std::nullopt;
    }

    const auto mean_x = sum_x / sum_weight;
    const auto mean_y = sum_y / sum_weight;
    const auto covariance_xx = sum_xx / sum_weight - mean_x * mean_x;
    const auto covariance_xy = sum_xy / sum_weight - mean_x * mean_y;
    const auto covariance_yy = sum_yy / sum_weight - mean_y * mean_y;
    const auto discriminant = std::hypot(covariance_xx - covariance_yy,
                                         2.0 * covariance_xy);
    const auto principal =
        (covariance_xx + covariance_yy + discriminant) * 0.5;
    const auto secondary =
        (covariance_xx + covariance_yy - discriminant) * 0.5;
    if (!std::isfinite(principal) || !std::isfinite(secondary) ||
        principal <= 1.0e-8 || principal <= secondary * 1.35) {
        return std::nullopt;
    }

    constexpr auto radians_per_degree =
        std::numbers::pi_v<double> / 180.0;
    auto angle = 0.5 * std::atan2(2.0 * covariance_xy,
                                  covariance_xx - covariance_yy);
    auto tangent_x = std::cos(angle);
    auto tangent_y = std::sin(angle);
    const auto fallback_radians = fallback_heading_degrees * radians_per_degree;
    const auto alignment = tangent_x * std::cos(fallback_radians) +
                           tangent_y * std::sin(fallback_radians);
    if (alignment < 0.0 ||
        (std::abs(alignment) <= 1.0e-9 && tangent_x < 0.0)) {
        tangent_x = -tangent_x;
        tangent_y = -tangent_y;
    }
    angle = std::atan2(tangent_y, tangent_x) / radians_per_degree;
    const auto heading = std::remainder(angle, 360.0);
    return std::isfinite(heading) ? std::optional<double>{heading}
                                  : std::nullopt;
}

[[nodiscard]] std::array<float, 3> elevation_color(float height,
                                                  float low,
                                                  float high) noexcept {
    const auto extent = high - low;
    const auto t = extent > 1.0e-8F ? std::clamp((height - low) / extent, 0.0F, 1.0F)
                                   : 0.5F;
    // A diagnostic low-to-high ramp, not a decoded original-game palette.
    if (t < 0.5F) {
        const auto blend = t * 2.0F;
        return {0.12F + 0.30F * blend, 0.24F + 0.25F * blend,
                0.18F + 0.06F * blend};
    }
    const auto blend = (t - 0.5F) * 2.0F;
    return {0.42F + 0.34F * blend, 0.49F + 0.30F * blend,
            0.24F + 0.18F * blend};
}

[[nodiscard]] TrackRenderVertex vertex(Vec3 position,
                                       std::array<float, 3> color,
                                       Vec3 normal) noexcept {
    return {position, color, normalize(normal), color, 0.0F, {}, 0.0F};
}

[[nodiscard]] std::array<float, 3> expand_rgb565(std::uint16_t pixel) noexcept {
    const auto red = static_cast<std::uint8_t>((pixel >> 11U) & 0x1fU);
    const auto green = static_cast<std::uint8_t>((pixel >> 5U) & 0x3fU);
    const auto blue = static_cast<std::uint8_t>(pixel & 0x1fU);
    return {
        static_cast<float>((red << 3U) | (red >> 2U)) / 255.0F,
        static_cast<float>((green << 2U) | (green >> 4U)) / 255.0F,
        static_cast<float>((blue << 3U) | (blue >> 2U)) / 255.0F,
    };
}

struct CourseTileMapProjection {
    double terrain_left{};
    double terrain_bottom{};
    double terrain_width{};
    double terrain_height{};
    double map_left{};
    double map_bottom{};
    double map_width{};
    double map_height{};
};

[[nodiscard]] std::optional<CourseTileMapProjection>
make_course_tile_map_projection(
    const TrackWorldMesh& mesh,
    const AsphaltDuellCourseTileMapOverview& overview) noexcept {
    if (mesh.terrain_vertices.empty() || overview.width == 0U ||
        overview.height == 0U ||
        overview.width > std::numeric_limits<std::size_t>::max() /
                             overview.height ||
        overview.pixels.size() != overview.width * overview.height ||
        overview.tile_cell_coverage.size() != overview.pixels.size()) {
        return std::nullopt;
    }

    auto terrain_minimum_x = std::numeric_limits<double>::infinity();
    auto terrain_maximum_x = -std::numeric_limits<double>::infinity();
    auto terrain_minimum_y = std::numeric_limits<double>::infinity();
    auto terrain_maximum_y = -std::numeric_limits<double>::infinity();
    for (const auto& terrain_vertex : mesh.terrain_vertices) {
        const auto x = static_cast<double>(terrain_vertex.position[0]);
        const auto y = static_cast<double>(terrain_vertex.position[1]);
        if (!std::isfinite(x) || !std::isfinite(y)) return std::nullopt;
        terrain_minimum_x = std::min(terrain_minimum_x, x);
        terrain_maximum_x = std::max(terrain_maximum_x, x);
        terrain_minimum_y = std::min(terrain_minimum_y, y);
        terrain_maximum_y = std::max(terrain_maximum_y, y);
    }
    const auto terrain_width = terrain_maximum_x - terrain_minimum_x;
    const auto terrain_height = terrain_maximum_y - terrain_minimum_y;
    if (!std::isfinite(terrain_width) || !std::isfinite(terrain_height) ||
        terrain_width <= 0.0 || terrain_height <= 0.0) {
        return std::nullopt;
    }

    const auto tile_world_scale = std::min(
        terrain_width / static_cast<double>(overview.width),
        terrain_height / static_cast<double>(overview.height));
    const auto map_world_width =
        tile_world_scale * static_cast<double>(overview.width);
    const auto map_world_height =
        tile_world_scale * static_cast<double>(overview.height);
    const auto terrain_center_x =
        (terrain_minimum_x + terrain_maximum_x) * 0.5;
    const auto terrain_center_y =
        (terrain_minimum_y + terrain_maximum_y) * 0.5;
    return CourseTileMapProjection{
        terrain_minimum_x,
        terrain_minimum_y,
        terrain_width,
        terrain_height,
        terrain_center_x - map_world_width * 0.5,
        terrain_center_y - map_world_height * 0.5,
        map_world_width,
        map_world_height,
    };
}

} // namespace

TrackWorldMeshResult prepare_track_world_mesh(
    const formats::AsphaltDuellCoursePayloadView& payload) {
    if (payload.height_grid_dimension == 0U) {
        return TrackWorldMeshError{TrackWorldMeshErrorCode::missing_height_sample, 0U};
    }

    TrackWorldMesh mesh;
    const auto dimension = static_cast<std::size_t>(payload.height_grid_dimension);
    const auto half_extent = payload.world_half_extent();
    if (!std::isfinite(half_extent) || half_extent <= 0.0F) {
        return TrackWorldMeshError{TrackWorldMeshErrorCode::missing_height_sample, 0U};
    }
    const auto sample_spacing = 2.0F * half_extent /
                                static_cast<float>(payload.height_grid_dimension);
    std::vector<float> heights(dimension * dimension);
    mesh.minimum = {std::numeric_limits<double>::infinity(),
                    std::numeric_limits<double>::infinity(),
                    std::numeric_limits<double>::infinity()};
    mesh.maximum = {-std::numeric_limits<double>::infinity(),
                    -std::numeric_limits<double>::infinity(),
                    -std::numeric_limits<double>::infinity()};
    mesh.minimum_elevation = std::numeric_limits<float>::infinity();
    mesh.maximum_elevation = -std::numeric_limits<float>::infinity();

    for (std::size_t row = 0; row < dimension; ++row) {
        for (std::size_t column = 0; column < dimension; ++column) {
            const auto sample = payload.height_sample(row, column);
            const auto index = row * dimension + column;
            if (!sample) {
                return TrackWorldMeshError{TrackWorldMeshErrorCode::missing_height_sample,
                                           index};
            }
            if (!std::isfinite(*sample)) {
                return TrackWorldMeshError{TrackWorldMeshErrorCode::non_finite_height_sample,
                                           index};
            }
            heights[index] = *sample;
            mesh.minimum_elevation = std::min(mesh.minimum_elevation, *sample);
            mesh.maximum_elevation = std::max(mesh.maximum_elevation, *sample);
        }
    }

    const auto subdivisions = dimension > 1U ? terrain_cell_subdivisions : 1U;
    const auto terrain_dimension =
        dimension > 1U ? (dimension - 1U) * subdivisions + 1U : 1U;
    const auto terrain_spacing = sample_spacing / static_cast<float>(subdivisions);
    const auto terrain_sample = [&](std::size_t row, std::size_t column) {
        if (dimension == 1U) return heights.front();
        const auto source_column = std::min(column / subdivisions,
                                            dimension - 2U);
        const auto source_row = std::min(row / subdivisions, dimension - 2U);
        const auto tx = static_cast<float>(column - source_column * subdivisions) /
                        static_cast<float>(subdivisions);
        const auto ty = static_cast<float>(row - source_row * subdivisions) /
                        static_cast<float>(subdivisions);
        const auto h00 = heights[source_row * dimension + source_column];
        const auto h10 = heights[source_row * dimension + source_column + 1U];
        const auto h01 = heights[(source_row + 1U) * dimension + source_column];
        const auto h11 = heights[(source_row + 1U) * dimension + source_column + 1U];
        const auto top = (1.0F - tx) * h00 + tx * h10;
        const auto bottom = (1.0F - tx) * h01 + tx * h11;
        return (1.0F - ty) * top + ty * bottom;
    };

    mesh.terrain_vertices.reserve(terrain_dimension * terrain_dimension);
    for (std::size_t row = 0; row < terrain_dimension; ++row) {
        for (std::size_t column = 0; column < terrain_dimension; ++column) {
            const auto left = column == 0U ? column : column - 1U;
            const auto right = std::min(column + 1U, terrain_dimension - 1U);
            const auto above = row == 0U ? row : row - 1U;
            const auto below = std::min(row + 1U, terrain_dimension - 1U);
            const auto dx = std::max(static_cast<float>(right - left) * terrain_spacing,
                                     terrain_spacing);
            const auto dy = std::max(static_cast<float>(below - above) * terrain_spacing,
                                     terrain_spacing);
            const auto dz_dx = (terrain_sample(row, right) -
                                terrain_sample(row, left)) / dx;
            const auto dz_dy = (terrain_sample(below, column) -
                                terrain_sample(above, column)) / dy;
            const auto x = -half_extent + static_cast<float>(column) * terrain_spacing;
            const auto y = -half_extent + static_cast<float>(row) * terrain_spacing;
            const auto z = terrain_sample(row, column);
            const auto color = elevation_color(z, mesh.minimum_elevation,
                                               mesh.maximum_elevation);
            mesh.terrain_vertices.push_back(vertex({x, y, z}, color,
                                                    {-dz_dx, -dz_dy, 1.0F}));
            mesh.minimum[0] = std::min(mesh.minimum[0], static_cast<double>(x));
            mesh.minimum[1] = std::min(mesh.minimum[1], static_cast<double>(y));
            mesh.minimum[2] = std::min(mesh.minimum[2], static_cast<double>(z));
            mesh.maximum[0] = std::max(mesh.maximum[0], static_cast<double>(x));
            mesh.maximum[1] = std::max(mesh.maximum[1], static_cast<double>(y));
            mesh.maximum[2] = std::max(mesh.maximum[2], static_cast<double>(z));
        }
    }

    if (terrain_dimension > 1U) {
        const auto quad_count =
            (terrain_dimension - 1U) * (terrain_dimension - 1U);
        mesh.terrain_indices.reserve(quad_count * 6U);
        for (std::size_t row = 0; row + 1U < terrain_dimension; ++row) {
            for (std::size_t column = 0; column + 1U < terrain_dimension; ++column) {
                const auto a = static_cast<std::uint32_t>(
                    row * terrain_dimension + column);
                const auto b = a + 1U;
                const auto c = a + static_cast<std::uint32_t>(terrain_dimension);
                const auto d = c + 1U;
                mesh.terrain_indices.insert(mesh.terrain_indices.end(),
                                            {a, b, d, a, d, c});
            }
        }
    }
    mesh.terrain_triangle_count = mesh.terrain_indices.size() / 3U;

    mesh.triangle_vertices.reserve(static_cast<std::size_t>(payload.face_count) * 3U);
    constexpr std::array<float, 3> triangle_color{0.92F, 0.34F, 0.13F};
    for (std::size_t face_index = 0; face_index < payload.face_count; ++face_index) {
        const auto face = payload.face(face_index);
        if (!face) {
            return TrackWorldMeshError{TrackWorldMeshErrorCode::missing_face,
                                       face_index};
        }
        std::array<Vec3, 3> positions{};
        for (std::size_t corner = 0; corner < positions.size(); ++corner) {
            const auto point = payload.vertex(
                static_cast<std::size_t>(face->index_words[corner]));
            if (!point) {
                return TrackWorldMeshError{TrackWorldMeshErrorCode::missing_vertex,
                                           face_index};
            }
            if (!std::isfinite(point->x) || !std::isfinite(point->y) ||
                !std::isfinite(point->z)) {
                return TrackWorldMeshError{TrackWorldMeshErrorCode::non_finite_vertex,
                                           face_index};
            }
            positions[corner] = {point->x, point->y, point->z};
            for (std::size_t axis = 0; axis < 3U; ++axis) {
                mesh.minimum[axis] = std::min(mesh.minimum[axis],
                                               static_cast<double>(positions[corner][axis]));
                mesh.maximum[axis] = std::max(mesh.maximum[axis],
                                               static_cast<double>(positions[corner][axis]));
            }
        }
        const auto normal = face_normal(positions[0], positions[1], positions[2]);
        for (const auto& position : positions) {
            mesh.triangle_vertices.push_back(vertex(position, triangle_color, normal));
        }
    }

    const auto axis_extent = std::min(half_extent, 4.0F);
    constexpr std::array<float, 3> x_axis_color{0.96F, 0.20F, 0.20F};
    constexpr std::array<float, 3> y_axis_color{0.20F, 0.90F, 0.30F};
    constexpr std::array<float, 3> z_axis_color{0.25F, 0.55F, 1.00F};
    mesh.world_axes = {
        vertex({-axis_extent, 0.0F, 0.0F}, x_axis_color, {0.0F, 0.0F, 1.0F}),
        vertex({ axis_extent, 0.0F, 0.0F}, x_axis_color, {0.0F, 0.0F, 1.0F}),
        vertex({0.0F, -axis_extent, 0.0F}, y_axis_color, {0.0F, 0.0F, 1.0F}),
        vertex({0.0F,  axis_extent, 0.0F}, y_axis_color, {0.0F, 0.0F, 1.0F}),
        vertex({0.0F, 0.0F, -axis_extent * 0.25F}, z_axis_color, {0.0F, 0.0F, 1.0F}),
        vertex({0.0F, 0.0F,  axis_extent * 0.25F}, z_axis_color, {0.0F, 0.0F, 1.0F}),
    };
    return mesh;
}

std::optional<CourseTileTerrainOverlayStats>
apply_course_tile_map_projection(
    TrackWorldMesh& mesh,
    const AsphaltDuellCourseTileMapOverview& overview,
    const CourseTileWorldProjection* world_projection) noexcept {
    const auto projection = world_projection == nullptr
        ? make_course_tile_map_projection(mesh, overview)
        : std::optional<CourseTileMapProjection>{};
    if (world_projection == nullptr && !projection) return std::nullopt;
    if (world_projection != nullptr) {
        if (overview.tile_texture_width == 0U ||
            overview.tile_texture_height == 0U ||
            overview.width == 0U || overview.height == 0U ||
            !std::isfinite(world_projection->alignment_f1) ||
            world_projection->alignment_f1 <= 0.0 ||
            !std::isfinite(world_projection->world_to_texture[0]) ||
            !std::isfinite(world_projection->world_to_texture[1]) ||
            !std::isfinite(world_projection->world_to_texture[2]) ||
            !std::isfinite(world_projection->world_to_texture[3]) ||
            !std::isfinite(world_projection->world_center[0]) ||
            !std::isfinite(world_projection->world_center[1]) ||
            !std::isfinite(world_projection->texture_center[0]) ||
            !std::isfinite(world_projection->texture_center[1])) {
            return std::nullopt;
        }
        const auto determinant = world_projection->world_to_texture[0] *
                                     world_projection->world_to_texture[3] -
                                 world_projection->world_to_texture[1] *
                                     world_projection->world_to_texture[2];
        if (!std::isfinite(determinant) || std::abs(determinant) <= 1.0e-9)
            return std::nullopt;
    }
    CourseTileTerrainOverlayStats stats;

    for (auto& terrain_vertex : mesh.terrain_vertices) {
        double map_x{};
        double map_y{};
        if (world_projection != nullptr) {
            const auto world_x = static_cast<double>(terrain_vertex.position[0]) -
                                 world_projection->world_center[0];
            const auto world_y = static_cast<double>(terrain_vertex.position[1]) -
                                 world_projection->world_center[1];
            const auto texture_x = world_projection->texture_center[0] +
                world_projection->world_to_texture[0] * world_x +
                world_projection->world_to_texture[1] * world_y;
            const auto texture_y = world_projection->texture_center[1] +
                world_projection->world_to_texture[2] * world_x +
                world_projection->world_to_texture[3] * world_y;
            map_x = texture_x /
                    static_cast<double>(overview.tile_texture_width);
            map_y = texture_y /
                    static_cast<double>(overview.tile_texture_height);
        } else {
            map_x = (static_cast<double>(terrain_vertex.position[0]) -
                     projection->map_left) / projection->map_width;
            map_y = (static_cast<double>(terrain_vertex.position[1]) -
                     projection->map_bottom) / projection->map_height;
        }
        if (!std::isfinite(map_x) || !std::isfinite(map_y) || map_x < 0.0 ||
            map_y < 0.0 || map_x > 1.0 || map_y > 1.0) {
            terrain_vertex.course_tile_color = terrain_vertex.color;
            terrain_vertex.course_tile_coverage = 0.0F;
            terrain_vertex.course_tile_uv = {};
            terrain_vertex.course_tile_texture_coverage = 0.0F;
            ++stats.vertices_without_tile_data;
            continue;
        }

        terrain_vertex.course_tile_uv = {
            static_cast<float>(map_x), static_cast<float>(map_y)};
        terrain_vertex.course_tile_texture_coverage = 1.0F;

        const auto column = std::min(
            overview.width - 1U,
            static_cast<std::size_t>(map_x *
                                     static_cast<double>(overview.width)));
        const auto row = std::min(
            overview.height - 1U,
            static_cast<std::size_t>(map_y *
                                     static_cast<double>(overview.height)));
        const auto overview_index = row * overview.width + column;
        if (overview.tile_cell_coverage[overview_index] == 0U) {
            terrain_vertex.course_tile_color = terrain_vertex.color;
            terrain_vertex.course_tile_coverage = 0.0F;
            ++stats.vertices_without_tile_data;
            continue;
        }

        terrain_vertex.course_tile_color =
            expand_rgb565(overview.pixels[overview_index]);
        terrain_vertex.course_tile_coverage = 1.0F;
        ++stats.vertices_with_tile_data;
    }

    // An accepted face-to-road fit also maps the indexed course faces into
    // the tile texture. Do not use the centered fallback here: it does not
    // establish alignment between these faces and the source road pixels.
    if (world_projection != nullptr) {
        for (auto& face_vertex : mesh.triangle_vertices) {
            const auto world_x = static_cast<double>(face_vertex.position[0]) -
                                 world_projection->world_center[0];
            const auto world_y = static_cast<double>(face_vertex.position[1]) -
                                 world_projection->world_center[1];
            const auto texture_x = world_projection->texture_center[0] +
                world_projection->world_to_texture[0] * world_x +
                world_projection->world_to_texture[1] * world_y;
            const auto texture_y = world_projection->texture_center[1] +
                world_projection->world_to_texture[2] * world_x +
                world_projection->world_to_texture[3] * world_y;
            const auto u = texture_x /
                           static_cast<double>(overview.tile_texture_width);
            const auto v = texture_y /
                           static_cast<double>(overview.tile_texture_height);
            if (!std::isfinite(u) || !std::isfinite(v)) return std::nullopt;
            face_vertex.course_tile_uv = {static_cast<float>(u),
                                          static_cast<float>(v)};
            face_vertex.course_tile_texture_coverage =
                u >= 0.0 && u <= 1.0 && v >= 0.0 && v <= 1.0 ? 1.0F : 0.0F;
            if (face_vertex.course_tile_texture_coverage > 0.0F)
                ++stats.face_vertices_with_tile_texture;
            else
                ++stats.face_vertices_without_tile_texture;
        }
    }
    return stats;
}

std::optional<CourseTileMapSurfaceStats>
apply_course_tile_map_grid_surface(
    TrackWorldMesh& mesh,
    const AsphaltDuellCourseTileMapOverview& overview) {
    if (overview.width == 0U || overview.height == 0U ||
        overview.width > std::numeric_limits<std::size_t>::max() /
                             overview.height) {
        return std::nullopt;
    }
    const auto cell_count = overview.width * overview.height;
    if (overview.pixels.size() != cell_count ||
        overview.tile_cell_coverage.size() != cell_count ||
        cell_count > std::numeric_limits<std::size_t>::max() / 6U ||
        cell_count > static_cast<std::size_t>(
                         std::numeric_limits<std::uint32_t>::max()) / 4U ||
        overview.width > (1U << 24U) || overview.height > (1U << 24U)) {
        return std::nullopt;
    }

    mesh.course_map_vertices.clear();
    mesh.course_map_indices.clear();
    mesh.course_map_vertices.reserve(cell_count * 4U);
    mesh.course_map_indices.reserve(cell_count * 6U);
    const auto half_width = static_cast<float>(overview.width) * 0.5F;
    const auto half_height = static_cast<float>(overview.height) * 0.5F;
    const auto width = static_cast<double>(overview.width);
    const auto height = static_cast<double>(overview.height);

    for (std::size_t row = 0U; row < overview.height; ++row) {
        const auto y_top = half_height - static_cast<float>(row);
        const auto y_bottom = y_top - 1.0F;
        const auto v_top = static_cast<float>(static_cast<double>(row) / height);
        const auto v_bottom = static_cast<float>(
            static_cast<double>(row + 1U) / height);
        for (std::size_t column = 0U; column < overview.width; ++column) {
            const auto cell_index = row * overview.width + column;
            const auto color = expand_rgb565(overview.pixels[cell_index]);
            const auto x_left = static_cast<float>(column) - half_width;
            const auto x_right = x_left + 1.0F;
            const auto u_left = static_cast<float>(
                static_cast<double>(column) / width);
            const auto u_right = static_cast<float>(
                static_cast<double>(column + 1U) / width);
            const auto first_vertex = static_cast<std::uint32_t>(
                mesh.course_map_vertices.size());
            const auto make_map_vertex = [&](float x, float y, float u, float v) {
                auto result = vertex({x, y, 0.0F}, color, {0.0F, 0.0F, 1.0F});
                result.course_tile_color = color;
                result.course_tile_coverage = 1.0F;
                result.course_tile_uv = {u, v};
                result.course_tile_texture_coverage = 1.0F;
                return result;
            };
            mesh.course_map_vertices.push_back(
                make_map_vertex(x_left, y_top, u_left, v_top));
            mesh.course_map_vertices.push_back(
                make_map_vertex(x_left, y_bottom, u_left, v_bottom));
            mesh.course_map_vertices.push_back(
                make_map_vertex(x_right, y_bottom, u_right, v_bottom));
            mesh.course_map_vertices.push_back(
                make_map_vertex(x_right, y_top, u_right, v_top));
            mesh.course_map_indices.insert(
                mesh.course_map_indices.end(),
                {first_vertex, first_vertex + 1U, first_vertex + 2U,
                 first_vertex, first_vertex + 2U, first_vertex + 3U});
        }
    }

    return CourseTileMapSurfaceStats{
        cell_count,
        overview.referenced_tile_cells,
        overview.empty_pattern_reference_cells,
        overview.unpopulated_map_cells,
    };
}

std::optional<double> sample_course_terrain_height(
    const TrackWorldMesh& mesh,
    std::array<double, 2> world_position) noexcept {
    for (const auto coordinate : world_position) {
        if (!std::isfinite(coordinate)) return std::nullopt;
    }
    const auto dimension = static_cast<std::size_t>(std::sqrt(
        static_cast<double>(mesh.terrain_vertices.size())));
    if (dimension < 2U ||
        dimension > std::numeric_limits<std::size_t>::max() / dimension ||
        dimension * dimension != mesh.terrain_vertices.size()) {
        return std::nullopt;
    }
    const auto x_start = static_cast<double>(
        mesh.terrain_vertices.front().position[0]);
    const auto x_end = static_cast<double>(
        mesh.terrain_vertices[dimension - 1U].position[0]);
    const auto y_start = static_cast<double>(
        mesh.terrain_vertices.front().position[1]);
    const auto y_end = static_cast<double>(
        mesh.terrain_vertices[(dimension - 1U) * dimension].position[1]);
    const auto x_extent = x_end - x_start;
    const auto y_extent = y_end - y_start;
    if (!std::isfinite(x_start) || !std::isfinite(x_end) ||
        !std::isfinite(y_start) || !std::isfinite(y_end) ||
        !std::isfinite(x_extent) || !std::isfinite(y_extent) ||
        std::abs(x_extent) <= 1.0e-12 || std::abs(y_extent) <= 1.0e-12) {
        return std::nullopt;
    }
    const auto maximum_index = static_cast<double>(dimension - 1U);
    const auto grid_x =
        (world_position[0] - x_start) / x_extent * maximum_index;
    const auto grid_y =
        (world_position[1] - y_start) / y_extent * maximum_index;
    if (!std::isfinite(grid_x) || !std::isfinite(grid_y) ||
        grid_x < 0.0 || grid_y < 0.0 ||
        grid_x > maximum_index || grid_y > maximum_index) {
        return std::nullopt;
    }

    const auto x0 = std::min(static_cast<std::size_t>(std::floor(grid_x)),
                             dimension - 2U);
    const auto y0 = std::min(static_cast<std::size_t>(std::floor(grid_y)),
                             dimension - 2U);
    const auto x1 = x0 + 1U;
    const auto y1 = y0 + 1U;
    const auto tx = grid_x - static_cast<double>(x0);
    const auto ty = grid_y - static_cast<double>(y0);
    const auto height_at = [&](std::size_t x, std::size_t y)
        -> std::optional<double> {
        const auto z = static_cast<double>(
            mesh.terrain_vertices[y * dimension + x].position[2]);
        if (!std::isfinite(z)) return std::nullopt;
        return z;
    };
    const auto h00 = height_at(x0, y0);
    const auto h10 = height_at(x1, y0);
    const auto h01 = height_at(x0, y1);
    const auto h11 = height_at(x1, y1);
    if (!h00 || !h10 || !h01 || !h11) return std::nullopt;
    // The rendered grid splits each cell along its a-to-d diagonal, forming
    // triangles (a,b,d) and (a,d,c). Match their piecewise-planar surface.
    const auto height = ty <= tx
        ? (1.0 - tx) * *h00 + (tx - ty) * *h10 + ty * *h11
        : (1.0 - ty) * *h00 + tx * *h11 + (ty - tx) * *h01;
    if (!std::isfinite(height)) return std::nullopt;
    return height;
}

namespace {

std::optional<std::array<double, 3>> intersect_triangle_list_ray(
    const std::vector<TrackRenderVertex>& vertices,
    const std::vector<std::uint32_t>* indices,
    std::array<double, 3> ray_origin,
    std::array<double, 3> ray_direction) noexcept {
    for (const auto coordinate : ray_origin) {
        if (!std::isfinite(coordinate)) return std::nullopt;
    }
    for (const auto component : ray_direction) {
        if (!std::isfinite(component)) return std::nullopt;
    }
    const auto element_count = indices != nullptr ? indices->size()
                                                  : vertices.size();
    if (element_count % 3U != 0U) return std::nullopt;

    const auto dot = [](const std::array<double, 3>& left,
                        const std::array<double, 3>& right) noexcept {
        return left[0] * right[0] + left[1] * right[1] + left[2] * right[2];
    };
    const auto cross = [](const std::array<double, 3>& left,
                          const std::array<double, 3>& right) noexcept {
        return std::array<double, 3>{
            left[1] * right[2] - left[2] * right[1],
            left[2] * right[0] - left[0] * right[2],
            left[0] * right[1] - left[1] * right[0],
        };
    };
    if (dot(ray_direction, ray_direction) <= 1.0e-24) return std::nullopt;

    constexpr double edge_epsilon = 1.0e-10;
    auto closest_distance = std::numeric_limits<double>::infinity();
    std::optional<std::array<double, 3>> closest_hit;
    for (std::size_t index = 0U; index < element_count; index += 3U) {
        const auto first_index = indices != nullptr
            ? static_cast<std::size_t>((*indices)[index])
            : index;
        const auto second_index = indices != nullptr
            ? static_cast<std::size_t>((*indices)[index + 1U])
            : index + 1U;
        const auto third_index = indices != nullptr
            ? static_cast<std::size_t>((*indices)[index + 2U])
            : index + 2U;
        if (first_index >= vertices.size() ||
            second_index >= vertices.size() || third_index >= vertices.size()) {
            continue;
        }
        const auto to_double = [](const TrackRenderVertex& vertex) {
            return std::array<double, 3>{
                static_cast<double>(vertex.position[0]),
                static_cast<double>(vertex.position[1]),
                static_cast<double>(vertex.position[2]),
            };
        };
        const auto first = to_double(vertices[first_index]);
        const auto second = to_double(vertices[second_index]);
        const auto third = to_double(vertices[third_index]);
        if (!std::isfinite(first[0]) || !std::isfinite(first[1]) ||
            !std::isfinite(first[2]) || !std::isfinite(second[0]) ||
            !std::isfinite(second[1]) || !std::isfinite(second[2]) ||
            !std::isfinite(third[0]) || !std::isfinite(third[1]) ||
            !std::isfinite(third[2])) {
            continue;
        }

        const std::array<double, 3> edge_one{
            second[0] - first[0], second[1] - first[1],
            second[2] - first[2]};
        const std::array<double, 3> edge_two{
            third[0] - first[0], third[1] - first[1],
            third[2] - first[2]};
        const auto direction_cross_edge = cross(ray_direction, edge_two);
        const auto determinant = dot(edge_one, direction_cross_edge);
        if (!std::isfinite(determinant) ||
            std::abs(determinant) <= edge_epsilon) {
            continue;
        }
        const auto inverse_determinant = 1.0 / determinant;
        const std::array<double, 3> origin_delta{
            ray_origin[0] - first[0], ray_origin[1] - first[1],
            ray_origin[2] - first[2]};
        const auto barycentric_u =
            dot(origin_delta, direction_cross_edge) * inverse_determinant;
        if (barycentric_u < -edge_epsilon ||
            barycentric_u > 1.0 + edge_epsilon) {
            continue;
        }
        const auto delta_cross_edge = cross(origin_delta, edge_one);
        const auto barycentric_v =
            dot(ray_direction, delta_cross_edge) * inverse_determinant;
        if (barycentric_v < -edge_epsilon ||
            barycentric_u + barycentric_v > 1.0 + edge_epsilon) {
            continue;
        }
        const auto distance = dot(edge_two, delta_cross_edge) *
                              inverse_determinant;
        if (!std::isfinite(distance) || distance < 0.0 ||
            distance >= closest_distance) {
            continue;
        }
        const std::array<double, 3> hit{
            ray_origin[0] + ray_direction[0] * distance,
            ray_origin[1] + ray_direction[1] * distance,
            ray_origin[2] + ray_direction[2] * distance,
        };
        if (!std::isfinite(hit[0]) || !std::isfinite(hit[1]) ||
            !std::isfinite(hit[2])) {
            continue;
        }
        closest_distance = distance;
        closest_hit = hit;
    }
    return closest_hit;
}

} // namespace

std::optional<std::array<double, 3>> intersect_course_terrain_ray(
    const TrackWorldMesh& mesh, std::array<double, 3> ray_origin,
    std::array<double, 3> ray_direction) noexcept {
    return intersect_triangle_list_ray(mesh.terrain_vertices,
                                       &mesh.terrain_indices, ray_origin,
                                       ray_direction);
}

std::optional<CourseSurfaceHit> intersect_course_surface_ray(
    const TrackWorldMesh& mesh, std::array<double, 3> ray_origin,
    std::array<double, 3> ray_direction,
    bool include_course_faces) noexcept {
    const auto terrain_hit = intersect_course_terrain_ray(
        mesh, ray_origin, ray_direction);
    std::optional<CourseSurfaceHit> closest;
    if (terrain_hit) {
        closest = CourseSurfaceHit{*terrain_hit,
                                   CourseSurfaceKind::heightfield};
    }
    if (!include_course_faces) return closest;

    const auto face_hit = intersect_triangle_list_ray(
        mesh.triangle_vertices, nullptr, ray_origin, ray_direction);
    if (!face_hit) return closest;

    const auto squared_distance = [&](const std::array<double, 3>& position) {
        const auto dx = position[0] - ray_origin[0];
        const auto dy = position[1] - ray_origin[1];
        const auto dz = position[2] - ray_origin[2];
        return dx * dx + dy * dy + dz * dz;
    };
    if (!closest || squared_distance(*face_hit) <=
                        squared_distance(closest->position)) {
        closest = CourseSurfaceHit{*face_hit, CourseSurfaceKind::course_faces};
    }
    return closest;
}

std::optional<double> sample_course_surface_height(
    const TrackWorldMesh& mesh, std::array<double, 2> world_position,
    bool include_course_faces) noexcept {
    const auto terrain_height =
        sample_course_terrain_height(mesh, world_position);
    if (!include_course_faces || mesh.triangle_vertices.empty()) {
        return terrain_height;
    }

    auto maximum_height = terrain_height.value_or(
        -std::numeric_limits<double>::infinity());
    if (std::isfinite(mesh.maximum[2])) {
        maximum_height = std::max(maximum_height, mesh.maximum[2]);
    }
    for (const auto& vertex : mesh.triangle_vertices) {
        const auto height = static_cast<double>(vertex.position[2]);
        if (std::isfinite(height)) maximum_height = std::max(maximum_height, height);
    }
    if (!std::isfinite(maximum_height)) return terrain_height;
    const auto ray_origin = std::array<double, 3>{
        world_position[0], world_position[1], maximum_height + 1.0};
    if (!std::isfinite(ray_origin[2])) return terrain_height;
    const auto face_hit = intersect_triangle_list_ray(
        mesh.triangle_vertices, nullptr, ray_origin, {0.0, 0.0, -1.0});
    if (!face_hit ||
        (terrain_height && (*face_hit)[2] < *terrain_height)) {
        return terrain_height;
    }
    return (*face_hit)[2];
}

std::optional<std::array<double, 5>>
make_course_tile_map_camera_pose(
    const AsphaltDuellCourseTileMapOverview& overview,
    std::array<std::int32_t, 2> raster_camera_pixels,
    std::size_t viewport_width, std::size_t viewport_height) noexcept {
    if (viewport_width == 0U || viewport_height == 0U ||
        overview.width == 0U || overview.height == 0U ||
        overview.width > std::numeric_limits<std::size_t>::max() /
                             overview.height ||
        overview.pixels.size() != overview.width * overview.height) {
        return std::nullopt;
    }

    constexpr auto tile_pixels =
        static_cast<double>(asphalt_duell_tile_pixel_dimension);
    const auto source_column =
        (static_cast<double>(raster_camera_pixels[0]) +
         static_cast<double>(viewport_width) * 0.5) / tile_pixels;
    const auto source_row =
        (static_cast<double>(raster_camera_pixels[1]) +
         static_cast<double>(viewport_height) * 0.5) / tile_pixels;
    const auto map_x = source_column -
                       static_cast<double>(overview.minimum_column);
    const auto map_y = source_row - static_cast<double>(overview.minimum_row);
    if (!std::isfinite(map_x) || !std::isfinite(map_y) || map_x < 0.0 ||
        map_y < 0.0 || map_x >= static_cast<double>(overview.width) ||
        map_y >= static_cast<double>(overview.height)) {
        return std::nullopt;
    }

    constexpr auto vertical_half_fov = std::numbers::pi_v<double> / 6.0;
    const auto visible_rows = static_cast<double>(viewport_height) / tile_pixels;
    const auto camera_height = visible_rows /
                               (2.0 * std::tan(vertical_half_fov));
    if (!std::isfinite(camera_height) || camera_height <= 0.0) {
        return std::nullopt;
    }

    return std::array<double, 5>{
        map_x - static_cast<double>(overview.width) * 0.5,
        static_cast<double>(overview.height) * 0.5 - map_y,
        camera_height,
        90.0,
        -90.0,
    };
}

std::optional<std::array<double, 5>>
make_inferred_course_free_camera_pose(
    const TrackWorldMesh& mesh,
    const AsphaltDuellCourseTileMapOverview& overview,
    std::array<std::int32_t, 2> raster_camera_pixels,
    std::size_t viewport_width, std::size_t viewport_height,
    const CourseTileWorldProjection* world_projection,
    CourseFreeCameraPreset preset, bool include_course_faces) noexcept {
    if (viewport_width == 0U || viewport_height == 0U) return std::nullopt;
    const auto projection = make_course_tile_map_projection(mesh, overview);
    if (!projection) return std::nullopt;

    constexpr auto tile_pixel_dimension =
        static_cast<double>(asphalt_duell_tile_pixel_dimension);
    const auto source_column =
        (static_cast<double>(raster_camera_pixels[0]) +
         static_cast<double>(viewport_width) * 0.5) /
        tile_pixel_dimension;
    const auto source_row =
        (static_cast<double>(raster_camera_pixels[1]) +
         static_cast<double>(viewport_height) * 0.5) /
        tile_pixel_dimension;
    const auto map_x = source_column -
                       static_cast<double>(overview.minimum_column);
    const auto map_y = source_row -
                       static_cast<double>(overview.minimum_row);
    const auto normalized_x = map_x / static_cast<double>(overview.width);
    const auto normalized_y = map_y / static_cast<double>(overview.height);
    if (!std::isfinite(normalized_x) || !std::isfinite(normalized_y) ||
        normalized_x < 0.0 || normalized_y < 0.0 || normalized_x >= 1.0 ||
        normalized_y >= 1.0) {
        return std::nullopt;
    }

    const auto cell_column = static_cast<std::size_t>(std::floor(map_x));
    const auto cell_row = static_cast<std::size_t>(std::floor(map_y));
    const auto cell_index = cell_row * overview.width + cell_column;
    if (cell_index >= overview.tile_cell_coverage.size() ||
        overview.tile_cell_coverage[cell_index] == 0U) {
        return std::nullopt;
    }

    double world_x{};
    double world_y{};
    double map_y_direction_x{};
    double map_y_direction_y{};
    double map_x_direction_x{};
    double map_x_direction_y{};
    if (world_projection != nullptr) {
        if (overview.tile_texture_width == 0U ||
            overview.tile_texture_height == 0U) return std::nullopt;
        const auto texture_scale_x =
            static_cast<double>(overview.tile_texture_width) /
            static_cast<double>(overview.width);
        const auto texture_scale_y =
            static_cast<double>(overview.tile_texture_height) /
            static_cast<double>(overview.height);
        const auto texture_x = map_x * texture_scale_x;
        const auto texture_y = map_y * texture_scale_y;
        const auto m00 = world_projection->world_to_texture[0];
        const auto m01 = world_projection->world_to_texture[1];
        const auto m10 = world_projection->world_to_texture[2];
        const auto m11 = world_projection->world_to_texture[3];
        const auto determinant = m00 * m11 - m01 * m10;
        if (!std::isfinite(determinant) || std::abs(determinant) <= 1.0e-9)
            return std::nullopt;
        const auto pixel_delta_x = texture_x -
                                   world_projection->texture_center[0];
        const auto pixel_delta_y = texture_y -
                                   world_projection->texture_center[1];
        world_x = world_projection->world_center[0] +
                  (m11 * pixel_delta_x - m01 * pixel_delta_y) / determinant;
        world_y = world_projection->world_center[1] +
                  (-m10 * pixel_delta_x + m00 * pixel_delta_y) / determinant;
        map_y_direction_x = -m01 / determinant;
        map_y_direction_y = m00 / determinant;
        map_x_direction_x = m11 / determinant;
        map_x_direction_y = -m10 / determinant;
    } else {
        world_x = projection->map_left + normalized_x * projection->map_width;
        world_y = projection->map_bottom + normalized_y * projection->map_height;
    }
    if (!std::isfinite(world_x) || !std::isfinite(world_y)) return std::nullopt;
    const auto terrain_x = std::clamp(
        world_x, projection->terrain_left,
        projection->terrain_left + projection->terrain_width);
    const auto terrain_y = std::clamp(
        world_y, projection->terrain_bottom,
        projection->terrain_bottom + projection->terrain_height);
    const auto surface_height = sample_course_surface_height(
        mesh, {terrain_x, terrain_y}, include_course_faces);
    if (!surface_height) return std::nullopt;

    const auto camera_clearance =
        preset == CourseFreeCameraPreset::low_angle
            ? course_low_angle_camera_clearance
            : 8.0;
    auto navigation_yaw_degrees = 0.0;
    auto navigation_pitch_degrees =
        preset == CourseFreeCameraPreset::low_angle ? -34.0 : -52.0;
    // A landscape map is much easier to explore from a camera facing across
    // its short (row) axis; portrait maps use the short column axis. This is
    // a viewer navigation heuristic, not an original camera orientation.
    if (overview.width > overview.height) {
        navigation_yaw_degrees = normalized_y > 0.5 ? -90.0 : 90.0;
        if (preset == CourseFreeCameraPreset::survey)
            navigation_pitch_degrees = -75.0;
    } else if (overview.height > overview.width) {
        navigation_yaw_degrees = normalized_x > 0.5 ? 180.0 : 0.0;
        if (preset == CourseFreeCameraPreset::survey)
            navigation_pitch_degrees = -75.0;
    }
    if (world_projection != nullptr && overview.width != overview.height) {
        constexpr auto degrees_per_radian = 180.0 / std::numbers::pi_v<double>;
        if (overview.width > overview.height) {
            navigation_yaw_degrees =
                std::atan2(map_y_direction_y, map_y_direction_x) *
                degrees_per_radian;
            if (normalized_y > 0.5) navigation_yaw_degrees += 180.0;
        } else {
            navigation_yaw_degrees =
                std::atan2(map_x_direction_y, map_x_direction_x) *
                degrees_per_radian;
            if (normalized_x > 0.5) navigation_yaw_degrees += 180.0;
        }
        navigation_yaw_degrees = std::remainder(navigation_yaw_degrees, 360.0);
    }
    // Orient the native viewer along a nearby course-face segment when its
    // local centroid distribution has a stable principal direction. This is
    // an inferred navigation aid; the map-axis heading remains the fallback.
    if (include_course_faces) {
        if (const auto road_heading = local_course_face_heading_degrees(
                mesh, {world_x, world_y}, navigation_yaw_degrees)) {
            navigation_yaw_degrees = *road_heading;
        }
    }
    return std::array<double, 5>{
        world_x, world_y, *surface_height + camera_clearance,
        navigation_yaw_degrees, navigation_pitch_degrees};
}

std::optional<std::array<std::int32_t, 2>>
make_inferred_course_raster_camera_position(
    const TrackWorldMesh& mesh,
    const AsphaltDuellCourseTileMapOverview& overview,
    std::array<double, 3> camera_position,
    std::size_t viewport_width, std::size_t viewport_height,
    const CourseTileWorldProjection* world_projection) noexcept {
    if (viewport_width == 0U || viewport_height == 0U) return std::nullopt;
    for (const auto coordinate : camera_position) {
        if (!std::isfinite(coordinate)) return std::nullopt;
    }
    const auto projection = world_projection == nullptr
        ? make_course_tile_map_projection(mesh, overview)
        : std::optional<CourseTileMapProjection>{};
    if (world_projection == nullptr && !projection) return std::nullopt;

    double normalized_x{};
    double normalized_y{};
    if (world_projection != nullptr) {
        if (overview.tile_texture_width == 0U ||
            overview.tile_texture_height == 0U || overview.width == 0U ||
            overview.height == 0U) return std::nullopt;
        const auto world_x = camera_position[0] - world_projection->world_center[0];
        const auto world_y = camera_position[1] - world_projection->world_center[1];
        const auto texture_x = world_projection->texture_center[0] +
            world_projection->world_to_texture[0] * world_x +
            world_projection->world_to_texture[1] * world_y;
        const auto texture_y = world_projection->texture_center[1] +
            world_projection->world_to_texture[2] * world_x +
            world_projection->world_to_texture[3] * world_y;
        normalized_x = texture_x /
            static_cast<double>(overview.tile_texture_width);
        normalized_y = texture_y /
            static_cast<double>(overview.tile_texture_height);
    } else {
        normalized_x =
            (camera_position[0] - projection->map_left) / projection->map_width;
        normalized_y =
            (camera_position[1] - projection->map_bottom) / projection->map_height;
    }
    const auto source_column = static_cast<double>(overview.minimum_column) +
                               normalized_x *
                                   static_cast<double>(overview.width);
    const auto source_row = static_cast<double>(overview.minimum_row) +
                            normalized_y *
                                static_cast<double>(overview.height);
    constexpr auto tile_pixel_dimension =
        static_cast<double>(asphalt_duell_tile_pixel_dimension);
    const auto camera_x = source_column * tile_pixel_dimension -
                          static_cast<double>(viewport_width) * 0.5;
    const auto camera_y = source_row * tile_pixel_dimension -
                          static_cast<double>(viewport_height) * 0.5;
    if (!std::isfinite(camera_x) || !std::isfinite(camera_y) ||
        camera_x < static_cast<double>(std::numeric_limits<std::int32_t>::min()) ||
        camera_x > static_cast<double>(std::numeric_limits<std::int32_t>::max()) ||
        camera_y < static_cast<double>(std::numeric_limits<std::int32_t>::min()) ||
        camera_y > static_cast<double>(std::numeric_limits<std::int32_t>::max())) {
        return std::nullopt;
    }
    return std::array<std::int32_t, 2>{
        static_cast<std::int32_t>(std::llround(camera_x)),
        static_cast<std::int32_t>(std::llround(camera_y))};
}

} // namespace mcr::render
