#pragma once

#include "mcr/render/orbit_camera.hpp"

#include <array>
#include <optional>

namespace mcr::render {

class FreeCamera {
public:
    void reset() noexcept;
    void look(float delta_x, float delta_y) noexcept;
    void move(float forward, float right, float vertical,
              float elapsed_seconds, bool fast,
              bool horizontal_movement = false) noexcept;
    void set_pose(std::array<double, 3> position,
                  double yaw_degrees, double pitch_degrees) noexcept;

    [[nodiscard]] CameraMatrices matrices(int viewport_width,
                                          int viewport_height) const noexcept;
    // Returns the world-space view ray through a pixel in this camera's
    // 60-degree perspective viewport.
    [[nodiscard]] std::optional<std::array<double, 3>> ray_direction_for_pixel(
        double pixel_x, double pixel_y, int viewport_width,
        int viewport_height) const noexcept;
    [[nodiscard]] std::array<double, 3> position() const noexcept {
        return position_;
    }
    [[nodiscard]] double yaw_degrees() const noexcept { return yaw_degrees_; }
    [[nodiscard]] double pitch_degrees() const noexcept { return pitch_degrees_; }

private:
    std::array<double, 3> position_{0.0, -20.0, 8.0};
    double yaw_degrees_{90.0};
    double pitch_degrees_{-22.0};
};

} // namespace mcr::render
