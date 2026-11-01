#include "mcr/render/orbit_camera.hpp"

#include <algorithm>
#include <cmath>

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

} // namespace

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
    yaw_ = -0.72;
    pitch_ = 0.48;
    has_bounds_ = true;
}

void OrbitCamera::reset() noexcept {
    if (has_bounds_) {
        fit(fitted_minimum_, fitted_maximum_);
    }
}

void OrbitCamera::orbit(float delta_x, float delta_y) noexcept {
    yaw_ += static_cast<double>(delta_x) * 0.006;
    pitch_ = std::clamp(pitch_ + static_cast<double>(delta_y) * 0.006,
                        -1.48, 1.48);
}

void OrbitCamera::zoom(float wheel_steps) noexcept {
    const auto factor = std::exp(-static_cast<double>(wheel_steps) * 0.12);
    distance_ = std::clamp(distance_ * factor,
                           std::max(fit_radius_ * 0.18, 1.0e-4),
                           std::max(fit_radius_ * 80.0, 1.0));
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

CameraMatrices OrbitCamera::matrices(int viewport_width,
                                     int viewport_height) const noexcept {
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
