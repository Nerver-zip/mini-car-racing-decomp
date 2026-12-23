#pragma once

#include "mcr/simulation/binding.hpp"
#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/recovery_place.hpp"

#include <cstdint>

namespace mcr::simulation {

// Common destroyed/respawn path: FUN_0040d380, FUN_004084a0 and
// FUN_0040ab00. Fun does not supply the Time Trial checkpoint pose. When the
// native simulation has never seen a valid face, the initial pose is a bounded
// fallback; original +0xb60 initialization is not yet verified.
class FunVehicleLifecycle {
public:
    FunVehicleLifecycle(OriginalVehicleState initial, const CourseCollisionWorld& world)
        : initial_(initial), world_(&world) {}

    void reset() noexcept { last_face_id_ = -1; }

    bool pre_step(OriginalVehicleState& car, bool allow_respawn = true) const noexcept {
        // FUN_00408470 stores +0xb0c before testing +0x795, even for parked
        // participants and on the update that calls FUN_0040ab00.
        advance_fun_damage_clock(car);
        if (allow_respawn && !car.car_active && car.respawn_timer > 0 && --car.respawn_timer == 0)
            respawn(car);
        return car.car_active;
    }

    void post_step(OriginalVehicleState& car, std::uint8_t* fun_protection = nullptr) noexcept {
        if (car.face_id >= 0) last_face_id_ = car.face_id;
        if (car.car_active && car.current_health < 0) {
            car.car_active = false;
            car.respawn_timer = 120;
            // 0x40d380 leaves +0x894 and +0x898 latched. Inactive
            // human polls still reach the latch before the next activation.
            // FUN_0040d380 clears the EMP mask and protection at destruction.
            car.clear_destroyed_effects();
            if (fun_protection) *fun_protection = 0U;
        }
    }

private:
    void respawn(OriginalVehicleState& car) const noexcept {
        if (car.face_id < 0) {
            if (const auto place = last_face_place(*world_, last_face_id_)) {
                car.pos_x = (*place)[0]; car.pos_y = (*place)[1]; car.pos_z = (*place)[2];
            } else {
                car.pos_x = initial_.pos_x; car.pos_y = initial_.pos_y;
                car.pos_z = initial_.pos_z; car.yaw = initial_.yaw;
                car.forward_x = initial_.forward_x; car.forward_y = initial_.forward_y;
            }
        }
        car.reactivate(car.max_health);
        car.pos_z += static_cast<double>(0.2F);
    }
    OriginalVehicleState initial_;
    Binding<const CourseCollisionWorld> world_;
    std::int32_t last_face_id_{-1};
};

} // namespace mcr::simulation
