#include "mcr/simulation/extended.hpp"
#include "mcr/simulation/deterministic_math.hpp"
#include "height.hpp"
#include "numeric.hpp"

#include "mcr/simulation/opponent_course_navigation.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace mcr::simulation {

using physics::HeightQuery;
using physics::store_x87_float;
using physics::triangle_height;

namespace {

constexpr std::size_t kMaxCollectedFaces = 400U;
constexpr std::size_t kMaxObjectiveFaceGridCellReferences = 400U;

void compute_missing_face_slopes(
    const std::vector<formats::AsphaltDuellCoursePoint>& vertices,
    std::vector<CourseTriangleFace>& faces) noexcept {
    for (auto& f : faces) {
        if (f.slope_magnitude == 0.0F &&
            f.vertices[0] >= 0 && f.vertices[1] >= 0 && f.vertices[2] >= 0 &&
            static_cast<std::size_t>(f.vertices[0]) < vertices.size() &&
            static_cast<std::size_t>(f.vertices[1]) < vertices.size() &&
            static_cast<std::size_t>(f.vertices[2]) < vertices.size()) {
            const auto& v0 = vertices[static_cast<std::size_t>(f.vertices[0])];
            const auto& v1 = vertices[static_cast<std::size_t>(f.vertices[1])];
            const auto& v2 = vertices[static_cast<std::size_t>(f.vertices[2])];
            // FUN_0044c6f0 (0x44cb1c..0x44cbda) stores both edge
            // vectors. Keep the directed differences and FCHS signs
            // even on horizontal faces, where FPATAN sees signed zero.
            const Extended ax = v1.x - v2.x, bx = v0.x - v1.x;
            const Extended ay = v1.y - v2.y, by = v0.y - v1.y;
            const Extended az = v1.z - v2.z, bz = v0.z - v1.z;
            const auto nx = -(az * by - ay * bz);
            const Extended ny = store_x87_float(-(ax * bz - bx * az));
            const auto z = -(bx * ay - ax * by);
            // FST (0x44cb8b) keeps the extended value in ST(0).
            // Its first multiply reads back the rounded copy.
            const Extended nz = store_x87_float(z);
            const Extended length = store_x87_float(dmath::sqrt(z * nz + ny * ny + nx * nx));
            if (length == 0 || nz == 0) continue;
            const auto x_unit = nx / length;
            const auto y_unit = ny / length;
            const auto z_unit = nz / length;
            f.slope_magnitude = store_x87_float(dmath::sqrt(y_unit * y_unit + x_unit * x_unit) / z_unit);
            f.slope_azimuth = store_x87_float(dmath::atan2(y_unit, x_unit));
        }
    }
}

[[nodiscard]] std::array<OriginalSurfaceParameters, 3U>
surface_table_for_theme(std::uint32_t theme) noexcept {
    // Matches FUN_0044d070 (0x44d070..0x44d2ee) surface parameter table by theme (0..9).
    OriginalSurfaceParameters road{1.0F, 1.0F, 1.0F};
    OriginalSurfaceParameters offroad1{0.8F, 0.5F, 2.0F};
    OriginalSurfaceParameters offroad2{0.8F, 0.5F, 2.0F};
    if (theme == 1U) {
        offroad2 = {0.2F, 0.1F, 0.7F};
    } else if (theme == 9U) {
        offroad2 = {1.0F, 0.5F, 1.5F};
    }
    return {road, offroad1, offroad2};
}

void build_face_grid_from_aabbs(
    const std::vector<formats::AsphaltDuellCoursePoint>& vertices,
    const std::vector<CourseTriangleFace>& faces,
    std::uint32_t face_grid_dim,
    float face_grid_cell_size,
    float world_half_extent,
    std::vector<std::vector<std::uint32_t>>& out_grid) {
    out_grid.clear();
    if (face_grid_dim == 0U || face_grid_cell_size <= 0.0F) return;
    const std::size_t cell_count =
        static_cast<std::size_t>(face_grid_dim) *
        static_cast<std::size_t>(face_grid_dim);
    out_grid.resize(cell_count);
    const int max_cell = static_cast<int>(face_grid_dim) - 1;
    const auto coord_to_cell = [&](float coord) -> int {
        const int idx = static_cast<int>(std::floor(
            (coord + world_half_extent) / face_grid_cell_size));
        return std::clamp(idx, 0, max_cell);
    };
    for (std::uint32_t fi = 0; fi < faces.size(); ++fi) {
        const auto& f = faces[fi];
        const auto& v0 = vertices[static_cast<std::size_t>(f.vertices[0])];
        const auto& v1 = vertices[static_cast<std::size_t>(f.vertices[1])];
        const auto& v2 = vertices[static_cast<std::size_t>(f.vertices[2])];
        const int ix0 = coord_to_cell(std::min({v0.x, v1.x, v2.x}));
        const int ix1 = coord_to_cell(std::max({v0.x, v1.x, v2.x}));
        const int iy0 = coord_to_cell(std::min({v0.y, v1.y, v2.y}));
        const int iy1 = coord_to_cell(std::max({v0.y, v1.y, v2.y}));
        for (int gy = iy0; gy <= iy1; ++gy) {
            for (int gx = ix0; gx <= ix1; ++gx) {
                const std::size_t cell =
                    static_cast<std::size_t>(gy) * face_grid_dim +
                    static_cast<std::size_t>(gx);
                out_grid[cell].push_back(fi);
            }
        }
    }
}

} // namespace

