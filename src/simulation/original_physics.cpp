#include "physics/damage.hpp"
#include "physics/numeric.hpp"

#include "mcr/formats/asphalt_duell_angle.hpp"
#include "mcr/simulation/original_object_contact.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace mcr::simulation {

using physics::apply_fun_self_sourced_damage;
using physics::store_x87_float;
using physics::wrap_sub_i32;

// The single-car entry point at the end runs motion then contact. The
// multi-car coordinator inserts the pair pass between these two phases.
// See physics/ for vehicle setup, course queries, contact and effects.
namespace {

// 0x408982 snap constants read from .rdata: 0x45c468 = 3.141592502593994 (float pi) divides
// the yaw before the 2x and 65536 scale; 0x45c460 = 6.283185308 converts back. Using exact 2*pi
// in both directions loses one 1/65536 quantum when the product lands just below an integer.
constexpr double kOriginalTwoPiBack = 6.283185308;

constexpr float kSteerDegToRadNegative = -0.017508848F;
constexpr double kSlideYawMultiplier = 1.3;

// 0x409003..08: FCOS (0x452832) produces an extended result before
// FSTP QWORD. Near one, even one bit changes the centre subtraction.
// Round the small decrement on the binary80 grid (spacing 2^-64)
// explicitly so this case also works with binary64 long double.
[[nodiscard]] double arc_cosine(double angle) noexcept {
    if (std::abs(angle) < 0x1p-12) {
        const double half_sine = std::sin(angle * 0.5);
        return 1.0 - std::nearbyint(half_sine * half_sine * 0x1p65) * 0x1p-64;
    }
    return static_cast<double>(std::cos(static_cast<long double>(angle)));
}

// FCOS / FSIN (0x452832 and 0x452782) return an extended result.
// The final bit of their approximation can resolve a binary64 tie.
struct Heading {
    long double x, y;
};

[[nodiscard]] Heading original_heading(double yaw) noexcept {
#if (defined(__GNUC__) || defined(__clang__)) && (defined(__i386__) || defined(__x86_64__)) &&     \
    defined(__LDBL_MANT_DIG__) && __LDBL_MANT_DIG__ == 64
    // Outside the x87 argument range FCOS and FSIN can leave ST(0)
    // unchanged. All measured headings are far inside this range.
    if (std::abs(yaw) < 0x1p63) {
        const long double angle = yaw;
        Heading value;
        __asm__("fcos" : "=t"(value.x) : "0"(angle));
        __asm__("fsin" : "=t"(value.y) : "0"(angle));
        return value;
    }
#endif
    // Portable approximation of the 66-bit pi/2 reduction. Keep both
    // parts for cancellation near multiples of a quarter turn.
    constexpr double high = 0x1.921fb54442d18p0;
    constexpr double low = 0x1.1a6p-54;
    const auto quarter = std::nearbyint(yaw / high);
    // Normal driving spans just over one revolution. Bound the integral
    // conversion and keep the high product exact for outlying yaw.
    if (std::abs(quarter) <= 8) {
        const long double angle = (static_cast<long double>(yaw) - quarter * high) - quarter * low;
        const auto s = std::sin(angle);
        const auto c = std::cos(angle);
        switch ((static_cast<int>(quarter) + 8) % 4) {
        case 1:
            return {-s, c};
        case 2:
            return {-c, -s};
        case 3:
            return {s, -c};
        default:
            return {c, s};
        }
    }
    return {std::cos(static_cast<long double>(yaw)), std::sin(static_cast<long double>(yaw))};
}

// Both 0x408a56..97 and 0x4091f0..231 multiply the x87 trigonometric
// results before the QWORD store. Rounding each factor first changes
// the heading on banked roads and can change a later CPU aim decision.
void refresh_pitched_forward(OriginalVehicleState& state) noexcept {
    const auto heading = original_heading(state.yaw);
    const long double pitch = state.pitch;
    const long double scale = std::cos(pitch);
    state.forward_x = static_cast<double>(heading.x * scale);
    state.forward_y = static_cast<double>(heading.y * scale);
    state.forward_z = static_cast<double>(std::sin(pitch));
}

void update_wheel_positions(OriginalVehicleState& state,
                            const OriginalVehicleParameters& params) noexcept {
    if (params.model_contact_anchors) {
        state.wheel_positions = transform_original_vehicle_contact_anchors(
            state, *params.model_contact_anchors);
        return;
    }

    // Rear-left, rear-right, front-left, front-right in vehicle body XY.
    const double half_track = static_cast<double>(params.bounding_radius) * 0.65;
    const std::array<std::array<double, 2U>, 4U> local_wheels{{
        {static_cast<double>(params.rear_axle_offset), half_track},
        {static_cast<double>(params.rear_axle_offset), -half_track},
        {static_cast<double>(params.front_axle_offset), half_track},
        {static_cast<double>(params.front_axle_offset), -half_track},
    }};
    const double cos_yaw = std::cos(state.yaw);
    const double sin_yaw = std::sin(state.yaw);
    for (std::size_t w = 0; w < 4U; ++w) {
        const double lx = local_wheels[w][0];
        const double ly = local_wheels[w][1];
        state.wheel_positions[w][0] = state.pos_x + lx * cos_yaw - ly * sin_yaw;
        state.wheel_positions[w][1] = state.pos_y + lx * sin_yaw + ly * cos_yaw;
        state.wheel_positions[w][2] = state.pos_z;
    }
}

} // namespace

