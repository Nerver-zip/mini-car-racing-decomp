#include "numeric.hpp"

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/simulation/fun_vehicle_collision_pass.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/vehicle_attributes.hpp"
#include "mcr/simulation/vehicle_collision_extents.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>

namespace mcr::simulation {

using physics::store_x87_float;
using physics::wrap_add_i32;
using physics::wrap_sub_i32;

namespace {

constexpr double kPi = std::numbers::pi;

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

OriginalVehicleParameters OriginalVehicleParameters::from_model_index(
    std::size_t model_index,
    int engine_upgrade_level,
    int tire_upgrade_level,
    int armor_upgrade_level,
    std::uint32_t course_theme) noexcept {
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
    // Theme selection at 0x40d480..d4d3 precedes upgrades. The initial
    // division of +0x860 by four is overwritten at 0x40d6a8 with the
    // upgraded +0x868 float. Only the final lateral limit is observable.
    if (course_theme == 5U) {
        p.mass_scale = 0.2F;
        p.top_speed /= 2.0;
        p.k_drag /= 3.0;
        p.k_roll /= 4.0;
    }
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

} // namespace mcr::simulation
