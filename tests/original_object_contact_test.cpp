#include "mcr/simulation/original_object_contact.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <cmath>
#include <iostream>

using namespace mcr::simulation;

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) { std::cerr << label << "\n"; ++failures; }
    };
    OriginalVehicleState car;
    OriginalVehicleParameters params;
    params.bounding_radius = 0.125F;
    params.aspect_scale = 2.0F;
    check(original_object_contact(car, params, 0.0F, 0.0F, 0.0F, 0.05), "center");
    check(!original_object_contact(car, params, 0.2F, 0.0F, 0.0F, 0.05), "longitudinal ellipse");
    check(original_object_contact(car, params, 0.0F, 0.17F, 0.0F, 0.05), "lateral ellipse");
    check(!original_object_contact(car, params, 0.0F, 0.18F, 0.0F, 0.05), "outside radius");
    check(original_object_contact(car, params, 0.0F, 0.0F, 0.019F, 0.05), "within vertical limit");
    check(!original_object_contact(car, params, 0.0F, 0.0F, 0.021F, 0.05), "outside vertical limit");
    car.forward_x = 0.0; car.forward_y = 1.0; car.yaw = std::acos(-1.0) / 2.0;
    check(original_object_contact(car, params, 0.17F, 0.0F, 0.0F, 0.05), "rotated lateral");
    check(!original_object_contact(car, params, 0.0F, 0.2F, 0.0F, 0.05), "rotated longitudinal");
    car.car_active = false;
    check(!original_object_contact(car, params, 0.0F, 0.0F, 0.0F, 0.05), "inactive gate");
    check(original_object_contact(car, params, 0.0F, 0.0F, 0.0F, 0.05, false), "legacy hazard caller");
    return failures == 0 ? 0 : 1;
}
