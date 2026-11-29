#pragma once

#include <array>
#include <cstdint>

namespace mcr::render {

struct CameraMatrices {
    // OpenGL column-major matrices.
    std::array<float, 16> view{};
    std::array<float, 16> projection{};
    float near_plane{};
    float far_plane{};
};

class OrbitCamera {
public:
    void fit(const std::array<double, 3>& minimum,
             const std::array<double, 3>& maximum) noexcept;
    void reset() noexcept;
    void orbit(float delta_x, float delta_y) noexcept;
    void zoom(float wheel_steps) noexcept;
    void pan(float delta_x, float delta_y) noexcept;
    void set_native_picker_view(bool enabled) noexcept;
    void set_native_picker_angle_degrees(double angle) noexcept;
    void set_native_picker_angle_offset_degrees(double offset) noexcept;
    void adjust_native_picker_angle_degrees(double delta) noexcept;

    [[nodiscard]] CameraMatrices matrices(int viewport_width,
                                          int viewport_height) const noexcept;
    [[nodiscard]] std::array<float, 3> target() const noexcept;
    [[nodiscard]] float distance() const noexcept { return distance_; }
    [[nodiscard]] bool native_picker_view_enabled() const noexcept {
        return native_picker_view_;
    }
    [[nodiscard]] double native_picker_angle_degrees() const noexcept {
        return native_picker_angle_degrees_;
    }
    [[nodiscard]] double native_picker_angle_offset_degrees() const noexcept {
        return native_picker_angle_offset_degrees_;
    }
    [[nodiscard]] double native_picker_transform_angle_degrees() const noexcept;

private:
    std::array<double, 3> fitted_minimum_{};
    std::array<double, 3> fitted_maximum_{};
    std::array<double, 3> target_{};
    double fit_radius_{0.5};
    double distance_{2.0};
    double native_picker_angle_degrees_{90.0};
    double native_picker_angle_offset_degrees_{};
    double native_zoom_{1.0};
    double yaw_{-0.72};
    double pitch_{0.48};
    bool native_picker_view_{};
    bool has_bounds_{};
};

// Row-major picker transform (rotation, scale and angle) before the signed
// 8.8 conversion; wheel groups compose with it first (FUN_00416470).
[[nodiscard]] std::array<float, 16> native_picker_projection_matrix(
    double angle_degrees) noexcept;

// Reproduces the picker matrix coefficient conversion in FUN_00416470 /
// FUN_004255d0 after FUN_00413450's setup and FUN_00416e60's dynamic rotation.
// The matrix is divided by its common scale of 25 for viewer framing. Native
// vertex integer arithmetic and screen projection remain separate.
[[nodiscard]] std::array<float, 16> native_picker_transform_matrix(
    double angle_degrees) noexcept;

// The same rotation without the projection scale (renderer +0x244), row-major.
[[nodiscard]] std::array<float, 16> native_picker_orientation_matrix(
    double angle_degrees) noexcept;

// The exact signed 8.8 coefficients consumed by FUN_00413a60. Coefficients
// are returned as a row-major 3x4 matrix and use the pinned x87 conversion.
[[nodiscard]] std::array<std::int32_t, 12>
native_picker_transform_coefficients_8_8(double angle_degrees) noexcept;

// FUN_004255d0 scales float coefficients by 256, adds 0.5, and calls the
// x87 truncate-toward-zero helper FUN_00451f30.
[[nodiscard]] std::int32_t native_picker_coefficient_to_8_8(
    float coefficient) noexcept;

} // namespace mcr::render
