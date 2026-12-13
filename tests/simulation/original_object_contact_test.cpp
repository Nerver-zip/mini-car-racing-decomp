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

    car.car_active = true;
    car.forward_x = 1.0;
    car.forward_y = 0.0;
    car.forward_y = 0.0;
    car.fun_self_index = 2;
    params.aspect_scale = 1.0F;
    params.model_contact_anchors.emplace();
    params.model_contact_anchors->longitudinal_field_7d0 = 0.2F;
    params.model_contact_anchors->lateral_field_7d8 = 0.1F;
    check(!original_object_contact(car, params, 0.005F, 0.18F, 0.0F, 0.05,
                                   true, -1, -1),
          "booster latch window is independent of the final summed-radius test");
    check(car.original_contact_latched, "nonzero contact mode sets the CPU contact latch");
    check(car.original_contact_mode == -1, "negative contact mode is retained");
    check(std::abs(car.original_contact_side + 1.8F) < 1e-6F &&
              std::abs(car.original_contact_along - 0.025F) < 1e-7F,
          "contact offsets are normalized by model bounds");
    auto zero_mode = car;
    zero_mode.original_contact_latched = false;
    (void)original_object_contact(zero_mode, params, 0.005F, 0.18F, 0.0F, 0.05,
                                  true, 0, -1);
    check(!zero_mode.original_contact_latched,
          "mode-zero object contacts do not publish the CPU latch");
    auto nearer = car;
    (void)original_object_contact(nearer, params, 0.008F, -0.19F, 0.0F, 0.05,
                                  true, 1, -1);
    check(nearer.original_contact_mode == 1 && nearer.original_contact_side == 1.9F,
          "a nearer positive-mode object replaces the prior latch");
    auto retained = car;
    retained.original_contact_along = 0.001F;
    (void)original_object_contact(retained, params, 0.008F, -0.19F, 0.0F, 0.05,
                                  true, 1, -1);
    check(retained.original_contact_mode == -1 && retained.original_contact_side < 0.0F,
          "a farther contact does not replace a nearer retained latch");

    auto strict_params = params;
    strict_params.model_contact_anchors->longitudinal_field_7d0 = 0.25F;
    strict_params.model_contact_anchors->lateral_field_7d8 = 0.125F;
    const auto rejected_latch = [&](float x, float y, const char* label) {
        auto candidate = car;
        candidate.original_contact_latched = false;
        (void)original_object_contact(candidate, strict_params, x, y, 0.0F, 0.05,
                                      true, 1, -1);
        check(!candidate.original_contact_latched, label);
    };
    rejected_latch(0.0F, 0.18F, "zero along offset is outside the strict latch window");
    rejected_latch(-0.005F, 0.18F, "negative along offset is outside the latch window");
    rejected_latch(1.25F, 0.18F, "the +7d0 times 5.0 boundary is strict");
    rejected_latch(1.26F, 0.18F, "offset beyond +7d0 times 5.0 is excluded");
    rejected_latch(0.005F, 0.25F, "the lateral boundary is strict");
    auto owner = OriginalVehicleState{};
    owner.fun_self_index = 2;
    (void)original_object_contact(owner, params, 0.005F, 0.18F, 0.0F, 0.05,
                                  true, 1, 2);
    check(!owner.original_contact_latched, "self-owned contacts do not publish the CPU latch");
    auto signed_owner = OriginalVehicleState{};
    signed_owner.fun_self_index = -1;
    (void)original_object_contact(signed_owner, params, 0.005F, 0.18F, 0.0F, 0.05,
                                  true, 1, 0xff);
    check(!signed_owner.original_contact_latched,
          "the x86 owner argument is sign-extended from its low byte");
    const auto const_owner = owner;
    (void)original_object_contact(const_owner, params, 0.005F, 0.18F, 0.0F, 0.05,
                                  true, 1, -1);
    check(!const_owner.original_contact_latched,
          "read-only contact query keeps the const overload side-effect free");

    auto cached_up = OriginalVehicleState{};
    cached_up.original_contact_up = {1.0F, 0.0F, 0.0F};
    cached_up.original_contact_up_valid = true;
    auto tall_params = params;
    tall_params.bounding_radius = 0.2F;
    check(original_object_contact(cached_up, tall_params, 0.01F, 0.0F, 0.1F, 0.05),
          "contact vertical gate reads the transformed +0x798 vector");

    auto rounded_position = OriginalVehicleState{};
    rounded_position.pos_x = 1.00000003;
    auto rounded_params = params;
    rounded_params.model_contact_anchors->longitudinal_field_7d0 = 0.00000002F;
    (void)original_object_contact(rounded_position, rounded_params,
                                  1.0000001192092896F, 0.0F, 0.0F, 0.05,
                                  true, 1, -1);
    check(!rounded_position.original_contact_latched,
          "booster along offset uses the x86 DWORD-rounded vehicle position");
    return failures == 0 ? 0 : 1;
}
