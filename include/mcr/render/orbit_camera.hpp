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

    [[nodiscard]] CameraMatrices matrices(int viewport_width,
                                          int viewport_height) const noexcept;
    [[nodiscard]] std::array<float, 3> target() const noexcept;
    [[nodiscard]] float distance() const noexcept { return distance_; }

private:
    std::array<double, 3> fitted_minimum_{};
    std::array<double, 3> fitted_maximum_{};
    std::array<double, 3> target_{};
    double fit_radius_{0.5};
    double distance_{2.0};
    double yaw_{-0.72};
    double pitch_{0.48};
    bool has_bounds_{};
};

} // namespace mcr::render
