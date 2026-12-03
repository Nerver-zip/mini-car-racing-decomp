#include "mcr/simulation/original_object_contact.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <cmath>

namespace mcr::simulation {

bool original_object_contact(const OriginalVehicleState& car,
                             const OriginalVehicleParameters& params,
                             float object_x, float object_y, float object_z,
                             double object_radius, bool require_active) noexcept {
    if (require_active && !car.car_active) return false;
    const double fx = car.forward_x;
    const double fy = car.forward_y;
    const double cr = std::cos(car.roll);
    const double sr = std::sin(car.roll);
    const double cp = std::cos(car.pitch);
    const double sp = std::sin(car.pitch);
    const double up_z = cr * cp;
    const double up_x = (-cr * sp) * std::cos(car.yaw) + sr * std::sin(car.yaw);
    const double up_y = (-cr * sp) * std::sin(car.yaw) - sr * std::cos(car.yaw);
    const double dx = static_cast<double>(object_x) - car.pos_x;
    const double dy = static_cast<double>(object_y) - car.pos_y;
    const double dz = static_cast<double>(object_z) - car.pos_z;
    const double vertical = dx * up_x + dy * up_y + dz * up_z;
    if (vertical < -0.02 || vertical > 0.02) return false;
    const double along = (fy * dy + fx * dx) * static_cast<double>(params.aspect_scale);
    const double side = -fx * dy + fy * dx;
    const double rx = side * fy + along * fx;
    const double ry = -side * fx + along * fy;
    const double reach = static_cast<double>(params.bounding_radius) + object_radius;
    return rx * rx + ry * ry < reach * reach;
}

}  // namespace mcr::simulation
