// Diagnostic adapter for a two-car Versus grid. Original observations go
// only to the shadow controller. The race keeps using the recorded commands.
#pragma once

#include "mcr/simulation/cpu_driver.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <array>
#include <iostream>
#include <stdexcept>

namespace mcr::qa {

struct CpuFrame {
    std::array<simulation::CpuVehicle, 2> cars;
    simulation::CpuObservation observation;
};

inline CpuFrame read_cpu_frame() {
    CpuFrame frame{};
    auto& o = frame.observation;
    for (auto& c : frame.cars) {
        int contact;
        if (!(std::cin >> c.x >> c.y >> c.z >> c.radius >> c.active >> contact
              >> c.forward_x >> c.forward_y >> c.response_field_7cc >> c.last_damage_source) ||
            contact < 0 || contact > 2) throw std::runtime_error("invalid CPU participant");
        c.contact = static_cast<simulation::GroundContactState>(contact);
    }
    o.car = frame.cars[1];
    auto& t = o.tactics;
    o.forward_x = o.car.forward_x;
    o.forward_y = o.car.forward_y;
    if (!(std::cin >> o.vx >> o.vy >> o.speed
          >> o.segment >> o.checkpoint >> o.layer >> o.started >> o.barrier_seconds
          >> o.barrier_longitudinal >> o.lateral_acceleration >> o.lateral_threshold
          >> o.up[0] >> o.up[1] >> o.up[2]
          >> t.vehicle_field_acc >> t.vehicle_field_964 >> t.vehicle_rear_id >> t.vehicle_field_a38
          >> t.vehicle_field_ad3 >> t.vehicle_extra_id >> t.vehicle_extra_charges
          >> t.positive_contact_latched >> t.contact_side >> t.contact_along >> t.contact_mode
          >> t.course_field_3f68 >> t.course_route_count_3f50 >> t.vehicle_pointer_low14))
        throw std::runtime_error("missing CPU observation");
    for (auto& slot : o.front)
        if (!(std::cin >> slot.available >> slot.flag_1 >> slot.flag_2 >> slot.flag_3 >> slot.automatic))
            throw std::runtime_error("missing CPU front slots");
    return frame;
}

inline void emit_cpu_observation(int tick, const CpuFrame& frame) {
    const auto& o = frame.observation;
    std::cout << "O," << tick;
    for (const auto& c : frame.cars)
        std::cout << ',' << c.x << ',' << c.y << ',' << c.z << ',' << c.radius << ','
                  << c.active << ',' << int(c.contact) << ',' << c.forward_x << ',' << c.forward_y
                  << ',' << c.response_field_7cc << ',' << c.last_damage_source;
    std::cout << ',' << o.vx << ',' << o.vy
              << ',' << o.speed << ',' << o.segment << ',' << o.checkpoint << ',' << o.layer
              << ',' << o.started << ',' << o.barrier_seconds << ',' << o.barrier_longitudinal
              << ',' << o.lateral_acceleration << ',' << o.lateral_threshold << ',' << o.up[0]
              << ',' << o.up[1] << ',' << o.up[2];
    const auto& t = o.tactics;
    std::cout << ',' << t.vehicle_field_acc << ',' << t.vehicle_field_964 << ',' << t.vehicle_rear_id
              << ',' << t.vehicle_field_a38 << ',' << t.vehicle_field_ad3 << ',' << t.vehicle_extra_id
              << ',' << t.vehicle_extra_charges << ',' << t.positive_contact_latched << ',' << t.contact_side
              << ',' << t.contact_along << ',' << t.contact_mode << ',' << t.course_field_3f68
              << ',' << t.course_route_count_3f50 << ',' << t.vehicle_pointer_low14;
    for (const auto& slot : o.front)
        std::cout << ',' << slot.available << ',' << slot.flag_1 << ',' << slot.flag_2
                  << ',' << slot.flag_3 << ',' << slot.automatic;
    std::cout << '\n';
}

inline void emit_cpu_decision(const char* phase, int tick, const simulation::CpuDrivingState& s) {
    std::cout << phase << ',' << tick << ',' << s.segment;
    for (auto i : s.path) std::cout << ',' << i;
    std::cout << ',' << s.fork << ',' << s.backward << ',' << s.reversing << ',' << s.reverse_count
              << ',' << s.extra_timer << ',' << s.nearby_count << ',' << s.nearest;
    for (auto v : s.eligible) std::cout << ',' << v;
    for (auto v : s.consecutive) std::cout << ',' << v;
    for (auto v : s.cooldown) std::cout << ',' << v;
    std::cout << ',' << s.rear_pulse_200 << ',' << s.rear_pulse_wait_204
              << ',' << s.tactic_score_memory_208 << ',' << s.hit_steer_timer_22c
              << ',' << s.steering_override_230 << ',' << s.tactic_score_234
              << ',' << s.command.steering << ','
              << s.command.throttle << ',' << s.command.buttons
              << ',' << ((tick < 0 || tick % 4 == 0) && s.contact_latch_consumed)
              << ',' << ((tick < 0 || tick % 4 == 0) && s.vehicle_field_a38_consumed) << '\n';
}

} // namespace mcr::qa
