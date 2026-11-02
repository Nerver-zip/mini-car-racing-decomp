#pragma once

#include <array>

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

private:
    std::array<double, 3> fitted_minimum_{};
    std::array<double, 3> fitted_maximum_{};
    std::array<double, 3> target_{};
    double fit_radius_{0.5};
    double distance_{2.0};
    double native_picker_angle_degrees_{90.0};
    double native_zoom_{1.0};
    double yaw_{-0.72};
    double pitch_{0.48};
    bool native_picker_view_{};
    bool has_bounds_{};
};

// Builds the picker body transform from FUN_00413450's retained setup
// rotations and mode-2 scale, FUN_00416e60's dynamic rotation, and
// FUN_00413a60's mode-2 half-scale. The global scale cancels in fitted view
// framing; the 0.9 Y ratio remains. Screen projection and fixed-point
// rounding are separate and not reproduced.
[[nodiscard]] std::array<float, 16> native_picker_transform_matrix(
    double angle_degrees) noexcept;

} // namespace mcr::render