double original_neutral_steer_yaw_snap(double yaw, double speed) noexcept {
    // 0x408982..0x408a50. max_steps = chop(speed * [0x45c470] / [+0x8b8]) with
    // [0x45c470] = 3000.0 and [+0x8b8] = 120; the fixed-point yaw divides by
    // [0x45c468] (the float-pi double) and [0x45c3f0] = 2.0, scales by
    // [0x45c3b0] = 65536.0 through the chop helper, and converts back with
    // [0x45c460] = 6.283185308. __ftol truncates toward zero and the original
    // yaw is not wrapped between snaps (captured range -0.325..6.56), so a
    // slightly negative yaw rounds up.
    const std::int32_t max_steps =
        static_cast<std::int32_t>(std::floor(speed * 3000.0 / 120.0));
    const std::int32_t theta_fixed =
        static_cast<std::int32_t>(
            std::trunc((yaw / formats::original_angle_pi / 2.0) * 65536.0)) &
        0xFFFF;
    const std::int32_t q = theta_fixed & 0x7FF;
    std::int32_t dq = (q <= 1023) ? -q : (2048 - q);
    dq = std::clamp(dq, -max_steps, max_steps);
    // AND at 0x4089ee precedes the adjustment. 0x408a1c..22 loads
    // the full sum into the FPU, including 65536 for one update.
    const std::int32_t snapped = theta_fixed + dq;
    return (static_cast<double>(snapped) / 65536.0) * kOriginalTwoPiBack;
}

void latch_original_vehicle_controls(OriginalVehicleState& state,
                                     OriginalVehicleInput requested_input) noexcept {
    const float steer = std::isfinite(requested_input.steering)
        ? std::clamp(requested_input.steering, -1.0F, 1.0F)
        : 0.0F;
    const float throttle = std::isfinite(requested_input.throttle)
        ? std::clamp(requested_input.throttle, -1.0F, 1.0F)
        : 0.0F;
    // FUN_0040d2b0 (0x40d2b0..0x40d370): the steering TARGET `+0x8a8`
    // (0x40d2c2) and the throttle target `+0xb78` (0x40d2c8) are stored on
    // EVERY latch call, before the `+0x7a5` airborne test at 0x40d2ce.
    // With the recovery counter `+0x878` active, the latched smoothing is
    // blended with the previous value and the throttle is scaled toward
    // arg / 6 by the recovery alpha `+0x880` (observed: oil hit on course
    // 23, throttle_smoothed 1.0 -> 0.1667). The smoothed steering
    // `+0x894` is written only when NOT airborne; `+0x7a5 == 0`
    // (airborne) leaves it untouched.
    state.ctrl_steer_target = steer;
    state.ctrl_throttle_target = throttle;
    state.ctrl_buttons = state.ctrl_buttons_target = requested_input.buttons;
    if (state.recovery_timer > 0) {
        // 0x40d2e2..e8 and 0x40d331..3b each spill +880 to a DWORD
        // before blending. The traction calculation still uses the QWORD.
        const double alpha = static_cast<float>(state.recovery_alpha);
        if (state.contact_state != GroundContactState::airborne) {
            state.ctrl_steer = static_cast<float>(
                (1.0 - alpha) * steer + alpha * state.ctrl_steer);
        }
        state.ctrl_throttle = static_cast<float>(
            (1.0 - alpha) * throttle + (throttle / 6.0) * alpha);
    } else {
        if (state.contact_state != GroundContactState::airborne) {
            state.ctrl_steer = steer;
        }
        state.ctrl_throttle = throttle;
    }
}

void apply_original_finish_lock(OriginalVehicleState& state) noexcept {
    // 0x4084df jumps directly here for inactive cars. The three stores at
    // 0x408515..0x408521 precede the active-car check at 0x408527.
    if (state.finish_lock) {
        state.ctrl_steer = 0.0F;
        state.ctrl_throttle = 0.0F;
        state.ctrl_buttons = 0;
    }
}

