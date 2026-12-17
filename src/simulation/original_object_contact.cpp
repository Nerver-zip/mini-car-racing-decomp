#include "mcr/simulation/deterministic_math.hpp"
#include "mcr/simulation/original_object_contact.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <bit>
#include <array>
#include <cmath>
#include <cstdint>

namespace mcr::simulation {
namespace {

bool original_object_contact_impl(const OriginalVehicleState& car,
                                  OriginalVehicleState* mutable_car,
                                  const OriginalVehicleParameters& params,
                                  float object_x, float object_y, float object_z,
                                  double object_radius, bool require_active,
                                  std::int32_t mode, std::int32_t owner) noexcept {

    if (car.barrier_pose != BarrierPose::valid || (require_active && !car.car_active)) return false;
    const double fx = car.forward_x;
    const double fy = car.forward_y;
    const double cr = dmath::cos(car.roll);
    const double sr = dmath::sin(car.roll);
    const double cp = dmath::cos(car.pitch);
    const double sp = dmath::sin(car.pitch);
    const double dx = static_cast<double>(object_x) - car.pos_x;
    const double dy = static_cast<double>(object_y) - car.pos_y;
    std::array<float, 3U> up = car.original_contact_up;
    if (!car.original_contact_up_valid) {
        // Standalone contact queries can run before the first movement-boundary
        // transform. Use the current pose as the fallback; after that, +0x798
        // is the exact cached value written by FUN_0040c850.
        up = {static_cast<float>((-cr * sp) * dmath::cos(car.yaw) + sr * dmath::sin(car.yaw)),
              static_cast<float>((-cr * sp) * dmath::sin(car.yaw) - sr * dmath::cos(car.yaw)),
              static_cast<float>(cr * cp)};
    }
    const std::array<float, 3U> object_position{object_x, object_y, object_z};
    const std::array<float, 3U> car_position{static_cast<float>(car.pos_x),
                                              static_cast<float>(car.pos_y),
                                              static_cast<float>(car.pos_z)};
    float vertical = 0.0F;
    for (std::size_t axis = 0; axis < object_position.size(); ++axis) {
        // FUN_0040cf60 rounds the QWORD vehicle position to DWORD, then stores
        // each x87 difference and accumulated dot product at a DWORD local.
        const float difference = static_cast<float>(
            static_cast<long double>(object_position[axis]) -
            static_cast<long double>(car_position[axis]));
        vertical = static_cast<float>(
            static_cast<long double>(difference) * static_cast<long double>(up[axis]) +
            static_cast<long double>(vertical));
    }
    if (vertical < -0.02F || vertical > 0.02F) return false;
    const double along = (fy * dy + fx * dx) * static_cast<double>(params.aspect_scale);
    const double side = -fx * dy + fy * dx;
    const double rx = side * fy + along * fx;
    const double ry = -side * fx + along * fy;

    // FUN_0040cf60, 0x40d08f..0x40d12e. The CPU contact latch is written
    // before the final summed-radius test. It has its own longitudinal and
    // lateral window, and excludes a contact against the same participant.
    // Source coordinates and the horizontal basis are rounded to binary32
    // before these stored contact values are formed. FUN_0040cf60 compares the
    // raw along value with +7d0 * 5.0, compares a signed-byte owner, and only
    // divides by +7d0 for the final +a40 store.
    const auto owner_byte = std::bit_cast<std::int8_t>(
        static_cast<std::uint8_t>(static_cast<std::uint32_t>(owner)));
    if (mutable_car && mode != 0 &&
        static_cast<std::int32_t>(owner_byte) != car.fun_self_index &&
        params.model_contact_anchors) {
        // The x86 code stores each coordinate difference and forward-vector
        // component to a float local, performs the two-term products in x87,
        // then stores each sum to float. Long double carries those products
        // through the sum before the same binary32 store.
        const float fdx = static_cast<float>(
            static_cast<long double>(object_x) -
            static_cast<long double>(static_cast<float>(car.pos_x)));
        const float fdy = static_cast<float>(
            static_cast<long double>(object_y) -
            static_cast<long double>(static_cast<float>(car.pos_y)));
        const float ffx = static_cast<float>(fx);
        const float ffy = static_cast<float>(fy);
        const auto& anchors = *params.model_contact_anchors;
        const float contact_along = static_cast<float>(
            (static_cast<long double>(ffy) * fdy +
             static_cast<long double>(ffx) * fdx) *
            static_cast<long double>(params.aspect_scale));
        const float contact_side = static_cast<float>(
            -static_cast<long double>(ffx) * fdy +
             static_cast<long double>(ffy) * fdx);
        const long double longitudinal_limit =
            static_cast<long double>(anchors.longitudinal_field_7d0) *
            static_cast<long double>(5.0F);
        const long double side_limit =
            static_cast<long double>(anchors.lateral_field_7d8) * 2.0L;
        // The old +a40 is normalized, but x86 compares it directly to the new
        // raw forward offset at 0x40d0f7..0x40d106 before deciding to replace.
        if (contact_along > 0.0F &&
            static_cast<long double>(contact_along) < longitudinal_limit &&
            static_cast<long double>(std::abs(contact_side)) < side_limit &&
            (!mutable_car->original_contact_latched ||
             mutable_car->original_contact_along > contact_along)) {
            mutable_car->original_contact_latched = true;
            mutable_car->original_contact_mode = mode;
            mutable_car->original_contact_side = static_cast<float>(
                static_cast<long double>(contact_side) /
                static_cast<long double>(anchors.lateral_field_7d8));
            mutable_car->original_contact_along = static_cast<float>(
                static_cast<long double>(contact_along) /
                static_cast<long double>(anchors.longitudinal_field_7d0));
        }
    }
    const double reach = static_cast<double>(params.bounding_radius) + object_radius;
    return rx * rx + ry * ry < reach * reach;
}

} // namespace

bool original_object_contact(const OriginalVehicleState& car,
                             const OriginalVehicleParameters& params,
                             float object_x, float object_y, float object_z,
                             double object_radius, bool require_active,
                             std::int32_t mode, std::int32_t owner) noexcept {
    return original_object_contact_impl(car, nullptr, params, object_x, object_y, object_z,
                                        object_radius, require_active, mode, owner);
}

bool original_object_contact(OriginalVehicleState& car,
                             const OriginalVehicleParameters& params,
                             float object_x, float object_y, float object_z,
                             double object_radius, bool require_active,
                             std::int32_t mode, std::int32_t owner) noexcept {
    return original_object_contact_impl(car, &car, params, object_x, object_y, object_z,
                                        object_radius, require_active, mode, owner);
}

}  // namespace mcr::simulation
