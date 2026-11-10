#include "mcr/render/free_camera.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mcr::render {
namespace {

using Vec3 = std::array<double, 3>;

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
    if (!std::isfinite(length) || length <= 1.0e-12) return {0.0, 1.0, 0.0};
    return {value[0] / length, value[1] / length, value[2] / length};
}

[[nodiscard]] Vec3 forward_vector(double yaw_degrees,
                                  double pitch_degrees) noexcept {
    constexpr auto radians = std::numbers::pi_v<double> / 180.0;
    const auto yaw = yaw_degrees * radians;
    const auto pitch = pitch_degrees * radians;
    const auto horizontal = std::cos(pitch);
    return {horizontal * std::cos(yaw), horizontal * std::sin(yaw),
            std::sin(pitch)};
}

[[nodiscard]] std::array<float, 16> look_at(const Vec3& eye,
                                           const Vec3& target) noexcept {
    const auto forward = normalized(subtract(target, eye));
    const Vec3 world_up{0.0, 0.0, 1.0};
    auto side = cross(forward, world_up);
    if (dot(side, side) <= 1.0e-12) side = {1.0, 0.0, 0.0};
    side = normalized(side);
    const auto up = normalized(cross(side, forward));
    return {
        static_cast<float>(side[0]), static_cast<float>(up[0]),
        static_cast<float>(-forward[0]), 0.0F,
        static_cast<float>(side[1]), static_cast<float>(up[1]),
        static_cast<float>(-forward[1]), 0.0F,
        static_cast<float>(side[2]), static_cast<float>(up[2]),
        static_cast<float>(-forward[2]), 0.0F,
        static_cast<float>(-dot(side, eye)),
        static_cast<float>(-dot(up, eye)),
        static_cast<float>(dot(forward, eye)), 1.0F,
    };
}

[[nodiscard]] std::array<float, 16> perspective(double aspect) noexcept {
    constexpr double fov_radians = 60.0 * std::numbers::pi_v<double> / 180.0;
    constexpr double near_plane = 0.05;
    constexpr double far_plane = 200.0;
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

} // namespace

void FreeCamera::reset() noexcept {
    position_ = {0.0, -14.0, 14.0};
    yaw_degrees_ = 90.0;
    pitch_degrees_ = -32.0;
}

void FreeCamera::look(float delta_x, float delta_y) noexcept {
    yaw_degrees_ = std::remainder(yaw_degrees_ +
                                      static_cast<double>(delta_x) * 0.12,
                                  360.0);
    pitch_degrees_ = std::clamp(pitch_degrees_ -
                                    static_cast<double>(delta_y) * 0.12,
                                -89.0, 89.0);
}

void FreeCamera::move(float forward, float right, float vertical,
                      float elapsed_seconds, bool fast,
                      bool horizontal_movement) noexcept {
    if (!std::isfinite(elapsed_seconds) || elapsed_seconds <= 0.0F) return;
    const auto dt = std::min(elapsed_seconds, 0.1F);
    const auto yaw = yaw_degrees_ * std::numbers::pi_v<double> / 180.0;
    auto direction = forward_vector(yaw_degrees_, pitch_degrees_);
    if (horizontal_movement) direction = {std::cos(yaw), std::sin(yaw), 0.0};
    const Vec3 right_vector{std::sin(yaw), -std::cos(yaw), 0.0};
    Vec3 displacement{
        direction[0] * forward + right_vector[0] * right,
        direction[1] * forward + right_vector[1] * right,
        direction[2] * forward + right_vector[2] * right + vertical,
    };
    const auto magnitude = std::sqrt(dot(displacement, displacement));
    if (magnitude <= 1.0e-12) return;
    const auto speed = fast ? 24.0 : 6.0;
    const auto scale = speed * static_cast<double>(dt) / magnitude;
    for (std::size_t axis = 0; axis < 3U; ++axis) {
        position_[axis] += displacement[axis] * scale;
    }
}

void FreeCamera::set_pose(std::array<double, 3> position,
                          double yaw_degrees, double pitch_degrees) noexcept {
    for (const auto coordinate : position) {
        if (!std::isfinite(coordinate)) return;
    }
    if (!std::isfinite(yaw_degrees) || !std::isfinite(pitch_degrees)) return;
    position_ = position;
    yaw_degrees_ = std::remainder(yaw_degrees, 360.0);
    pitch_degrees_ = std::clamp(pitch_degrees, -89.0, 89.0);
}

CameraMatrices FreeCamera::matrices(int viewport_width,
                                    int viewport_height) const noexcept {
    const auto width = std::max(viewport_width, 1);
    const auto height = std::max(viewport_height, 1);
    const auto direction = forward_vector(yaw_degrees_, pitch_degrees_);
    const Vec3 target{position_[0] + direction[0],
                      position_[1] + direction[1],
                      position_[2] + direction[2]};
    return {look_at(position_, target),
            perspective(static_cast<double>(width) / height), 0.05F, 200.0F};
}

std::optional<std::array<double, 3>> FreeCamera::ray_direction_for_pixel(
    double pixel_x, double pixel_y, int viewport_width,
    int viewport_height) const noexcept {
    if (viewport_width <= 0 || viewport_height <= 0 ||
        !std::isfinite(pixel_x) || !std::isfinite(pixel_y) || pixel_x < 0.0 ||
        pixel_y < 0.0 || pixel_x >= static_cast<double>(viewport_width) ||
        pixel_y >= static_cast<double>(viewport_height)) {
        return std::nullopt;
    }

    const auto width = static_cast<double>(viewport_width);
    const auto height = static_cast<double>(viewport_height);
    const auto aspect = width / height;
    const auto normalized_x = 2.0 * (pixel_x + 0.5) / width - 1.0;
    const auto normalized_y = 1.0 - 2.0 * (pixel_y + 0.5) / height;
    const auto tangent_half_fov =
        std::tan(std::numbers::pi_v<double> / 6.0);
    constexpr auto radians_per_degree =
        std::numbers::pi_v<double> / 180.0;
    const auto yaw = yaw_degrees_ * radians_per_degree;
    const auto pitch = pitch_degrees_ * radians_per_degree;
    const auto forward = forward_vector(yaw_degrees_, pitch_degrees_);
    const Vec3 right{std::sin(yaw), -std::cos(yaw), 0.0};
    const Vec3 up{-std::cos(yaw) * std::sin(pitch),
                  -std::sin(yaw) * std::sin(pitch), std::cos(pitch)};
    const Vec3 direction{
        forward[0] + right[0] * normalized_x * aspect * tangent_half_fov +
            up[0] * normalized_y * tangent_half_fov,
        forward[1] + right[1] * normalized_x * aspect * tangent_half_fov +
            up[1] * normalized_y * tangent_half_fov,
        forward[2] + up[2] * normalized_y * tangent_half_fov,
    };
    const auto length = std::sqrt(dot(direction, direction));
    if (!std::isfinite(length) || length <= 1.0e-12) return std::nullopt;
    return normalized(direction);
}

} // namespace mcr::render
