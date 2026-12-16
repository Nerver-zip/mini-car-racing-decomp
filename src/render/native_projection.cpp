#include "mcr/render/native_projection.hpp"
#include "mcr/formats/asphalt_duell_angle.hpp"
#include "mcr/render/vehicle_mesh.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <string_view>
#include <limits>
#include <utility>

namespace mcr::render {
namespace {

[[nodiscard]] std::int32_t wrap_add(std::int32_t a,
                                    std::int32_t b) noexcept {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(a) +
                                       static_cast<std::uint32_t>(b));
}

[[nodiscard]] std::int32_t wrap_sub(std::int32_t a,
                                    std::int32_t b) noexcept {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(a) -
                                       static_cast<std::uint32_t>(b));
}

[[nodiscard]] std::int32_t wrap_mul(std::int32_t a,
                                    std::int32_t b) noexcept {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(a) *
                                       static_cast<std::uint32_t>(b));
}

[[nodiscard]] std::int32_t arithmetic_shift_16(std::int32_t value) noexcept {
    auto quotient = value / 65'536;
    if (value % 65'536 < 0) --quotient;
    return quotient;
}

[[nodiscard]] std::int32_t arithmetic_shift_7(std::int32_t value) noexcept {
    auto quotient = value / 128;
    if (value % 128 < 0) --quotient;
    return quotient;
}

[[nodiscard]] std::int32_t rounded_low_16(std::int32_t value) noexcept {
    const auto bits = static_cast<std::uint32_t>(value) & 0xffff0000U;
    return std::bit_cast<std::int32_t>(bits);
}

[[nodiscard]] std::int16_t low_signed_word(std::int32_t value) noexcept {
    return std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(value));
}

[[nodiscard]] std::int32_t truncate_half(std::int32_t value) noexcept {
    // The native path uses CDQ; SUB EAX, EDX; SAR EAX, 1, which rounds
    // negative odd values toward zero rather than toward negative infinity.
    return value / 2;
}

[[nodiscard]] std::int32_t transform_row(
    const std::array<std::int32_t, 12>& matrix, std::size_t row,
    const formats::AsphaltDuellMeshVertex& vertex) noexcept {
    const auto base = row * 4U;
    auto result = wrap_mul(matrix[base], vertex.x);
    result = wrap_add(result, wrap_mul(matrix[base + 1U], vertex.y));
    result = wrap_add(result, wrap_mul(matrix[base + 2U], vertex.z));
    const auto translation = std::bit_cast<std::int32_t>(
        static_cast<std::uint32_t>(matrix[base + 3U]) << 8U);
    return wrap_add(result, translation);
}

