#pragma once

#include "mcr/simulation/fun_damage.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>

namespace mcr::simulation {

// Common destroyed/respawn path: FUN_0040d380, FUN_004084a0 and
// FUN_0040ab00. Fun does not supply the Time Trial checkpoint pose. When the
// native simulation has never seen a valid face, the initial pose is a bounded
// fallback; original +0xb60 initialization is not yet verified.
class FunVehicleLifecycle {
public:
    FunVehicleLifecycle(OriginalVehicleState initial, const CourseCollisionWorld& world)
        : initial_(initial), world_(&world) {}

    void reset() noexcept { last_face_.reset(); last_face_id_ = -1; }

    bool pre_step(OriginalVehicleState& car, bool allow_respawn = true) const noexcept {
        // FUN_00408470 stores +0xb0c before testing +0x795, even for parked
        // participants and on the update that calls FUN_0040ab00.
        advance_fun_damage_clock(car);
        if (allow_respawn && !car.car_active && car.respawn_timer > 0 && --car.respawn_timer == 0)
            respawn(car);
        return car.car_active;
    }

    void post_step(OriginalVehicleState& car, std::uint8_t* fun_protection = nullptr) noexcept {
        if (car.face_id >= 0 && car.face_id != last_face_id_) {
            last_face_id_ = car.face_id;
            const auto& faces = world_->faces();
            const auto found = std::find_if(faces.begin(), faces.end(),
                [&](const auto& face) { return face.face_id == car.face_id; });
            if (found != faces.end()) last_face_ = static_cast<std::size_t>(found - faces.begin());
        }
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
            bool placed = false;
            if (last_face_ && *last_face_ < world_->faces().size()) {
                const auto& face = world_->faces()[*last_face_];
                const auto& points = world_->vertices();
                double x = 0.0, y = 0.0, z = 0.0;
                int count = 0;
                for (std::size_t i = 0; i < 3; ++i) {
                    const auto a = face.vertices[i], b = face.vertices[(i + 1U) % 3U];
                    if (face.neighbors[i] < 0 || a < 0 || b < 0 ||
                        static_cast<std::size_t>(a) >= points.size() ||
                        static_cast<std::size_t>(b) >= points.size()) continue;
                    x += (points[a].x + points[b].x) * 0.5;
                    y += (points[a].y + points[b].y) * 0.5;
                    z += (points[a].z + points[b].z) * 0.5;
                    ++count;
                }
                if (count > 0) {
                    car.pos_x = x / count; car.pos_y = y / count; car.pos_z = z / count;
                    placed = true;
                }
            }
            if (!placed) {
                car.pos_x = initial_.pos_x; car.pos_y = initial_.pos_y;
                car.pos_z = initial_.pos_z; car.yaw = initial_.yaw;
                car.forward_x = initial_.forward_x; car.forward_y = initial_.forward_y;
            }
        }
        car.low_health.clear();  // 0x40ab56
        car.current_health = car.max_health;
        car.fun_last_damage_source = -1;  // 0x40ab62 leaves +0xb0c alone.
        car.fun_self_damage_penalty = false;
        car.vel_x = car.vel_y = car.vel_z = car.speed = 0.0;
        car.speed_2d = car.signed_speed = 0.0F;
        car.pitch = car.roll = 0.0;
        car.pos_z += static_cast<double>(0.2F);
        // 0x40ab00 also preserves the current human poll.
        // FUN_0040ab00 0x40ab43 clears the electronics mask on activation.
        car.emp.mask = 0U;
        car.push_ticks = car.smoke_suppress_ticks = 0;
        car.skidmark_active = 0U;
        car.car_active = true;
    }
    OriginalVehicleState initial_;
    const CourseCollisionWorld* world_;
    std::optional<std::size_t> last_face_;
    std::int32_t last_face_id_{-1};
};

} // namespace mcr::simulation