bool original_projectile_point_in_triangle_2d(
    float px, float py,
    const formats::AsphaltDuellCoursePoint& v0,
    const formats::AsphaltDuellCoursePoint& v1,
    const formats::AsphaltDuellCoursePoint& v2) noexcept {
    // FUN_00412190 (0x4121f7..0x41222a): nothing is stored between the x87 operations.
    // Each difference, product and the cross product are 53-bit intermediates (D-28),
    // so the edge test is evaluated in double from float operands, and the sign is
    // tested against 0.0 at 0x41222c without a float store. All three edges must have
    // cross <= 0. A point just outside an edge can still give cross == 0 in float.
    const std::array<formats::AsphaltDuellCoursePoint, 3> verts{v0, v1, v2};
    int inside_count = 0;
    for (std::size_t i = 0; i < 3U; ++i) {
        const auto& a = verts[i];
        const auto& b = verts[(i + 1U) % 3U];
        const double dx = static_cast<double>(b.x) - static_cast<double>(a.x);
        const double dy = static_cast<double>(b.y) - static_cast<double>(a.y);
        const double cross = (static_cast<double>(py) - static_cast<double>(a.y)) * dx -
                             (static_cast<double>(px) - static_cast<double>(a.x)) * dy;
        if (cross <= 0.0) {
            ++inside_count;
        }
    }
    return inside_count == 3;
}

bool original_car_point_in_triangle_2d(
    float px, float py,
    const formats::AsphaltDuellCoursePoint& v0,
    const formats::AsphaltDuellCoursePoint& v1,
    const formats::AsphaltDuellCoursePoint& v2) noexcept {
    // FUN_0040a0a0 (0x40a14e..0x40a18d): the edge vector components are stored as float
    // (fstp DWORD at 0x40a13f and 0x40a14a); the two products and their difference are
    // 53-bit intermediates; the cross product is stored as float (fstp DWORD at 0x40a168)
    // before the test against 0.0 at 0x40a170.
    const std::array<formats::AsphaltDuellCoursePoint, 3> verts{v0, v1, v2};
    int inside_count = 0;
    for (std::size_t i = 0; i < 3U; ++i) {
        const auto& a = verts[i];
        const auto& b = verts[(i + 1U) % 3U];
        const float dx = static_cast<float>(static_cast<double>(b.x) - static_cast<double>(a.x));
        const float dy = static_cast<float>(static_cast<double>(b.y) - static_cast<double>(a.y));
        const double cross = (static_cast<double>(py) - static_cast<double>(a.y)) * static_cast<double>(dx) -
                             (static_cast<double>(px) - static_cast<double>(a.x)) * static_cast<double>(dy);
        if (static_cast<float>(cross) <= 0.0F) {
            ++inside_count;
        }
    }
    return inside_count == 3;
}