[[nodiscard]] NativePickerProjectionResult normalize_projected_points(
    const std::vector<std::array<std::int32_t, 3>>& transformed,
    std::int32_t projection_mode,
    const std::array<std::int32_t, 3>* reference_anchor = nullptr) {
    if (transformed.empty()) return NativePickerProjectionError::no_vertices;

    auto minimum_x = std::numeric_limits<std::int32_t>::max();
    auto maximum_y = std::numeric_limits<std::int32_t>::min();
    for (const auto& point : transformed) {
        minimum_x = std::min(minimum_x, point[0]);
        maximum_y = std::max(maximum_y, point[1]);
    }

    auto x_origin_16_16 = rounded_low_16(minimum_x);
    auto y_maximum_16_16 = rounded_low_16(maximum_y);
    if ((static_cast<std::uint32_t>(maximum_y) & 0xffffU) != 0U) {
        y_maximum_16_16 = wrap_add(y_maximum_16_16, 0x1'0000);
    }
    auto x_origin = arithmetic_shift_16(x_origin_16_16);
    if (projection_mode != 0 &&
        (static_cast<std::uint32_t>(x_origin) & 1U) != 0U) {
        x_origin = wrap_sub(x_origin, 1);
        x_origin_16_16 = wrap_sub(x_origin_16_16, 0x1'0000);
    }
    auto y_origin = wrap_sub(0, arithmetic_shift_16(y_maximum_16_16));
    if (projection_mode == 2 &&
        (static_cast<std::uint32_t>(y_origin) & 1U) != 0U) {
        y_origin = wrap_sub(y_origin, 1);
        y_maximum_16_16 = wrap_add(y_maximum_16_16, 0x1'0000);
    }

    NativePickerProjection projection;
    projection.vertices.reserve(transformed.size());
    auto maximum_relative_x = std::numeric_limits<std::int32_t>::min();
    auto maximum_relative_y = std::numeric_limits<std::int32_t>::min();
    for (const auto& point : transformed) {
        const auto relative_x = wrap_sub(point[0], x_origin_16_16);
        const auto relative_y = wrap_sub(y_maximum_16_16, point[1]);
        maximum_relative_x = std::max(maximum_relative_x, relative_x);
        maximum_relative_y = std::max(maximum_relative_y, relative_y);
        projection.vertices.push_back({
            relative_x, point[2], low_signed_word(arithmetic_shift_16(relative_y))});
    }

    auto width = arithmetic_shift_16(maximum_relative_x);
    auto height = arithmetic_shift_16(maximum_relative_y);
    if ((static_cast<std::uint32_t>(width) & 1U) != 0U) {
        width = wrap_add(width, 1);
    }
    if ((static_cast<std::uint32_t>(height) & 1U) != 0U) {
        height = wrap_add(height, 1);
    }
    projection.bounds = {x_origin, y_origin, width, height};
    if (reference_anchor != nullptr) {
        projection.reference_anchor = {
            wrap_sub((*reference_anchor)[0], x_origin_16_16),
            low_signed_word(arithmetic_shift_16(
                wrap_sub(y_maximum_16_16, (*reference_anchor)[1]))),
            true,
        };
    }
    return projection;
}

[[nodiscard]] std::array<float, 16U> multiply_row_major_4x4(
    std::span<const float, 16U> left,
    std::span<const float, 16U> right) noexcept {
    std::array<float, 16U> result{};
    for (std::size_t row = 0U; row < 4U; ++row) {
        for (std::size_t column = 0U; column < 4U; ++column) {
            double value = 0.0;
            for (std::size_t inner = 0U; inner < 4U; ++inner) {
                value += static_cast<double>(left[row * 4U + inner]) *
                         right[inner * 4U + column];
            }
            result[row * 4U + column] = static_cast<float>(value);
        }
    }
    return result;
}

[[nodiscard]] std::array<float, 16U> build_vehicle_pose_matrix(
    double heading_radians,
    double pitch_radians,
    double roll_radians) noexcept {
    // Rotate about the prepared-space origin (0, 0, 0): Rz(yaw) * Rx(pitch) * Ry(roll).
    const double cosine = std::cos(heading_radians);
    const double sine = std::sin(heading_radians);
    if (pitch_radians == 0.0 && roll_radians == 0.0) {
        return {
            static_cast<float>(cosine), static_cast<float>(-sine), 0.0F, 0.0F,
            static_cast<float>(sine), static_cast<float>(cosine), 0.0F, 0.0F,
            0.0F, 0.0F, 1.0F, 0.0F,
            0.0F, 0.0F, 0.0F, 1.0F,
        };
    }
    const double cp = std::cos(pitch_radians);
    const double sp = std::sin(pitch_radians);
    const double cr = std::cos(roll_radians);
    const double sr = std::sin(roll_radians);
    return {
        static_cast<float>(cosine * cr - sine * sp * sr),
        static_cast<float>(-sine * cp),
        static_cast<float>(cosine * sr + sine * sp * cr),
        0.0F,
        static_cast<float>(sine * cr + cosine * sp * sr),
        static_cast<float>(cosine * cp),
        static_cast<float>(sine * sr - cosine * sp * cr),
        0.0F,
        static_cast<float>(-cp * sr),
        static_cast<float>(sp),
        static_cast<float>(cp * cr),
        0.0F,
        0.0F, 0.0F, 0.0F, 1.0F,
    };
}

[[nodiscard]] std::variant<formats::AsphaltDuellMeshVertex, NativePickerProjectionError>
extract_ring_local_wheel_vertex(const NativeWheelAssembly& wheels,
                                std::size_t index) noexcept {
    const auto& source = wheels.vertices[index];
    const auto group_id = source.wheel_id;
    if (group_id < 1U || group_id > 4U || group_id != index / 16U + 1U) {
        return NativePickerProjectionError::invalid_wheel_geometry;
    }
    const auto& wheel = wheels.wheels[group_id - 1U];
    const auto side_sign = (group_id & 1U) != 0U ? -1.0 : 1.0;
    const std::array<double, 3U> local{
        (source.position[0] - wheel.center[0]) * side_sign,
        source.position[1] - wheel.center[1],
        source.position[2] - wheel.center[2],
    };
    std::array<std::int32_t, 3U> integer_local{};
    for (std::size_t axis = 0U; axis < local.size(); ++axis) {
        if (!std::isfinite(local[axis]) ||
            local[axis] <
                static_cast<double>(std::numeric_limits<std::int32_t>::min()) ||
            local[axis] >
                static_cast<double>(std::numeric_limits<std::int32_t>::max()) ||
            std::trunc(local[axis]) != local[axis]) {
            return NativePickerProjectionError::unsupported_wheel_pose;
        }
        integer_local[axis] = static_cast<std::int32_t>(local[axis]);
    }
    return formats::AsphaltDuellMeshVertex{
        integer_local[0U], integer_local[1U], integer_local[2U]};
}

[[nodiscard]] float adjusted_race_vertical_offset(
    const formats::AsphaltDuellMeshPayloadView& payload,
    std::int32_t body_z_translation) noexcept {
    // FUN_004176d0 at 0x417810..0x417820: +0x2bc = header[4] - z_center * (1/256).
    return static_cast<float>(
        static_cast<long double>(std::bit_cast<float>(payload.header_words[4U])) -
        static_cast<long double>(wrap_sub(0, body_z_translation)) *
            static_cast<long double>(1.0F / 256.0F));
}

[[nodiscard]] std::array<float, 16U> identity_matrix() noexcept {
    return {1.0F, 0.0F, 0.0F, 0.0F,
            0.0F, 1.0F, 0.0F, 0.0F,
            0.0F, 0.0F, 1.0F, 0.0F,
            0.0F, 0.0F, 0.0F, 1.0F};
}

[[nodiscard]] std::array<float, 16U> rotation_x(float radians) noexcept {
    const auto cosine = std::cos(radians);
    const auto sine = std::sin(radians);
    return {1.0F, 0.0F, 0.0F, 0.0F,
            0.0F, cosine, -sine, 0.0F,
            0.0F, sine, cosine, 0.0F,
            0.0F, 0.0F, 0.0F, 1.0F};
}

[[nodiscard]] std::array<float, 16U> rotation_z(float radians) noexcept {
    const auto cosine = std::cos(radians);
    const auto sine = std::sin(radians);
    return {cosine, -sine, 0.0F, 0.0F,
            sine, cosine, 0.0F, 0.0F,
            0.0F, 0.0F, 1.0F, 0.0F,
            0.0F, 0.0F, 0.0F, 1.0F};
}

[[nodiscard]] std::array<float, 16U> translation_z(float value) noexcept {
    auto result = identity_matrix();
    result[11U] = value;
    return result;
}

[[nodiscard]] std::array<float, 16U> scale_x(float value) noexcept {
    return {value, 0.0F, 0.0F, 0.0F,
            0.0F, 1.0F, 0.0F, 0.0F,
            0.0F, 0.0F, 1.0F, 0.0F,
            0.0F, 0.0F, 0.0F, 1.0F};
}

[[nodiscard]] std::array<std::int32_t, 12> wheel_group_coefficients_8_8(
    std::span<const float, 16U> main_matrix, std::uint16_t group_id,
    float track_width, float front_y_offset, float rear_y_offset,
    float vertical_offset, float spin_pivot_z, double steering_radians,
    double wheel_spin_radians) noexcept {
    const bool odd_group = (group_id & 1U) != 0U;
    const auto side = odd_group ? -0.5F : 0.5F;
    const std::array<float, 16U> group_matrix{{
        odd_group ? -1.0F : 1.0F, 0.0F, 0.0F, track_width * side,
        0.0F, 1.0F, 0.0F, group_id < 3U ? front_y_offset : rear_y_offset,
        0.0F, 0.0F, 1.0F, vertical_offset,
        0.0F, 0.0F, 0.0F, 1.0F,
    }};
    // FUN_00416470 (0x4164a1..0x416581) composes Tz(-pivot), Rx(-spin),
    // Tz(+pivot), the odd-group mirror and, for groups 1/2, Rz(steering) into
    // the group matrix before the 8.8 conversion (0x4255d0). The ring vertices
    // themselves are never posed.
    std::array<float, 16U> wheel_pose = group_matrix;
    if (steering_radians != 0.0 || wheel_spin_radians != 0.0) {
        wheel_pose = translation_z(-spin_pivot_z);
        wheel_pose = multiply_row_major_4x4(
            rotation_x(static_cast<float>(-wheel_spin_radians)), wheel_pose);
        wheel_pose = multiply_row_major_4x4(
            translation_z(spin_pivot_z), wheel_pose);
        if (odd_group) {
            wheel_pose = multiply_row_major_4x4(scale_x(-1.0F), wheel_pose);
        }
        if (group_id < 3U) {
            wheel_pose = multiply_row_major_4x4(
                rotation_z(static_cast<float>(steering_radians)), wheel_pose);
        }
        wheel_pose[3] += group_matrix[3];
        wheel_pose[7] += group_matrix[7];
        wheel_pose[11] += group_matrix[11];
    }

    std::array<float, 16U> composed{};
    for (std::size_t row = 0U; row < 4U; ++row) {
        for (std::size_t column = 0U; column < 4U; ++column) {
            double value = 0.0;
            for (std::size_t inner = 0U; inner < 4U; ++inner) {
                value += static_cast<double>(main_matrix[row * 4U + inner]) *
                         wheel_pose[inner * 4U + column];
            }
            composed[row * 4U + column] = static_cast<float>(value);
        }
    }
    return native_projection_matrix_coefficients_8_8(
        std::span<const float, 12U>{composed.data(), 12U});
}

[[nodiscard]] std::array<std::int32_t, 12U> face_group_orientation_8_8(
    std::span<const float, 16U> base_orientation,
    std::int8_t group_marker,
    double steering_radians,
    double wheel_spin_radians) noexcept {
    std::array<float, 16U> group = identity_matrix();
    if (group_marker > 0) {
        // FUN_00416470 applies Tz(-pivot), Rx(-spin), Tz(+pivot),
        // optional X reflection for odd groups, then steering for groups 1/2.
        // +0x2c4/+0x2c8 were both captured as 0.31f in one pinned A1 sample;
        // those fields are pivots, not rotation angles. Their live values are
        // not yet sampled, so this remains a captured-pose approximation.
        constexpr float a1_wheel_spin_pivot_z = 0.31F;
        group = multiply_row_major_4x4(
            translation_z(-a1_wheel_spin_pivot_z), group);
        group = multiply_row_major_4x4(
            rotation_x(static_cast<float>(-wheel_spin_radians)), group);
        group = multiply_row_major_4x4(
            translation_z(a1_wheel_spin_pivot_z), group);
        if ((group_marker & 1) != 0) {
            group = multiply_row_major_4x4(scale_x(-1.0F), group);
        }
        if (group_marker < 3) {
            group = multiply_row_major_4x4(
                rotation_z(static_cast<float>(steering_radians)), group);
        }
    }

    std::array<float, 16U> base{};
    std::copy(base_orientation.begin(), base_orientation.end(), base.begin());
    const auto composed = multiply_row_major_4x4(base, group);
    return native_projection_matrix_coefficients_8_8(
        std::span<const float, 12U>{composed.data(), 12U});
}

[[nodiscard]] std::array<std::int8_t, 3U> native_face_normal_bytes(
    const std::array<double, 3U>& first,
    const std::array<double, 3U>& second,
    const std::array<double, 3U>& third) noexcept {
    const auto ab_x = static_cast<float>(second[0U] - first[0U]);
    const auto ab_y = static_cast<float>(second[1U] - first[1U]);
    const auto ab_z = static_cast<float>(second[2U] - first[2U]);
    const auto ac_x = static_cast<float>(third[0U] - first[0U]);
    const auto ac_y = static_cast<float>(third[1U] - first[1U]);
    const auto ac_z = static_cast<float>(third[2U] - first[2U]);
    const std::array<float, 3U> cross{
        ab_y * ac_z - ab_z * ac_y,
        ab_z * ac_x - ab_x * ac_z,
        ab_x * ac_y - ab_y * ac_x,
    };
    // FUN_004155b0 stores the cross product as binary32 and keeps the length
    // on the x87 stack (53-bit precision).
    const auto length = std::sqrt(
        static_cast<double>(cross[0U]) * cross[0U] +
        static_cast<double>(cross[1U]) * cross[1U] +
        static_cast<double>(cross[2U]) * cross[2U]);
    std::array<std::int8_t, 3U> result{};
    // A zero length gives __ftol the integer indefinite, whose low dword is 0.
    if (!std::isfinite(length) || length == 0.0) return result;

    for (std::size_t axis = 0U; axis < cross.size(); ++axis) {
        // 0x41567a..0x4156a5: multiply by 128.0 (VA 0x45c610), add 0.5, __ftol
        // (VA 0x451f30, truncation) and clamp to [-127, 127].
        const auto scaled = static_cast<std::int32_t>(
            static_cast<double>(cross[axis]) / length * 128.0 + 0.5);
        result[axis] = static_cast<std::int8_t>(std::clamp(scaled, -127, 127));
    }
    return result;
}

[[nodiscard]] bool native_face_passes_orientation_gate(
    const std::array<std::int8_t, 3U>& normal,
    const std::array<std::int32_t, 12U>& matrix,
    std::uint8_t face_flags) noexcept {
    // FUN_00413e40 multiplies the signed-byte normal by the quantized third
    // matrix row, adds with x86 32-bit wrap, then uses SAR 7 before testing
    // the high-nibble backface exception.
    auto facing = wrap_mul(normal[0U], matrix[8U]);
    facing = wrap_add(facing, wrap_mul(normal[1U], matrix[9U]));
    facing = wrap_add(facing, wrap_mul(normal[2U], matrix[10U]));
    facing = arithmetic_shift_7(facing);
    if (facing < 0 && (face_flags & 0xf0U) != 0U) {
        facing = wrap_sub(0, facing);
    }
    return facing >= 0;
}

// Per-face visibility and light levels, body faces then wheel faces.
[[nodiscard]] bool prepare_native_faces(
    NativePickerProjection& projection,
    const formats::AsphaltDuellMeshPayloadView& payload,
    std::span<const formats::AsphaltDuellMeshVertex> body_vertices,
    const NativeWheelAssembly& zero_angle_wheels,
    const NativeWheelAssembly* face_normal_wheels,
    std::span<const float, 16U> face_orientation_matrix,
    double steering_radians, double wheel_spin_radians,
    std::optional<std::array<std::int32_t, 3U>> light) {
    projection.native_face_visibility.reserve(
        payload.face_count + zero_angle_wheels.faces.size());
    for (std::size_t face_index = 0U; face_index < payload.face_count;
         ++face_index) {
        const auto face = payload.face(face_index);
        if (!face || (face->corner_count != 3U && face->corner_count != 4U)) {
            return false;
        }
        std::array<std::array<double, 3U>, 3U> points{};
        for (std::size_t corner = 0U; corner < points.size(); ++corner) {
            const auto vertex_index = face->vertex_indices[corner];
            if (vertex_index < 0 ||
                static_cast<std::size_t>(vertex_index) >=
                    body_vertices.size()) {
                return false;
            }
            const auto& vertex = body_vertices[
                static_cast<std::size_t>(vertex_index)];
            points[corner] = {static_cast<double>(vertex.x),
                              static_cast<double>(vertex.y),
                              static_cast<double>(vertex.z)};
        }
        const auto normal = native_face_normal_bytes(
            points[0U], points[1U], points[2U]);
        const auto flags = payload.component_group_id(face_index).value_or(0U);
        // FUN_00417ae0 initializes the internal source-face marker at +0x31
        // to zero. The DAT record's raw byte +31 is not copied into that
        // runtime field; FUN_00415ec0 assigns markers 1-4 to generated wheel
        // faces. Treating source_byte_31 as a marker rotates ordinary body
        // faces with wheel spin and culls most of the body in driven poses.
        constexpr std::int8_t source_face_group_marker = 0;
        const auto face_matrix = face_group_orientation_8_8(
            face_orientation_matrix, source_face_group_marker,
            steering_radians, wheel_spin_radians);
        projection.native_face_visibility.push_back(
            static_cast<std::uint8_t>(native_face_passes_orientation_gate(
                normal, face_matrix, flags)));
        if (light) projection.native_face_light_levels.push_back(
            native_face_light_level(normal, face_matrix, *light,
                                    (flags & 0xf0U) != 0U));
    }
    const auto& normal_wheels = face_normal_wheels == nullptr
        ? zero_angle_wheels : *face_normal_wheels;
    for (const auto& face : zero_angle_wheels.faces) {
        if (face.wheel_id < 1U || face.wheel_id > 4U ||
            (face.corner_count != 3U && face.corner_count != 4U)) {
            return false;
        }
        const auto& wheel = normal_wheels.wheels[face.wheel_id - 1U];
        const auto side_sign = (face.wheel_id & 1U) != 0U ? -1.0 : 1.0;
        std::array<std::array<double, 3U>, 3U> points{};
        for (std::size_t corner = 0U; corner < points.size(); ++corner) {
            const auto vertex_index = face.vertex_indices[corner];
            if (vertex_index >= normal_wheels.vertices.size()) {
                return false;
            }
            const auto& vertex = normal_wheels.vertices[vertex_index];
            if (vertex.wheel_id != face.wheel_id) {
                return false;
            }
            points[corner] = {
                (vertex.position[0U] - wheel.center[0U]) * side_sign,
                vertex.position[1U] - wheel.center[1U],
                vertex.position[2U] - wheel.center[2U],
            };
        }
        const auto normal = native_face_normal_bytes(
            points[0U], points[1U], points[2U]);
        const auto face_matrix = face_group_orientation_8_8(
            face_orientation_matrix,
            static_cast<std::int8_t>(face.wheel_id),
            steering_radians, wheel_spin_radians);
        projection.native_face_visibility.push_back(
            static_cast<std::uint8_t>(native_face_passes_orientation_gate(
                normal, face_matrix, 0U)));
        if (light) projection.native_face_light_levels.push_back(
            native_face_light_level(normal, face_matrix, *light));
    }
    return true;
}

} // namespace

std::uint8_t native_face_light_level(
    std::array<std::int8_t, 3U> normal,
    const std::array<std::int32_t, 12U>& matrix,
    std::array<std::int32_t, 3U> light,
    bool reverse_facing) noexcept {
    std::array<std::int32_t, 3U> transformed{};
    for (std::size_t row = 0; row < 3U; ++row) {
        auto dot = wrap_mul(normal[0], matrix[row * 4U]);
        dot = wrap_add(dot, wrap_mul(normal[1], matrix[row * 4U + 1U]));
        dot = wrap_add(dot, wrap_mul(normal[2], matrix[row * 4U + 2U]));
        transformed[row] = arithmetic_shift_7(dot);
    }
    if (reverse_facing && transformed[2] < 0)
        transformed[2] = wrap_sub(0, transformed[2]);
    auto dot = wrap_mul(transformed[0], light[0]);
    dot = wrap_add(dot, wrap_mul(transformed[1], light[1]));
    dot = wrap_add(dot, wrap_mul(transformed[2], light[2]));
    return static_cast<std::uint8_t>(
        std::clamp(arithmetic_shift_16(dot), 0, 26) + 5);
}

std::int32_t native_projection_coefficient_to_8_8(float coefficient) noexcept {
    const auto scaled = std::trunc(
        static_cast<double>(coefficient) * 256.0 + 0.5);
    constexpr double qword_limit = 0x1p63;
    if (!std::isfinite(scaled) || scaled < -qword_limit ||
        scaled >= qword_limit) {
        // FISTP stores the x87 integer-indefinite qword on overflow; the
        // original caller keeps its low dword, which is zero.
        return 0;
    }
    const auto qword = static_cast<std::int64_t>(scaled);
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(qword));
}

std::array<std::int32_t, 12U> native_projection_matrix_coefficients_8_8(
    std::span<const float, 12U> row_major_coefficients) noexcept {
    std::array<std::int32_t, 12U> result{};
    for (std::size_t index = 0U; index < result.size(); ++index) {
        result[index] = native_projection_coefficient_to_8_8(
            row_major_coefficients[index]);
    }
    return result;
}

NativeRaceBodyPreparationResult prepare_native_race_body_source_vertices(
    const formats::AsphaltDuellMeshPayloadView& payload,
    std::int32_t z_alignment_reference,
    bool three_way_y_center_correction) {
    if (payload.mode != 1U || payload.header_word_count < 4U) {
        return NativeRaceBodyPreparationError::unsupported_payload_mode;
    }
    if (payload.vertex_count == 0U) {
        return NativeRaceBodyPreparationError::no_vertices;
    }

    const auto first_vertex = payload.vertex(0U);
    if (!first_vertex) {
        return NativeRaceBodyPreparationError::invalid_vertex_table;
    }

    auto minimum_z = first_vertex->z;
    std::vector<formats::AsphaltDuellMeshVertex> vertices;
    vertices.reserve(payload.vertex_count);
    vertices.push_back(*first_vertex);
    for (std::size_t index = 1U; index < payload.vertex_count; ++index) {
        const auto vertex = payload.vertex(index);
        if (!vertex) {
            return NativeRaceBodyPreparationError::invalid_vertex_table;
        }
        minimum_z = std::min(minimum_z, vertex->z);
        vertices.push_back(*vertex);
    }

    // The mode-1 loader stores header words 2 and 3 at renderer +0x2b4 and
    // +0x2b8. FUN_004176d0 scales each by 256, adds one half, then truncates.
    const auto first_offset = native_projection_coefficient_to_8_8(
        std::bit_cast<float>(payload.header_words[2U]));
    const auto second_offset = native_projection_coefficient_to_8_8(
        std::bit_cast<float>(payload.header_words[3U]));
    auto y_center = wrap_add(first_offset, second_offset) / 2;
    if (three_way_y_center_correction) {
        y_center = wrap_sub(
            y_center, wrap_sub(first_offset, second_offset) / 3);
    }

    {
        // FUN_004176d0 (VA 0x4176d0) takes the minimum Z over every vertex
        // record (+0x48 count), body and generated wheel rings together, but
        // subtracts the result only from the body vertices (+0x298 count). The
        // wheel-ring records are ring-local (bottom at 0, matching original
        // B1 captures for models 2/3/5/7), so they cap the minimum at 0.
        minimum_z = std::min<std::int32_t>(minimum_z, 0);
    }
    const auto z_center = wrap_sub(minimum_z, z_alignment_reference);
    const formats::AsphaltDuellMeshVertex translation{
        0,
        wrap_sub(0, y_center),
        wrap_sub(0, z_center),
    };
    for (auto& vertex : vertices) {
        vertex.x = wrap_add(vertex.x, translation.x);
        vertex.y = wrap_add(vertex.y, translation.y);
        vertex.z = wrap_add(vertex.z, translation.z);
    }

    return NativeRaceBodyPreparedVertices{std::move(vertices), translation};
}

NativePickerProjectionResult project_native_picker_geometry(
    std::span<const formats::AsphaltDuellMeshVertex> source_vertices,
    const std::array<std::int32_t, 12>& row_major_8_8,
    std::int32_t projection_mode) {
    if (source_vertices.empty()) return NativePickerProjectionError::no_vertices;

    std::vector<std::array<std::int32_t, 3>> transformed;
    transformed.reserve(source_vertices.size());
    for (const auto& vertex : source_vertices) {
        const std::array<std::int32_t, 3> point{
            transform_row(row_major_8_8, 0U, vertex),
            transform_row(row_major_8_8, 1U, vertex),
            transform_row(row_major_8_8, 2U, vertex),
        };
        transformed.push_back(point);
    }
    return normalize_projected_points(transformed, projection_mode);
}

NativePickerProjectionResult project_native_race_body_group0(
    std::span<const formats::AsphaltDuellMeshVertex> source_vertices,
    const std::array<std::int32_t, 12>& row_major_8_8) {
    // FUN_00413700 passes projection mode 1 into FUN_00413a60 for the
    // ordinary active-race body path. The row arithmetic is shared with the
    // reconstructed picker mode; only mode-dependent origin parity differs.
    return project_native_picker_geometry(source_vertices, row_major_8_8, 1);
}

namespace {

// FUN_00413a60 with per-group matrices. Projection mode 1 is the race (with a
// reference anchor), mode 2 the vehicle picker (without one).
[[nodiscard]] NativePickerProjectionResult project_native_vehicle(
    std::int32_t projection_mode,
    const formats::AsphaltDuellMeshPayloadView& payload,
    const NativeWheelAssembly& zero_angle_wheels,
    std::span<const float, 16U> row_major_main_matrix,
    std::int32_t z_alignment_reference,
    std::span<const float> native_face_orientation_matrix,
    double steering_radians,
    double wheel_spin_radians,
    const NativeWheelAssembly* face_normal_wheels,
    std::optional<std::array<std::int32_t, 3U>> light,
    bool reference_anchor_is_model_origin,
    SampleGrid samples = {}) {
    const bool race = projection_mode == 1;
    if (payload.header_word_count < 10U || payload.header_words[1U] != 1U) {
        return NativePickerProjectionError::invalid_source_geometry;
    }
    if (!std::isfinite(steering_radians) || !std::isfinite(wheel_spin_radians)) {
        return NativePickerProjectionError::unsupported_wheel_pose;
    }
    const auto prepared_result = prepare_native_race_body_source_vertices(
        payload, z_alignment_reference, race);
    const auto* prepared =
        std::get_if<NativeRaceBodyPreparedVertices>(&prepared_result);
    if (prepared == nullptr) {
        if (std::get<NativeRaceBodyPreparationError>(prepared_result) ==
            NativeRaceBodyPreparationError::no_vertices) {
            return NativePickerProjectionError::no_vertices;
        }
        return NativePickerProjectionError::invalid_source_geometry;
    }

    const auto main_coefficients = native_projection_matrix_coefficients_8_8(
        std::span<const float, 12U>{row_major_main_matrix.data(), 12U});
    const auto face_orientation_matrix =
        native_face_orientation_matrix.size() >= 16U
            ? native_face_orientation_matrix.first<16U>()
            : std::span<const float, 16U>{row_major_main_matrix};
    const auto header_track_width =
        std::bit_cast<float>(payload.header_words[5U]);
    const auto header_front_y = std::bit_cast<float>(payload.header_words[2U]);
    const auto header_rear_y = std::bit_cast<float>(payload.header_words[3U]);
    // FUN_004176d0 also rewrites the wheel vertical offset (renderer +0x2bc)
    // by the Z translation it applied to the body: live captures read
    // header -0.88 -> +0x2bc -0.2081 for model 6 (translation z 172), and the
    // unchanged round header value for models whose Z translation is 0.
    const auto header_vertical_offset =
        adjusted_race_vertical_offset(payload, prepared->translation.z);
    const auto loader_y_delta =
        static_cast<float>(prepared->translation.y) * (1.0F / 256.0F);
    const auto adjusted_front_y = header_front_y + loader_y_delta;
    const auto adjusted_rear_y = header_rear_y + loader_y_delta;

    std::array<std::array<std::int32_t, 12U>, 5U> group_coefficients{};
    group_coefficients[0U] = main_coefficients;
    for (std::uint16_t group_id = 1U; group_id <= 4U; ++group_id) {
        group_coefficients[group_id] = wheel_group_coefficients_8_8(
            row_major_main_matrix, group_id, header_track_width,
            adjusted_front_y, adjusted_rear_y, header_vertical_offset,
            std::bit_cast<float>(payload.header_words[group_id < 3U ? 6U : 7U]),
            steering_radians, wheel_spin_radians);
    }

    std::vector<std::array<std::int32_t, 3U>> transformed;
    transformed.reserve(prepared->vertices.size() +
                        zero_angle_wheels.vertices.size());
    for (const auto& vertex : prepared->vertices) {
        transformed.push_back({
            transform_row(group_coefficients[0U], 0U, vertex),
            transform_row(group_coefficients[0U], 1U, vertex),
            transform_row(group_coefficients[0U], 2U, vertex),
        });
    }

    std::array<std::size_t, 5U> group_counts{};
    for (std::size_t index = 0U; index < zero_angle_wheels.vertices.size();
         ++index) {
        const auto local_vertex =
            extract_ring_local_wheel_vertex(zero_angle_wheels, index);
        if (const auto* error =
                std::get_if<NativePickerProjectionError>(&local_vertex)) {
            return *error;
        }
        const auto vertex =
            std::get<formats::AsphaltDuellMeshVertex>(local_vertex);
        const auto group_id = zero_angle_wheels.vertices[index].wheel_id;
        ++group_counts[group_id];
        transformed.push_back({
            transform_row(group_coefficients[group_id], 0U, vertex),
            transform_row(group_coefficients[group_id], 1U, vertex),
            transform_row(group_coefficients[group_id], 2U, vertex),
        });
    }
    for (std::size_t group_id = 1U; group_id <= 4U; ++group_id) {
        if (group_counts[group_id] != 16U) {
            return NativePickerProjectionError::invalid_wheel_geometry;
        }
    }

    // The wheel header's vertical offset places the bottom of each generated
    // tire ring. Add its DAT radius to reach the axle center, then average the
    // four transformed centers. This anchor follows the physical vehicle
    // reference through the same 8.8 matrix and stays separate from bounds.
    std::array<std::int32_t, 3U> reference_anchor{};
    for (std::size_t row = 0U; race && row < reference_anchor.size(); ++row) {
        if (reference_anchor_is_model_origin) {
            reference_anchor[row] = transform_row(
                group_coefficients[0U], row,
                formats::AsphaltDuellMeshVertex{0, 0, 0});
            continue;
        }
        std::int64_t sum = 0;
        for (std::uint16_t group_id = 1U; group_id <= 4U; ++group_id) {
            const auto radius_header = group_id <= 2U
                ? payload.header_words[6U] : payload.header_words[7U];
            const auto radius_source = std::trunc(
                static_cast<double>(std::bit_cast<float>(radius_header)) *
                    256.0 +
                0.5);
            if (!std::isfinite(radius_source) ||
                radius_source < std::numeric_limits<std::int32_t>::min() ||
                radius_source > std::numeric_limits<std::int32_t>::max()) {
                return NativePickerProjectionError::invalid_wheel_geometry;
            }
            const formats::AsphaltDuellMeshVertex wheel_center{
                0, 0, static_cast<std::int32_t>(radius_source)};
            sum += transform_row(group_coefficients[group_id], row,
                                 wheel_center);
        }
        reference_anchor[row] = static_cast<std::int32_t>(sum / 4);
    }

    // FUN_00413700 passes the renderer level as the alignment mode.
    auto projection_result = normalize_projected_points(
        transformed, race ? samples.level() : projection_mode,
        race ? &reference_anchor : nullptr);
    auto* projection = std::get_if<NativePickerProjection>(&projection_result);
    if (projection == nullptr) return projection_result;

    if (!prepare_native_faces(*projection, payload, prepared->vertices,
                              zero_angle_wheels, face_normal_wheels,
                              face_orientation_matrix, steering_radians,
                              wheel_spin_radians, light)) {
        return NativePickerProjectionError::invalid_source_geometry;
    }
    projection->samples = samples;
    return projection_result;
}

} // namespace

NativePickerProjectionResult project_native_race_vehicle_zero_angle(
    const formats::AsphaltDuellMeshPayloadView& payload,
    const NativeWheelAssembly& zero_angle_wheels,
    std::span<const float, 16U> row_major_main_matrix,
    std::int32_t z_alignment_reference,
    std::span<const float> native_face_orientation_matrix,
    double steering_radians,
    double wheel_spin_radians,
    const NativeWheelAssembly* face_normal_wheels,
    std::optional<std::array<std::int32_t, 3U>> light,
    bool reference_anchor_is_model_origin,
    SampleGrid samples) {
    return project_native_vehicle(
        1, payload, zero_angle_wheels, row_major_main_matrix,
        z_alignment_reference, native_face_orientation_matrix,
        steering_radians, wheel_spin_radians, face_normal_wheels, light,
        reference_anchor_is_model_origin, samples);
}

NativePickerProjectionResult project_native_picker_vehicle(
    const formats::AsphaltDuellMeshPayloadView& payload,
    const NativeWheelAssembly& zero_angle_wheels,
    std::span<const float, 16U> row_major_transform,
    std::span<const float, 16U> row_major_orientation,
    std::int32_t z_alignment_reference) {
    // FUN_00413450 rotates (58,0,0) by the camera's light angle and keeps the
    // 8.8 result; the picker passes 0.7 radians (0x401c6b).
    constexpr std::array<std::int32_t, 3U> light{58 * 196, 58 * 165, 0};
    return project_native_vehicle(
        2, payload, zero_angle_wheels, row_major_transform,
        z_alignment_reference, row_major_orientation, 0.0, 0.0, nullptr,
        light, false);
}

NativePickerProjectionResult project_native_race_vehicle_pose(
    const formats::AsphaltDuellMeshPayloadView& payload,
    const NativeWheelAssembly& zero_angle_wheels,
    std::span<const float, 16U> row_major_main_matrix,
    std::int32_t z_alignment_reference,
    double heading_radians,
    double steering_radians,
    double wheel_spin_radians,
    std::span<const float> native_face_orientation_matrix,
    std::optional<std::array<std::int32_t, 3U>> light,
    double pitch_radians,
    double roll_radians,
    SampleGrid samples) {
    if (!std::isfinite(heading_radians) ||
        !std::isfinite(steering_radians) ||
        !std::isfinite(wheel_spin_radians) ||
        !std::isfinite(pitch_radians) ||
        !std::isfinite(roll_radians)) {
        return NativePickerProjectionError::unsupported_wheel_pose;
    }
    const auto bounds = payload.vertex_bounds();
    if (!bounds) return NativePickerProjectionError::invalid_source_geometry;
    const auto prepared_result = prepare_native_race_body_source_vertices(
        payload, z_alignment_reference, true);
    const auto* prepared =
        std::get_if<NativeRaceBodyPreparedVertices>(&prepared_result);
    if (prepared == nullptr) {
        return NativePickerProjectionError::invalid_source_geometry;
    }

    // NativeWheelAssembly centers already use the loader's +0.5 then truncate
    // conversion of each DAT offset. Use their shared front/rear midpoint for
    // the yaw pivot instead of an unrounded header-float average.
    // Original-runtime B1 captures (FUN_00413700 return, VA 0x424278; course 15
    // yaw -pi/8, model 2) show all 198 projected body vertices equal the matrix
    // product of the prepared vertices rotated about the prepared-space origin
    // (0,0), with that origin pinned at a fixed screen point. The previous axle
    // pivot only coincided at the A1 reference yaw.
    const auto pose_matrix = build_vehicle_pose_matrix(
        heading_radians, pitch_radians, roll_radians);
    auto posed_main_matrix = multiply_row_major_4x4(
        row_major_main_matrix, pose_matrix);
    // The renderer scales the screen axes before the 8.8 quantization
    // (0x4134cf..0x4134f6). The captured matrix carries the level-1 grid:
    // x doubled, y not. Scaling a float row by a power of two is exact.
    scale_race_sample_rows(std::span<float, 16U>{posed_main_matrix}, samples);
    std::array<float, 16U> posed_face_orientation_matrix{};
    std::span<const float> posed_face_orientation_view;
    if (native_face_orientation_matrix.size() >= 16U) {
        posed_face_orientation_matrix = multiply_row_major_4x4(
            native_face_orientation_matrix.first<16U>(), pose_matrix);
        posed_face_orientation_view = posed_face_orientation_matrix;
    }
    return project_native_race_vehicle_zero_angle(
        payload, zero_angle_wheels, posed_main_matrix, z_alignment_reference,
        posed_face_orientation_view, steering_radians, wheel_spin_radians,
        nullptr, light, true, samples);
}

void scale_race_sample_rows(std::span<float, 16U> row_major,
                            SampleGrid samples) noexcept {
    for (std::size_t row = 0U; row < 2U; ++row)
        for (std::size_t column = 0U; column < 4U; ++column)
            row_major[row * 4U + column] *= samples.row_scale_from_good(row);
}

bool apply_native_main_viewport_mode0(
    NativePickerProjection& projection,
    std::int32_t viewport_width,
    std::int32_t viewport_height,
    std::int32_t offset_x,
    std::int32_t offset_y) noexcept {
    auto& bounds = projection.bounds;
    // 0x4156d4..0x41573a: origin = offset + bounds origin, in pixels. The
    // original adds it to every vertex; native vertices stay relative to
    // the bounds origin, which the rasterizer adds back.
    bounds.x_origin = wrap_add(bounds.x_origin, offset_x);
    bounds.y_origin = wrap_add(bounds.y_origin, offset_y);
    // 0x41571a..0x41576f: signed rejects, in this order.
    if (wrap_add(bounds.y_origin, bounds.height) < 0) return false;
    if (wrap_add(bounds.x_origin, bounds.width) < 0) return false;
    if (bounds.x_origin >= viewport_width) return false;
    return bounds.y_origin < viewport_height;
}

bool apply_native_main_viewport_mode1(
    NativePickerProjection& projection,
    std::int32_t viewport_width,
    std::int32_t viewport_height,
    std::int32_t offset_x,
    std::int32_t offset_y) noexcept {
    auto& bounds = projection.bounds;

    auto top = wrap_add(bounds.y_origin, offset_y);
    if (top < 0) {
        for (auto& vertex : projection.vertices) {
            vertex.y = low_signed_word(wrap_add(
                static_cast<std::int32_t>(vertex.y), top));
        }
        if (projection.reference_anchor.valid) {
            projection.reference_anchor.y = wrap_add(
                projection.reference_anchor.y, top);
        }
        bounds.y_origin = 0;
        bounds.height = wrap_add(bounds.height, top);
    } else {
        bounds.y_origin = top;
    }
    if (wrap_add(bounds.y_origin, bounds.height) > viewport_height) {
        bounds.height = wrap_sub(viewport_height, bounds.y_origin);
    }

    auto left = wrap_add(bounds.x_origin, wrap_mul(offset_x, 2));
    if (left < 0) {
        const auto fixed_shift = std::bit_cast<std::int32_t>(
            static_cast<std::uint32_t>(left) << 16U);
        for (auto& vertex : projection.vertices) {
            vertex.x_16_16 = wrap_add(vertex.x_16_16, fixed_shift);
        }
        if (projection.reference_anchor.valid) {
            projection.reference_anchor.x_16_16 = wrap_add(
                projection.reference_anchor.x_16_16, fixed_shift);
        }
        bounds.x_origin = 0;
        bounds.width = wrap_add(bounds.width, left);
        if ((static_cast<std::uint32_t>(bounds.width) & 1U) != 0U) {
            bounds.width = wrap_add(bounds.width, 1);
        }
    } else {
        bounds.x_origin = truncate_half(left);
    }
    const auto logical_width = truncate_half(bounds.width);
    if (wrap_add(bounds.x_origin, logical_width) > viewport_width) {
        bounds.width = wrap_mul(
            wrap_sub(viewport_width, bounds.x_origin), 2);
    }

    return bounds.height > 0 && bounds.width > 0;
}

bool apply_native_picker_viewport_mode2(
    NativePickerProjection& projection,
    std::int32_t viewport_width,
    std::int32_t viewport_height,
    std::int32_t offset_x,
    std::int32_t offset_y) noexcept {
    auto& bounds = projection.bounds;
    auto top = wrap_add(bounds.y_origin, wrap_mul(offset_y, 2));
    if (truncate_half(top) < 0) {
        for (auto& vertex : projection.vertices) {
            vertex.y = low_signed_word(
                wrap_add(static_cast<std::int32_t>(vertex.y), top));
        }
        bounds.y_origin = 0;
        bounds.height = wrap_add(bounds.height, top);
        if ((static_cast<std::uint32_t>(bounds.height) & 1U) != 0U) {
            bounds.height = wrap_add(bounds.height, 1);
        }
    } else {
        bounds.y_origin = truncate_half(top);
    }
    if (wrap_add(truncate_half(bounds.height), bounds.y_origin) >
        viewport_height) {
        bounds.height = wrap_mul(
            wrap_sub(viewport_height, bounds.y_origin), 2);
    }

    auto left = wrap_add(bounds.x_origin, wrap_mul(offset_x, 2));
    if (truncate_half(left) < 0) {
        const auto fixed_shift = std::bit_cast<std::int32_t>(
            static_cast<std::uint32_t>(left) << 16U);
        for (auto& vertex : projection.vertices) {
            vertex.x_16_16 = wrap_add(vertex.x_16_16, fixed_shift);
        }
        bounds.x_origin = 0;
        bounds.width = wrap_add(bounds.width, left);
        if ((static_cast<std::uint32_t>(bounds.width) & 1U) != 0U) {
            bounds.width = wrap_add(bounds.width, 1);
        }
    } else {
        bounds.x_origin = truncate_half(left);
    }
    if (wrap_add(truncate_half(bounds.width), bounds.x_origin) >
        viewport_width) {
        bounds.width = wrap_mul(
            wrap_sub(viewport_width, bounds.x_origin), 2);
    }

    return bounds.height > 0 && bounds.width > 0;
}

double original_visual_wheel_angle(double value, double half_turn) noexcept {
    return formats::decode_wheel_angle(formats::encode_wheel_angle(value, half_turn));
}

float original_render_angle(double radians) noexcept {
    const auto word = static_cast<std::uint16_t>(static_cast<std::int64_t>(
        radians / 2.0 / static_cast<double>(3.1415925F) *
        static_cast<double>(65535.8984375F)));
    return static_cast<float>(word) * std::bit_cast<float>(0x38c90fdaU);
}

NativeRaceBodyAngles original_race_body_angles(
    double yaw, double pitch, double roll, float drift_lean) noexcept {
    // 0x40bb19..82 subtracts the fixed world yaw at 0x45c508, then
    // stores each angle as a truncated 16-bit turn in the scene record.
    return {original_render_angle(yaw - 1.5707963705062866),
            original_render_angle(pitch), original_render_angle(roll + drift_lean)};
}

NativeRaceShadowPose original_race_shadow_pose(
    double pitch, float ground_pitch, double roll, float ground_roll,
    double position_z, double forward_z, float center_offset,
    double ground_z) noexcept {
    const auto z = static_cast<float>(
        static_cast<double>(static_cast<float>(position_z)) -
        static_cast<double>(static_cast<float>(forward_z)) * center_offset);
    const auto height =
        static_cast<float>(static_cast<double>(z) - ground_z);
    return {
        original_render_angle((static_cast<double>(ground_pitch) + pitch) / 2.0),
        original_render_angle((static_cast<double>(ground_roll) + roll) / 2.0),
        height < 0.0F ? 0.0F : height,
    };
}

std::optional<NativeRaceGroundShadow> project_native_race_ground_shadow(
    const formats::AsphaltDuellMeshPayloadView& payload,
    const NativeWheelAssembly& zero_angle_wheels,
    std::span<const float, 16U> row_major_main_matrix,
    std::int32_t z_alignment_reference,
    double heading_radians,
    double pitch_radians,
    double roll_radians,
    float height_above_ground,
    std::int32_t screen_x,
    std::int32_t screen_y,
    std::int32_t viewport_width,
    std::int32_t viewport_height) {
    if (payload.mode != 1U || payload.header_word_count < 5U ||
        !std::isfinite(heading_radians) || !std::isfinite(pitch_radians) ||
        !std::isfinite(roll_radians) || !std::isfinite(height_above_ground) ||
        viewport_width <= 0 || viewport_height <= 0) {
        return std::nullopt;
    }

    const auto prepared_result = prepare_native_race_body_source_vertices(
        payload, z_alignment_reference, true);
    const auto* prepared =
        std::get_if<NativeRaceBodyPreparedVertices>(&prepared_result);
    if (prepared == nullptr || prepared->vertices.empty()) {
        return std::nullopt;
    }

    const float adjusted_vertical_offset =
        adjusted_race_vertical_offset(payload, prepared->translation.z);

    // FUN_00417830 (0x41784b..0x4178e6): XY bounds across prepared body
    // vertices and all ring-local wheel vertices.
    auto min_x = std::numeric_limits<std::int32_t>::max();
    auto max_x = std::numeric_limits<std::int32_t>::min();
    auto min_y = std::numeric_limits<std::int32_t>::max();
    auto max_y = std::numeric_limits<std::int32_t>::min();
    for (const auto& vertex : prepared->vertices) {
        min_x = std::min(min_x, vertex.x);
        max_x = std::max(max_x, vertex.x);
        min_y = std::min(min_y, vertex.y);
        max_y = std::max(max_y, vertex.y);
    }
    for (std::size_t index = 0U; index < zero_angle_wheels.vertices.size();
         ++index) {
        const auto local_vertex =
            extract_ring_local_wheel_vertex(zero_angle_wheels, index);
        const auto* wheel_vertex =
            std::get_if<formats::AsphaltDuellMeshVertex>(&local_vertex);
        if (wheel_vertex == nullptr) {
            return std::nullopt;
        }
        min_x = std::min(min_x, wheel_vertex->x);
        max_x = std::max(max_x, wheel_vertex->x);
        min_y = std::min(min_y, wheel_vertex->y);
        max_y = std::max(max_y, wheel_vertex->y);
    }

    const auto z_corner =
        native_projection_coefficient_to_8_8(adjusted_vertical_offset);
    const std::array<formats::AsphaltDuellMeshVertex, 4U> corners{{
        {min_x, min_y, z_corner},
        {min_x, max_y, z_corner},
        {max_x, max_y, z_corner},
        {max_x, min_y, z_corner},
    }};

    // FUN_004138d0 (0x4138e9..0x413914): v118 = trunc((-voff * 0.1f - h) * 2560 + 0.5f).
    const auto v118_scaled = std::trunc(
        (-static_cast<long double>(adjusted_vertical_offset) *
             static_cast<long double>(0.1F) -
         static_cast<long double>(height_above_ground)) *
            2560.0L +
        0.5L);
    if (!std::isfinite(v118_scaled) ||
        v118_scaled < -0x1p63L || v118_scaled >= 0x1p63L) {
        return std::nullopt;
    }
    const auto v118 = std::bit_cast<std::int32_t>(
        static_cast<std::uint32_t>(static_cast<std::int64_t>(v118_scaled)));

    auto posed_main_matrix = multiply_row_major_4x4(
        row_major_main_matrix,
        build_vehicle_pose_matrix(
            heading_radians, pitch_radians, roll_radians));
    // FUN_00413a60 with [edi+0x174] == 1 scales row 0 by 0.5f via 0x425200.
    for (std::size_t col = 0U; col < 4U; ++col) {
        posed_main_matrix[col] *= 0.5F;
    }
    const auto q = native_projection_matrix_coefficients_8_8(
        std::span<const float, 12U>{posed_main_matrix.data(), 12U});

    const auto sun_shift = wrap_mul(2560, v118);
    std::vector<std::array<std::int32_t, 3U>> transformed;
    transformed.reserve(corners.size());
    for (const auto& corner : corners) {
        transformed.push_back({
            wrap_add(transform_row(q, 0U, corner), sun_shift),
            wrap_add(transform_row(q, 1U, corner), sun_shift),
            transform_row(q, 2U, corner),
        });
    }

    const auto normalized_result = normalize_projected_points(transformed, 0);
    const auto* normalized =
        std::get_if<NativePickerProjection>(&normalized_result);
    if (normalized == nullptr || normalized->vertices.size() != 4U) {
        return std::nullopt;
    }

    // FUN_004138d0 (0x413933..0x413a03): add screen offset and cull off-screen quads.
    const auto left = wrap_add(normalized->bounds.x_origin, screen_x);
    const auto top = wrap_add(normalized->bounds.y_origin, screen_y);
    const auto right = wrap_add(left, normalized->bounds.width);
    const auto bottom = wrap_add(top, normalized->bounds.height);
    if (bottom <= 0 || right <= 0 ||
        left >= viewport_width || top >= viewport_height) {
        return std::nullopt;
    }

    const auto fixed_left = std::bit_cast<std::int32_t>(
        static_cast<std::uint32_t>(left) << 16U);
    NativeRaceGroundShadow shadow;
    for (std::size_t index = 0U; index < 4U; ++index) {
        shadow.polygon[index] = NativeProjectedVertex{
            wrap_add(normalized->vertices[index].x_16_16, fixed_left),
            low_signed_word(wrap_add(
                static_cast<std::int32_t>(normalized->vertices[index].y), top)),
            0,
            0,
        };
    }
    shadow.bounds = {left, top, right, bottom};
    return shadow;
}

} // namespace mcr::render
