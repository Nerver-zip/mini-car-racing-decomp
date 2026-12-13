#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/original_object_contact.hpp"
#include "mcr/simulation/vehicle_collision_extents.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>

namespace mcr::simulation {
namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kTwoPi = 2.0 * std::numbers::pi;
// 0x408982 snap constants read from .rdata: 0x45c468 = 3.141592502593994 (float pi) divides
// the yaw before the 2x and 65536 scale; 0x45c460 = 6.283185308 converts back. Using exact 2*pi
// in both directions loses one 1/65536 quantum when the product lands just below an integer.
constexpr double kOriginalPiFloat = 3.141592502593994;
constexpr double kOriginalTwoPiBack = 6.283185308;
constexpr float kWheelbaseUnits = 0.4F;
constexpr float kSteerDegToRadNegative = -0.017508848F;
constexpr double kSlideYawMultiplier = 1.3;
constexpr float kAirbornePitchRateNumerator = 0.47123888F;
constexpr std::size_t kMaxCollectedFaces = 400U;
constexpr std::size_t kMaxObjectiveFaceGridCellReferences = 400U;
constexpr std::uint32_t kOriginalSkidReplacementRange = 4000U;
constexpr std::uint32_t kOriginalRandomMaximum = 0x7fffU;


[[nodiscard]] std::int32_t wrap_add_i32(
    std::int32_t left, std::int32_t right) noexcept {
    const auto bits = std::bit_cast<std::uint32_t>(left) +
                      std::bit_cast<std::uint32_t>(right);
    return std::bit_cast<std::int32_t>(bits);
}

[[nodiscard]] std::int32_t wrap_sub_i32(
    std::int32_t left, std::int32_t right) noexcept {
    const auto bits = std::bit_cast<std::uint32_t>(left) -
                      std::bit_cast<std::uint32_t>(right);
    return std::bit_cast<std::int32_t>(bits);
}

[[nodiscard]] bool original_model_header_offset(
    float header_value, std::int32_t& result) noexcept {
    constexpr float tenth = 0.1F;
    constexpr float coordinate_scale = 2560.0F;
    constexpr float round_bias = 0.5F;
    if (!std::isfinite(header_value)) return false;

    const long double scaled =
        static_cast<long double>(header_value) *
            static_cast<long double>(tenth) *
            static_cast<long double>(coordinate_scale) +
        static_cast<long double>(round_bias);
    if (!std::isfinite(scaled)) return false;
    const auto truncated = std::trunc(scaled);
    if (truncated < static_cast<long double>(
                        std::numeric_limits<std::int32_t>::min()) ||
        truncated > static_cast<long double>(
                        std::numeric_limits<std::int32_t>::max())) {
        return false;
    }
    result = static_cast<std::int32_t>(truncated);
    return true;
}

[[nodiscard]] bool original_model_y_recenter(
    const formats::AsphaltDuellMeshPayloadView& model,
    std::int32_t& recenter) noexcept {
    if (model.mode != 1U || model.header_word_count < 4U ||
        model.vertex_count == 0U) {
        return false;
    }
    const float first_header = std::bit_cast<float>(model.header_words[2U]);
    const float second_header = std::bit_cast<float>(model.header_words[3U]);
    std::int32_t first_offset{};
    std::int32_t second_offset{};
    if (!original_model_header_offset(first_header, first_offset) ||
        !original_model_header_offset(second_header, second_offset)) {
        return false;
    }

    // FUN_004176d0 wraps the signed dword add/subtract before IDIV. Division
    // uses signed truncation toward zero, matching the x86 IDIV instruction.
    const auto base = wrap_add_i32(first_offset, second_offset) / 2;
    const auto third = wrap_sub_i32(second_offset, first_offset) / 3;
    recenter = wrap_add_i32(base, third);
    return true;
}

struct OriginalModelScaledBounds {
    float minimum_first{};
    float maximum_first{};
    float minimum_second{};
    float maximum_second{};
};

[[nodiscard]] bool original_model_scaled_bounds(
    const formats::AsphaltDuellMeshPayloadView& model,
    OriginalModelScaledBounds& result) noexcept {
    std::int32_t recenter{};
    if (!original_model_y_recenter(model, recenter)) return false;

    std::int32_t minimum_first{};
    std::int32_t maximum_first{};
    std::int32_t minimum_second{};
    std::int32_t maximum_second{};
    bool have_vertex = false;
    for (std::size_t index = 0; index < model.vertex_count; ++index) {
        const auto vertex = model.vertex(index);
        if (!vertex) return false;
        const auto recentered_second = wrap_sub_i32(vertex->y, recenter);
        if (!have_vertex) {
            minimum_first = maximum_first = vertex->x;
            minimum_second = maximum_second = recentered_second;
            have_vertex = true;
        } else {
            minimum_first = std::min(minimum_first, vertex->x);
            maximum_first = std::max(maximum_first, vertex->x);
            minimum_second = std::min(minimum_second, recentered_second);
            maximum_second = std::max(maximum_second, recentered_second);
        }
    }
    if (!have_vertex) return false;

    constexpr float coordinate_scale = 0.000390625F;
    const auto convert_bound = [](std::int32_t value) noexcept {
        return static_cast<float>(
            static_cast<long double>(value) *
            static_cast<long double>(coordinate_scale));
    };
    result = {convert_bound(minimum_first), convert_bound(maximum_first),
              convert_bound(minimum_second), convert_bound(maximum_second)};
    return std::isfinite(result.minimum_first) &&
           std::isfinite(result.maximum_first) &&
           std::isfinite(result.minimum_second) &&
           std::isfinite(result.maximum_second);
}

[[nodiscard]] float original_model_update_scale() noexcept {
    constexpr float nominal_size = 17.6F;
    constexpr float reference_size = 25.6F;
    constexpr float model_scale = 0.88F;
    return static_cast<float>(
        static_cast<long double>(nominal_size) /
        static_cast<long double>(reference_size) *
        static_cast<long double>(model_scale));
}

[[nodiscard]] float store_x87_float(long double value) noexcept {
    return static_cast<float>(value);
}

enum class HeightQuery { car, projectile };

// FUN_00409ee0 and FUN_00412430 both store the crossings as binary32.
// The car also spills the weights at 0x409fcd, 0x409fe4 and 0x40a041.
// The projectile retains them on the x87 stack through the interpolation.
[[nodiscard]] long double triangle_height(
    HeightQuery query, float px, float py,
    const formats::AsphaltDuellCoursePoint& v0,
    const formats::AsphaltDuellCoursePoint& v1,
    const formats::AsphaltDuellCoursePoint& v2) noexcept {
    const auto weight = [query](long double value) -> long double {
        return query == HeightQuery::car ? store_x87_float(value) : value;
    };
    const std::array<const formats::AsphaltDuellCoursePoint*, 3U> verts{&v0, &v1, &v2};
    std::array<float, 3U> cross_x{};
    std::array<float, 3U> cross_z{};
    std::size_t count = 0;
    // At a horizontal edge the previous weight survives. Use zero for
    // an initial horizontal edge (the original still has a pointer word).
    long double t = 0;
    for (std::size_t k = 0; k < verts.size(); ++k) {
        const auto& a = *verts[k];
        const auto& b = *verts[(k + 1U) % verts.size()];
        if (!(py >= std::min(a.y, b.y) && py <= std::max(a.y, b.y))) continue;
        if (a.y != b.y)
            t = weight((static_cast<long double>(py) - a.y) / (static_cast<long double>(b.y) - a.y));
        const auto complement = weight(1.0L - t);
        cross_x[count] = store_x87_float(t * b.x + complement * a.x);
        cross_z[count] = store_x87_float(complement * a.z + t * b.z);
        ++count;
    }
    if (count == 2) {
        const auto u = weight((static_cast<long double>(px) - cross_x[0]) /
                              (static_cast<long double>(cross_x[1]) - cross_x[0]));
        return (1.0L - u) * cross_z[0] + cross_z[1] * u;
    }
    long double sum = 0;
    for (std::size_t i = 0; i < count; ++i)
        sum = weight(cross_z[i] / static_cast<long double>(count) + sum);
    return sum;
}

[[nodiscard]] double compute_setup_speed(
    double top_speed, double k_drag, double k_roll,
    float mass_scale, float gravity_scale) noexcept {
    // Matches 0x40d6ae..0x40d772 of the SHA-256-pinned AsphaltDuell.exe:
    // fsin(0.3490658700466156) is stored with `fstp DWORD` at 0x40d6bf, so the
    // slope factor is the float 0x3eaf1d44 (0.3420201539993286), not the
    // unrounded double sine. Products run as (slope*mass)*gravity, then a
    // 400-tick straight-line simulation (divisor 120, 0x407ca0 setter), and the
    // result is multiplied by 1.05f. Evidence: MCR-13-UPGRADE-FORMULAS.md.
    constexpr float kOriginalSlopeSine = std::bit_cast<float>(0x3eaf1d44U);
    const double accel_term =
        (static_cast<double>(kOriginalSlopeSine) * static_cast<double>(mass_scale) *
             static_cast<double>(gravity_scale) +
         top_speed) /
        static_cast<double>(kOriginalIntegrationDivisor);
    double v = 0.0;
    for (int i = 0; i < 400; ++i) {
        const double drag_term =
            (k_drag * v * v * v + k_roll) /
            static_cast<double>(kOriginalIntegrationDivisor);
        v = v - drag_term + accel_term;
    }
    return v;
}

void update_wheel_positions(OriginalVehicleState& state,
                            const OriginalVehicleParameters& params) noexcept {
    if (params.model_contact_anchors) {
        state.wheel_positions = transform_original_vehicle_contact_anchors(
            state, *params.model_contact_anchors);
        return;
    }

    // Rear-left, rear-right, front-left, front-right in vehicle body XY.
    const double half_track = static_cast<double>(params.bounding_radius) * 0.65;
    const std::array<std::array<double, 2U>, 4U> local_wheels{{
        {static_cast<double>(params.rear_axle_offset), half_track},
        {static_cast<double>(params.rear_axle_offset), -half_track},
        {static_cast<double>(params.front_axle_offset), half_track},
        {static_cast<double>(params.front_axle_offset), -half_track},
    }};
    const double cos_yaw = std::cos(state.yaw);
    const double sin_yaw = std::sin(state.yaw);
    for (std::size_t w = 0; w < 4U; ++w) {
        const double lx = local_wheels[w][0];
        const double ly = local_wheels[w][1];
        state.wheel_positions[w][0] = state.pos_x + lx * cos_yaw - ly * sin_yaw;
        state.wheel_positions[w][1] = state.pos_y + lx * sin_yaw + ly * cos_yaw;
        state.wheel_positions[w][2] = state.pos_z;
    }
}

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
            const long double ax = v1.x - v2.x, bx = v0.x - v1.x;
            const long double ay = v1.y - v2.y, by = v0.y - v1.y;
            const long double az = v1.z - v2.z, bz = v0.z - v1.z;
            const auto nx = -(az * by - ay * bz);
            const long double ny = store_x87_float(-(ax * bz - bx * az));
            const auto z = -(bx * ay - ax * by);
            // FST (0x44cb8b) keeps the extended value in ST(0).
            // Its first multiply reads back the rounded copy.
            const long double nz = store_x87_float(z);
            const long double length = store_x87_float(std::sqrt(z * nz + ny * ny + nx * nx));
            if (length == 0 || nz == 0) continue;
            const auto x_unit = nx / length;
            const auto y_unit = ny / length;
            const auto z_unit = nz / length;
            f.slope_magnitude = store_x87_float(std::sqrt(y_unit * y_unit + x_unit * x_unit) / z_unit);
            f.slope_azimuth = store_x87_float(std::atan2(y_unit, x_unit));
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

double original_neutral_steer_yaw_snap(double yaw, double speed) noexcept {
    // 0x408982..0x408a50. max_steps = chop(speed * [0x45c470] / [+0x8b8]) with
    // [0x45c470] = 3000.0 and [+0x8b8] = 120; the fixed-point yaw divides by
    // [0x45c468] (the float-pi double) and [0x45c3f0] = 2.0, scales by
    // [0x45c3b0] = 65536.0 through the chop helper, and converts back with
    // [0x45c460] = 6.283185308. __ftol truncates toward zero and the original
    // yaw is not wrapped between snaps (captured range -0.325..6.56), so a
    // slightly negative yaw rounds up.
    const std::int32_t max_steps =
        static_cast<std::int32_t>(std::floor(speed * 3000.0 / 120.0));
    const std::int32_t theta_fixed =
        static_cast<std::int32_t>(
            std::trunc((yaw / kOriginalPiFloat / 2.0) * 65536.0)) &
        0xFFFF;
    const std::int32_t q = theta_fixed & 0x7FF;
    std::int32_t dq = (q <= 1023) ? -q : (2048 - q);
    dq = std::clamp(dq, -max_steps, max_steps);
    // AND at 0x4089ee precedes the adjustment. 0x408a1c..22 loads
    // the full sum into the FPU, including 65536 for one update.
    const std::int32_t snapped = theta_fixed + dq;
    return (static_cast<double>(snapped) / 65536.0) * kOriginalTwoPiBack;
}

CourseCollisionWorld CourseCollisionWorld::from_course_payload(
    const formats::AsphaltDuellCoursePayloadView& payload) {
    CourseCollisionWorld world;
    world.world_half_extent_ = payload.world_half_extent();
    world.course_theme_ = payload.course_theme();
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
        if (!chosen || next < current.z) {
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
    // mapping (coord + c) * dim / (2c) is evaluated once and rounded to
    // float32 (c = [course+0x3f4c] = world half extent), the index conversion
    // is the chop-rounding __ftol helper (truncate toward zero), and the
    // bilinear weights are the float32 remainders. Samples come from
    // [course+0x384c] row-major with stride dim; the second coordinate (y)
    // selects the row.
    const float xf = static_cast<float>(x);
    const float yf = static_cast<float>(y);
    const double c = static_cast<double>(world_half_extent_);
    const double n = static_cast<double>(height_grid_dim_);
    const float gx_f = static_cast<float>(
        (static_cast<double>(xf) + c) * n / (c + c));
    const float gy_f = static_cast<float>(
        (static_cast<double>(yf) + c) * n / (c + c));
    const std::int64_t ix_s = static_cast<std::int64_t>(
        std::trunc(static_cast<double>(gx_f)));
    const std::int64_t iy_s = static_cast<std::int64_t>(
        std::trunc(static_cast<double>(gy_f)));
    const std::int64_t max_idx = static_cast<std::int64_t>(height_grid_dim_) - 1;
    // Matches FUN_0044cf80 0x44cff6..0x44d005: returns 0.0 outside
    // [0, dim - 1) on either axis.
    if (ix_s < 0 || ix_s >= max_idx || iy_s < 0 || iy_s >= max_idx) {
        return 0.0;
    }
    const float tx = static_cast<float>(
        static_cast<double>(gx_f) - static_cast<double>(
            static_cast<float>(ix_s)));
    const float ty = static_cast<float>(
        static_cast<double>(gy_f) - static_cast<double>(
            static_cast<float>(iy_s)));
    const std::size_t ix0 = static_cast<std::size_t>(ix_s);
    const std::size_t iy0 = static_cast<std::size_t>(iy_s);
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

OriginalVehicleParameters OriginalVehicleParameters::from_model_index(
    std::size_t model_index,
    int engine_upgrade_level,
    int tire_upgrade_level,
    int armor_upgrade_level) noexcept {
    const auto attr = original_vehicle_attributes(model_index)
                          .value_or(original_vehicle_attributes(2U).value());
    OriginalVehicleParameters p;
    p.top_speed = static_cast<double>(attr.drive_power_or_speed);
    p.k_drag = static_cast<double>(attr.drag_coefficient);
    p.k_roll = static_cast<double>(attr.rolling_resistance);
    p.base_accel = attr.raw_acceleration;
    p.steer_sensitivity = attr.steering_sensitivity;
    p.armor_units = attr.armor_units;
    p.engine_upgrade_level = engine_upgrade_level;
    p.tire_upgrade_level = tire_upgrade_level;
    p.armor_upgrade_level = armor_upgrade_level;
    // Matches FUN_00407dde / FUN_0040d440 (0x40d633..0x40d696):
    // max_health = (armor_units + armor_upgrade_level) * 20;
    // engine level scales top_speed by 1.17 and base_accel by 0.85f;
    // tire level scales base_accel by 1.23f (Time Trial uses +0/+2/+2).
    p.max_health = (attr.armor_units + armor_upgrade_level) * 20;
    for (int i = 0; i < engine_upgrade_level; ++i) {
        p.top_speed *= 1.1699999570846558;
        p.base_accel *= 0.8500000238418579F;
    }
    for (int i = 0; i < tire_upgrade_level; ++i) {
        p.base_accel *= 1.2300000190734863F;
    }
    p.max_lat_accel = static_cast<double>(p.base_accel);
    p.setup_speed = compute_setup_speed(
        p.top_speed, p.k_drag, p.k_roll, p.mass_scale, p.gravity_scale);
    p.nominal_speed = static_cast<float>(p.setup_speed) * 1.05F;
    return p;
}

void SkidMarkPool::add_segment(const SkidMarkSegment& segment) {
    auto stored = segment;
    stored.render_sequence = next_render_sequence_++;
    pending_segments_.push_back(stored);
    if (segments_.size() < kOriginalSkidMarkPoolCapacity) {
        segments_.push_back(stored);
        return;
    }
    // The draw transform follows FUN_00439850 at VA 0x439919–0x43993f:
    // floor(4000 * draw / 32767), matching its signed x86 magic division.
    // The native pool keeps a private deterministic stream; the original uses
    // the shared DAT_00470c4c stream, so its draw sequence is not reproduced.
    rng_state_ = rng_state_ * 214013U + 2531011U;
    const std::uint32_t draw = (rng_state_ >> 16U) & kOriginalRandomMaximum;
    const std::size_t slot = static_cast<std::size_t>(
        kOriginalSkidReplacementRange * draw / kOriginalRandomMaximum);
    segments_[slot] = stored;
}

void SkidMarkPool::step_lifetimes(std::int16_t elapsed_ticks) {
    std::size_t i = 0;
    while (i < segments_.size()) {
        segments_[i].lifetime =
            static_cast<std::int16_t>(segments_[i].lifetime - elapsed_ticks);
        if (segments_[i].lifetime < 0) {
            segments_[i] = segments_.back();
            segments_.pop_back();
        } else {
            ++i;
        }
    }
}

void SkidMarkPool::clear() noexcept {
    segments_.clear();
    pending_segments_.clear();
    next_render_sequence_ = 0U;
    ++render_generation_;
}

std::vector<SkidMarkSegment> SkidMarkPool::take_emitted_segments() noexcept {
    std::vector<SkidMarkSegment> emitted;
    emitted.swap(pending_segments_);
    return emitted;
}

void OriginalSmokePool::start_versus(std::size_t participants) noexcept {
    clear();
    reserve_participant_emitters(participants);
    // 0x412fb4 sets 2. One setup update precedes tick 0, whose recorded
    // post-update gate is 0 (V14). The first wheel pass sees 0, 2, 1 ...
    cursor_gate_ = 1;
    age_after_projectiles_ = true;
}

void OriginalSmokePool::reserve_participant_emitters(std::size_t participant_count) noexcept {
    reserved_emitters_ = std::min(participant_count, kEmitterCount / kWheelCount) * kWheelCount;
}

std::optional<std::size_t> OriginalSmokePool::allocate_dynamic() {
    // FUN_00412fd0 scans from the driver-reserved emitters to slot 79.
    for (std::size_t i = reserved_emitters_; i < kEmitterCount; ++i) {
        if (active_[i]) continue;
        slots_[i] = {};
        cursors_[i] = 0U;
        sequences_[i] = 0U;
        active_[i] = true;
        ++generation_;
        return i;
    }
    return std::nullopt;
}

void OriginalSmokePool::emit(std::size_t wheel, const OriginalSmokePuff& puff) {
    if (wheel >= kEmitterCount) return;
    // FUN_00413060 0x4130a0..0x4130ca: mark trail active, advance the per-wheel
    // ring cursor only when the shared gate (owner +0x62d4) is zero, wrapping at
    // 12 slots, then assign monotonic sequence (+0x138) on every call.
    active_[wheel] = true;
    if (cursor_gate_ == 0U) {
        cursors_[wheel] = (cursors_[wheel] + 1U) % kSlotsPerWheel;
    }
    auto stored = puff;
    stored.sequence = sequences_[wheel]++;
    slots_[wheel][cursors_[wheel]] = stored;
    ++generation_;
}

void OriginalSmokePool::emit_projectile(std::size_t emitter, const OriginalSmokePuff& puff) {
    if (age_after_projectiles_) return emit(emitter, puff);
    if (emitter >= kEmitterCount) return;
    active_[emitter] = true;
    // At this point the native coordinator already advanced gate 0 -> 2.
    // Reconstruct the Original's gate at the earlier projectile emission.
    if (cursor_gate_ == 2U)
        cursors_[emitter] = (cursors_[emitter] + 1U) % kSlotsPerWheel;
    auto stored = puff;
    stored.sequence = sequences_[emitter]++;
    if (stored.lifetime >= 0) --stored.lifetime;
    slots_[emitter][cursors_[emitter]] = stored;
    ++generation_;
}

void OriginalSmokePool::step_lifetimes(std::int16_t elapsed_ticks) {
    // FUN_00413220 0x413223..0x413245: the shared cursor gate cycles 2,1,0.
    for (std::int16_t t = 0; t < elapsed_ticks; ++t) {
        if (cursor_gate_ == 0U) {
            cursor_gate_ = 2U;
        } else {
            --cursor_gate_;
        }
    }
    for (std::size_t w = 0; w < kEmitterCount; ++w) {
        if (!active_[w]) continue;
        bool any_alive = false;
        for (auto& slot : slots_[w]) {
            if (slot.lifetime >= 0) {
                slot.lifetime =
                    static_cast<std::int16_t>(slot.lifetime - elapsed_ticks);
                if (slot.lifetime >= 0) any_alive = true;
            }
        }
        active_[w] = any_alive;
    }
}

void OriginalSmokePool::clear() noexcept {
    slots_ = {};
    cursors_ = {};
    sequences_ = {};
    active_ = {};
    cursor_gate_ = 0U;
    age_after_projectiles_ = false;
    ++generation_;
}

const OriginalSmokePuff* OriginalSmokePool::puff(std::size_t wheel,
                                                 std::size_t slot) const noexcept {
    if (wheel >= kEmitterCount || slot >= kSlotsPerWheel) return nullptr;
    return &slots_[wheel][slot];
}

std::vector<OriginalSmokePuff> OriginalSmokePool::alive_puffs() const {
    std::vector<OriginalSmokePuff> alive;
    for (const auto& wheel_slots : slots_) {
        for (const auto& slot : wheel_slots) {
            if (slot.lifetime >= 0) alive.push_back(slot);
        }
    }
    return alive;
}

std::vector<OriginalSmokePuff> OriginalSmokePool::wheel_trail_puffs(
    std::size_t wheel) const {
    std::vector<OriginalSmokePuff> trail;
    if (wheel >= kEmitterCount || !active_[wheel]) return trail;
    trail.reserve(kSlotsPerWheel);
    for (std::size_t offset = 0U; offset < kSlotsPerWheel; ++offset) {
        const auto slot_index =
            (cursors_[wheel] + kSlotsPerWheel - offset) % kSlotsPerWheel;
        const auto& slot = slots_[wheel][slot_index];
        if (slot.lifetime < 0) break;
        trail.push_back(slot);
    }
    return trail;
}

std::array<std::optional<std::array<float, 3U>>, OriginalSmokePool::kEmitterCount>
OriginalSmokePool::scene_sort_positions() const noexcept {
    std::array<std::optional<std::array<float, 3U>>, kEmitterCount> positions{};
    std::uint32_t total = 0U;
    for (std::size_t emitter = 0; emitter < kEmitterCount; ++emitter) {
        if (!active_[emitter]) continue;
        std::array<float, 3U> sum{};
        std::uint32_t local = 0U;
        for (const auto& puff : slots_[emitter]) {
            if (puff.lifetime < 0) continue;
            sum[0] += static_cast<float>(puff.x);
            sum[1] += static_cast<float>(puff.y);
            sum[2] += static_cast<float>(puff.z);
            ++total;
            ++local;
        }
        if (local != 0U) {
            positions[emitter] = std::array<float, 3U>{
                static_cast<float>(static_cast<double>(sum[0]) / total),
                static_cast<float>(static_cast<double>(sum[1]) / total),
                static_cast<float>(static_cast<double>(sum[2]) / total)};
        }
    }
    return positions;
}

OriginalVehicleState canonical_a1_initial_state() noexcept {
    OriginalVehicleState s;
    s.pos_x = -0.021;
    s.pos_y = -2.5;
    s.pos_z = 0.0;
    s.yaw = kPi * 0.5;
    s.forward_x = std::cos(s.yaw);
    s.forward_y = std::sin(s.yaw);
    s.forward_z = 0.0;
    s.contact_state = GroundContactState::on_ground;
    s.grip_state = 1U;
    return s;
}

namespace {

struct OriginalModelStartMetrics {
    float camera_center{};
    float half_extent{};
    float rear_probe_offset{};
};

[[nodiscard]] bool original_model_start_metrics(
    const formats::AsphaltDuellMeshPayloadView& model,
    OriginalModelStartMetrics& result) noexcept {
    // Mirror the float32 stores around FUN_00417950/FUN_00408110. The original
    // x87 path converts the recentered signed bounds using 0.000390625f,
    // computes the 17.6f / 25.6f * 0.88f scale, stores the scaled midpoint at
    // +0x7dc, then stores scale * maxY - midpoint at +0x80c. Long double keeps
    // x87 intermediate precision on the supported x86-64 host; every original
    // FSTP-to-float boundary is reproduced explicitly below.
    OriginalModelScaledBounds bounds;
    if (!original_model_scaled_bounds(model, bounds)) return false;
    constexpr float two = 2.0F;
    const float scale = original_model_update_scale();
    const float midpoint = static_cast<float>(
        (static_cast<long double>(bounds.maximum_second) +
         static_cast<long double>(bounds.minimum_second)) /
        static_cast<long double>(two) * static_cast<long double>(scale));
    const float half_extent = static_cast<float>(
        static_cast<long double>(scale) *
            static_cast<long double>(bounds.maximum_second) -
        static_cast<long double>(midpoint));
    // 0x4081bd..ca uses the rounded +0x7dc again. Negating the front
    // extent loses one float step on model 1.
    const float rear = static_cast<float>(
        static_cast<long double>(scale) * bounds.minimum_second - midpoint);
    if (!std::isfinite(midpoint) || !std::isfinite(half_extent) || !std::isfinite(rear)) return false;
    result = {midpoint, half_extent, rear};
    return true;
}

} // namespace

float original_model_start_half_extent(
    const formats::AsphaltDuellMeshPayloadView& model) noexcept {
    OriginalModelStartMetrics metrics;
    return original_model_start_metrics(model, metrics)
        ? metrics.half_extent
        : std::numeric_limits<float>::quiet_NaN();
}

float original_model_start_camera_center(
    const formats::AsphaltDuellMeshPayloadView& model) noexcept {
    OriginalModelStartMetrics metrics;
    return original_model_start_metrics(model, metrics)
        ? metrics.camera_center
        : std::numeric_limits<float>::quiet_NaN();
}

bool apply_original_model_collision_ellipse(
    OriginalVehicleParameters& params,
    const formats::AsphaltDuellMeshPayloadView& model) noexcept {
    // FUN_00408110 0x408168..0x4081b7: +0x7e0 = (maxX - minX) / 2 * scale and
    // +0x7e4 = +0x7e0 / ((maxY - minY) / 2 * scale). FUN_00409650 uses +0x7e0
    // as the barrier radius and +0x7e4 as the longitudinal stretch.
    OriginalModelScaledBounds bounds;
    if (!original_model_scaled_bounds(model, bounds)) return false;
    constexpr long double two = 2.0L;
    const long double scale = original_model_update_scale();
    const float radius = store_x87_float(
        (static_cast<long double>(bounds.maximum_first) -
         static_cast<long double>(bounds.minimum_first)) / two * scale);
    const long double half_length =
        (static_cast<long double>(bounds.maximum_second) -
         static_cast<long double>(bounds.minimum_second)) / two * scale;
    if (!(radius > 0.0F) || !(half_length > 0.0L)) return false;
    const float aspect = store_x87_float(
        static_cast<long double>(radius) / half_length);
    if (!std::isfinite(radius) || !std::isfinite(aspect)) return false;
    // FUN_00417950 0x4179a7..0x4179bd: (+0x2c8 + +0x2c4) * 0.05f; FUN_00408110
    // 0x408193..0x40819b stores +0x7e8 = scale * that. FUN_00417ae0
    // (0x417b5f..0x417b7c) loads +0x2c4/+0x2c8 from mode-1 header words 6, 7
    // (only mode 1 passes the bounds check above).
    const float field_2c4 = std::bit_cast<float>(model.header_words[6U]);
    const float field_2c8 = std::bit_cast<float>(model.header_words[7U]);
    const float size = store_x87_float(
        (static_cast<long double>(field_2c8) +
         static_cast<long double>(field_2c4)) *
        static_cast<long double>(0.05F));
    const float wheel_radius =
        store_x87_float(scale * static_cast<long double>(size));
    if (!std::isfinite(wheel_radius) || !(wheel_radius > 0.0F)) return false;
    params.bounding_radius = radius;
    params.aspect_scale = aspect;
    params.wheel_radius = wheel_radius;
    const auto extents = original_vehicle_collision_extents(model);
    params.low_health_emitter_local = extents
        ? std::optional<std::array<float, 3U>>{{
            store_x87_float(static_cast<long double>((*extents)[2U]) * 0.7F), 0.0F, 0.05F}}
        : std::nullopt;
    if (extents) {
        // Nitro flame (FUN_0040b9c0 0x40be41..): base x is +0x808, base y 0, base z 0.03f
        // (0x407e9e..0x407f2b); lateral 0 reads +0x7d8 (= +0x804) and 1 reads +0x7d4 (= +0x800).
        params.nitro_nozzle_base = std::array<float, 3U>{(*extents)[2U], 0.0F, 0.03F};
        params.nitro_nozzle_lateral = std::array<float, 2U>{(*extents)[1U], (*extents)[0U]};
    }
    return true;
}

std::optional<std::array<float, 4U>> original_collision_extents_from_bounds(
    float min_x, float max_x, float min_y, float max_y) noexcept {
    // FUN_00408110 0x408110..0x4081f9 (scale argument 17.6f from 0x4228e2 and
    // 0x41fd78): s = 17.6f / 25.6f * 0.88f (0x408110..0x408120), then
    // mid = float((maxY + minY) / 2 * s) at 0x408168..0x408178 (+0x7dc),
    // +0x800 = float(s * minX), +0x804 = float(s * maxX),
    // +0x808 = float(s * minY - mid) (0x4081bd..0x4081ca) and
    // +0x80c = float(s * maxY - mid) (0x4081d0..0x4081e3). Each store is a
    // float, the products are kept in long double as the x87 stack does.
    const float scale = original_model_update_scale();
    const float midpoint = store_x87_float(
        (static_cast<long double>(max_y) + static_cast<long double>(min_y)) /
        static_cast<long double>(2.0F) * static_cast<long double>(scale));
    const float lateral_min = store_x87_float(static_cast<long double>(scale) *
                                              static_cast<long double>(min_x));
    const float lateral_max = store_x87_float(static_cast<long double>(scale) *
                                              static_cast<long double>(max_x));
    const float longitudinal_min = store_x87_float(
        static_cast<long double>(scale) * static_cast<long double>(min_y) -
        static_cast<long double>(midpoint));
    const float longitudinal_max = store_x87_float(
        static_cast<long double>(scale) * static_cast<long double>(max_y) -
        static_cast<long double>(midpoint));
    const std::array<float, 4U> extents{lateral_min, lateral_max, longitudinal_min,
                                        longitudinal_max};
    for (const float value : extents) {
        if (!std::isfinite(value)) return std::nullopt;
    }
    return extents;
}

std::optional<std::array<float, 4U>> original_vehicle_collision_extents(
    const formats::AsphaltDuellMeshPayloadView& model) noexcept {
    OriginalModelScaledBounds bounds;
    if (!original_model_scaled_bounds(model, bounds)) return std::nullopt;
    return original_collision_extents_from_bounds(
        bounds.minimum_first, bounds.maximum_first, bounds.minimum_second,
        bounds.maximum_second);
}

std::optional<FunCollisionInputs> original_vehicle_collision_inputs(
    const formats::AsphaltDuellMeshPayloadView& model,
    const OriginalVehicleParameters& params) noexcept {
    const auto extents = original_vehicle_collision_extents(model);
    if (!extents || !(params.nominal_speed > 0.0F)) return std::nullopt;
    FunCollisionInputs inputs;
    inputs.extents = *extents;
    inputs.mass = params.nominal_speed;  // +0xaa8, the nominal speed (see header)
    if (!inputs.valid()) return std::nullopt;
    return inputs;
}

std::optional<OriginalVehicleContactAnchors> original_model_contact_anchors(
    const formats::AsphaltDuellMeshPayloadView& model) noexcept {
    OriginalModelScaledBounds bounds;
    std::int32_t y_recenter{};
    if (!original_model_scaled_bounds(model, bounds) ||
        !original_model_y_recenter(model, y_recenter)) {
        return std::nullopt;
    }

    // FUN_004176d0 (0x4177e7..0x41780e) recenters both +0x2b4/+0x2b8 by
    // subtracting `y_recenter * [0x45c61c]` (`0.00390625f = 1/256`) BEFORE
    // FUN_00417950 (0x417986..0x4179a5) multiplies them by 0.1f. The payload
    // stores those original float words at header indices 2 and 3.
    constexpr float coordinate_scale = 0.00390625F;
    constexpr float tenth = 0.1F;
    constexpr float two = 2.0F;
    const auto adjusted_header = [y_recenter](std::uint32_t word) noexcept {
        const float header = std::bit_cast<float>(word);
        return static_cast<float>(
            static_cast<long double>(header) -
            static_cast<long double>(y_recenter) *
                static_cast<long double>(coordinate_scale));
    };
    const float header_2b4 = adjusted_header(model.header_words[2U]);
    const float header_2b8 = adjusted_header(model.header_words[3U]);
    const float param_2b4 = store_x87_float(
        static_cast<long double>(header_2b4) * static_cast<long double>(tenth));
    const float param_2b8 = store_x87_float(
        static_cast<long double>(header_2b8) * static_cast<long double>(tenth));
    const float scale = original_model_update_scale();

    // FUN_00408110 stores +0x7cc..+0x7dc at these float boundaries.
    const float field_7cc = store_x87_float(
        static_cast<long double>(param_2b8) * static_cast<long double>(scale));
    const float field_7d0 = store_x87_float(
        static_cast<long double>(param_2b4) * static_cast<long double>(scale));
    const float field_7d4 = store_x87_float(
        static_cast<long double>(bounds.minimum_first) *
        static_cast<long double>(scale));
    const float field_7d8 = store_x87_float(
        static_cast<long double>(bounds.maximum_first) *
        static_cast<long double>(scale));
    const float field_7dc = store_x87_float(
        (static_cast<long double>(bounds.maximum_second) +
         static_cast<long double>(bounds.minimum_second)) /
        static_cast<long double>(two) * static_cast<long double>(scale));

    OriginalVehicleContactAnchors result;
    result.field_7cc = field_7cc;
    result.longitudinal_field_7d0 = field_7d0;
    result.lateral_field_7d8 = field_7d8;
    result.wheelbase = static_cast<double>(field_7d0) - field_7cc;
    result.center_offset = field_7dc;
    result.local_points = {{
        {{field_7d0 - field_7dc, -field_7d4, 0.0F}},
        {{field_7d0 - field_7dc, -field_7d8, 0.0F}},
        {{field_7cc - field_7dc, -field_7d8, 0.0F}},
        {{field_7cc - field_7dc, -field_7d4, 0.0F}},
    }};
    for (const auto& point : result.local_points) {
        if (!std::isfinite(point[0]) || !std::isfinite(point[1]) ||
            !std::isfinite(point[2])) {
            return std::nullopt;
        }
    }
    return result;
}

std::array<std::array<float, 2>, 2> original_vehicle_probes(
    const OriginalVehicleState& car, float front_extent) noexcept {
    // 0x40c8fe..932 uses the movement matrix +0x56c and the current
    // position. A pair collision can change yaw without rotating the probes.
    // The position rounds to float before addition, the product does not.
    const auto rotation = car.movement_rotation ? *car.movement_rotation
                                                : original_vehicle_rotation_matrix(car);
    const auto project = [&](std::size_t axis, float extent, double position) {
        return static_cast<float>(static_cast<double>(extent) * rotation[axis][0] +
                                  static_cast<float>(position) + rotation[axis][3]);
    };
    const float rear = car.rear_probe_offset.value_or(-front_extent);
    return {{{project(0, front_extent, car.pos_x), project(1, front_extent, car.pos_y)},
             {project(0, rear, car.pos_x), project(1, rear, car.pos_y)}}};
}

OriginalVehicleRotation original_vehicle_rotation_matrix(
    double yaw, double pitch, double roll) noexcept {
    // FUN_004250e0 initializes a row-major 3x4 identity transform. The three
    // FUN_004252c0 calls left-multiply X(roll), Y(-pitch), then Z(yaw), with
    // each x87 result stored back to float before the next rotation.
    std::array<std::array<float, 4U>, 3U> matrix{{
        {{1.0F, 0.0F, 0.0F, 0.0F}},
        {{0.0F, 1.0F, 0.0F, 0.0F}},
        {{0.0F, 0.0F, 1.0F, 0.0F}},
    }};
    const auto rotate = [&](std::size_t axis, float angle) noexcept {
        const long double cosine = std::cos(static_cast<long double>(angle));
        const long double sine = std::sin(static_cast<long double>(angle));
        const auto old = matrix;
        for (std::size_t column = 0; column < 4U; ++column) {
            if (axis == 0U) {
                matrix[1U][column] = store_x87_float(
                    cosine * old[1U][column] - sine * old[2U][column]);
                matrix[2U][column] = store_x87_float(
                    cosine * old[2U][column] + sine * old[1U][column]);
            } else if (axis == 1U) {
                matrix[0U][column] = store_x87_float(
                    cosine * old[0U][column] + sine * old[2U][column]);
                matrix[2U][column] = store_x87_float(
                    cosine * old[2U][column] - sine * old[0U][column]);
            } else {
                matrix[0U][column] = store_x87_float(
                    cosine * old[0U][column] - sine * old[1U][column]);
                matrix[1U][column] = store_x87_float(
                    sine * old[0U][column] + cosine * old[1U][column]);
            }
        }
    };
    rotate(0U, static_cast<float>(roll));
    rotate(1U, -static_cast<float>(pitch));
    rotate(2U, static_cast<float>(yaw));

    return matrix;
}

std::array<float, 3U> original_low_health_emitter_source(
    const OriginalVehicleState& state, const std::array<float, 3U>& local) noexcept {
    const auto matrix = original_vehicle_rotation_matrix(state);
    const std::array<float, 3U> origin{static_cast<float>(state.pos_x),
        static_cast<float>(state.pos_y), static_cast<float>(state.pos_z)};
    std::array<float, 3U> source{};
    for (std::size_t axis = 0; axis < 3U; ++axis) {
        long double value = static_cast<long double>(matrix[axis][2U]) * local[2U] +
                            static_cast<long double>(matrix[axis][1U]) * local[1U];
        value += static_cast<long double>(matrix[axis][0U]) * local[0U];
        value += static_cast<long double>(matrix[axis][3U]);
        source[axis] = store_x87_float(value + origin[axis]);
    }
    return source;
}

std::array<float, 3U> original_attached_effect_position(
    const OriginalVehicleState& state, float center_offset,
    const std::array<float, 3U>& local,
    const std::array<double, 3>* previous_render_anchor) noexcept {
    const auto matrix = state.movement_rotation ? *state.movement_rotation
                                                : original_vehicle_rotation_matrix(state);
    const std::array<double, 3U> pos{state.pos_x, state.pos_y, state.pos_z};
    const std::array<double, 3U> forward{state.forward_x, state.forward_y, state.forward_z};
    std::array<float, 3U> out{};
    for (std::size_t axis = 0; axis < 3U; ++axis) {
        // 0x420ec3 updates only active origins before 0x420f5f. The camera
        // overwrites the local origin later, after the effect records exist.
        const float origin = !state.car_active && previous_render_anchor
            ? static_cast<float>((*previous_render_anchor)[axis])
            : store_x87_float(static_cast<long double>(static_cast<float>(pos[axis])) -
                  static_cast<long double>(static_cast<float>(forward[axis])) * center_offset);
        const float rotated = store_x87_float(static_cast<long double>(matrix[axis][2]) * local[2] +
            static_cast<long double>(matrix[axis][1]) * local[1] +
            static_cast<long double>(matrix[axis][0]) * local[0] + matrix[axis][3]);
        out[axis] = store_x87_float(static_cast<long double>(origin) + rotated);
    }
    return out;
}

void record_original_low_health_emitter(OriginalVehicleState& state,
                                        const OriginalVehicleParameters& params) noexcept {
    state.nitro_nozzle_base = params.nitro_nozzle_base;
    state.nitro_nozzle_lateral = params.nitro_nozzle_lateral;
    state.low_health_emitter_source = params.low_health_emitter_local
        ? std::optional{original_low_health_emitter_source(state, *params.low_health_emitter_local)}
        : std::nullopt;
    if (!state.low_health_emitter_source) return;
    for (std::size_t i = state.low_health_emitter_history.size() - 1U; i > 0U; --i)
        state.low_health_emitter_history[i] = state.low_health_emitter_history[i - 1U];
    state.low_health_emitter_history[0] = *state.low_health_emitter_source;
    if (state.low_health_emitter_history_size < state.low_health_emitter_history.size())
        ++state.low_health_emitter_history_size;
}

std::array<std::array<double, 3U>, 4U>
transform_original_vehicle_contact_anchors(
    const OriginalVehicleState& state,
    const OriginalVehicleContactAnchors& anchors) noexcept {
    auto matrix = original_vehicle_rotation_matrix(state);

    constexpr float uniform_scale = 0.7F;
    for (auto& row : matrix) {
        for (auto& value : row) {
            value = store_x87_float(
                static_cast<long double>(value) *
                static_cast<long double>(uniform_scale));
        }
    }

    const std::array<float, 3U> origin{
        static_cast<float>(state.pos_x), static_cast<float>(state.pos_y),
        static_cast<float>(state.pos_z)};
    std::array<std::array<double, 3U>, 4U> result{};
    for (std::size_t point_index = 0; point_index < anchors.local_points.size();
         ++point_index) {
        const auto& point = anchors.local_points[point_index];
        for (std::size_t axis = 0; axis < 3U; ++axis) {
            // Preserve the x87 instruction order in FUN_00408230: M1*p1,
            // then M2*p2, M0*p0, and the row translation.
            long double transformed =
                static_cast<long double>(matrix[axis][1U]) * point[1U] +
                static_cast<long double>(matrix[axis][2U]) * point[2U];
            transformed += static_cast<long double>(matrix[axis][0U]) *
                           point[0U];
            transformed += static_cast<long double>(matrix[axis][3U]);
            const float local = store_x87_float(transformed);
            result[point_index][axis] = static_cast<double>(store_x87_float(
                static_cast<long double>(origin[axis]) +
                static_cast<long double>(local)));
        }
    }
    return result;
}

float original_vehicle_visual_drift_roll(
    const OriginalVehicleState& state) noexcept {
    // FUN_0040b9c0 (0x40b9d2..0x40bad9): `lat_accel (+0xb88) / -300.0f`
    // ([0x45c510]), clamped to [-0.3f, +0.3f] ([0x45c3c0]), zeroed when spinout
    // (+0x888 != 0) is active.
    if (state.spin_active) return 0.0F;
    const float lean = state.lat_accel / -300.0F;
    return std::clamp(lean, -0.3F, 0.3F);
}

std::uint8_t original_offroad_dust_kind_for_theme(
    std::uint32_t course_theme) noexcept {
    // FUN_0040b460 (0x40b474..0x40b4c7): stack LUT for +0xa10 (course theme).
    constexpr std::array<std::uint8_t, 10U> kOffroadDustKindByTheme{
        2U, 4U, 2U, 2U, 2U, 2U, 2U, 2U, 2U, 5U,
    };
    return course_theme < kOffroadDustKindByTheme.size()
        ? kOffroadDustKindByTheme[course_theme]
        : 2U;
}

std::int16_t original_smoke_initial_lifetime(
    std::uint8_t kind, std::int32_t life_pct) noexcept {
    // FUN_00413060 (0x413068..0x413158): defaults `{100, 50, 70, 50, 70, 70}`.
    constexpr std::array<std::int32_t, 6U> kDefaultLifePct{
        100, 50, 70, 50, 70, 70,
    };
    const std::int32_t effective_pct = (life_pct == 0)
        ? (kind < kDefaultLifePct.size() ? kDefaultLifePct[kind] : 70)
        : life_pct;
    return static_cast<std::int16_t>((effective_pct * 24) / 100);
}

OriginalVehicleState make_original_vehicle_start_state(
    const formats::AsphaltDuellCourseStartSlot& slot,
    const formats::AsphaltDuellMeshPayloadView& model) noexcept {
    OriginalVehicleState state;
    OriginalModelStartMetrics metrics;
    const bool valid = original_model_start_metrics(model, metrics);
    const float model_half_extent = valid ? metrics.half_extent : std::numeric_limits<float>::quiet_NaN();
    if (valid) state.rear_probe_offset = metrics.rear_probe_offset;
    const double yaw = static_cast<double>(slot.yaw);
    state.yaw = yaw;
    state.pos_x = static_cast<double>(slot.position.x) -
                  static_cast<double>(model_half_extent) * std::cos(yaw);
    state.pos_y = static_cast<double>(slot.position.y) -
                  static_cast<double>(model_half_extent) * std::sin(yaw);
    state.pos_z = static_cast<double>(slot.position.z);
    // Native startup policy only: the original setup copy proves slot Z, but
    // no retained runtime sample establishes terrain/contact before update 1.
    state.ground_z = state.pos_z;
    state.prev_ground_z = state.pos_z;
    state.forward_x = std::cos(yaw);
    state.forward_y = std::sin(yaw);
    state.forward_z = 0.0;
    // These simulation defaults are not claimed as original seed-time flags.
    state.contact_state = GroundContactState::on_ground;
    state.grip_state = 1U;
    return state;
}

std::optional<OriginalVehicleState> make_original_race_start_state(
    const formats::AsphaltDuellCoursePayloadView& course,
    const formats::AsphaltDuellMeshPayloadView& model,
    OriginalRaceMode mode) noexcept {
    const auto slot_index = original_player_start_slot(mode);
    if (!slot_index) return std::nullopt;
    const auto slot = course.start_slot(*slot_index);
    if (!slot) return std::nullopt;
    return make_original_vehicle_start_state(*slot, model);
}

// FUN_0040ef00 with the car as its own source (`+0xaa4`): lava, the type-2 hazard
// and Time Trial hazards, and the countdown damage. A protection charge blocks a
// hit strictly between 15 and 1000 and latches the shield position; otherwise
// health drops and the self-source latch is set. Used by the motion phase and by
// the object pass of the contact phase.
static void apply_fun_self_sourced_damage(OriginalVehicleState& state,
                                          std::uint8_t* fun_protection,
                                          std::int32_t amount) noexcept {
    if (fun_protection && *fun_protection && amount > 15 && amount < 1000) {
        *fun_protection = 0U;
        state.fun_shield_block_position = std::array<float, 2U>{
            static_cast<float>(state.pos_x), static_cast<float>(state.pos_y)};
        return;
    }
    state.current_health = std::bit_cast<std::int32_t>(
        std::bit_cast<std::uint32_t>(state.current_health) - static_cast<std::uint32_t>(amount));
    record_fun_damage_penalty(state, state.fun_self_index, state.fun_self_index);
    state.fun_self_source_this_tick = true;
}

// FUN_00409650 is called for inactive participants too; use the anchors
// retained by the last active transform when building its candidate list.
static void original_barrier_pass(
    OriginalVehicleState& state, const OriginalVehicleParameters& params,
    const CourseCollisionWorld& world, const std::vector<std::uint32_t>& barrier_candidates,
    std::uint8_t* fun_protection) noexcept {
    const auto& faces = world.faces();
    const auto& verts = world.vertices();
    const auto self_damage = [&](std::int32_t amount) {
        if (fun_protection && *fun_protection && amount > 15 && amount < 1000) {
            *fun_protection = 0U;
            state.fun_shield_block_position = std::array<float, 2U>{
                static_cast<float>(state.pos_x), static_cast<float>(state.pos_y)};
            return;
        }
        // Source per FUN_00409650 0x409cfb..0x409d05: the last hit source inside
        // the 40-tick window, otherwise the car itself.
        const std::int32_t source = fun_barrier_damage_source(state);
        state.current_health = std::bit_cast<std::int32_t>(
            std::bit_cast<std::uint32_t>(state.current_health) - static_cast<std::uint32_t>(amount));
        record_fun_damage_penalty(state, source, state.fun_self_index);
        if (source == state.fun_self_index) state.fun_self_source_this_tick = true;
    };
    // 4. FUN_00409650 Barrier / Road Edge Collision (neighbor < 0 on same layer).
    // Pinned AsphaltDuell.exe VA 0x409650..0x409ee0:
    // Transforms candidate boundary edges into the vehicle's oriented coordinate
    // frame, scaled by params.aspect_scale (1.5F) along forward_x/forward_y.
    // Accumulates contact normals across all colliding edges before applying a
    // composite position correction and reflected restitution velocity response.
    state.wall_drag_active = 0U;
    // Match the FSTP DWORD boundaries of 0x409685..0x409a86. Keep
    // arithmetic between stores wider than the values on the stack.
    const auto stored = [](double v) { return static_cast<double>(static_cast<float>(v)); };
    const double r_sq = stored(static_cast<double>(params.bounding_radius) * params.bounding_radius);
    const double aspect = static_cast<double>(params.aspect_scale);
    const double fx = stored(state.forward_x), fy = stored(state.forward_y);
    const double car_x = stored(state.pos_x), car_y = stored(state.pos_y);

    double accum_x = 0.0;
    double accum_y = 0.0;
    double min_dist_sq = r_sq * 10.0;
    bool collided = false;

    for (const std::uint32_t fi : barrier_candidates) {
        const auto& f = faces[fi];
        if (static_cast<std::int32_t>(f.layer) != state.surface_material) {
            continue;
        }
        for (std::size_t e = 0; e < 3U; ++e) {
            if (f.neighbors[e] >= 0) {
                continue;
            }
            const auto& a = verts[static_cast<std::size_t>(f.vertices[e])];
            const auto& b =
                verts[static_cast<std::size_t>(f.vertices[(e + 1U) % 3U])];

            // Transform relative vertices into car's oriented & aspect-scaled frame
            const double rel_ax = stored(static_cast<double>(a.x) - car_x);
            const double rel_ay = stored(static_cast<double>(a.y) - car_y);
            const double rel_bx = stored(static_cast<double>(b.x) - car_x);
            const double rel_by = stored(static_cast<double>(b.y) - car_y);

            const double long_a = stored((rel_ax * fx + rel_ay * fy) * aspect);
            const double lat_a = stored(rel_ax * fy - rel_ay * fx);
            const double scaled_ax = stored(long_a * fx + lat_a * fy);
            const double scaled_ay = stored(long_a * fy - lat_a * fx);

            const double long_b = stored((rel_bx * fx + rel_by * fy) * aspect);
            const double lat_b = stored(rel_bx * fy - rel_by * fx);
            // The second endpoint stays on the FPU until after subtraction.
            const double edx = stored(long_b * fx + lat_b * fy - scaled_ax);
            const double edy = stored(long_b * fy - lat_b * fx - scaled_ay);
            const double edge_len = stored(std::sqrt(edx * edx + edy * edy));
            if (edge_len <= 1e-12) {
                continue;
            }
            const double dir_x = stored(edx / edge_len);
            const double dir_y = stored(edy / edge_len);

            const double proj = stored(-scaled_ax * dir_x - scaled_ay * dir_y);
            double dist_sq = 0.0;
            if (proj < 0.0) {
                dist_sq = scaled_ax * scaled_ax + scaled_ay * scaled_ay;
            } else if (proj > edge_len) {
                const double cx = stored(scaled_ax + edge_len * dir_x);
                const double cy = stored(scaled_ay + edge_len * dir_y);
                dist_sq = cx * cx + cy * cy;
            } else {
                const double cross = stored(std::abs(dir_y * scaled_ax - dir_x * scaled_ay));
                dist_sq = cross * cross;
            }

            dist_sq = stored(dist_sq);
            if (dist_sq < r_sq) {
                const bool height_ok = ((f.flags & 2U) != 0U) ||
                    (std::abs(state.pos_z - state.ground_z) < 0.05);
                if (height_ok) {
                    accum_x = stored(accum_x - dir_x);
                    accum_y = stored(accum_y + dir_y);
                    if (dist_sq < min_dist_sq) {
                        min_dist_sq = dist_sq;
                    }
                    collided = true;
                }
            }
        }
    }

    if (collided) {
        // Transform accumulated composite normal back through vehicle aspect scale
        const double v_long = stored((accum_x * fy + accum_y * fx) * aspect);
        // 0x409a04, 0x409e98..eb2. A non-contact only clears the timer.
        state.barrier_longitudinal = static_cast<float>(v_long);
        state.barrier_seconds = static_cast<float>(state.barrier_seconds +
                                                   1.0 / kOriginalIntegrationDivisor);
        const double v_lat = stored(accum_y * fy - accum_x * fx);
        const double unscaled_x = stored(v_long * fx + v_lat * fy);
        const double unscaled_y = stored(v_long * fy - v_lat * fx);
        const double norm_len = stored(std::sqrt(unscaled_x * unscaled_x + unscaled_y * unscaled_y));
        if (norm_len > 1e-12) {
            const double nx = stored(unscaled_x / norm_len);
            const double ny = stored(unscaled_y / norm_len);

            // FUN_00409650 0x409a8a..0x409b91. Position is generated
            // before penetration correction. The Fun coordinator can
            // supply its shared cosmetic stream for this cooldown.
            if (state.speed > 1.0 && state.collision_spark_cooldown < 0 &&
                aspect > 0.0) {
                const double along = stored((fy * ny + fx * nx) * params.bounding_radius / aspect);
                const double across = stored((-fx * ny + fy * nx) * params.bounding_radius);
                state.collision_spark_position = {
                    static_cast<float>(car_x - along * fx - across * fy),
                    static_cast<float>(car_y - along * fy + across * fx),
                    static_cast<float>(state.pos_z) + 0.05F,
                };
                state.collision_spark_this_tick = true;
                state.collision_spark_rng =
                    state.collision_spark_rng * 214013U + 2531011U;
                const auto draw = (state.collision_spark_rng >> 16U) & 0x7fffU;
                // 0x409b55..91, signed divisions with +0x8b8 = 120:
                // (120 * draw / 6) / 32767 + 120 / 12.
                state.collision_spark_cooldown = 10 +
                    static_cast<std::int32_t>((draw * 20U) / kOriginalRandomMaximum);
            }

            const double min_dist = stored(std::sqrt(min_dist_sq));
            const double depth = stored(params.bounding_radius - min_dist);
            state.pos_x += depth * nx;
            state.pos_y += depth * ny;

            // 0x4099ca stores the norm before the components are narrowed
            // at 0x409bc5/0x409bd7 for the normal projection.
            const double speed = stored(std::sqrt(state.vel_x * state.vel_x + state.vel_y * state.vel_y));
            const double vx = stored(state.vel_x), vy = stored(state.vel_y);
            double v_dot_n = 0.0;
            if (speed > 1e-12) {
                v_dot_n = stored((vx * nx + vy * ny) / speed);
                v_dot_n = std::clamp(v_dot_n, -1.0, 0.0);
            }

            // Collision damage, FUN_00409650 0x409c21..0x409d24 (static x86; see
            // analysis/evidence/MCR-13-OPEN-ITEMS-ROUND12.md section 3). The chain is
            // computed with float stores (original_barrier_impact in fun_damage.hpp):
            // strength = clamp(raw / (+0xaa8 / 2) * 1.4f - 0.45f, 0, 1) and
            // damage = ftol(strength * 10 + 0.5). The divisor is read directly as
            // `fld DWORD [esi+0xaa8]` at 0x409ca9. Mapping that field to
            // params.nominal_speed is inferred from one hit (MCR-10-RACE-LIFECYCLE.md).
            if (params.nominal_speed > 0.0F) {
                const auto impact = original_barrier_impact(
                    state.forward_x, state.forward_y, nx, ny, state.vel_x, state.vel_y,
                    params.nominal_speed);
                const float scale = impact.strength;
                // 0x409d29..0x409da7: queue 0x170 only when the previous
                // cooldown is nonpositive and damage strength is positive.
                state.barrier_sound_this_tick =
                    state.barrier_sound_cooldown <= 0 && scale > 0.0F;
                // 0x409db2..0x409dd5 sets the voice's volume byte from the
                // strength: ftol((s * 0.9f + 0.1f) * 255.0f).
                if (state.barrier_sound_this_tick)
                    state.barrier_sound_level = static_cast<std::uint8_t>(
                        (static_cast<double>(scale) *
                             static_cast<double>(0.9F) +
                         static_cast<double>(0.1F)) * 255.0);
                state.barrier_sound_cooldown = 20; // 120 / 6
                // FUN_00409650 passes the car's own +0xaa4 as damage source.
                self_damage(impact.damage);
            }

            // 0x409dda..0x409e92 narrows coefficient, local velocity,
            // and both results before publishing them in QWORD fields.
            const double coeff = stored(0.99F + 0.5 * v_dot_n);
            const double normal = stored(-(vx * nx + vy * ny) * coeff);
            const double tangent = stored((vy * nx - vx * ny) * coeff);
            state.vel_x = stored(normal * nx - tangent * ny);
            state.vel_y = stored(normal * ny + tangent * nx);

            state.grip_state = 0U;
            state.wall_drag_active = 1U;
            state.barrier_collided_this_tick = true;
        }
    } else {
        state.barrier_seconds = 0;
    }
}

bool step_inactive_original_barriers(
    OriginalVehicleState& state, const OriginalVehicleParameters& params,
    const CourseCollisionWorld& world, std::uint8_t* fun_protection) noexcept {
    if (state.car_active || !std::isfinite(state.pos_x) || !std::isfinite(state.pos_y) ||
        !std::isfinite(state.pos_z) || !std::isfinite(state.vel_x) ||
        !std::isfinite(state.vel_y)) return false;
    state.fun_self_source_this_tick = false;
    state.fun_shield_block_position.reset();
    state.barrier_collided_this_tick = false;
    state.barrier_sound_this_tick = false;
    state.collision_spark_this_tick = false;
    std::vector<std::uint32_t> candidates;
    if (!world.empty_geometry()) {
        float min_x = static_cast<float>(state.wheel_positions[0][0]);
        float max_x = min_x;
        float min_y = static_cast<float>(state.wheel_positions[0][1]);
        float max_y = min_y;
        for (const auto& anchor : state.wheel_positions) {
            min_x = std::min(min_x, static_cast<float>(anchor[0]));
            max_x = std::max(max_x, static_cast<float>(anchor[0]));
            min_y = std::min(min_y, static_cast<float>(anchor[1]));
            max_y = std::max(max_y, static_cast<float>(anchor[1]));
        }
        world.collect_faces(min_x, min_y, max_x, max_y, candidates);
    }
    original_barrier_pass(state, params, world, candidates, fun_protection);
    return true;
}

void latch_original_vehicle_controls(OriginalVehicleState& state,
                                     OriginalVehicleInput requested_input) noexcept {
    const float steer = std::isfinite(requested_input.steering)
        ? std::clamp(requested_input.steering, -1.0F, 1.0F)
        : 0.0F;
    const float throttle = std::isfinite(requested_input.throttle)
        ? std::clamp(requested_input.throttle, -1.0F, 1.0F)
        : 0.0F;
    // FUN_0040d2b0 (0x40d2b0..0x40d370): the steering TARGET `+0x8a8`
    // (0x40d2c2) and the throttle target `+0xb78` (0x40d2c8) are stored on
    // EVERY latch call, before the `+0x7a5` airborne test at 0x40d2ce.
    // With the recovery counter `+0x878` active, the latched smoothing is
    // blended with the previous value and the throttle is scaled toward
    // arg / 6 by the recovery alpha `+0x880` (observed: oil hit on course
    // 23, throttle_smoothed 1.0 -> 0.1667). The smoothed steering
    // `+0x894` is written only when NOT airborne; `+0x7a5 == 0`
    // (airborne) leaves it untouched.
    state.ctrl_steer_target = steer;
    state.ctrl_throttle_target = throttle;
    state.ctrl_buttons = state.ctrl_buttons_target = requested_input.buttons;
    if (state.recovery_timer > 0) {
        const double alpha = state.recovery_alpha;
        if (state.contact_state != GroundContactState::airborne) {
            state.ctrl_steer = static_cast<float>(
                (1.0 - alpha) * steer + alpha * state.ctrl_steer);
        }
        state.ctrl_throttle = static_cast<float>(
            (1.0 - alpha) * throttle + (throttle / 6.0) * alpha);
    } else {
        if (state.contact_state != GroundContactState::airborne) {
            state.ctrl_steer = steer;
        }
        state.ctrl_throttle = throttle;
    }
}

void apply_original_finish_lock(OriginalVehicleState& state) noexcept {
    // 0x4084df jumps directly here for inactive cars. The three stores at
    // 0x408515..0x408521 precede the active-car check at 0x408527.
    if (state.finish_lock) {
        state.ctrl_steer = 0.0F;
        state.ctrl_throttle = 0.0F;
        state.ctrl_buttons = 0;
    }
}

bool step_original_vehicle_motion(
    OriginalVehicleState& state,
    OriginalVehicleInput requested_input,
    const OriginalVehicleParameters& params,
    const CourseCollisionWorld& world,
    bool latch_input_every_6_ticks,
    std::uint8_t* fun_protection) noexcept {
    if (!std::isfinite(state.pos_x) || !std::isfinite(state.pos_y) ||
        !std::isfinite(state.pos_z) || !std::isfinite(state.vel_x) ||
        !std::isfinite(state.vel_y) || !std::isfinite(state.vel_z) ||
        !std::isfinite(state.yaw) || !std::isfinite(state.pitch) ||
        !std::isfinite(state.roll)) {
        return false;
    }

    state.fun_self_source_this_tick = false;
    state.fun_shield_block_position.reset();

    // FUN_0040ef00 consumes one protection charge for damage in (15, 1000).
    // A blocked hit leaves health and the self-damage latch untouched. Callers
    // here are self-sourced (lava, type-2 hazard, Time Trial hazards).
    const auto self_damage = [&](std::int32_t amount) {
        apply_fun_self_sourced_damage(state, fun_protection, amount);
    };

    // 0. Control sampling (every 6 ticks in FUN_00447f50 -> FUN_0040d2b0).
    if (!latch_input_every_6_ticks || (state.tick % 6ULL) == 0ULL) {
        latch_original_vehicle_controls(state, requested_input);
    }

    apply_original_finish_lock(state);

    state.barrier_collided_this_tick = false;
    state.barrier_sound_this_tick = false;
    state.hazard_sound_count = 0U;
    // 0x409577..0x4095ab decrements both signed timers even below zero.
    state.barrier_sound_cooldown = wrap_sub_i32(state.barrier_sound_cooldown, 1);
    state.collision_spark_this_tick = false;
    state.collision_spark_cooldown = wrap_sub_i32(state.collision_spark_cooldown, 1);
    constexpr double kInvDiv =
        1.0 / static_cast<double>(kOriginalIntegrationDivisor);

    // 1. FUN_00408590 dynamics integration.
    state.surface_index = (state.face_flags & 1U) ? 1 : 0;
    const auto surface = world.surface_params(state.surface_index);
    // FUN_00408590 0x4085c2..0x40861b mutates the stored controls before
    // surface scaling. EMP activation from projectiles remains unimplemented.
    state.emp.apply_controls(state.ctrl_throttle, state.ctrl_steer);
    // 0x40861b: `+0x898 *= factor` is stored back every tick, so off-road the
    // latched throttle decays (0.8^k) until the next 6-tick input latch
    // (observed in the course 8 off-road capture: deceleration grows within
    // each 6-tick cycle and resets at the latch).
    state.ctrl_throttle = static_cast<float>(
        static_cast<double>(state.ctrl_throttle) *
        static_cast<double>(surface.throttle_factor));
    double ctrl_throttle_eff = static_cast<double>(state.ctrl_throttle);
    double ctrl_steer_eff = static_cast<double>(state.ctrl_steer);

    // FUN_00408590 0x408629..0x408688: the active driver power-up
    // decrements first, then applies acceleration along the current heading.
    if (state.booster_timer > 0) {
        --state.booster_timer;
        state.vel_x += static_cast<double>(state.booster_accel) * state.forward_x /
                       static_cast<double>(kOriginalIntegrationDivisor);
        state.vel_y += static_cast<double>(state.booster_accel) * state.forward_y /
                       static_cast<double>(kOriginalIntegrationDivisor);
    } else {
        state.booster_accel = 0.0F;
    }

    // 0x40868e..0x4086ed: the booster push. While `+0xa54 > 0` the planar velocity
    // gains `push_vec * (counter / 120)` and the counter decrements (the counter
    // value before the decrement is used).
    if (state.push_ticks > 0) {
        const double scale = static_cast<double>(state.push_ticks) / kOriginalIntegrationDivisor;
        --state.push_ticks;
        state.vel_x += static_cast<double>(state.push_vec[0]) * scale;
        state.vel_y += static_cast<double>(state.push_vec[1]) * scale;
    }

    state.speed = std::sqrt(state.vel_x * state.vel_x +
                            state.vel_y * state.vel_y +
                            state.vel_z * state.vel_z);
    state.speed_negative = false;

    double lat_threshold = 0.0;
    if (state.recovery_timer > 0) {
        --state.recovery_timer;
        state.grip_state = 0U;
        state.recovery_alpha = std::min(
            1.0, (2.0 * static_cast<double>(state.recovery_timer)) /
                     (1.5 * static_cast<double>(kOriginalIntegrationDivisor)));
        lat_threshold =
            (params.max_lat_accel / (4.0 * state.recovery_alpha + 1.0)) *
            static_cast<double>(surface.traction_factor);
    } else if (state.spin_active) {
        // 0x408803..0x408866 (+0x888 set by a type-5 hazard): lateral threshold
        // scaled by 0.1, the stored throttle scaled by 0.1 / speed (x20 at
        // speed <= 0.05) every tick, and the smoothed steering forced to +0x88c.
        state.recovery_alpha = 0.0;
        // 0x408825 compares the unrounded QWORD. Only the division path
        // spills speed to a DWORD (0x408838) and reloads the binary32
        // factor at 0x45c3a8. Keep the quotient wide until 0x40885a.
        constexpr double spin_factor = static_cast<double>(0.1F);
        lat_threshold = params.max_lat_accel * spin_factor;
        const double scale = state.speed > 0.05
            ? spin_factor / static_cast<float>(state.speed) : 20.0;
        state.ctrl_throttle = static_cast<float>(state.ctrl_throttle * scale);
        ctrl_throttle_eff = static_cast<double>(state.ctrl_throttle);
        state.ctrl_steer = state.oil_spin_dir;
        ctrl_steer_eff = static_cast<double>(state.oil_spin_dir);
        if (state.contact_state == GroundContactState::airborne) {
            ctrl_throttle_eff = 0.0;
        }
    } else {
        // 0x40886e..0x408871: +0x860 takes the traction factor even in flight.
        state.recovery_alpha = 0.0;
        lat_threshold =
            params.max_lat_accel * static_cast<double>(surface.traction_factor);
    }
    if (state.airborne_flag != 0U) {
        // 0x409142 (0x40913e..0x409147): while the contact byte `+0x7a5` is 0
        // (airborne), the STORED smoothed throttle `+0x898` is zeroed, not
        // just this tick's drive value. Because `+0x898` is only refreshed by
        // the 6-tick input latch (FUN_00447f50 -> FUN_0040d2b0), the drive
        // stays off after touchdown until the next latch tick (course 24
        // original capture: throttle_smoothed 0.000 from the hop through the
        // landing ticks 198..203 and back to 1.000 at the 204 latch).
        state.ctrl_throttle = 0.0F;
        ctrl_throttle_eff = 0.0;
    }
    state.lateral_threshold = lat_threshold;

    // 0x408883..0x40897c: theme-9 (volcanic) off-road periodic effect.
    // This is the block the native was missing on course 27; the original does
    // switch +0x7c8 to 1 on the flagged volcanic face (FUN_0040a0a0
    // 0x40a64a..0x40a666; the fallback clears +0xa15 at 0x40a637), so the
    // former "original keeps surface_layer = 0"
    // reading was a misreading of the separate +0x7b8 layer field. The
    // divergence comes from this effect, not from the surface index itself:
    //   CMP [0x7c8],0 ; JZ skip
    //   CMP [0xa10],9 ; JNZ skip          (course theme 9)
    //   CMP [0x890],0 ; JG apply_only
    //   CMP [0x7a5],0 ; JZ apply_only     (grounded)
    //   FLD [0x738]; FADD [0x740]; FMUL [0x45c3b0] (65536.0); __ftol
    //   u = eax & 0xff
    //   [0x890] = (120 * (u + 0x40)) / 800
    //   FUN_0040ef00(2, [0xaa4])          -> health -= 2
    //   FUN_0040d190(((u + 0x100) * 0.88 / 800) * speed / 3)
    //   [0x88c] = (signed)(u - 0x80) / 2000
    // apply_only:
    //   DEC [0x890]; [0x894] += [0x88c]
    // The "random" byte is velocity-derived, not an RNG draw: on the retained
    // course-27 capture u = int32((planar_vx + planar_vy) * 65536) & 0xff
    // reproduces the observed 18/11/20-tick timers and +-0.032/0.054/0.0145
    // steering kicks exactly. FUN_0040d190 stores
    // `vel_z = dot(forward, planar_vel) * sin(pitch) + arg`, so the same block
    // also produces the observed 0.0008 m lava hop at tick 629.
    if (state.surface_index != 0 && world.course_theme() == 9U) {
        if (state.oil_spin_timer < 1 && state.airborne_flag == 0U) {
            const std::int32_t raw =
                static_cast<std::int32_t>((state.vel_x + state.vel_y) * 65536.0);
            const std::uint32_t u = static_cast<std::uint32_t>(raw) & 0xffU;
            state.oil_spin_timer =
                (kOriginalIntegrationDivisor * (static_cast<std::int32_t>(u) + 0x40)) /
                800;
            // FUN_0040ef00(2, +0xaa4): +0x908 (health) -= 2; +0xb0c = 40,
            // +0xb90 = 2, +0xa0c = own participant and +0x9ec is set only
            // when the resulting health is negative.
            self_damage(2);
            const float speed_f = static_cast<float>(state.speed);
            const float lava_arg =
                (static_cast<float>(static_cast<std::int32_t>(u) + 0x100) * 0.88F /
                 800.0F) *
                speed_f / 3.0F;
            const float dot_f = static_cast<float>(
                state.forward_y * state.vel_y + state.forward_x * state.vel_x);
            const float pitch_sin = static_cast<float>(std::sin(state.pitch));
            state.vel_z = static_cast<double>(dot_f * pitch_sin + lava_arg);
            state.oil_spin_dir =
                static_cast<float>(static_cast<std::int32_t>(u) - 0x80) / 2000.0F;
        }
        --state.oil_spin_timer;
        state.ctrl_steer = state.ctrl_steer + state.oil_spin_dir;
        ctrl_steer_eff = static_cast<double>(state.ctrl_steer);
    }

    // Self-centering 1/32 quadrant snap when steering is neutral (0x408982).
    // The x86 block (0x408982..0x408a50) gates on steer_target (+0x8a8)
    // == 0.0f AND steer_smoothed (+0x894) == 0.0f (two FCOMPs against
    // [0x45c358] = 0.0f); there is no airborne and no speed check. Because
    // FUN_0040d2b0 latches the target on every call while the smoothed value
    // only updates when grounded, an airborne car whose 6-tick window
    // switches to a nonzero steering input stops snapping (course-10 bridge
    // telemetry: the yaw freezes the tick the span turns while airborne at
    // tick 2748), while an airborne car whose window holds neutral steering
    // keeps snapping (course-4 ramp+booster jump: the post-touchdown bounce
    // steps -124, -121, -121, -120, -110 fixed units per tick and freezes
    // exactly on the grid point, telemetry 1.02700013762354 ->
    // 0.981747704375). The earlier native airborne gate froze the yaw one
    // step in (rel_yaw divergence 0.0232 > 0.02 at the first post-touchdown
    // tick). With max_steps <= 0 the original still rewrites yaw as the
    // quantized, wrapped grid value (dq == 0), so the speed early-out is
    // dropped as well.
    // 0x408a46..0x408a97: the pitched forward refresh runs ONLY on the
    // neutral-steering snap path. The active-steering gate at 0x408993
    // (either steer_target or steer_smoothed nonzero) jumps straight to
    // 0x408aa1, skipping this block, so during a turn +0x750/+0x758 keep
    // their previous stored value: the Branch A steered path stores the
    // UNPITCHED (cos yaw, sin yaw) at 0x4090c8..0x4090de and Branch B
    // re-stores the pitched triple at 0x4091f0..0x409231. Instrument
    // capture on course 4 (qa-io/sf_trace.txt, original-sfmin run): at
    // tick 823 the original's [esp+0x40] slope force is -0.869418128,
    // matching the unpitched-forward prediction -0.869418098 (3.0e-08)
    // while the pitched prediction gives -0.852611718; over the whole
    // turn window 823-833 the unpitched prediction tracks the capture at
    // 3-6e-08.
    const double cos_pitch = std::cos(state.pitch);
    if (ctrl_steer_eff == 0.0 &&
        static_cast<double>(state.ctrl_steer_target) == 0.0) {
        state.yaw = original_neutral_steer_yaw_snap(state.yaw, state.speed);
        state.forward_x = std::cos(state.yaw) * cos_pitch;
        state.forward_y = std::sin(state.yaw) * cos_pitch;
        state.forward_z = std::sin(state.pitch);
    }

    // Speed-dependent steering attenuation (0x408aa1..0x408b55).
    const double speed_ratio =
        (params.nominal_speed > 0.0F)
            ? std::min(1.0, state.speed / static_cast<double>(params.nominal_speed))
            : 0.0;
    const double k_steer = speed_ratio * 0.5 + (1.0 - speed_ratio) * 1.2;
    const double delta = ctrl_steer_eff *
                         static_cast<double>(params.steer_sensitivity) *
                         static_cast<double>(kSteerDegToRadNegative) * k_steer;
    // 0x408b04..0x408b22: the visual steering angle `+0x778` is the same
    // product but over the latched steering TARGET `+0x8a8`, not the smoothed
    // `+0x894`, so it tracks the current 6-tick input even while airborne.
    state.visual_steer_angle = static_cast<float>(
        // FSTP DWORD at 0x408b08 rounds the visual coefficient only.
        static_cast<double>(static_cast<float>(k_steer)) *
        params.steer_sensitivity * state.ctrl_steer_target * kSteerDegToRadNegative);
    // In AsphaltDuell.exe FUN_00408590 at VA 0x408b39:
    // flds 0x7d0(%esi); fsubs 0x7cc(%esi) computes (field_7d0 - field_7cc),
    // which is the model-derived wheelbase from DAT mesh contact anchors.
    const double wheelbase =
        (params.model_contact_anchors && params.model_contact_anchors->wheelbase > 0.0F)
            ? params.model_contact_anchors->wheelbase
            : static_cast<double>(params.front_axle_offset) - params.rear_axle_offset;
    // 0x408b39..0x408b51: FSUB and FDIV precede the single DWORD
    // store. Both turning branches reload this rounded radius.
    const double radius = delta == 0.0 ? 0.0 : store_x87_float(
        static_cast<long double>(wheelbase) / delta);

    // Exact [esp+0x40] slope drive-force (0x408b55..0x408c28).
    double slope_force = 0.0;
    if (state.contact_state != GroundContactState::airborne &&
        state.slope_magnitude != 0.0F) {
        const double az = static_cast<double>(state.slope_azimuth);
        // 0x408bbe..0x408bd0: f_mag = (gravity * mass) * slope, all DWORD operands,
        // then `fstp DWORD [esp+0x20]`: the product is stored as float.
        const double f_mag = static_cast<float>(static_cast<double>(params.gravity_scale) *
                                                static_cast<double>(params.mass_scale) *
                                                static_cast<double>(state.slope_magnitude));
        const double cos_az = std::cos(az);
        const double sin_az = std::sin(az);
        const double t1 =
            (sin_az * state.forward_y + cos_az * state.forward_x) * f_mag;
        const double steered = state.yaw + delta;
        const double t2 =
            (sin_az * std::sin(steered) + cos_az * std::cos(steered)) * f_mag;
        slope_force = 0.5 * (t1 + t2);
    }

    // 0x408c8a..0x4093da divides by +0x8b8 at each integration site.
    // A rounded reciprocal or a combined velocity scale changes the next
    // steering request on shallow turns (MCR-14-CPU, rematch tick 2028).
    // Aerodynamic cubic drag & rolling resistance (0x408c28..0x408db5).
    const double v = state.speed;
    const double f_drag =
        (state.contact_state != GroundContactState::airborne && state.recovery_timer == 0)
            ? (params.k_drag * v * v * v + params.k_roll)
            : (params.k_drag * v * v * v / 5.0);
    double dv_loss =
        (f_drag / kOriginalIntegrationDivisor) * static_cast<double>(surface.drag_factor);
    // 0x408c8e..0x408cd9: with the glue flag `+0x7a6` set (type-1 record, kind
    // 11) the per-tick loss gains 2 * v^5 *without* the 1/120 scaling, so the car
    // loses almost all its speed in one tick.
    if (state.glue_active) {
        dv_loss += 2.0 * v * v * v * v * v;
    }
    // 0x408cdd..0x408d05: with the finish lock `+0xad3` set the loss gains
    // `+0x848 * 0.5 / 120` (drive power `+0x848` = top speed) and +0x874/+0x870 are cleared.
    // Verified against the original one-lap capture: seeded at record 3300 native matches the
    // original speed to 4 decimals over 150 ticks only with this term (MCR-10-RACE-LIFECYCLE.md).
    if (state.finish_lock) {
        state.booster_timer = 0;
        state.booster_accel = 0.0F;
        dv_loss += params.top_speed * 0.5 / kOriginalIntegrationDivisor;
    }
    // No extra wall-contact drag: an earlier native 2*v^5 term for
    // `wall_drag_active` was not in the original. Without it a 360-tick course-0
    // wall run (two impacts, ~200 ticks of wall contact) matches the original
    // QA capture to 5e-6 (MCR-10-RACE-LIFECYCLE.md); with it speed diverged by
    // 0.36 at tick 216. The flag is kept for state-digest compatibility only.
    if (state.contact_state != GroundContactState::airborne && delta != 0.0) {
        dv_loss += (std::abs(std::sin(delta)) * v) / kOriginalIntegrationDivisor;
    }
    dv_loss = std::min(v, dv_loss);
    if (v > 0.0) {
        // FDIV, then a separate FMUL/FSUBR on each component (0x408d81..db5).
        const double fraction = dv_loss / v;
        state.vel_x -= state.vel_x * fraction;
        state.vel_y -= state.vel_y * fraction;
    }

    // Vertical velocity & gravity (0x408dbb..0x408e1d).
    const double dt_scale = static_cast<double>(params.dt_scale);
    state.vel_z -=
        (static_cast<double>(params.gravity_scale) *
         static_cast<double>(params.mass_scale) / kOriginalIntegrationDivisor) *
        dt_scale;
    state.pos_z += (state.vel_z * dt_scale) / kOriginalIntegrationDivisor;

    // Lateral acceleration candidate & grip loss (0x408e23..0x408ea4).
    if (state.grip_state != 0U &&
        state.contact_state != GroundContactState::airborne) {
        const double theta_steered = state.yaw + delta;
        const double v_lat_cand =
            -std::sin(theta_steered) * state.vel_x +
            std::cos(theta_steered) * state.vel_y;
        const double a_lat =
            (static_cast<double>(kOriginalIntegrationDivisor) * v_lat_cand) /
            4.0;
        state.lat_accel = static_cast<float>(a_lat);
        if (std::abs(a_lat) > lat_threshold) {
            state.grip_state = 0U;
        }
    }

    const double dv_drive =
        (ctrl_throttle_eff * params.top_speed + slope_force) / kOriginalIntegrationDivisor;

    if (state.grip_state != 0U &&
        state.contact_state != GroundContactState::airborne) {
        // Branch A: Full-Grip ICR circular arc orbit (0x408ecc..0x409108).
        state.vel_x += dv_drive * state.forward_x;
        state.vel_y += dv_drive * state.forward_y;
        // Two products and a sum before the square root at 0x408f5a.
        double horiz_speed = std::sqrt(state.vel_x * state.vel_x + state.vel_y * state.vel_y);
        if (state.vel_x * state.forward_x + state.vel_y * state.forward_y < 0.0) {
            horiz_speed = -horiz_speed;
        }
        state.speed = std::abs(horiz_speed);
        // 0x408f6d..0x408fc5: the sign flip only runs when the steering angle is
        // non-zero (the zero-delta path jumps to 0x40910d), so straight reverse
        // driving reports a positive +0x730 (course 23 reverse capture).
        // 0x408f63 / 0x408b2c: the zero test is an exact `fcomp` against 0.0 on delta
        // (`[esp+0x18]`), not a tolerance. A tiny nonzero delta (for example during
        // oil or recovery blending) takes the steered branch in the original.
        state.speed_negative = (delta != 0.0) && horiz_speed < 0.0;
        if (delta != 0.0) {
            const double d_theta = (horiz_speed * dt_scale) / kOriginalIntegrationDivisor / radius;
            const double cx = state.pos_x + radius * state.forward_y;
            const double cy = state.pos_y - radius * state.forward_x;
            const double dx = state.pos_x - cx;
            const double dy = state.pos_y - cy;
            const double c = std::cos(-d_theta);
            const double s = std::sin(-d_theta);
            // 0x40905d..0x40909c stores both rotated offsets as QWORDs
            // before adding the centre. Cancellation on nearly straight
            // arcs is observable in the next computer steering request.
            state.pos_x = cx + (dx * c - dy * s);
            state.pos_y = cy + (dy * c + dx * s);
            state.yaw = state.yaw + d_theta;
            // 0x4090c8..0x4090de: Branch A stores the UNPITCHED forward and
            // does not touch +0x760 (fwd_z keeps its previous value).
            state.forward_x = std::cos(state.yaw);
            state.forward_y = std::sin(state.yaw);
            state.vel_x = horiz_speed * std::cos(state.yaw);
            state.vel_y = horiz_speed * std::sin(state.yaw);
        } else {
            state.pos_x += state.vel_x / kOriginalIntegrationDivisor * dt_scale;
            state.pos_y += state.vel_y / kOriginalIntegrationDivisor * dt_scale;
        }
        state.slip_ratio = 0.0F;
    } else {
        // Branch B: Sliding / Airborne dynamics (0x40913e..0x4093eb).
        // Unlike Branch A (0x408fbe), [esi+0x730] stays unsigned (state.speed >= 0);
        // reverse sign is applied once via throttle_dir ([esi+0x7a4]) at 0x4091b8.
        // 0x409185..0x4091b1 update throttle_dir from the smoothed throttle and
        // 0x4091f0..0x409231 refresh the pitched forward EVERY Branch B tick;
        // only the d_yaw formula (0x409159..0x409177) is gated on delta != 0.
        double d_yaw = 0.0;
        // 0x409148..0x40914e: exact zero test on delta (see the Branch A note).
        if (delta != 0.0) {
            d_yaw = (state.speed / kOriginalIntegrationDivisor / radius) * kSlideYawMultiplier;
        }
        if (ctrl_throttle_eff > 0.0) {
            state.throttle_dir = 0U;
        } else if (ctrl_throttle_eff < 0.0) {
            state.throttle_dir = 1U;
        }
        if (state.throttle_dir != 0U) {
            d_yaw = -d_yaw;
        }
        state.yaw = state.yaw + d_yaw;
        state.forward_x = std::cos(state.yaw) * cos_pitch;
        state.forward_y = std::sin(state.yaw) * cos_pitch;
        state.forward_z = std::sin(state.pitch);

        state.vel_x += dv_drive * state.forward_x;
        state.vel_y += dv_drive * state.forward_y;

        {
            const double lat_nx = -state.forward_y;
            const double lat_ny = state.forward_x;
            const double v_lat = lat_nx * state.vel_x + lat_ny * state.vel_y;
            const double max_lat_dv = (lat_threshold / 5.0) / kOriginalIntegrationDivisor;
            // FUN_00408590 0x4092d7..0x4092f9: +0xa00 (slip_ratio) is fabs(ratio)
            // while +0xb88 (lat_accel) keeps the signed ratio divided by 4.0.
            const double signed_slip =
                (max_lat_dv > 0.0) ? (v_lat / max_lat_dv) : 0.0;
            state.slip_ratio = static_cast<float>(std::abs(signed_slip));
            state.lat_accel = static_cast<float>(signed_slip / 4.0);

            // 0x4092c9..0x409328: publish grip before the contact
            // gate at 0x40934a. Only the friction impulse needs ground.
            state.grip_state = std::abs(v_lat) < max_lat_dv ? 1U : 0U;
            if (state.contact_state != GroundContactState::airborne) {
                double dv_friction = std::min(std::abs(v_lat), max_lat_dv);
                if (v_lat > 0.0) {
                    dv_friction = -dv_friction;
                }
                state.vel_x += dv_friction * lat_nx;
                state.vel_y += dv_friction * lat_ny;
            }
        }

        state.pos_x += state.vel_x / kOriginalIntegrationDivisor * dt_scale;
        state.pos_y += state.vel_y / kOriginalIntegrationDivisor * dt_scale;
    }

    const double v_forward =
        state.forward_x * state.vel_x + state.forward_y * state.vel_y;
    state.signed_speed = static_cast<float>(v_forward);
    state.speed_2d = static_cast<float>(std::hypot(state.vel_x, state.vel_y));
    // FUN_00408590 0x4093ec..0x409434: +0x790 += float(dot(+0x750, +0x738) /
    // (2 * +0x8b8 * +0x7e8)); never wrapped.
    state.wheel_spin += static_cast<float>(
        v_forward / (2.0 * static_cast<double>(params.wheel_radius) *
                     static_cast<double>(kOriginalIntegrationDivisor)));

    // FUN_0040c850 at 0x409537 transforms the local +Z basis vector into
    // vehicle up and writes the three DWORDs at car +0x798. This occurs after
    // the dynamics update and before the type-3/type-4 object contact loop.
    // The object contact pass later in this tick reads the same stored vector,
    // even if ground contact changes pitch or roll in between.
    state.movement_rotation = original_vehicle_rotation_matrix(state);
    const auto& contact_rotation = *state.movement_rotation;
    state.original_contact_up = {contact_rotation[0U][2U],
                                 contact_rotation[1U][2U],
                                 contact_rotation[2U][2U]};
    state.original_contact_up_valid = true;

    // FUN_00408470 0x408539..0x408576 (after FUN_00408590 / FUN_00408230): every
    // type-3 / type-4 record is tested with FUN_0040cf60 (object radius 0.1) and
    // FUN_0040e480 arms the push: A = 30 (type 3) or -20 (type 4),
    // A' = A * k_drag^2 * 18 + A / 2 (the +0xa10 == 5 variant is not modelled),
    // counter = 120, push_vec = direction * A' / 120.
    for (const auto& hazard : world.hazards()) {
        if (hazard.record_type != 3U && hazard.record_type != 4U) continue;
        const auto mode = hazard.record_type == 3U ? -1 : 1;
        if (!original_object_contact(state, params, hazard.x, hazard.y, hazard.z,
                                     0.1, true, mode, -1)) continue;
        const double magnitude = hazard.record_type == 3U ? 30.0 : -20.0;
        const double k2 = params.k_drag * params.k_drag;
        const double amplitude = magnitude * k2 * 18.0 + magnitude / 2.0;
        state.push_ticks = static_cast<std::int32_t>(kOriginalIntegrationDivisor);
        state.push_vec = {static_cast<float>(amplitude * hazard.dx * kInvDiv),
                          static_cast<float>(amplitude * hazard.dy * kInvDiv),
                          static_cast<float>(amplitude * hazard.dz * kInvDiv)};
    }

    // Original movement writes the source before the ground/contact pass.
    record_original_low_health_emitter(state, params);

    // End-of-dynamics bookkeeping (FUN_00408590 tail, 0x409554..0x409571 and
    // 0x409542..0x409585): the type-2 cooldown `+0x7a8` counts down once per tick,
    // and `+0x889 = +0x888`, then `+0x888 = 0`. Both run before the car-to-car
    // pass and the contact phase; the object pass re-asserts the spin flag.
    if (state.hazard_cooldown > 0) --state.hazard_cooldown;
    state.spin_prev = state.spin_active;
    state.spin_active = false;
    state.glue_prev = state.glue_active;  // 0x409542 / 0x40955a, cleared at 0x4095c7
    state.glue_active = false;

    // 2. FUN_00408230 produces four transformed anchors; FUN_004083f0 reduces
    // their XY coordinates to the exact ground-query candidate AABB.
    // This is the only write of the anchors in a tick (call at 0x408534):
    // FUN_0040b460 emits from them after contact without recomputing.
    state.prev_wheel_positions = state.wheel_positions;
    update_wheel_positions(state, params);
    state.wheel_positions_valid = true;
    return true;
}

// Contact phase of FUN_004201b0 (physics loop after the car-to-car pass):
// candidate faces for the transformed anchors, FUN_0040a0a0 ground contact,
// FUN_00409650 barrier, skid marks and the object pass.
void step_original_vehicle_contact(
    OriginalVehicleState& state,
    const OriginalVehicleParameters& params,
    const CourseCollisionWorld& world,
    SkidMarkPool* skid_marks,
    OriginalSmokePool* smoke_pool,
    std::uint8_t* fun_protection,
    std::size_t emitter_base, WheelEffects wheels) noexcept {
    std::vector<std::uint32_t> ground_candidates;
    if (!world.empty_geometry()) {
        // FUN_004201b0 (0x42055x..0x4205xx) collects ONE candidate list from
        // the four transformed contact anchors' XY bounds (FUN_004083f0 ->
        // FUN_0044c4c0) and passes that same list to both FUN_0040a0a0
        // (center ground query) and FUN_00409650 (barrier ellipse). The
        // former center-radius barrier broadphase is not the original's.
        float min_x = static_cast<float>(state.wheel_positions[0][0]);
        float max_x = min_x;
        float min_y = static_cast<float>(state.wheel_positions[0][1]);
        float max_y = min_y;
        for (const auto& anchor : state.wheel_positions) {
            const float ax = static_cast<float>(anchor[0]);
            const float ay = static_cast<float>(anchor[1]);
            min_x = std::min(min_x, ax);
            max_x = std::max(max_x, ax);
            min_y = std::min(min_y, ay);
            max_y = std::max(max_y, ay);
        }
        world.collect_faces(min_x, min_y, max_x, max_y, ground_candidates);
    }
    const std::vector<std::uint32_t>& barrier_candidates = ground_candidates;

    // 3. FUN_0040a0a0 3D Ground Contact & Flight State Machine.
    // Match 0x40a0bc..0x40a208: latch prev_ground_z as float32 before scanning
    // overlapping faces, and only replace the selected triangle when another
    // overlapping triangle stays within 0.05000000074505806 (0x45c4c0) of prev_ground_z.
    constexpr double kMultilayerSnapTolerance = 0.05000000074505806;
    state.prev_ground_z = static_cast<double>(static_cast<float>(state.ground_z));

    const auto& verts = world.vertices();
    const auto& faces = world.faces();
    std::int32_t best_face_idx = -1;
    double best_ground_z = -std::numeric_limits<double>::infinity();
    const float px = static_cast<float>(state.pos_x);
    const float py = static_cast<float>(state.pos_y);

    for (const std::uint32_t fi : ground_candidates) {
        const auto& f = faces[fi];
        const auto& v0 = verts[static_cast<std::size_t>(f.vertices[0])];
        const auto& v1 = verts[static_cast<std::size_t>(f.vertices[1])];
        const auto& v2 = verts[static_cast<std::size_t>(f.vertices[2])];
        if (original_car_point_in_triangle_2d(px, py, v0, v1, v2)) {
            const float cand_z_f =
                store_x87_float(triangle_height(HeightQuery::car, px, py, v0, v1, v2));
            const double z = static_cast<double>(cand_z_f);
            if (best_face_idx < 0 ||
                std::abs(z - state.prev_ground_z) < kMultilayerSnapTolerance) {
                best_face_idx = static_cast<std::int32_t>(fi);
                best_ground_z = z;
            }
        }
    }

    if (best_face_idx >= 0) {
        const auto& f = faces[static_cast<std::size_t>(best_face_idx)];
        state.ground_z = best_ground_z;
        state.last_face_id = state.face_id = f.face_id;
        state.face_flags = f.flags;
        state.surface_material = f.layer;
        state.current_layer = f.layer;
        state.slope_azimuth = f.slope_azimuth;
        state.slope_magnitude = f.slope_magnitude;

        // 0x40a25f..0x40a2f9: trig, forward vector and both atan
        // arguments are individually stored, the dot products are not.
        const double cos_az = std::cos(f.slope_azimuth);
        const double sin_az = std::sin(f.slope_azimuth);
        const double fx = static_cast<float>(state.forward_x);
        const double fy = static_cast<float>(state.forward_y);
        state.target_pitch = -std::atan(store_x87_float(
            (fx * cos_az + fy * sin_az) * f.slope_magnitude));
        state.target_roll = -std::atan(store_x87_float(
            (fx * sin_az - fy * cos_az) * f.slope_magnitude));
    } else {
        state.ground_z = world.sample_heightfield(state.pos_x, state.pos_y);
        state.face_id = -1;
        state.face_flags = 0U;
        if (!world.empty_geometry() && state.pos_z < state.ground_z) {
            // Matches 0x40a5c3..0x40a637: falling below off-mesh heightfield
            // stores the fatal destruction state (+0x908 = -1 at 0x40a621,
            // +0xa0c and +0x9ec bookkeeping at 0x40a62b..0x40a631) for
            // FUN_0040d380 / FUN_0040d380-driven freeze in the coordinator.
            state.current_health = -1;
            state.fun_last_damage_source = state.fun_self_index;
            state.fun_self_damage_penalty = false;
            state.fun_self_source_this_tick = true;
        }
        // 0x40a5c3..0x40a637 (heightfield fallback) NEVER runs the
        // landing/downhill block: 0x40a385..0x40a5c1 (the landing transform,
        // the pos_z = ground_z snap and the vel_z 0.85/1.1 factors) is
        // reachable only through the face-found compare at 0x40a2fd. The
        // fallback stores ground_z, applies the fatal destruction when pos_z
        // is below it, clears the +0xa15 flag at 0x40a637 and falls straight
        // to the common tail, so pos_z keeps its integrated value and the
        // destroyed driver freezes on the next coordinator step
        // (+0x795 == 0 skips the update). The c4-bounce capture shows the
        // original at ticks 2801-2819 frozen at z = 0.0238 / vel_z = -3.2799
        // under the off-map heightfield with health -1 and no landing bounce.
    }

    if (best_face_idx < 0) {
        // Common tail 0x40a63e reached directly from 0x40a637: the existing
        // airborne pitch rate (+0x7bc) is applied to pitch (+0x780) unchanged.
        // No landing block, no rate recompute at 0x40a324..0x40a373, no
        // contact-state transition, no airborne_flag change.
        state.pitch += static_cast<double>(state.airborne_pitch_rate);
    } else if (state.pos_z <= state.ground_z) {
        if (state.contact_state == GroundContactState::airborne) {
            // Landing event (0x40a0a0).
            state.grip_state = 0U;
            state.contact_state = GroundContactState::landing;
            // 0x40a385..0x40a506: the landing angle is the ground slope seen along
            // the velocity direction, ang = -((v . (cos az, sin az)) / |v|) * mag
            // (|v| = 1 when zero), NOT the car's pitch.
            // 0x40a3cc..0x40a4ae: preserve DWORD intermediates
            // including the projection before the restitution average.
            const double hypot_v = store_x87_float(std::hypot(state.vel_x, state.vel_y));
            const double v_horiz = hypot_v > 0.0 ? hypot_v : 1.0;
            const double cos_az = std::cos(state.slope_azimuth);
            const double sin_az = std::sin(state.slope_azimuth);
            const float ang = store_x87_float(
                -((static_cast<float>(state.vel_y) * sin_az +
                   static_cast<float>(state.vel_x) * cos_az) / v_horiz) *
                state.slope_magnitude);
            const double cp = std::cos(ang);
            const double sp = std::sin(ang);
            const double vz = static_cast<float>(state.vel_z);
            const double f7 = store_x87_float(vz * sp + v_horiz * cp);
            const double f8 = store_x87_float(vz * cp - v_horiz * sp) / -3.0F;
            const double projected = store_x87_float(f7 * cp - f8 * sp);
            const double new_horiz = store_x87_float((projected + v_horiz) / 2.0);
            state.vel_z = f7 * sp + f8 * cp;
            state.vel_x = (state.vel_x / v_horiz) * new_horiz;
            state.vel_y = (state.vel_y / v_horiz) * new_horiz;
            state.pitch = static_cast<double>(state.target_pitch);
            state.roll = static_cast<double>(state.target_roll);
        } else {
            // 0x40a508..0x40a52e uses the same binary32 sine and
            // cosine, then stores the vertical slope speed as binary32.
            const double cos_az = std::cos(state.slope_azimuth);
            const double sin_az = std::sin(state.slope_azimuth);
            const double v_slope = -store_x87_float(
                (cos_az * state.vel_x + sin_az * state.vel_y) * state.slope_magnitude);
            if (state.vel_z < v_slope) {
                state.vel_z = v_slope;
                state.pitch = static_cast<double>(state.target_pitch);
                state.roll = static_cast<double>(state.target_roll);
            }
            state.contact_state = GroundContactState::on_ground;
        }
        if (state.vel_z > 0.0) {
            // QWORDs 0x45c4b0 and 0x45c4a8 hold widened binary32 constants.
            state.vel_z *= static_cast<double>(0.85F);
        }
        state.vel_z *= static_cast<double>(1.10F);
        state.pos_z = state.ground_z;
        state.airborne_flag = 0U;
        state.airborne_pitch_rate = 0.0F;
    } else {
        if (state.contact_state != GroundContactState::airborne) {
            const float rate = kAirbornePitchRateNumerator /
                               static_cast<float>(kOriginalIntegrationDivisor);
            // FUN_0040a0a0 airborne-entry block: the rate starts positive and
            // flips when the planar velocity has a positive forward component
            // (0 < vel_y * fwd_y + vel_x * fwd_x), not by signed speed.
            const double fwd_dot = state.vel_y * state.forward_y +
                                   state.vel_x * state.forward_x;
            state.airborne_pitch_rate = (fwd_dot > 0.0) ? -rate : rate;
        }
        state.contact_state = GroundContactState::airborne;
        state.airborne_flag = 1U;
        state.pitch += static_cast<double>(state.airborne_pitch_rate);
    }

    // 0x40a64a..0x40a666 publishes the newly selected face this tick.
    state.surface_index = (state.face_flags & 1U) ? 1 : 0;
    original_barrier_pass(state, params, world, barrier_candidates, fun_protection);

    const auto self_damage = [&](std::int32_t amount) {
        apply_fun_self_sourced_damage(state, fun_protection, amount);
    };
    // Object pass (FUN_0040f900 -> FUN_0040cf60 -> FUN_0040fcd0): a hazard
    // record touching the driver's ellipse and within 0.02 of its up axis acts.
    // Type 0 (kind 10): `+0x878 = 180` recovery; type 2 (kind 12, FUN_0040e550):
    // 20 damage when the cooldown is 0, then cooldown 24. Types 1 and 5 have
    // known stores (`+0x7a6`, spin) but unverified consumers and are skipped.
    const auto recovery_before_hazards = state.recovery_timer;
    const auto emit_hazard_sound = [&](audio::SoundId id) {
        if (state.hazard_sound_count < state.hazard_sounds_this_tick.size())
            state.hazard_sounds_this_tick[state.hazard_sound_count++] = id;
    };
    if (!world.hazards().empty()) {
        for (const auto& hazard : world.hazards()) {
            if (hazard.record_type != 0U && hazard.record_type != 1U &&
                hazard.record_type != 2U && hazard.record_type != 5U) continue;
            // An object evicted from the shared pool is no longer linked in the original.
            if (!hazard.pool_active) continue;
            // Shared-pool records are contacted by the unified object pass instead.
            if (hazard.in_object_pass) continue;
            // Preserve the existing hazard caller eligibility; the original
            // contact helper also supports an explicit car_active gate.
            const double object_radius = hazard.record_type == 5U ? 0.14 : 0.0;
            if (!original_object_contact(state, params, hazard.x, hazard.y, hazard.z,
                                         object_radius, false, 1, -1)) continue;
            if (hazard.record_type == 1U) {
                if (!state.glue_prev) emit_hazard_sound(audio::SoundId::glue);
                state.glue_active = true;  // kind 11 handler 0x40fda1: +0x7a6 = 1
                continue;
            }
            if (hazard.record_type == 5U) {
                // FUN_0040efd0 (0x40efd0): direction chosen only on the first
                // overlapping tick, from the sign of the smoothed steering, or the
                // parity of ftol(forward.x * 65536) when it is exactly zero.
                apply_course_oil_spin_contact(state);
                continue;
            }
            if (hazard.record_type == 0U) {
                if (recovery_before_hazards == 0) emit_hazard_sound(audio::SoundId::oil);
                state.recovery_timer = 3 * static_cast<std::int32_t>(
                                               kOriginalIntegrationDivisor) / 2;
            } else if (state.hazard_cooldown == 0) {
                self_damage(20);
                // FUN_0040e550 passes the car's own participant index.
                state.hazard_cooldown = static_cast<std::int32_t>(
                    kOriginalIntegrationDivisor) / 5;
            }
        }
    }

    if (wheels == WheelEffects::immediate) {
        if (smoke_pool && emitter_base == 0U) smoke_pool->step_lifetimes(1);
        emit_original_wheel_effects(state, world, skid_marks, smoke_pool, emitter_base, state.tick);
    }
    // 0x409600..0x40963f ages active electronics counters after dynamics.
    state.emp.tick();
    ++state.tick;
}

void emit_original_wheel_effects(
    OriginalVehicleState& state, const CourseCollisionWorld& world,
    SkidMarkPool* skid_marks, OriginalSmokePool* smoke_pool,
    std::size_t emitter_base, std::uint64_t tick) noexcept {
    // 5. FUN_0040b460 (0x40b4ce..0x40b6a5): off-road dust / drift smoke / 4-wheel
    // skid-mark emission, gated by groundedness (+0x7a5 != 0).
    if (state.airborne_flag != 0U) {
        state.skidmark_active = 0U;
    } else {
        if ((state.face_flags & 1U) != 0U) {
            state.smoke_suppress_ticks = kOriginalOffroadSmokeSuppressTicks;
            state.skidmark_active = 0U;
        }
        // FUN_0040b870: unit planar velocity direction (defaults to (1, 0) at rest).
        const auto planar_dir = [&]() -> std::array<float, 2U> {
            const float planar_speed = static_cast<float>(
                std::sqrt(state.vel_x * state.vel_x + state.vel_y * state.vel_y));
            if (planar_speed == 0.0F) return {1.0F, 0.0F};
            return {static_cast<float>(state.vel_x) / planar_speed,
                    static_cast<float>(state.vel_y) / planar_speed};
        };

        if (state.smoke_suppress_ticks > 0) {
            --state.smoke_suppress_ticks;
            if (smoke_pool != nullptr) {
                const auto [dir_x, dir_y] = planar_dir();
                const auto life_pct = (state.smoke_suppress_ticks * 100) /
                                      kOriginalOffroadSmokeSuppressTicks;
                const auto dust_kind =
                    original_offroad_dust_kind_for_theme(world.course_theme());
                const auto lifetime =
                    original_smoke_initial_lifetime(dust_kind, life_pct);
                for (std::size_t w = 0; w < 4U; ++w) {
                    smoke_pool->emit(emitter_base + w, OriginalSmokePuff{
                        state.wheel_positions[w][0],
                        state.wheel_positions[w][1],
                        state.wheel_positions[w][2],
                        lifetime,
                        static_cast<std::uint8_t>(state.surface_material),
                        dir_x,
                        dir_y,
                        dust_kind,
                        0U,
                        tick,
                    });
                }
            }
            // 0x40b56e: jmp 0x40b6a5 — skip kind-1 drift smoke and skid marks.
        } else if (state.grip_state == 0U) {
            if (smoke_pool != nullptr &&
                state.slip_ratio > kOriginalDriftSmokeSlipThreshold) {
                const auto [dir_x, dir_y] = planar_dir();
                const auto lifetime = original_smoke_initial_lifetime(1U, 0);
                for (std::size_t w = 0; w < 4U; ++w) {
                    smoke_pool->emit(emitter_base + w, OriginalSmokePuff{
                        state.wheel_positions[w][0],
                        state.wheel_positions[w][1],
                        state.wheel_positions[w][2],
                        lifetime,
                        static_cast<std::uint8_t>(state.surface_material),
                        dir_x,
                        dir_y,
                        1U,
                        0U,
                        tick,
                    });
                }
            }
            if (state.slip_ratio > kOriginalSkidMarkSlipThreshold &&
                !state.spin_active) {
                if (state.skidmark_active == 0U) {
                    state.skidmark_active = 1U;
                } else if (skid_marks != nullptr) {
                    for (std::size_t w = 0; w < 4U; ++w) {
                        state.wheel_skid_active[w] ^= 1U;
                        skid_marks->add_segment(SkidMarkSegment{
                            state.prev_wheel_positions[w][0],
                            state.prev_wheel_positions[w][1],
                            state.prev_wheel_positions[w][2],
                            state.wheel_positions[w][0],
                            state.wheel_positions[w][1],
                            state.wheel_positions[w][2],
                            2400,
                            static_cast<std::uint8_t>(w),
                            state.wheel_skid_active[w] != 0U,
                            0U,
                            tick,
                            state.surface_material,
                            static_cast<std::uint8_t>(emitter_base / OriginalSmokePool::kWheelCount),
                        });
                    }
                }
            } else {
                state.skidmark_active = 0U;
            }
        } else {
            state.skidmark_active = 0U;
        }
    }
}

bool step_original_vehicle(
    OriginalVehicleState& state,
    OriginalVehicleInput requested_input,
    const OriginalVehicleParameters& params,
    const CourseCollisionWorld& world,
    SkidMarkPool* skid_marks,
    OriginalSmokePool* smoke_pool,
    bool latch_input_every_6_ticks,
    std::uint8_t* fun_protection) noexcept {
    // Standalone callers do not have the Fun lifecycle that precedes split motion.
    advance_fun_damage_clock(state);
    if (!step_original_vehicle_motion(state, requested_input, params, world,
                                      latch_input_every_6_ticks, fun_protection)) {
        return false;
    }
    step_original_vehicle_contact(state, params, world, skid_marks, smoke_pool, fun_protection);
    return true;
}

void apply_course_oil_spin_contact(OriginalVehicleState& state) noexcept {
    if (!state.spin_prev) {
        if (state.hazard_sound_count < state.hazard_sounds_this_tick.size())
            state.hazard_sounds_this_tick[state.hazard_sound_count++] = audio::SoundId::oil;
        if (state.ctrl_steer < 0.0F) {
            state.oil_spin_dir = -1.0F;
        } else if (state.ctrl_steer > 0.0F) {
            state.oil_spin_dir = 1.0F;
        } else {
            const auto trunc = static_cast<std::int64_t>(state.forward_x * 65536.0);
            state.oil_spin_dir = (trunc & 1) != 0 ? -1.0F : 1.0F;
        }
    }
    state.spin_active = true;
}

} // namespace mcr::simulation