bool step_original_vehicle_motion(OriginalVehicleState &state, OriginalVehicleInput requested_input,
                                  const OriginalVehicleParameters &params,
                                  const CourseCollisionWorld &world, ControlPoll poll,
                                  std::uint8_t *fun_protection) noexcept {
    if (!std::isfinite(state.pos_x) || !std::isfinite(state.pos_y) ||
        !std::isfinite(state.pos_z) || !std::isfinite(state.vel_x) ||
        !std::isfinite(state.vel_y) || !std::isfinite(state.vel_z) ||
        !std::isfinite(state.yaw) || !std::isfinite(state.pitch) ||
        !std::isfinite(state.roll)) {
        return false;
    }

    state.fun_self_source_this_tick = false;
    state.fun_shield_block_position.reset();

    // FUN_0040ef00 consumes one protection charge for damage in (15, 1000).
    // A blocked hit leaves health and the self-damage latch untouched. Callers
    // here are self-sourced (lava, type-2 hazard, Time Trial hazards).
    const auto self_damage = [&](std::int32_t amount) {
        apply_fun_self_sourced_damage(state, fun_protection, amount);
    };

    // 0. Control sampling (every 6 ticks in FUN_00447f50 -> FUN_0040d2b0).
    if (sample_controls(poll, state.tick)) {
        latch_original_vehicle_controls(state, requested_input);
    }

    apply_original_finish_lock(state);

    state.barrier_collided_this_tick = false;
    state.barrier_sound_this_tick = false;
    state.hazard_sound_count = 0U;
    // 0x409577..0x4095ab decrements both signed timers even below zero.
    state.barrier_sound_cooldown = wrap_sub_i32(state.barrier_sound_cooldown, 1);
    state.collision_spark_this_tick = false;
    state.collision_spark_cooldown = wrap_sub_i32(state.collision_spark_cooldown, 1);

    // 1. FUN_00408590 dynamics integration.
    state.surface_index = (state.face_flags & 1U) ? 1 : 0;
    const auto surface = world.surface_params(state.surface_index);
    // FUN_00408590 0x4085c2..0x40861b mutates the stored controls before
    // surface scaling. EMP activation from projectiles remains unimplemented.
    state.emp.apply_controls(state.ctrl_throttle, state.ctrl_steer);
    // 0x40861b: `+0x898 *= factor` is stored back every tick, so off-road the
    // latched throttle decays (0.8^k) until the next 6-tick input latch
    // (observed in the course 8 off-road capture: deceleration grows within
    // each 6-tick cycle and resets at the latch).
    state.ctrl_throttle = static_cast<float>(
        static_cast<double>(state.ctrl_throttle) *
        static_cast<double>(surface.throttle_factor));
    double ctrl_throttle_eff = static_cast<double>(state.ctrl_throttle);
    double ctrl_steer_eff = static_cast<double>(state.ctrl_steer);

    // FUN_00408590 0x408629..0x408688: the active driver power-up
    // decrements first, then applies acceleration along the current heading.
    if (state.booster_timer > 0) {
        --state.booster_timer;
        state.vel_x += static_cast<double>(state.booster_accel) * state.forward_x /
                       static_cast<double>(kOriginalIntegrationDivisor);
        state.vel_y += static_cast<double>(state.booster_accel) * state.forward_y /
                       static_cast<double>(kOriginalIntegrationDivisor);
    } else {
        state.booster_accel = 0.0F;
    }

    // 0x40868e..0x4086ed: the booster push. While `+0xa54 > 0` the planar velocity
    // gains `push_vec * (counter / 120)` and the counter decrements (the counter
    // value before the decrement is used).
    if (state.push_ticks > 0) {
        const double scale = static_cast<double>(state.push_ticks) / kOriginalIntegrationDivisor;
        --state.push_ticks;
        state.vel_x += static_cast<double>(state.push_vec[0]) * scale;
        state.vel_y += static_cast<double>(state.push_vec[1]) * scale;
    }

    state.speed = std::sqrt(state.vel_x * state.vel_x +
                            state.vel_y * state.vel_y +
                            state.vel_z * state.vel_z);
    state.speed_negative = false;

    double lat_threshold = 0.0;
    if (state.recovery_timer > 0) {
        --state.recovery_timer;
        state.grip_state = 0U;
        state.recovery_alpha = std::min(
            1.0, (2.0 * static_cast<double>(state.recovery_timer)) /
                     (1.5 * static_cast<double>(kOriginalIntegrationDivisor)));
        lat_threshold =
            (params.max_lat_accel / (4.0 * state.recovery_alpha + 1.0)) *
            static_cast<double>(surface.traction_factor);
    } else if (state.spin_active) {
        // 0x408803..0x408866 (+0x888 set by a type-5 hazard): lateral threshold
        // scaled by 0.1, the stored throttle scaled by 0.1 / speed (x20 at
        // speed <= 0.05) every tick, and the smoothed steering forced to +0x88c.
        state.recovery_alpha = 0.0;
        // 0x408825 compares the unrounded QWORD. Only the division path
        // spills speed to a DWORD (0x408838) and reloads the binary32
        // factor at 0x45c3a8. Keep the quotient wide until 0x40885a.
        constexpr double spin_factor = static_cast<double>(0.1F);
        lat_threshold = params.max_lat_accel * spin_factor;
        const double scale = state.speed > 0.05
            ? spin_factor / static_cast<float>(state.speed) : 20.0;
        state.ctrl_throttle = static_cast<float>(state.ctrl_throttle * scale);
        ctrl_throttle_eff = static_cast<double>(state.ctrl_throttle);
        state.ctrl_steer = state.oil_spin_dir;
        ctrl_steer_eff = static_cast<double>(state.oil_spin_dir);
        if (state.contact_state == GroundContactState::airborne) {
            ctrl_throttle_eff = 0.0;
        }
    } else {
        // 0x40886e..0x408871: +0x860 takes the traction factor even in flight.
        state.recovery_alpha = 0.0;
        lat_threshold =
            params.max_lat_accel * static_cast<double>(surface.traction_factor);
    }
    if (state.airborne_flag != 0U) {
        // 0x409142 (0x40913e..0x409147): while the contact byte `+0x7a5` is 0
        // (airborne), the STORED smoothed throttle `+0x898` is zeroed, not
        // just this tick's drive value. Because `+0x898` is only refreshed by
        // the 6-tick input latch (FUN_00447f50 -> FUN_0040d2b0), the drive
        // stays off after touchdown until the next latch tick (course 24
        // original capture: throttle_smoothed 0.000 from the hop through the
        // landing ticks 198..203 and back to 1.000 at the 204 latch).
        state.ctrl_throttle = 0.0F;
        ctrl_throttle_eff = 0.0;
    }
    state.lateral_threshold = lat_threshold;

    // 0x408883..0x40897c: theme-9 (volcanic) off-road periodic effect.
    // This is the block the native was missing on course 27; the original does
    // switch +0x7c8 to 1 on the flagged volcanic face (FUN_0040a0a0
    // 0x40a64a..0x40a666; the fallback clears +0xa15 at 0x40a637), so the
    // former "original keeps surface_layer = 0"
    // reading was a misreading of the separate +0x7b8 layer field. The
    // divergence comes from this effect, not from the surface index itself:
    //   CMP [0x7c8],0 ; JZ skip
    //   CMP [0xa10],9 ; JNZ skip          (course theme 9)
    //   CMP [0x890],0 ; JG apply_only
    //   CMP [0x7a5],0 ; JZ apply_only     (grounded)
    //   FLD [0x738]; FADD [0x740]; FMUL [0x45c3b0] (65536.0); __ftol
    //   u = eax & 0xff
    //   [0x890] = (120 * (u + 0x40)) / 800
    //   FUN_0040ef00(2, [0xaa4])          -> health -= 2
    //   FUN_0040d190(((u + 0x100) * 0.88 / 800) * speed / 3)
    //   [0x88c] = (signed)(u - 0x80) / 2000
    // apply_only:
    //   DEC [0x890]; [0x894] += [0x88c]
    // The "random" byte is velocity-derived, not an RNG draw: on the retained
    // course-27 capture u = int32((planar_vx + planar_vy) * 65536) & 0xff
    // reproduces the observed 18/11/20-tick timers and +-0.032/0.054/0.0145
    // steering kicks exactly. FUN_0040d190 stores
    // `vel_z = dot(forward, planar_vel) * sin(pitch) + arg`, so the same block
    // also produces the observed 0.0008 m lava hop at tick 629.
    if (state.surface_index != 0 && world.course_theme() == 9U) {
        if (state.oil_spin_timer < 1 && state.airborne_flag == 0U) {
            const std::int32_t raw =
                static_cast<std::int32_t>((state.vel_x + state.vel_y) * 65536.0);
            const std::uint32_t u = static_cast<std::uint32_t>(raw) & 0xffU;
            state.oil_spin_timer =
                (kOriginalIntegrationDivisor * (static_cast<std::int32_t>(u) + 0x40)) /
                800;
            // FUN_0040ef00(2, +0xaa4): +0x908 (health) -= 2; +0xb0c = 40,
            // +0xb90 = 2, +0xa0c = own participant and +0x9ec is set only
            // when the resulting health is negative.
            self_damage(2);
            // 0x40891b..0x40893f spills speed to a DWORD but keeps the
            // intermediate factor on the x87 stack until the call.
            const double factor = static_cast<double>(u + 0x100U) * 0.88F / 800.0;
            state.launch_vertical(static_cast<float>(
                factor * static_cast<float>(state.speed) / 3.0));
            state.oil_spin_dir =
                static_cast<float>(static_cast<std::int32_t>(u) - 0x80) / 2000.0F;
        }
        --state.oil_spin_timer;
        state.ctrl_steer = state.ctrl_steer + state.oil_spin_dir;
        ctrl_steer_eff = static_cast<double>(state.ctrl_steer);
    }

    // Self-centering 1/32 quadrant snap when steering is neutral (0x408982).
    // The x86 block (0x408982..0x408a50) gates on steer_target (+0x8a8)
    // == 0.0f AND steer_smoothed (+0x894) == 0.0f (two FCOMPs against
    // [0x45c358] = 0.0f); there is no airborne and no speed check. Because
    // FUN_0040d2b0 latches the target on every call while the smoothed value
    // only updates when grounded, an airborne car whose 6-tick window
    // switches to a nonzero steering input stops snapping (course-10 bridge
    // telemetry: the yaw freezes the tick the span turns while airborne at
    // tick 2748), while an airborne car whose window holds neutral steering
    // keeps snapping (course-4 ramp+booster jump: the post-touchdown bounce
    // steps -124, -121, -121, -120, -110 fixed units per tick and freezes
    // exactly on the grid point, telemetry 1.02700013762354 ->
    // 0.981747704375). The earlier native airborne gate froze the yaw one
    // step in (rel_yaw divergence 0.0232 > 0.02 at the first post-touchdown
    // tick). With max_steps <= 0 the original still rewrites yaw as the
    // quantized, wrapped grid value (dq == 0), so the speed early-out is
    // dropped as well.
    // 0x408a46..0x408a97: the pitched forward refresh runs ONLY on the
    // neutral-steering snap path. The active-steering gate at 0x408993
    // (either steer_target or steer_smoothed nonzero) jumps straight to
    // 0x408aa1, skipping this block, so during a turn +0x750/+0x758 keep
    // their previous stored value: the Branch A steered path stores the
    // UNPITCHED (cos yaw, sin yaw) at 0x4090c8..0x4090de and Branch B
    // re-stores the pitched triple at 0x4091f0..0x409231. Instrument
    // capture on course 4 (qa-io/sf_trace.txt, original-sfmin run): at
    // tick 823 the original's [esp+0x40] slope force is -0.869418128,
    // matching the unpitched-forward prediction -0.869418098 (3.0e-08)
    // while the pitched prediction gives -0.852611718; over the whole
    // turn window 823-833 the unpitched prediction tracks the capture at
    // 3-6e-08.
    if (state.barrier_pose == BarrierPose::valid && ctrl_steer_eff == 0.0 &&
        static_cast<double>(state.ctrl_steer_target) == 0.0) {
        state.yaw = original_neutral_steer_yaw_snap(state.yaw, state.speed);
        refresh_pitched_forward(state);
    }

    // Speed-dependent steering attenuation (0x408aa1..0x408b55).
    const double speed_ratio =
        (params.nominal_speed > 0.0F)
            ? std::min(1.0, state.speed / static_cast<double>(params.nominal_speed))
            : 0.0;
    const double k_steer = speed_ratio * 0.5 + (1.0 - speed_ratio) * 1.2;
    const double delta = ctrl_steer_eff *
                         static_cast<double>(params.steer_sensitivity) *
                         static_cast<double>(kSteerDegToRadNegative) * k_steer;
    // 0x408b04..0x408b22: the visual steering angle `+0x778` is the same
    // product but over the latched steering TARGET `+0x8a8`, not the smoothed
    // `+0x894`, so it tracks the current 6-tick input even while airborne.
    state.visual_steer_angle = static_cast<float>(
        // FSTP DWORD at 0x408b08 rounds the visual coefficient only.
        static_cast<double>(static_cast<float>(k_steer)) *
        params.steer_sensitivity * state.ctrl_steer_target * kSteerDegToRadNegative);
    // In AsphaltDuell.exe FUN_00408590 at VA 0x408b39:
    // flds 0x7d0(%esi); fsubs 0x7cc(%esi) computes (field_7d0 - field_7cc),
    // which is the model-derived wheelbase from DAT mesh contact anchors.
    const double wheelbase =
        (params.model_contact_anchors && params.model_contact_anchors->wheelbase > 0.0F)
            ? params.model_contact_anchors->wheelbase
            : static_cast<double>(params.front_axle_offset) - params.rear_axle_offset;
    // 0x408b39..0x408b51: FSUB and FDIV precede the single DWORD
    // store. Both turning branches reload this rounded radius.
    const double radius = delta == 0.0 ? 0.0 : store_x87_float(
        static_cast<long double>(wheelbase) / delta);

    // Exact [esp+0x40] slope drive-force (0x408b55..0x408c28).
    double slope_force = 0.0;
    if (state.contact_state != GroundContactState::airborne &&
        state.slope_magnitude != 0.0F) {
        const double az = static_cast<double>(state.slope_azimuth);
        // 0x408bbe..0x408bd0: f_mag = (gravity * mass) * slope, all DWORD operands,
        // then `fstp DWORD [esp+0x20]`: the product is stored as float.
        const double f_mag = static_cast<float>(static_cast<double>(params.gravity_scale) *
                                                static_cast<double>(params.mass_scale) *
                                                static_cast<double>(state.slope_magnitude));
        const double cos_az = std::cos(az);
        const double sin_az = std::sin(az);
        const double t1 =
            (sin_az * state.forward_y + cos_az * state.forward_x) * f_mag;
        const double steered = state.yaw + delta;
        const double t2 =
            (sin_az * std::sin(steered) + cos_az * std::cos(steered)) * f_mag;
        slope_force = 0.5 * (t1 + t2);
    }

    // 0x408c8a..0x4093da divides by +0x8b8 at each integration site.
    // A rounded reciprocal or a combined velocity scale changes the next
    // steering request on shallow turns (MCR-14-CPU, rematch tick 2028).
    // Aerodynamic cubic drag & rolling resistance (0x408c28..0x408db5).
    const double v = state.speed;
    const double f_drag =
        (state.contact_state != GroundContactState::airborne && state.recovery_timer == 0)
            ? (params.k_drag * v * v * v + params.k_roll)
            : (params.k_drag * v * v * v / 5.0);
    double dv_loss =
        (f_drag / kOriginalIntegrationDivisor) * static_cast<double>(surface.drag_factor);
    // 0x408c8e..0x408cd9: with the glue flag `+0x7a6` set (type-1 record, kind
    // 11) the per-tick loss gains 2 * v^5 *without* the 1/120 scaling, so the car
    // loses almost all its speed in one tick.
    if (state.glue_active) {
        dv_loss += 2.0 * v * v * v * v * v;
    }
    // 0x408cdd..0x408d05: with the finish lock `+0xad3` set the loss gains
    // `+0x848 * 0.5 / 120` (drive power `+0x848` = top speed) and +0x874/+0x870 are cleared.
    // Verified against the original one-lap capture: seeded at record 3300 native matches the
    // original speed to 4 decimals over 150 ticks only with this term (MCR-10-RACE-LIFECYCLE.md).
    if (state.finish_lock) {
        state.booster_timer = 0;
        state.booster_accel = 0.0F;
        dv_loss += params.top_speed * 0.5 / kOriginalIntegrationDivisor;
    }
    // No extra wall-contact drag: an earlier native 2*v^5 term for
    // `wall_drag_active` was not in the original. Without it a 360-tick course-0
    // wall run (two impacts, ~200 ticks of wall contact) matches the original
    // QA capture to 5e-6 (MCR-10-RACE-LIFECYCLE.md); with it speed diverged by
    // 0.36 at tick 216. The flag is kept for state-digest compatibility only.
    if (state.contact_state != GroundContactState::airborne && delta != 0.0) {
        // 0x408d26..3d consumes FSIN directly in the speed product.
        const auto sine = std::sin(static_cast<long double>(delta));
        dv_loss += static_cast<double>(std::abs(sine) * v) / kOriginalIntegrationDivisor;
    }
    dv_loss = std::min(v, dv_loss);
    if (v > 0.0) {
        // FDIV, then a separate FMUL/FSUBR on each component (0x408d81..db5).
        const double fraction = dv_loss / v;
        state.vel_x -= state.vel_x * fraction;
        state.vel_y -= state.vel_y * fraction;
    }

    // Vertical velocity & gravity (0x408dbb..0x408e1d).
    const double dt_scale = static_cast<double>(params.dt_scale);
    state.vel_z -=
        (static_cast<double>(params.gravity_scale) *
         static_cast<double>(params.mass_scale) / kOriginalIntegrationDivisor) *
        dt_scale;
    state.pos_z += (state.vel_z * dt_scale) / kOriginalIntegrationDivisor;

    // Lateral acceleration candidate & grip loss (0x408e23..0x408ea4).
    if (state.grip_state != 0U &&
        state.contact_state != GroundContactState::airborne) {
        const double theta_steered = state.yaw + delta;
        const double v_lat_cand =
            -std::sin(theta_steered) * state.vel_x +
            std::cos(theta_steered) * state.vel_y;
        const double a_lat =
            (static_cast<double>(kOriginalIntegrationDivisor) * v_lat_cand) /
            4.0;
        state.lat_accel = static_cast<float>(a_lat);
        if (std::abs(a_lat) > lat_threshold) {
            state.grip_state = 0U;
        }
    }

    const double dv_drive =
        (ctrl_throttle_eff * params.top_speed + slope_force) / kOriginalIntegrationDivisor;

    if (state.barrier_pose != BarrierPose::valid) {
        // A cancelled barrier normal leaves the vertical integration above
        // intact. Hold the last finite horizontal pose until ground contact.
        state.vel_x = state.vel_y = 0.0;
    } else if (state.grip_state != 0U &&
        state.contact_state != GroundContactState::airborne) {
        // Branch A: Full-Grip ICR circular arc orbit (0x408ecc..0x409108).
        state.vel_x += dv_drive * state.forward_x;
        state.vel_y += dv_drive * state.forward_y;
        // Two products and a sum before the square root at 0x408f5a.
        double horiz_speed = std::sqrt(state.vel_x * state.vel_x + state.vel_y * state.vel_y);
        if (state.vel_x * state.forward_x + state.vel_y * state.forward_y < 0.0) {
            horiz_speed = -horiz_speed;
        }
        state.speed = std::abs(horiz_speed);
        // 0x408f6d..0x408fc5: the sign flip only runs when the steering angle is
        // non-zero (the zero-delta path jumps to 0x40910d), so straight reverse
        // driving reports a positive +0x730 (course 23 reverse capture).
        // 0x408f63 / 0x408b2c: the zero test is an exact `fcomp` against 0.0 on delta
        // (`[esp+0x18]`), not a tolerance. A tiny nonzero delta (for example during
        // oil or recovery blending) takes the steered branch in the original.
        state.speed_negative = (delta != 0.0) && horiz_speed < 0.0;
        if (delta != 0.0) {
            const double d_theta = (horiz_speed * dt_scale) / kOriginalIntegrationDivisor / radius;
            const double cx = state.pos_x + radius * state.forward_y;
            const double cy = state.pos_y - radius * state.forward_x;
            const double dx = state.pos_x - cx;
            const double dy = state.pos_y - cy;
            const double c = arc_cosine(-d_theta);
            const double s = static_cast<double>(std::sin(-static_cast<long double>(d_theta)));
            // 0x40905d..0x40909c stores both rotated offsets as QWORDs
            // before adding the centre. Cancellation on nearly straight
            // arcs is observable in the next computer steering request.
            state.pos_x = cx + (dx * c - dy * s);
            state.pos_y = cy + (dy * c + dx * s);
            state.yaw = state.yaw + d_theta;
            // 0x4090c8..0x4090de: Branch A stores the UNPITCHED forward and
            // does not touch +0x760 (fwd_z keeps its previous value).
            const auto heading = original_heading(state.yaw);
            state.forward_x = static_cast<double>(heading.x);
            state.forward_y = static_cast<double>(heading.y);
            state.vel_x = horiz_speed * state.forward_x;
            state.vel_y = horiz_speed * state.forward_y;
        } else {
            state.pos_x += state.vel_x / kOriginalIntegrationDivisor * dt_scale;
            state.pos_y += state.vel_y / kOriginalIntegrationDivisor * dt_scale;
        }
        state.slip_ratio = 0.0F;
    } else {
        // Branch B: Sliding / Airborne dynamics (0x40913e..0x4093eb).
        // Unlike Branch A (0x408fbe), [esi+0x730] stays unsigned (state.speed >= 0);
        // reverse sign is applied once via throttle_dir ([esi+0x7a4]) at 0x4091b8.
        // 0x409185..0x4091b1 update throttle_dir from the smoothed throttle and
        // 0x4091f0..0x409231 refresh the pitched forward EVERY Branch B tick;
        // only the d_yaw formula (0x409159..0x409177) is gated on delta != 0.
        double d_yaw = 0.0;
        // 0x409148..0x40914e: exact zero test on delta (see the Branch A note).
        if (delta != 0.0) {
            d_yaw = (state.speed / kOriginalIntegrationDivisor / radius) * kSlideYawMultiplier;
        }
        if (ctrl_throttle_eff > 0.0) {
            state.throttle_dir = 0U;
        } else if (ctrl_throttle_eff < 0.0) {
            state.throttle_dir = 1U;
        }
        if (state.throttle_dir != 0U) {
            d_yaw = -d_yaw;
        }
        state.yaw = state.yaw + d_yaw;
        refresh_pitched_forward(state);

        state.vel_x += dv_drive * state.forward_x;
        state.vel_y += dv_drive * state.forward_y;

        {
            const double lat_nx = -state.forward_y;
            const double lat_ny = state.forward_x;
            const double v_lat = lat_nx * state.vel_x + lat_ny * state.vel_y;
            const double max_lat_dv = (lat_threshold / 5.0) / kOriginalIntegrationDivisor;
            // FUN_00408590 0x4092d7..0x4092f9: +0xa00 (slip_ratio) is fabs(ratio)
            // while +0xb88 (lat_accel) keeps the signed ratio divided by 4.0.
            const double signed_slip =
                (max_lat_dv > 0.0) ? (v_lat / max_lat_dv) : 0.0;
            state.slip_ratio = static_cast<float>(std::abs(signed_slip));
            state.lat_accel = static_cast<float>(signed_slip / 4.0);

            // 0x4092c9..0x409328: publish grip before the contact
            // gate at 0x40934a. Only the friction impulse needs ground.
            state.grip_state = std::abs(v_lat) < max_lat_dv ? 1U : 0U;
            if (state.contact_state != GroundContactState::airborne) {
                double dv_friction = std::min(std::abs(v_lat), max_lat_dv);
                if (v_lat > 0.0) {
                    dv_friction = -dv_friction;
                }
                state.vel_x += dv_friction * lat_nx;
                state.vel_y += dv_friction * lat_ny;
            }
        }

        state.pos_x += state.vel_x / kOriginalIntegrationDivisor * dt_scale;
        state.pos_y += state.vel_y / kOriginalIntegrationDivisor * dt_scale;
    }

    const double v_forward =
        state.forward_x * state.vel_x + state.forward_y * state.vel_y;
    state.signed_speed = static_cast<float>(v_forward);
    state.speed_2d = static_cast<float>(std::hypot(state.vel_x, state.vel_y));
    // FUN_00408590 0x4093ec..0x409434: +0x790 += float(dot(+0x750, +0x738) /
    // (2 * +0x8b8 * +0x7e8)); never wrapped.
    state.wheel_spin += static_cast<float>(
        v_forward / (2.0 * static_cast<double>(params.wheel_radius) *
                     static_cast<double>(kOriginalIntegrationDivisor)));

    // FUN_0040c850 at 0x409537 transforms the local +Z basis vector into
    // vehicle up and writes the three DWORDs at car +0x798. This occurs after
    // the dynamics update and before the type-3/type-4 object contact loop.
    // The object contact pass later in this tick reads the same stored vector,
    // even if ground contact changes pitch or roll in between.
    state.movement_rotation = original_vehicle_rotation_matrix(state);
    const auto& contact_rotation = *state.movement_rotation;
    state.original_contact_up = {contact_rotation[0U][2U],
                                 contact_rotation[1U][2U],
                                 contact_rotation[2U][2U]};
    state.original_contact_up_valid = true;

    // FUN_00408470 0x408539..0x408576 (after FUN_00408590 / FUN_00408230): every
    // type-3 / type-4 record is tested with FUN_0040cf60 (object radius 0.1) and
    // FUN_0040e480 arms the push: A = 30 (type 3) or -20 (type 4),
    // with binary32 stores of squared drag and amplitude at 0x40e4cc/0x40e4ea.
    for (const auto& hazard : world.hazards()) {
        if (hazard.record_type != 3U && hazard.record_type != 4U) continue;
        const auto mode = hazard.record_type == 3U ? -1 : 1;
        if (!original_object_contact(state, params, hazard.x, hazard.y, hazard.z,
                                     0.1, true, mode, -1)) continue;
        const double magnitude = hazard.record_type == 3U ? 30.0 : -20.0;
        const float k2 = static_cast<float>(params.k_drag * params.k_drag);
        double amplitude = static_cast<float>(magnitude * k2 * 18.0 + magnitude / 2.0);
        state.push_ticks = static_cast<std::int32_t>(kOriginalIntegrationDivisor);
        if (world.course_theme() == 5U) {
            // 0x40e4ee..0x40e539 shortens the timer but keeps the full divisor.
            amplitude *= 2.0;
            state.push_ticks /= 3;
        }
        const auto impulse = [amplitude](float direction) {
            return static_cast<float>(amplitude * direction / kOriginalIntegrationDivisor);
        };
        state.push_vec = {impulse(hazard.dx), impulse(hazard.dy), impulse(hazard.dz)};
    }

    // Original movement writes the source before the ground/contact pass.
    record_original_low_health_emitter(state, params);

    // End-of-dynamics bookkeeping (FUN_00408590 tail, 0x409554..0x409571 and
    // 0x409542..0x409585): the type-2 cooldown `+0x7a8` counts down once per tick,
    // and `+0x889 = +0x888`, then `+0x888 = 0`. Both run before the car-to-car
    // pass and the contact phase; the object pass re-asserts the spin flag.
    if (state.hazard_cooldown > 0) --state.hazard_cooldown;
    state.spin_prev = state.spin_active;
    state.spin_active = false;
    state.glue_prev = state.glue_active;  // 0x409542 / 0x40955a, cleared at 0x4095c7
    state.glue_active = false;

    // 2. FUN_00408230 produces four transformed anchors; FUN_004083f0 reduces
    // their XY coordinates to the exact ground-query candidate AABB.
    // This is the only write of the anchors in a tick (call at 0x408534):
    // FUN_0040b460 emits from them after contact without recomputing.
    state.prev_wheel_positions = state.wheel_positions;
    update_wheel_positions(state, params);
    state.wheel_positions_valid = true;
    return true;
}

bool step_original_vehicle(
    OriginalVehicleState& state,
    OriginalVehicleInput requested_input,
    const OriginalVehicleParameters& params,
    const CourseCollisionWorld& world,
    SkidMarkPool* skid_marks,
    OriginalSmokePool* smoke_pool,
    bool latch_input_every_6_ticks,
    std::uint8_t* fun_protection) noexcept {
    // Standalone callers do not have the Fun lifecycle that precedes split motion.
    advance_fun_damage_clock(state);
    if (!step_original_vehicle_motion(state, requested_input, params, world,
                                      latch_input_every_6_ticks, fun_protection)) {
        return false;
    }
    step_original_vehicle_contact(state, params, world, skid_marks, smoke_pool, fun_protection);
    return true;
}

} // namespace mcr::simulation