CourseCollisionWorld CourseCollisionWorld::from_course_payload(
    const formats::AsphaltDuellCoursePayloadView& payload) {
    CourseCollisionWorld world;
    world.world_half_extent_ = payload.world_half_extent();
    world.course_theme_ = payload.course_theme();
    world.track_studio_course_ = made_by_track_studio(payload);
    world.surface_table_ = surface_table_for_theme(world.course_theme_);
    world.height_grid_dim_ = payload.height_grid_dimension;
    world.face_grid_dim_ = payload.face_grid_dimension();
    world.face_grid_cell_size_ = payload.face_grid_cell_size();

    for (std::size_t i = 0; i < payload.opaque_prefix_record_count; ++i) {
        if (const auto record = payload.interactive_record(i)) {
            world.hazards_.push_back({record->record_type, record->position.x,
                                      record->position.y, record->position.z,
                                      record->direction.x, record->direction.y,
                                      record->direction.z});
        }
    }

    world.vertices_.reserve(payload.vertex_count);
    for (std::uint32_t i = 0; i < payload.vertex_count; ++i) {
        if (const auto v = payload.vertex(i)) {
            world.vertices_.push_back(*v);
        }
    }

    world.faces_.reserve(payload.face_count);
    for (std::uint32_t i = 0; i < payload.face_count; ++i) {
        if (const auto f = payload.decoded_face(i)) {
            world.faces_.push_back(CourseTriangleFace{
                f->vertices,
                f->neighbors,
                f->layer,
                f->flags,
                f->face_id,
                0.0F, 0.0F, // FUN_0044c6f0 overwrites both serialized slope words.
            });
        }
    }
    compute_missing_face_slopes(world.vertices_, world.faces_);

    const std::size_t height_count =
        static_cast<std::size_t>(world.height_grid_dim_) *
        static_cast<std::size_t>(world.height_grid_dim_);
    world.height_samples_.reserve(height_count);
    for (std::uint32_t r = 0; r < world.height_grid_dim_; ++r) {
        for (std::uint32_t c = 0; c < world.height_grid_dim_; ++c) {
            world.height_samples_.push_back(
                payload.height_sample(r, c).value_or(0.0F));
        }
    }

    if (payload.has_face_grid && world.face_grid_dim_ > 0U) {
        const std::size_t cell_count =
            static_cast<std::size_t>(world.face_grid_dim_) *
            static_cast<std::size_t>(world.face_grid_dim_);
        world.face_grid_.resize(cell_count);
        for (std::size_t cell = 0; cell < cell_count; ++cell) {
            const auto range = payload.face_grid_cell(cell);
            if (!range || range->count <= 0) continue;
            auto& bucket = world.face_grid_[cell];
            bucket.reserve(static_cast<std::size_t>(range->count));
            for (std::int16_t k = 0; k < range->count; ++k) {
                if (const auto fi = payload.face_grid_ref_index(
                        static_cast<std::size_t>(range->first_ref) +
                        static_cast<std::size_t>(k))) {
                    bucket.push_back(static_cast<std::uint32_t>(*fi));
                }
            }
        }
    } else {
        build_face_grid_from_aabbs(
            world.vertices_, world.faces_, world.face_grid_dim_,
            world.face_grid_cell_size_, world.world_half_extent_,
            world.face_grid_);
    }
    return world;
}

CourseCollisionWorld CourseCollisionWorld::from_triangles(
    std::vector<formats::AsphaltDuellCoursePoint> vertices,
    std::vector<CourseTriangleFace> faces,
    float world_half_extent,
    std::uint32_t course_theme,
    std::vector<float> height_samples,
    std::uint32_t height_grid_dim,
    std::uint32_t face_grid_dim) {
    CourseCollisionWorld world;
    world.vertices_ = std::move(vertices);
    world.faces_ = std::move(faces);
    compute_missing_face_slopes(world.vertices_, world.faces_);
    world.world_half_extent_ = world_half_extent;
    world.course_theme_ = course_theme;
    world.surface_table_ = surface_table_for_theme(course_theme);
    world.height_grid_dim_ = height_grid_dim;
    world.height_samples_ = std::move(height_samples);
    world.face_grid_dim_ = face_grid_dim;
    world.face_grid_cell_size_ = (face_grid_dim > 0U)
        ? (2.0F * world_half_extent) / static_cast<float>(face_grid_dim)
        : 1.0F;
    build_face_grid_from_aabbs(
        world.vertices_, world.faces_, world.face_grid_dim_,
        world.face_grid_cell_size_, world.world_half_extent_,
        world.face_grid_);
    return world;
}

CourseCollisionWorld CourseCollisionWorld::flat_plane(float half_extent) {
    CourseCollisionWorld world;
    world.world_half_extent_ = half_extent;
    return world;
}

