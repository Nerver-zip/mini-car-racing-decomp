#include "mcr/render/orbit_camera.hpp"

#include "mcr/render/native_projection.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

namespace mcr::render {
namespace {

using Vec3 = std::array<double, 3>;
using Mat4 = std::array<float, 16>;

[[nodiscard]] Vec3 subtract(const Vec3& a, const Vec3& b) noexcept {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

[[nodiscard]] Vec3 cross(const Vec3& a, const Vec3& b) noexcept {
    return {a[1] * b[2] - a[2] * b[1],
            a[2] * b[0] - a[0] * b[2],
            a[0] * b[1] - a[1] * b[0]};
}

[[nodiscard]] double dot(const Vec3& a, const Vec3& b) noexcept {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

[[nodiscard]] Vec3 normalized(const Vec3& value) noexcept {
    const auto length = std::sqrt(dot(value, value));
    if (length <= 1.0e-12) {
        return {0.0, 0.0, 1.0};
    }
    return {value[0] / length, value[1] / length, value[2] / length};
}

[[nodiscard]] Mat4 look_at(const Vec3& eye, const Vec3& center) noexcept {
    const Vec3 up{0.0, 0.0, 1.0};
    const auto forward = normalized(subtract(center, eye));
    auto side = cross(forward, up);
    if (dot(side, side) <= 1.0e-12) {
        side = {1.0, 0.0, 0.0};
    }
    side = normalized(side);
    const auto camera_up = normalized(cross(side, forward));

    return {
        static_cast<float>(side[0]), static_cast<float>(camera_up[0]),
        static_cast<float>(-forward[0]), 0.0F,
        static_cast<float>(side[1]), static_cast<float>(camera_up[1]),
        static_cast<float>(-forward[1]), 0.0F,
        static_cast<float>(side[2]), static_cast<float>(camera_up[2]),
        static_cast<float>(-forward[2]), 0.0F,
        static_cast<float>(-dot(side, eye)),
        static_cast<float>(-dot(camera_up, eye)),
        static_cast<float>(dot(forward, eye)), 1.0F,
    };
}

[[nodiscard]] Mat4 perspective(double aspect, double near_plane,
                               double far_plane) noexcept {
    constexpr double fov_radians = 50.0 * 3.14159265358979323846 / 180.0;
    const auto f = 1.0 / std::tan(fov_radians * 0.5);
    const auto safe_aspect = std::max(aspect, 1.0e-6);
    const auto range = far_plane - near_plane;
    return {
        static_cast<float>(f / safe_aspect), 0.0F, 0.0F, 0.0F,
        0.0F, static_cast<float>(f), 0.0F, 0.0F,
        0.0F, 0.0F, static_cast<float>(-(far_plane + near_plane) / range), -1.0F,
        0.0F, 0.0F, static_cast<float>(-(2.0 * far_plane * near_plane) / range), 0.0F,
    };
}

[[nodiscard]] Mat4 identity_matrix() noexcept {
    return {1.0F, 0.0F, 0.0F, 0.0F,
            0.0F, 1.0F, 0.0F, 0.0F,
            0.0F, 0.0F, 1.0F, 0.0F,
            0.0F, 0.0F, 0.0F, 1.0F};
}

[[nodiscard]] Mat4 multiply_native_matrices(const Mat4& left,
                                            const Mat4& right) noexcept {
    Mat4 result{};
    // FUN_00425560 consumes row-major matrices and writes right * left.
    for (std::size_t column = 0; column < 4; ++column) {
        for (std::size_t row = 0; row < 4; ++row) {
            for (std::size_t k = 0; k < 4; ++k) {
                result[column * 4 + row] +=
                    right[column * 4 + k] * left[k * 4 + row];
            }
        }
    }
    return result;
}

void rotate_game_matrix(Mat4& matrix, int axis, float angle) noexcept {
    // FUN_004252c0 stores a row-major rotation and left-multiplies it.
    const auto radians = -static_cast<double>(angle);
    const auto cosine = static_cast<float>(std::cos(radians));
    const auto sine = static_cast<float>(std::sin(radians));
    auto rotation = identity_matrix();
    if (axis == 0) {
        rotation[5] = cosine;
        rotation[9] = -sine;
        rotation[6] = sine;
        rotation[10] = cosine;
    } else if (axis == 1) {
        rotation[0] = cosine;
        rotation[8] = sine;
        rotation[2] = -sine;
        rotation[10] = cosine;
    } else {
        rotation[0] = cosine;
        rotation[4] = -sine;
        rotation[1] = sine;
        rotation[5] = cosine;
    }
    matrix = multiply_native_matrices(matrix, rotation);
}

[[nodiscard]] std::array<double, 3> transform_point(
    const Mat4& matrix, const std::array<double, 3>& point) noexcept {
    return {
        static_cast<double>(matrix[0]) * point[0] +
            static_cast<double>(matrix[4]) * point[1] +
            static_cast<double>(matrix[8]) * point[2],
        static_cast<double>(matrix[1]) * point[0] +
            static_cast<double>(matrix[5]) * point[1] +
            static_cast<double>(matrix[9]) * point[2],
        static_cast<double>(matrix[2]) * point[0] +
            static_cast<double>(matrix[6]) * point[1] +
            static_cast<double>(matrix[10]) * point[2],
    };
}

[[nodiscard]] CameraMatrices native_picker_matrices(
    const std::array<double, 3>& minimum,
    const std::array<double, 3>& maximum,
    const std::array<double, 3>& target,
    double angle_degrees, double zoom,
    int viewport_width, int viewport_height) noexcept {
    const auto width = std::max(viewport_width, 1);
    const auto height = std::max(viewport_height, 1);
    const auto aspect = static_cast<double>(width) / height;
    const auto transform = native_picker_transform_matrix(angle_degrees);

    std::array<double, 3> transformed_minimum{
        std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::infinity()};
    std::array<double, 3> transformed_maximum{
        -std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity()};
    for (int x = 0; x < 2; ++x) {
        for (int y = 0; y < 2; ++y) {
            for (int z = 0; z < 2; ++z) {
                const std::array<double, 3> point{
                    (x == 0 ? minimum[0] : maximum[0]) - target[0],
                    (y == 0 ? minimum[1] : maximum[1]) - target[1],
                    (z == 0 ? minimum[2] : maximum[2]) - target[2]};
                const auto transformed = transform_point(transform, point);
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    transformed_minimum[axis] =
                        std::min(transformed_minimum[axis], transformed[axis]);
                    transformed_maximum[axis] =
                        std::max(transformed_maximum[axis], transformed[axis]);
                }
            }
        }
    }
    std::array<double, 3> transformed_center{};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        transformed_center[axis] =
            (transformed_minimum[axis] + transformed_maximum[axis]) * 0.5;
    }

    Mat4 view = transform;
    view[12] = static_cast<float>(-transformed_center[0]);
    view[13] = static_cast<float>(-transformed_center[1]);
    view[14] = static_cast<float>(-transformed_center[2]);

    const auto half_x = std::max(
        (transformed_maximum[0] - transformed_minimum[0]) * 0.5, 1.0e-4);
    const auto half_y = std::max(
        (transformed_maximum[1] - transformed_minimum[1]) * 0.5, 1.0e-4);
    const auto half_z = std::max(
        (transformed_maximum[2] - transformed_minimum[2]) * 0.5, 1.0e-4);
    const auto half_height =
        std::max(half_y, half_x / std::max(aspect, 1.0e-6)) * 1.08 /
        std::clamp(zoom, 0.1, 10.0);
    const auto half_width = half_height * aspect;
    const auto depth = half_z * 1.08;
    const Mat4 projection{
        static_cast<float>(1.0 / half_width), 0.0F, 0.0F, 0.0F,
        0.0F, static_cast<float>(1.0 / half_height), 0.0F, 0.0F,
        0.0F, 0.0F, static_cast<float>(-1.0 / depth), 0.0F,
        0.0F, 0.0F, 0.0F, 1.0F};
    return {view, projection, static_cast<float>(-depth),
            static_cast<float>(depth)};
}

} // namespace

std::array<float, 16> native_picker_transform_matrix(
    double angle_degrees) noexcept {
    const auto coefficients =
        native_picker_transform_coefficients_8_8(angle_degrees);
    Mat4 native_row_major{};
    for (std::size_t row = 0; row < 3U; ++row) {
        for (std::size_t column = 0; column < 4U; ++column) {
            const auto index = row * 4U + column;
            native_row_major[index] =
                static_cast<float>(coefficients[index]) / (256.0F * 25.0F);
        }
    }
    native_row_major[15] = 1.0F;
    Mat4 opengl_column_major{};
    for (std::size_t row = 0; row < 4; ++row) {
        for (std::size_t column = 0; column < 4; ++column) {
            opengl_column_major[column * 4 + row] =
                native_row_major[row * 4 + column];
        }
    }
    return opengl_column_major;
}

std::array<float, 16> native_picker_orientation_matrix(
    double angle_degrees) noexcept {
    constexpr float radians_per_degree = 0.017453292F;
    const auto wrapped = std::fmod(std::fmod(angle_degrees, 360.0) + 360.0, 360.0);
    auto base = identity_matrix();
    rotate_game_matrix(base, 2, -0.7853981852531433F);
    rotate_game_matrix(base, 0, -1.2217299938201904F);
    auto dynamic = identity_matrix();
    rotate_game_matrix(dynamic, 2,
                       static_cast<float>(wrapped) * radians_per_degree);
    return multiply_native_matrices(dynamic, base);
}

std::array<float, 16> native_picker_projection_matrix(
    double angle_degrees) noexcept {
    constexpr float radians_per_degree = 0.017453292F;
    const auto wrapped_degrees = std::fmod(
        std::fmod(angle_degrees, 360.0) + 360.0, 360.0);
    const auto picker_angle = static_cast<float>(wrapped_degrees) *
                             radians_per_degree;

    constexpr float setup_yaw = -0.7853981852531433F;
    constexpr float setup_pitch = -1.2217299938201904F;
    auto base = identity_matrix();
    rotate_game_matrix(base, 2, setup_yaw);
    rotate_game_matrix(base, 0, setup_pitch);
    auto scale = identity_matrix();
    scale[0] = 50.0F;
    scale[5] = 45.0F;
    scale[10] = 25.0F;
    base = multiply_native_matrices(base, scale);
    auto dynamic = identity_matrix();
    rotate_game_matrix(dynamic, 1, 0.0F);
    rotate_game_matrix(dynamic, 0, 0.0F);
    rotate_game_matrix(dynamic, 2, picker_angle);
    return multiply_native_matrices(dynamic, base);
}

std::array<std::int32_t, 12> native_picker_transform_coefficients_8_8(
    double angle_degrees) noexcept {
    const auto native_row_major = native_picker_projection_matrix(angle_degrees);
    std::array<std::int32_t, 12> coefficients{};
    for (std::size_t row = 0; row < 3U; ++row) {
        for (std::size_t column = 0; column < 4U; ++column) {
            const auto index = row * 4U + column;
            coefficients[index] = native_picker_coefficient_to_8_8(
                native_row_major[index]);
        }
    }
    return coefficients;
}

std::int32_t native_picker_coefficient_to_8_8(float coefficient) noexcept {
    return native_projection_coefficient_to_8_8(coefficient);
}

void OrbitCamera::fit(const std::array<double, 3>& minimum,
                      const std::array<double, 3>& maximum) noexcept {
    fitted_minimum_ = minimum;
    fitted_maximum_ = maximum;
    target_ = {
        (minimum[0] + maximum[0]) * 0.5,
        (minimum[1] + maximum[1]) * 0.5,
        (minimum[2] + maximum[2]) * 0.5,
    };
    const auto dx = maximum[0] - minimum[0];
    const auto dy = maximum[1] - minimum[1];
    const auto dz = maximum[2] - minimum[2];
    fit_radius_ = std::max(0.5 * std::sqrt(dx * dx + dy * dy + dz * dz), 1.0e-3);
    constexpr double half_fov = 25.0 * 3.14159265358979323846 / 180.0;
    distance_ = fit_radius_ / std::sin(half_fov) * 1.12;
    native_zoom_ = 1.0;
    yaw_ = -0.72;
    pitch_ = 0.48;
    has_bounds_ = true;
}

void OrbitCamera::reset() noexcept {
    if (has_bounds_) {
        fit(fitted_minimum_, fitted_maximum_);
        native_picker_angle_degrees_ = 90.0;
    }
}

void OrbitCamera::orbit(float delta_x, float delta_y) noexcept {
    if (native_picker_view_) {
        adjust_native_picker_angle_degrees(
            static_cast<double>(delta_x) * 0.25);
        return;
    }
    yaw_ += static_cast<double>(delta_x) * 0.006;
    pitch_ = std::clamp(pitch_ + static_cast<double>(delta_y) * 0.006,
                        -1.48, 1.48);
}

void OrbitCamera::zoom(float wheel_steps) noexcept {
    const auto factor = std::exp(-static_cast<double>(wheel_steps) * 0.12);
    distance_ = std::clamp(distance_ * factor,
                           std::max(fit_radius_ * 0.18, 1.0e-4),
                           std::max(fit_radius_ * 80.0, 1.0));
    native_zoom_ = std::clamp(native_zoom_ * factor, 0.1, 10.0);
}

void OrbitCamera::pan(float delta_x, float delta_y) noexcept {
    const Vec3 forward{
        std::cos(pitch_) * std::cos(yaw_),
        std::cos(pitch_) * std::sin(yaw_),
        std::sin(pitch_),
    };
    const auto right = normalized(cross(forward, Vec3{0.0, 0.0, 1.0}));
    const auto up = normalized(cross(right, forward));
    const auto amount = distance_ * 0.0015;
    for (std::size_t i = 0; i < 3; ++i) {
        target_[i] += (-right[i] * static_cast<double>(delta_x) +
                       up[i] * static_cast<double>(delta_y)) * amount;
    }
}

void OrbitCamera::set_native_picker_view(bool enabled) noexcept {
    native_picker_view_ = enabled;
    native_picker_angle_degrees_ = 90.0;
    native_zoom_ = 1.0;
}

void OrbitCamera::set_native_picker_angle_degrees(double angle) noexcept {
    const auto finite_angle = std::isfinite(angle) ? angle : 90.0;
    native_picker_angle_degrees_ =
        std::fmod(std::fmod(finite_angle, 360.0) + 360.0, 360.0);
}

void OrbitCamera::set_native_picker_angle_offset_degrees(
    double offset) noexcept {
    const auto finite_offset = std::isfinite(offset) ? offset : 0.0;
    native_picker_angle_offset_degrees_ =
        std::clamp(finite_offset, -180.0, 180.0);
}

double OrbitCamera::native_picker_transform_angle_degrees() const noexcept {
    const auto transform_angle = native_picker_angle_degrees_ +
                                 native_picker_angle_offset_degrees_;
    return std::fmod(std::fmod(transform_angle, 360.0) + 360.0, 360.0);
}

void OrbitCamera::adjust_native_picker_angle_degrees(double delta) noexcept {
    set_native_picker_angle_degrees(native_picker_angle_degrees_ + delta);
}

CameraMatrices OrbitCamera::matrices(int viewport_width,
                                     int viewport_height) const noexcept {
    if (native_picker_view_) {
        return native_picker_matrices(
            fitted_minimum_, fitted_maximum_, target_,
            native_picker_transform_angle_degrees(), native_zoom_,
            viewport_width, viewport_height);
    }
    const auto width = std::max(viewport_width, 1);
    const auto height = std::max(viewport_height, 1);
    const Vec3 direction{
        std::cos(pitch_) * std::cos(yaw_),
        std::cos(pitch_) * std::sin(yaw_),
        std::sin(pitch_),
    };
    const Vec3 eye{
        target_[0] + direction[0] * distance_,
        target_[1] + direction[1] * distance_,
        target_[2] + direction[2] * distance_,
    };
    const auto near_plane = std::max(fit_radius_ * 0.001, 1.0e-4);
    const auto far_plane = std::max(distance_ + fit_radius_ * 4.0,
                                    near_plane + 1.0);
    return {
        look_at(eye, target_),
        perspective(static_cast<double>(width) / height, near_plane, far_plane),
        static_cast<float>(near_plane),
        static_cast<float>(far_plane),
    };
}

std::array<float, 3> OrbitCamera::target() const noexcept {
    return {static_cast<float>(target_[0]), static_cast<float>(target_[1]),
            static_cast<float>(target_[2])};
}

} // namespace mcr::render
