#include "mcr/render/track_world_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace mcr::render {
namespace {

using Vec3 = std::array<float, 3>;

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
    return {position, color, normalize(normal)};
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

    mesh.terrain_vertices.reserve(dimension * dimension);
    for (std::size_t row = 0; row < dimension; ++row) {
        for (std::size_t column = 0; column < dimension; ++column) {
            const auto index = row * dimension + column;
            const auto left = column == 0U ? column : column - 1U;
            const auto right = std::min(column + 1U, dimension - 1U);
            const auto above = row == 0U ? row : row - 1U;
            const auto below = std::min(row + 1U, dimension - 1U);
            const auto dx = std::max(static_cast<float>(right - left) * sample_spacing,
                                     sample_spacing);
            const auto dy = std::max(static_cast<float>(below - above) * sample_spacing,
                                     sample_spacing);
            const auto dz_dx = (heights[row * dimension + right] -
                                heights[row * dimension + left]) / dx;
            const auto dz_dy = (heights[below * dimension + column] -
                                heights[above * dimension + column]) / dy;
            const auto x = -half_extent + static_cast<float>(column) * sample_spacing;
            const auto y = -half_extent + static_cast<float>(row) * sample_spacing;
            const auto z = heights[index];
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

    if (dimension > 1U) {
        const auto quad_count = (dimension - 1U) * (dimension - 1U);
        mesh.terrain_indices.reserve(quad_count * 6U);
        for (std::size_t row = 0; row + 1U < dimension; ++row) {
            for (std::size_t column = 0; column + 1U < dimension; ++column) {
                const auto a = static_cast<std::uint32_t>(row * dimension + column);
                const auto b = a + 1U;
                const auto c = a + static_cast<std::uint32_t>(dimension);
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

} // namespace mcr::render