void CourseCollisionWorld::collect_faces(
    float min_x, float min_y, float max_x, float max_y,
    std::vector<std::uint32_t>& out_face_indices) const {
    out_face_indices.clear();
    if (faces_.empty() || face_grid_dim_ == 0U || face_grid_cell_size_ <= 0.0F) {
        return;
    }
    const int max_cell = static_cast<int>(face_grid_dim_) - 1;
    const auto coord_to_cell = [&](float coord) -> int {
        const int idx = static_cast<int>(std::floor(
            (coord + world_half_extent_) / face_grid_cell_size_));
        return std::clamp(idx, 0, max_cell);
    };
    const int ix0 = coord_to_cell(min_x);
    const int ix1 = coord_to_cell(max_x);
    const int iy0 = coord_to_cell(min_y);
    const int iy1 = coord_to_cell(max_y);

    for (int gy = iy0; gy <= iy1; ++gy) {
        for (int gx = ix0; gx <= ix1; ++gx) {
            const std::size_t cell =
                static_cast<std::size_t>(gy) * face_grid_dim_ +
                static_cast<std::size_t>(gx);
            for (const std::uint32_t fi : face_grid_[cell]) {
                if (std::find(out_face_indices.begin(), out_face_indices.end(),
                              fi) == out_face_indices.end()) {
                    out_face_indices.push_back(fi);
                    if (out_face_indices.size() >= kMaxCollectedFaces) {
                        return;
                    }
                }
            }
        }
    }
}

void CourseCollisionWorld::collect_face_grid_cell(
    float x, float y, std::vector<std::uint32_t>& out_face_indices) const {
    out_face_indices.clear();
    if (faces_.empty() || face_grid_dim_ == 0U ||
        !std::isfinite(face_grid_cell_size_) || face_grid_cell_size_ <= 0.0F ||
        !std::isfinite(world_half_extent_) || !std::isfinite(x) || !std::isfinite(y)) {
        return;
    }
    const auto to_cell = [&](float coordinate) -> std::uint32_t {
        const float scaled = (coordinate + world_half_extent_) / face_grid_cell_size_;
        if (scaled <= 0.0F) return 0U;
        const auto last = face_grid_dim_ - 1U;
        if (!std::isfinite(scaled) || scaled >= static_cast<float>(last)) return last;
        return static_cast<std::uint32_t>(std::floor(scaled));
    };
    const auto cell_x = to_cell(x);
    const auto cell_y = to_cell(y);
    const auto cell = static_cast<std::size_t>(cell_y) * face_grid_dim_ + cell_x;
    if (cell >= face_grid_.size()) return;

    const auto& references = face_grid_[cell];
    // FUN_0044c640 returns zero for a cell with more than 400 references.
    if (references.size() > kMaxObjectiveFaceGridCellReferences) return;
    out_face_indices = references;
}

std::optional<std::int8_t> CourseCollisionWorld::interactive_layer(
    const formats::AsphaltDuellCoursePoint& point) const {
    std::vector<std::uint32_t> candidates;
    collect_face_grid_cell(point.x, point.y, candidates);
    std::optional<std::int8_t> layer;
    for (auto index : candidates) {
        if (index >= faces_.size()) continue;
        const auto& face = faces_[index];
        if (std::any_of(face.vertices.begin(), face.vertices.end(), [&](auto i) {
                return i < 0 || static_cast<std::size_t>(i) >= vertices_.size();
            })) continue;
        const auto& a = vertices_[face.vertices[0]];
        const auto& b = vertices_[face.vertices[1]];
        const auto& c = vertices_[face.vertices[2]];
        // 0x421df2..0x421e4f uses the same unspilled edge tests as 0x412190.
        if (!original_projectile_point_in_triangle_2d(point.x, point.y, a, b, c)) continue;
        const float height = store_x87_float(triangle_height(HeightQuery::car, point.x, point.y, a, b, c));
        // 0x421e6a..0x421e98 takes the first containing face unconditionally,
        // then the last within the strict tolerance at 0x45cfa0.
        if (!layer || std::abs(double(height) - point.z) < double(0.1F)) layer = face.layer;
    }
    return layer;
}

