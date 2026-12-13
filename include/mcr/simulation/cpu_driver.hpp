#pragma once

#include "mcr/simulation/cpu_parameters.hpp"
#include "mcr/simulation/opponent_course_navigation.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/versus_grid.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace mcr::simulation {

// Pre-motion values visible to one controller at VA 0x420250.
struct CpuVehicle {
    double x{}, y{}, z{};
    float radius{};
    bool active{};
    GroundContactState contact{};
    double forward_x{1.0}, forward_y{};
    float response_field_7cc{};
    std::int32_t last_damage_source{-1};
};

// Definition bits copied at 0x403645..0x403674. Keep the original
// offsets until all nine weapon rows are independently checked.
struct CpuFrontSlot {
    bool available{}, flag_1{}, flag_2{}, flag_3{}, automatic{};
};

// Decision-boundary values consumed by the post-route routines at VA 0x404790
// and 0x4048d0. Offset-based names retain their traceability. RaceDrivers maps
// the live inputs; `controller_field_208_initial` is only a fallback when route
// records are absent.
struct CpuTacticsObservation {
    std::int32_t course_field_3f68{};       // inferred arg 3 copied to controller +0x1fc
    std::int32_t course_route_count_3f50{}; // copied to controller +0x15c
    std::span<const std::byte> course_route_records_3e98{}; // 60-byte records
    std::uint32_t vehicle_pointer_low14{};  // car pointer low word used by setup helper
    std::int32_t vehicle_field_acc{};
    std::int32_t vehicle_field_964{};
    float controller_field_208_initial{};   // fallback when raw route bytes are absent
    std::int32_t vehicle_rear_id{-1};       // vehicle +0x958
    bool vehicle_field_a38{};               // consumed by the common +0x200 timer
    bool vehicle_field_ad3{};               // suppresses both post-route calls
    std::int32_t vehicle_extra_id{-1};      // vehicle +0x970
    std::int32_t vehicle_extra_charges{};   // vehicle +0x978
    bool positive_contact_latched{};        // vehicle +0xa39
    float contact_side{};                   // vehicle +0xa3c
    float contact_along{};                  // vehicle +0xa40, normalized forward offset
    std::int32_t contact_mode{};            // vehicle +0xa44
};

struct CpuObservation {
    CpuVehicle car;
    double forward_x{}, forward_y{}, vx{}, vy{}, speed{};
    std::int32_t segment{-1}, checkpoint{}, layer{};
    bool started{};
    std::array<float, 3> up{};
    std::array<CpuFrontSlot, 3> front{};
    float barrier_seconds{}, barrier_longitudinal{}, lateral_acceleration{};
    double lateral_threshold{};
    CpuTacticsObservation tactics{};
};

[[nodiscard]] CpuVehicle cpu_vehicle(const OriginalVehicleState&, const OriginalVehicleParameters&);
[[nodiscard]] CpuObservation cpu_observation(const OriginalVehicleState&, const OriginalVehicleParameters&,
                                             int segment, int checkpoint, bool started);

struct CpuDrivingState {
    OriginalVehicleInput command{};
    std::int32_t segment{-1};
    std::array<std::int32_t, 6> path{}; // +18c..+1a0
    std::int32_t fork{-1};             // +1b0
    bool backward{};                   // +214, +218 on the driving path
    bool reversing{};
    bool stuck_damage{}; // +0x8f8 > 5 during the recovery check, refresh only
    std::uint32_t reverse_count{};
    std::int32_t extra_timer{};
    std::int32_t nearby_count{};
    std::int32_t nearest{-1};
    std::uint32_t refresh_count{};
    std::array<bool, 3> eligible{};
    std::array<std::int32_t, 3> consecutive{}, cooldown{};
    bool clipped_near{};
    std::int32_t rear_pulse_200{};      // controller +0x200
    std::int32_t rear_pulse_wait_204{}; // controller +0x204
    std::int32_t hit_steer_timer_22c{};     // controller +0x22c
    float steering_override_230{};          // controller +0x230, shared by both routines
    float tactic_score_memory_208{};        // controller +0x208
    float tactic_score_234{};               // controller +0x234
    bool tactic_memory_initialized{};
    bool vehicle_field_a38_consumed{};
    bool contact_latch_consumed{};
};

// One instance per driver per race. Driving and front requests only.
// No observations or course storage are retained between calls.
class CpuDriver {
public:
    CpuDriver(OriginalCpuParameters profile, const OriginalVehicleParameters& vehicle,
              CpuRouteMemory previous = {});
    [[nodiscard]] OriginalVehicleInput decide(bool refresh, const CpuObservation& observation,
        std::span<const CpuVehicle> participants, std::size_t self, const OpponentCourseNavigation& course);
    [[nodiscard]] const CpuDrivingState& state() const noexcept { return state_; }

private:
    void follow(const CpuObservation&, const OpponentCourseNavigation&);
    void steer(const CpuObservation&, std::span<const CpuVehicle>, std::size_t,
               const OpponentCourseNavigation&);
    OriginalCpuParameters profile_;
    float steering_scale_{}, inset_{}, front_{}, nominal_speed_{};
    CpuDrivingState state_;
};

} // namespace mcr::simulation
