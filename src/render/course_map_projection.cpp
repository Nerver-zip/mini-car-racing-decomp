#include "mcr/render/track_world_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

namespace mcr::render {
namespace {

constexpr std::size_t model_mask_dimension = 512U;
constexpr double minimum_alignment_score = 0.30;

struct Point2 {
    double x{};
    double y{};
};

struct Candidate {
    double score{-1.0};
    double intersection{};
    double projected_mesh_area{};
    double theta_x{};
    double theta_y{};
    double scale_x{};
    double scale_y{};
    double offset_x{};
    double offset_y{};
};

struct RoadMaskProfile {
    std::uint32_t maximum_chroma{};
    std::uint32_t minimum_luminance{};
    std::uint32_t maximum_luminance{};
};

struct FitData {
    std::vector<std::uint8_t> face_mask;
    std::vector<Point2> road_points;
    std::vector<Point2> coarse_road_points;
    Point2 world_minimum{};
    Point2 world_maximum{};
    Point2 world_center{};
    Point2 raster_center{};
    double world_width{};
    double world_height{};
    double mesh_area{};
    std::size_t raster_width{};
    std::size_t raster_height{};
    std::size_t block_size{};
};

[[nodiscard]] bool rasterize_mesh(const TrackWorldMesh& mesh,
                                  FitData& fit) {
    if (mesh.triangle_vertices.empty() ||
        mesh.triangle_vertices.size() % 3U != 0U) {
        return false;
    }
    fit.world_minimum = {std::numeric_limits<double>::infinity(),
                         std::numeric_limits<double>::infinity()};
    fit.world_maximum = {-std::numeric_limits<double>::infinity(),
                         -std::numeric_limits<double>::infinity()};
    for (const auto& vertex : mesh.triangle_vertices) {
        const auto x = static_cast<double>(vertex.position[0]);
        const auto y = static_cast<double>(vertex.position[1]);
        if (!std::isfinite(x) || !std::isfinite(y)) return false;
        fit.world_minimum.x = std::min(fit.world_minimum.x, x);
        fit.world_minimum.y = std::min(fit.world_minimum.y, y);
        fit.world_maximum.x = std::max(fit.world_maximum.x, x);
        fit.world_maximum.y = std::max(fit.world_maximum.y, y);
    }
    fit.world_width = fit.world_maximum.x - fit.world_minimum.x;
    fit.world_height = fit.world_maximum.y - fit.world_minimum.y;
    if (!std::isfinite(fit.world_width) || !std::isfinite(fit.world_height) ||
        fit.world_width <= 0.0 || fit.world_height <= 0.0) {
        return false;
    }

    fit.face_mask.assign(model_mask_dimension * model_mask_dimension, 0U);
    for (std::size_t face = 0; face < mesh.triangle_vertices.size(); face += 3U) {
        std::array<Point2, 3U> points{};
        for (std::size_t corner = 0; corner < points.size(); ++corner) {
            const auto& position = mesh.triangle_vertices[face + corner].position;
            points[corner] = {
                (static_cast<double>(position[0]) - fit.world_minimum.x) /
                    fit.world_width * static_cast<double>(model_mask_dimension - 1U),
                (fit.world_maximum.y - static_cast<double>(position[1])) /
                    fit.world_height * static_cast<double>(model_mask_dimension - 1U),
            };
        }
        const auto denominator =
            (points[1].y - points[2].y) * (points[0].x - points[2].x) +
            (points[2].x - points[1].x) * (points[0].y - points[2].y);
        if (std::abs(denominator) <= 1.0e-9) continue;

        const auto min_x = std::max(0.0, std::ceil(std::min(
            {points[0].x, points[1].x, points[2].x})));
        const auto max_x = std::min(
            static_cast<double>(model_mask_dimension - 1U),
            std::floor(std::max({points[0].x, points[1].x, points[2].x})));
        const auto min_y = std::max(0.0, std::ceil(std::min(
            {points[0].y, points[1].y, points[2].y})));
        const auto max_y = std::min(
            static_cast<double>(model_mask_dimension - 1U),
            std::floor(std::max({points[0].y, points[1].y, points[2].y})));
        if (min_x > max_x || min_y > max_y) continue;

        for (auto y = static_cast<std::size_t>(min_y);
             y <= static_cast<std::size_t>(max_y); ++y) {
            for (auto x = static_cast<std::size_t>(min_x);
                 x <= static_cast<std::size_t>(max_x); ++x) {
                const auto px = static_cast<double>(x);
                const auto py = static_cast<double>(y);
                const auto alpha =
                    ((points[1].y - points[2].y) * (px - points[2].x) +
                     (points[2].x - points[1].x) * (py - points[2].y)) /
                    denominator;
                const auto beta =
                    ((points[2].y - points[0].y) * (px - points[2].x) +
                     (points[0].x - points[2].x) * (py - points[2].y)) /
                    denominator;
                const auto gamma = 1.0 - alpha - beta;
                if (alpha >= -1.0e-9 && beta >= -1.0e-9 &&
                    gamma >= -1.0e-9) {
                    fit.face_mask[y * model_mask_dimension + x] = 1U;
                }
            }
        }
    }

    double center_x{};
    double center_y{};
    std::size_t covered{};
    for (std::size_t y = 0; y < model_mask_dimension; ++y) {
        for (std::size_t x = 0; x < model_mask_dimension; ++x) {
            if (fit.face_mask[y * model_mask_dimension + x] == 0U) continue;
            center_x += static_cast<double>(x);
            center_y += static_cast<double>(y);
            ++covered;
        }
    }
    if (covered == 0U) return false;
    const auto denominator = static_cast<double>(model_mask_dimension - 1U);
    fit.world_center = {
        fit.world_minimum.x + center_x / static_cast<double>(covered) /
                                  denominator * fit.world_width,
        fit.world_maximum.y - center_y / static_cast<double>(covered) /
                                  denominator * fit.world_height,
    };
    fit.mesh_area = static_cast<double>(covered) * fit.world_width /
                    denominator * fit.world_height / denominator;
    return std::isfinite(fit.mesh_area) && fit.mesh_area > 0.0;
}

[[nodiscard]] bool collect_road_pixels(
    const AsphaltDuellCourseTileMapOverview& overview, FitData& fit,
    const RoadMaskProfile& profile) {
    if (overview.tile_texture_width == 0U ||
        overview.tile_texture_height == 0U ||
        overview.tile_texture_pixels_per_cell == 0U ||
        overview.tile_texture_width >
            std::numeric_limits<std::size_t>::max() /
                overview.tile_texture_height ||
        overview.tile_texture_pixels.size() !=
            overview.tile_texture_width * overview.tile_texture_height) {
        return false;
    }

    fit.block_size = std::min<std::size_t>(8U,
                                          overview.tile_texture_pixels_per_cell);
    fit.raster_width =
        (overview.tile_texture_width + fit.block_size - 1U) / fit.block_size;
    fit.raster_height =
        (overview.tile_texture_height + fit.block_size - 1U) / fit.block_size;
    std::size_t center_x_count{};
    std::size_t center_y_count{};
    // Coarse hypotheses are only search seeds; final refinement scores every
    // detected road block below.
    constexpr std::size_t coarse_sample_spacing = 4U;
    for (std::size_t coarse_y = 0; coarse_y < fit.raster_height; ++coarse_y) {
        for (std::size_t coarse_x = 0; coarse_x < fit.raster_width; ++coarse_x) {
            const auto first_x = coarse_x * fit.block_size;
            const auto first_y = coarse_y * fit.block_size;
            const auto end_x = std::min(first_x + fit.block_size,
                                        overview.tile_texture_width);
            const auto end_y = std::min(first_y + fit.block_size,
                                        overview.tile_texture_height);
            std::size_t samples{};
            std::size_t road_samples{};
            for (auto y = first_y; y < end_y; ++y) {
                for (auto x = first_x; x < end_x; ++x) {
                    const auto pixel = overview.tile_texture_pixels[
                        y * overview.tile_texture_width + x];
                    const auto red5 = static_cast<std::uint32_t>((pixel >> 11U) & 0x1fU);
                    const auto green6 = static_cast<std::uint32_t>((pixel >> 5U) & 0x3fU);
                    const auto blue5 = static_cast<std::uint32_t>(pixel & 0x1fU);
                    const auto red = (red5 << 3U) | (red5 >> 2U);
                    const auto green = (green6 << 2U) | (green6 >> 4U);
                    const auto blue = (blue5 << 3U) | (blue5 >> 2U);
                    const auto low = std::min({red, green, blue});
                    const auto high = std::max({red, green, blue});
                    const auto luminance =
                        (299U * red + 587U * green + 114U * blue) / 1000U;
                    if (high - low <= profile.maximum_chroma &&
                        luminance >= profile.minimum_luminance &&
                        luminance <= profile.maximum_luminance) {
                        ++road_samples;
                    }
                    ++samples;
                }
            }
            // This is the same >25% block coverage used to reduce the source
            // road mask before fitting, which suppresses isolated markings.
            if (samples > 0U && road_samples * 100U > samples * 25U) {
                fit.road_points.push_back({static_cast<double>(coarse_x),
                                           static_cast<double>(coarse_y)});
                center_x_count += coarse_x;
                center_y_count += coarse_y;
                if (coarse_x % coarse_sample_spacing == 0U &&
                    coarse_y % coarse_sample_spacing == 0U)
                    fit.coarse_road_points.push_back(
                        {static_cast<double>(coarse_x),
                         static_cast<double>(coarse_y)});
            }
        }
    }
    if (fit.road_points.empty()) return false;
    fit.raster_center = {
        static_cast<double>(center_x_count) /
            static_cast<double>(fit.road_points.size()),
        static_cast<double>(center_y_count) /
            static_cast<double>(fit.road_points.size()),
    };
    if (fit.coarse_road_points.size() < 16U)
        fit.coarse_road_points = fit.road_points;
    return true;
}

[[nodiscard]] Candidate evaluate_candidate(const FitData& fit,
                                            double theta_x,
                                            double theta_y,
                                            double scale_x,
                                            double scale_y,
                                            double offset_x,
                                            double offset_y,
                                            const std::vector<Point2>& points,
                                            double point_weight) {
    Candidate candidate;
    candidate.theta_x = theta_x;
    candidate.theta_y = theta_y;
    candidate.scale_x = scale_x;
    candidate.scale_y = scale_y;
    candidate.offset_x = offset_x;
    candidate.offset_y = offset_y;
    const auto a = scale_x * std::cos(theta_x);
    const auto b = scale_x * std::sin(theta_x);
    const auto c = scale_y * std::cos(theta_y);
    const auto d = scale_y * std::sin(theta_y);
    const auto determinant = a * d - c * b;
    if (!std::isfinite(determinant) || std::abs(determinant) <= 1.0e-6)
        return candidate;

    const auto raster_area = static_cast<double>(fit.road_points.size());
    candidate.projected_mesh_area = fit.mesh_area * std::abs(determinant);
    if (candidate.projected_mesh_area < raster_area * 0.18 ||
        candidate.projected_mesh_area > raster_area * 3.0) {
        return candidate;
    }

    for (const auto& point : points) {
        const auto dx = point.x - fit.raster_center.x - offset_x;
        const auto dy = point.y - fit.raster_center.y - offset_y;
        const auto world_x = fit.world_center.x + (d * dx - c * dy) / determinant;
        const auto world_y = fit.world_center.y + (-b * dx + a * dy) / determinant;
        const auto model_x =
            (world_x - fit.world_minimum.x) / fit.world_width *
            static_cast<double>(model_mask_dimension - 1U);
        const auto model_y =
            (fit.world_maximum.y - world_y) / fit.world_height *
            static_cast<double>(model_mask_dimension - 1U);
        if (model_x < 0.0 || model_y < 0.0 ||
            model_x >= static_cast<double>(model_mask_dimension) ||
            model_y >= static_cast<double>(model_mask_dimension)) {
            continue;
        }
        const auto x = static_cast<std::size_t>(model_x);
        const auto y = static_cast<std::size_t>(model_y);
        if (fit.face_mask[y * model_mask_dimension + x] != 0U)
            candidate.intersection += point_weight;
    }
    const auto denominator = candidate.projected_mesh_area + raster_area;
    if (denominator > 0.0) {
        candidate.score = 2.0 * candidate.intersection / denominator;
    }
    return candidate;
}

} // namespace

namespace {

[[nodiscard]] std::optional<CourseTileWorldProjection>
fit_course_tile_world_projection(
    const FitData& fit,
    const AsphaltDuellCourseTileMapOverview& overview) {
    if (fit.coarse_road_points.empty()) {
        return std::nullopt;
    }

    Candidate best;
    const auto coarse_weight = static_cast<double>(fit.road_points.size()) /
                               static_cast<double>(fit.coarse_road_points.size());
    for (int theta_x_degrees = 0; theta_x_degrees < 360;
         theta_x_degrees += 15) {
        const auto theta_x = static_cast<double>(theta_x_degrees) *
                             3.14159265358979323846 / 180.0;
        for (int theta_y_degrees = 0; theta_y_degrees < 360;
             theta_y_degrees += 15) {
            const auto theta_y = static_cast<double>(theta_y_degrees) *
                                 3.14159265358979323846 / 180.0;
            for (double scale_x = 10.0; scale_x <= 90.0; scale_x += 10.0) {
                for (double scale_y = 5.0; scale_y <= 50.0; scale_y += 5.0) {
                    const auto candidate = evaluate_candidate(
                        fit, theta_x, theta_y, scale_x, scale_y, 0.0, 0.0,
                        fit.coarse_road_points, coarse_weight);
                    if (candidate.score > best.score) best = candidate;
                }
            }
        }
    }
    if (best.score < 0.0) return std::nullopt;

    const auto coarse_theta_x_degrees =
        static_cast<int>(std::lround(best.theta_x * 180.0 /
                                     3.14159265358979323846));
    const auto coarse_theta_y_degrees =
        static_cast<int>(std::lround(best.theta_y * 180.0 /
                                     3.14159265358979323846));
    Candidate refined = best;
    for (int theta_x_degrees = coarse_theta_x_degrees - 15;
         theta_x_degrees <= coarse_theta_x_degrees + 15;
         theta_x_degrees += 3) {
        const auto theta_x = static_cast<double>(theta_x_degrees) *
                             3.14159265358979323846 / 180.0;
        for (int theta_y_degrees = coarse_theta_y_degrees - 15;
             theta_y_degrees <= coarse_theta_y_degrees + 15;
             theta_y_degrees += 3) {
            const auto theta_y = static_cast<double>(theta_y_degrees) *
                                 3.14159265358979323846 / 180.0;
            for (double scale_x = std::max(2.0, best.scale_x - 15.0);
                 scale_x <= best.scale_x + 15.0; scale_x += 5.0) {
                for (double scale_y = std::max(2.0, best.scale_y - 10.0);
                     scale_y <= best.scale_y + 10.0; scale_y += 5.0) {
                    const auto candidate = evaluate_candidate(
                        fit, theta_x, theta_y, scale_x, scale_y, 0.0, 0.0,
                        fit.road_points, 1.0);
                    if (candidate.score > refined.score) refined = candidate;
                }
            }
        }
    }

    best = refined;
    for (double offset_y = -12.0; offset_y <= 12.0; offset_y += 2.0) {
        for (double offset_x = -12.0; offset_x <= 12.0; offset_x += 2.0) {
            const auto candidate = evaluate_candidate(
                fit, best.theta_x, best.theta_y, best.scale_x, best.scale_y,
                offset_x, offset_y, fit.road_points, 1.0);
            if (candidate.score > best.score) best = candidate;
        }
    }

    for (const auto step : {1.0, 0.25, 0.05}) {
        for (std::size_t parameter = 0; parameter < 6U; ++parameter) {
            auto local_best = best;
            for (int delta = -2; delta <= 2; ++delta) {
                auto theta_x = best.theta_x;
                auto theta_y = best.theta_y;
                auto scale_x = best.scale_x;
                auto scale_y = best.scale_y;
                auto offset_x = best.offset_x;
                auto offset_y = best.offset_y;
                const auto adjustment = static_cast<double>(delta) * step;
                switch (parameter) {
                case 0U: theta_x += adjustment * 3.14159265358979323846 / 180.0; break;
                case 1U: theta_y += adjustment * 3.14159265358979323846 / 180.0; break;
                case 2U: scale_x = std::max(1.0, scale_x + adjustment); break;
                case 3U: scale_y = std::max(1.0, scale_y + adjustment); break;
                case 4U: offset_x += adjustment; break;
                case 5U: offset_y += adjustment; break;
                default: break;
                }
                const auto candidate = evaluate_candidate(
                    fit, theta_x, theta_y, scale_x, scale_y, offset_x,
                    offset_y, fit.road_points, 1.0);
                if (candidate.score > local_best.score) local_best = candidate;
            }
            best = local_best;
        }
    }
    if (!std::isfinite(best.score) || best.score < minimum_alignment_score)
        return std::nullopt;

    const auto matrix_xx = best.scale_x * std::cos(best.theta_x);
    const auto matrix_xy = best.scale_y * std::cos(best.theta_y);
    const auto matrix_yx = best.scale_x * std::sin(best.theta_x);
    const auto matrix_yy = best.scale_y * std::sin(best.theta_y);
    const auto texture_scale_x =
        static_cast<double>(overview.tile_texture_width) /
        static_cast<double>(fit.raster_width);
    const auto texture_scale_y =
        static_cast<double>(overview.tile_texture_height) /
        static_cast<double>(fit.raster_height);
    const auto pixel_center_offset =
        (static_cast<double>(fit.block_size) - 1.0) * 0.5;

    CourseTileWorldProjection projection;
    projection.world_center = {fit.world_center.x, fit.world_center.y};
    projection.texture_center = {
        (fit.raster_center.x + best.offset_x) *
                texture_scale_x + pixel_center_offset,
        (fit.raster_center.y + best.offset_y) *
                texture_scale_y + pixel_center_offset,
    };
    projection.world_to_texture = {
        matrix_xx * texture_scale_x,
        matrix_xy * texture_scale_x,
        matrix_yx * texture_scale_y,
        matrix_yy * texture_scale_y,
    };
    projection.alignment_f1 = best.score;
    return projection;
}

} // namespace

std::optional<CourseTileWorldProjection>
estimate_course_tile_world_projection(
    const TrackWorldMesh& mesh,
    const AsphaltDuellCourseTileMapOverview& overview) {
    constexpr std::array<RoadMaskProfile, 3U> road_profiles{{
        {7U, 60U, 130U},
        {12U, 45U, 145U},
        {20U, 35U, 165U},
    }};

    FitData geometry;
    if (!rasterize_mesh(mesh, geometry)) return std::nullopt;

    for (const auto& profile : road_profiles) {
        auto fit = geometry;
        if (!collect_road_pixels(overview, fit, profile)) continue;
        auto projection = fit_course_tile_world_projection(fit, overview);
        if (projection) return projection;
    }
    return std::nullopt;
}

} // namespace mcr::render