OriginalProjectileGround original_projectile_ground(
    const CourseCollisionWorld& world,
    const formats::AsphaltDuellCoursePoint& previous,
    const formats::AsphaltDuellCoursePoint& current) {
    std::vector<std::uint32_t> candidates;
    world.collect_faces(std::min(previous.x, current.x), std::min(previous.y, current.y),
                        std::max(previous.x, current.x), std::max(previous.y, current.y),
                        candidates);
    std::optional<std::uint32_t> chosen;
    float height = 0.0F;
    // On a Track Studio course the highest road that the shot is not under wins. A shot that
    // flies into a rising road is a little below it for one step and still belongs to it.
    const auto rank = [&](double road) {
        constexpr double rise_of_one_step = 0.05, under_every_road = -1.0e6;
        return road <= current.z + rise_of_one_step ? road : under_every_road - road;
    };
    for (const auto index : candidates) {
        if (index >= world.faces().size()) continue;
        const auto& face = world.faces()[index];
        const auto& verts = world.vertices();
        if (std::any_of(face.vertices.begin(), face.vertices.end(), [&](auto i) {
                return i < 0 || static_cast<std::size_t>(i) >= verts.size();
            })) continue;
        const auto& a = verts[face.vertices[0]];
        const auto& b = verts[face.vertices[1]];
        const auto& c = verts[face.vertices[2]];
        if (!original_projectile_point_in_triangle_2d(current.x, current.y, a, b, c)) continue;
        const auto next = triangle_height(HeightQuery::projectile, current.x, current.y, a, b, c);
        // 0x412264..0x41229b keeps the first face, then replaces it for
        // each subsequent containing face strictly below the projectile.
        if (!chosen || (world.track_studio_course() ? rank(next) > rank(height)
                                                    : next < current.z)) {
            chosen = index;
            height = store_x87_float(next);
        }
    }
    if (chosen) {
        return {height, world.faces()[*chosen].layer, current.z < height, chosen};
    }
    height = static_cast<float>(world.sample_heightfield(current.x, current.y));
    return {height, std::nullopt, current.z < height};
}

double CourseCollisionWorld::sample_heightfield(double x,
                                                double y) const noexcept {
    if (height_grid_dim_ < 2U || height_samples_.empty() ||
        world_half_extent_ <= 0.0F) {
        return 0.0;
    }
    // FUN_0044cf80 (RVA 0x4cf80), pinned AsphaltDuell.exe: callers round the
    // world coordinates to float32 (FUN_0040a0a0 0x40a5c3..0x40a5ea), the grid
    // mapping (coord + c) * dim / (2c) spills X at 0x44cfaa. Y stays in
    // the x87 stack across both __ftol calls until the remainder store
    // at 0x44cff0. Both bilinear weights are binary32. Samples come from
    // [course+0x384c] row-major with stride dim; the second coordinate (y)
    // selects the row.
    const float xf = static_cast<float>(x);
    const float yf = static_cast<float>(y);
    const double c = static_cast<double>(world_half_extent_);
    const double n = static_cast<double>(height_grid_dim_);
    const float gx_f = static_cast<float>(
        (static_cast<double>(xf) + c) * n / (c + c));
    const double gy = (static_cast<double>(yf) + c) * n / (c + c);
    // Check the chopped indices before narrowing. Values between -1 and
    // zero truncate to cell zero and keep their negative remainders.
    const double ix = std::trunc(static_cast<double>(gx_f));
    const double iy = std::trunc(gy);
    if (!(ix >= 0.0 && ix < n - 1.0 && iy >= 0.0 && iy < n - 1.0)) {
        return 0.0;
    }
    const float tx = static_cast<float>(static_cast<double>(gx_f) - ix);
    const float ty = static_cast<float>(gy - iy);
    const std::size_t ix0 = static_cast<std::size_t>(ix);
    const std::size_t iy0 = static_cast<std::size_t>(iy);
    const std::size_t ix1 = ix0 + 1U;
    const std::size_t iy1 = iy0 + 1U;

    const auto sample = [&](std::size_t r, std::size_t c2) noexcept {
        return static_cast<double>(
            height_samples_[r * static_cast<std::size_t>(height_grid_dim_) + c2]);
    };
    const double z00 = sample(iy0, ix0);
    const double z10 = sample(iy0, ix1);
    const double z01 = sample(iy1, ix0);
    const double z11 = sample(iy1, ix1);
    // FUN_0044cf80 interpolates along the row axis first (weight ty, stack
    // order at 0x44d00c..0x44d032) and then along the column axis (weight tx,
    // 0x44d034..0x44d056).
    const double col0 = (1.0 - static_cast<double>(ty)) * z00 +
                        static_cast<double>(ty) * z01;
    const double col1 = (1.0 - static_cast<double>(ty)) * z10 +
                        static_cast<double>(ty) * z11;
    return (1.0 - static_cast<double>(tx)) * col0 +
           static_cast<double>(tx) * col1;
}

OriginalSurfaceParameters CourseCollisionWorld::surface_params(
    std::int32_t surface_index) const noexcept {
    if (surface_index < 0 ||
        static_cast<std::size_t>(surface_index) >= surface_table_.size()) {
        return surface_table_[0];
    }
    return surface_table_[static_cast<std::size_t>(surface_index)];
}

} // namespace mcr::simulation
