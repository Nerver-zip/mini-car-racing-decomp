#include "mcr/simulation/deterministic_math.hpp"
#include "damage.hpp"
#include "height.hpp"
#include "numeric.hpp"

#include "mcr/audio/sound_event.hpp"
#include "mcr/simulation/original_object_contact.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace mcr::simulation {

using physics::HeightQuery;
using physics::apply_fun_self_sourced_damage;
using physics::kOriginalRandomMaximum;
using physics::store_x87_float;
using physics::triangle_height;

namespace {

constexpr float kAirbornePitchRateNumerator = 0.47123888F;

} // namespace

// FUN_00409650 is called for inactive participants too; use the anchors
// retained by the last active transform when building its candidate list.
static void original_barrier_pass(
    OriginalVehicleState& state, const OriginalVehicleParameters& params,
    const CourseCollisionWorld& world, const std::vector<std::uint32_t>& barrier_candidates,
    std::uint8_t* fun_protection) noexcept {
    const auto& faces = world.faces();
    const auto& verts = world.vertices();
    const auto self_damage = [&](std::int32_t amount) {
        if (fun_protection && *fun_protection && amount > 15 && amount < 1000) {
            *fun_protection = 0U;
            state.fun_shield_block_position = std::array<float, 2U>{
                static_cast<float>(state.pos_x), static_cast<float>(state.pos_y)};
            return;
        }
        // Source per FUN_00409650 0x409cfb..0x409d05: the last hit source inside
        // the 40-tick window, otherwise the car itself.
        const std::int32_t source = fun_barrier_damage_source(state);
        state.current_health = std::bit_cast<std::int32_t>(
            std::bit_cast<std::uint32_t>(state.current_health) - static_cast<std::uint32_t>(amount));
        record_fun_damage_penalty(state, source, state.fun_self_index);
        if (source == state.fun_self_index) state.fun_self_source_this_tick = true;
    };
    // 4. FUN_00409650 Barrier / Road Edge Collision (neighbor < 0 on same layer).
    // Pinned AsphaltDuell.exe VA 0x409650..0x409ee0:
    // Transforms candidate boundary edges into the vehicle's oriented coordinate
    // frame, scaled by params.aspect_scale (1.5F) along forward_x/forward_y.
    // Accumulates contact normals across all colliding edges before applying a
    // composite position correction and reflected restitution velocity response.
    state.wall_drag_active = 0U;
    // Match the FSTP DWORD boundaries of 0x409685..0x409a86. Keep
    // arithmetic between stores wider than the values on the stack.
    const auto stored = [](double v) { return static_cast<double>(static_cast<float>(v)); };
    const double r_sq = stored(static_cast<double>(params.bounding_radius) * params.bounding_radius);
    const double aspect = static_cast<double>(params.aspect_scale);
    const double fx = stored(state.forward_x), fy = stored(state.forward_y);
    const double car_x = stored(state.pos_x), car_y = stored(state.pos_y);

    double accum_x = 0.0;
    double accum_y = 0.0;
    double min_dist_sq = r_sq * 10.0;
    bool collided = false;

    for (const std::uint32_t fi : barrier_candidates) {
        const auto& f = faces[fi];
        if (static_cast<std::int32_t>(f.layer) != state.surface_material) {
            continue;
        }
        for (std::size_t e = 0; e < 3U; ++e) {
            if (f.neighbors[e] >= 0) {
                continue;
            }
            const auto& a = verts[static_cast<std::size_t>(f.vertices[e])];
            const auto& b =
                verts[static_cast<std::size_t>(f.vertices[(e + 1U) % 3U])];

            // Transform relative vertices into car's oriented & aspect-scaled frame
            const double rel_ax = stored(static_cast<double>(a.x) - car_x);
            const double rel_ay = stored(static_cast<double>(a.y) - car_y);
            const double rel_bx = stored(static_cast<double>(b.x) - car_x);
            const double rel_by = stored(static_cast<double>(b.y) - car_y);

            const double long_a = stored((rel_ax * fx + rel_ay * fy) * aspect);
            const double lat_a = stored(rel_ax * fy - rel_ay * fx);
            const double scaled_ax = stored(long_a * fx + lat_a * fy);
            const double scaled_ay = stored(long_a * fy - lat_a * fx);

            const double long_b = stored((rel_bx * fx + rel_by * fy) * aspect);
            const double lat_b = stored(rel_bx * fy - rel_by * fx);
            // The second endpoint stays on the FPU until after subtraction.
            const double edx = stored(long_b * fx + lat_b * fy - scaled_ax);
            const double edy = stored(long_b * fy - lat_b * fx - scaled_ay);
            const double edge_len = stored(dmath::sqrt(edx * edx + edy * edy));
            if (edge_len <= 1e-12) {
                continue;
            }
            const double dir_x = stored(edx / edge_len);
            const double dir_y = stored(edy / edge_len);

            const double proj = stored(-scaled_ax * dir_x - scaled_ay * dir_y);
            double dist_sq = 0.0;
            if (proj < 0.0) {
                dist_sq = scaled_ax * scaled_ax + scaled_ay * scaled_ay;
            } else if (proj > edge_len) {
                const double cx = stored(scaled_ax + edge_len * dir_x);
                const double cy = stored(scaled_ay + edge_len * dir_y);
                dist_sq = cx * cx + cy * cy;
            } else {
                const double cross = stored(std::abs(dir_y * scaled_ax - dir_x * scaled_ay));
                dist_sq = cross * cross;
            }

            dist_sq = stored(dist_sq);
            if (dist_sq < r_sq) {
                const bool height_ok = ((f.flags & 2U) != 0U) ||
                    (std::abs(state.pos_z - state.ground_z) < 0.05);
                if (height_ok) {
                    accum_x = stored(accum_x - dir_x);
                    accum_y = stored(accum_y + dir_y);
                    if (dist_sq < min_dist_sq) {
                        min_dist_sq = dist_sq;
                    }
                    collided = true;
                }
            }
        }
    }

    if (collided) {
        // Transform accumulated composite normal back through vehicle aspect scale
        const double v_long = stored((accum_x * fy + accum_y * fx) * aspect);
        // 0x409a04, 0x409e98..eb2. A non-contact only clears the timer.
        state.barrier_longitudinal = static_cast<float>(v_long);
        state.barrier_seconds = static_cast<float>(state.barrier_seconds +
                                                   1.0 / kOriginalIntegrationDivisor);
        const double v_lat = stored(accum_y * fy - accum_x * fx);
        const double unscaled_x = stored(v_long * fx + v_lat * fy);
        const double unscaled_y = stored(v_long * fy - v_lat * fx);
        const double norm_len = stored(dmath::sqrt(unscaled_x * unscaled_x + unscaled_y * unscaled_y));
        if (std::isfinite(norm_len)) {
            // 0x409a76/82 divide unconditionally, including exact cancellation
            // of opposing edges. Preserve damage and the spark draw. A zero
            // normal leaves a finite rendering anchor until the next ground pass.
            const double nx = norm_len == 0.0 ? 0.0 : stored(unscaled_x / norm_len);
            const double ny = norm_len == 0.0 ? 0.0 : stored(unscaled_y / norm_len);
            if (norm_len == 0.0) state.barrier_pose = BarrierPose::undefined_xy;

            // FUN_00409650 0x409a8a..0x409b91. Position is generated
            // before penetration correction. The Fun coordinator can
            // supply its shared cosmetic stream for this cooldown.
            // +0x730 is signed after a steered full-grip update. The native
            // state keeps its magnitude and sign in separate fields.
            if (!state.speed_negative && state.speed > 1.0 &&
                state.collision_spark_cooldown < 0 && aspect > 0.0) {
                const double along = stored((fy * ny + fx * nx) * params.bounding_radius / aspect);
                const double across = stored((-fx * ny + fy * nx) * params.bounding_radius);
                state.collision_spark_position = {
                    static_cast<float>(car_x - along * fx - across * fy),
                    static_cast<float>(car_y - along * fy + across * fx),
                    static_cast<float>(state.pos_z) + 0.05F,
                };
                state.collision_spark_this_tick = true;
                state.collision_spark_rng =
                    state.collision_spark_rng * 214013U + 2531011U;
                const auto draw = (state.collision_spark_rng >> 16U) & 0x7fffU;
                // 0x409b55..91, signed divisions with +0x8b8 = 120:
                // (120 * draw / 6) / 32767 + 120 / 12.
                state.collision_spark_cooldown = 10 +
                    static_cast<std::int32_t>((draw * 20U) / kOriginalRandomMaximum);
            }

            const double min_dist = stored(dmath::sqrt(min_dist_sq));
            const double depth = stored(params.bounding_radius - min_dist);
            state.pos_x += depth * nx;
            state.pos_y += depth * ny;

            // 0x4099ca stores the norm before the components are narrowed
            // at 0x409bc5/0x409bd7 for the normal projection.
            const double speed = stored(dmath::sqrt(state.vel_x * state.vel_x + state.vel_y * state.vel_y));
            const double vx = stored(state.vel_x), vy = stored(state.vel_y);
            double v_dot_n = 0.0;
            if (speed > 1e-12) {
                v_dot_n = stored((vx * nx + vy * ny) / speed);
                v_dot_n = std::clamp(v_dot_n, -1.0, 0.0);
            }

            // Collision damage, FUN_00409650 0x409c21..0x409d24 (static x86; see
            // analysis/evidence/MCR-13-OPEN-ITEMS-ROUND12.md section 3). The chain is
            // computed with float stores (original_barrier_impact in fun_damage.hpp):
            // strength = clamp(raw / (+0xaa8 / 2) * 1.4f - 0.45f, 0, 1) and
            // damage = ftol(strength * 10 + 0.5). The divisor is read directly as
            // `fld DWORD [esi+0xaa8]` at 0x409ca9. Mapping that field to
            // params.nominal_speed is inferred from one hit (MCR-10-RACE-LIFECYCLE.md).
            if (params.nominal_speed > 0.0F) {
                const auto impact = original_barrier_impact(
                    state.forward_x, state.forward_y, nx, ny, state.vel_x, state.vel_y,
                    params.nominal_speed);
                const float scale = impact.strength;
                // 0x409d29..0x409da7: queue 0x170 only when the previous
                // cooldown is nonpositive and damage strength is positive.
                state.barrier_sound_this_tick =
                    state.barrier_sound_cooldown <= 0 && scale > 0.0F;
                // 0x409db2..0x409dd5 sets the voice's volume byte from the
                // strength: ftol((s * 0.9f + 0.1f) * 255.0f).
                if (state.barrier_sound_this_tick)
                    state.barrier_sound_level = static_cast<std::uint8_t>(
                        (static_cast<double>(scale) *
                             static_cast<double>(0.9F) +
                         static_cast<double>(0.1F)) * 255.0);
                state.barrier_sound_cooldown = 20; // 120 / 6
                // FUN_00409650 passes the car's own +0xaa4 as damage source.
                self_damage(impact.damage);
            }

            // 0x409dda..0x409e92 narrows coefficient, local velocity,
            // and both results before publishing them in QWORD fields.
            const double coeff = stored(0.99F + 0.5 * v_dot_n);
            // 0x409e20 negates the first product before FSUBP.
            // 0x409e52 negates the stored tangent. Moving either FCHS
            // across a subtraction can change a resting car's zero sign.
            const double normal = stored((-(vx * nx) - vy * ny) * coeff);
            const double tangent = -stored((vx * ny - vy * nx) * coeff);
            state.vel_x = stored(normal * nx - tangent * ny);
            state.vel_y = stored(normal * ny + tangent * nx);

            state.grip_state = 0U;
            state.wall_drag_active = 1U;
            state.barrier_collided_this_tick = true;
        }
    } else {
        state.barrier_seconds = 0;
    }
}

bool step_inactive_original_barriers(
    OriginalVehicleState& state, const OriginalVehicleParameters& params,
    const CourseCollisionWorld& world, std::uint8_t* fun_protection) noexcept {
    if (state.car_active || !std::isfinite(state.pos_x) || !std::isfinite(state.pos_y) ||
        !std::isfinite(state.pos_z) || !std::isfinite(state.vel_x) ||
        !std::isfinite(state.vel_y)) return false;
    state.fun_self_source_this_tick = false;
    state.fun_shield_block_position.reset();
    state.barrier_collided_this_tick = false;
    state.barrier_sound_this_tick = false;
    state.collision_spark_this_tick = false;
    if (state.barrier_pose != BarrierPose::valid) return true;
    std::vector<std::uint32_t> candidates;
    if (!world.empty_geometry()) {
        float min_x = static_cast<float>(state.wheel_positions[0][0]);
        float max_x = min_x;
        float min_y = static_cast<float>(state.wheel_positions[0][1]);
        float max_y = min_y;
        for (const auto& anchor : state.wheel_positions) {
            min_x = std::min(min_x, static_cast<float>(anchor[0]));
            max_x = std::max(max_x, static_cast<float>(anchor[0]));
            min_y = std::min(min_y, static_cast<float>(anchor[1]));
            max_y = std::max(max_y, static_cast<float>(anchor[1]));
        }
        world.collect_faces(min_x, min_y, max_x, max_y, candidates);
    }
    original_barrier_pass(state, params, world, candidates, fun_protection);
    return true;
}

// Contact phase of FUN_004201b0 (physics loop after the car-to-car pass):
// candidate faces for the transformed anchors, FUN_0040a0a0 ground contact,
// FUN_00409650 barrier, skid marks and the object pass.
void step_original_vehicle_contact(
    OriginalVehicleState& state,
    const OriginalVehicleParameters& params,
    const CourseCollisionWorld& world,
    SkidMarkPool* skid_marks,
    OriginalSmokePool* smoke_pool,
    std::uint8_t* fun_protection,
    std::size_t emitter_base, WheelEffects wheels) noexcept {
    std::vector<std::uint32_t> ground_candidates;
    if (!world.empty_geometry() && state.barrier_pose == BarrierPose::valid) {
        // FUN_004201b0 (0x42055x..0x4205xx) collects ONE candidate list from
        // the four transformed contact anchors' XY bounds (FUN_004083f0 ->
        // FUN_0044c4c0) and passes that same list to both FUN_0040a0a0
        // (center ground query) and FUN_00409650 (barrier ellipse). The
        // former center-radius barrier broadphase is not the original's.
        float min_x = static_cast<float>(state.wheel_positions[0][0]);
        float max_x = min_x;
        float min_y = static_cast<float>(state.wheel_positions[0][1]);
        float max_y = min_y;
        for (const auto& anchor : state.wheel_positions) {
            const float ax = static_cast<float>(anchor[0]);
            const float ay = static_cast<float>(anchor[1]);
            min_x = std::min(min_x, ax);
            max_x = std::max(max_x, ax);
            min_y = std::min(min_y, ay);
            max_y = std::max(max_y, ay);
        }
        world.collect_faces(min_x, min_y, max_x, max_y, ground_candidates);
    }
    const std::vector<std::uint32_t>& barrier_candidates = ground_candidates;

    // 3. FUN_0040a0a0 3D Ground Contact & Flight State Machine.
    // Match 0x40a0bc..0x40a208: latch prev_ground_z as float32 before scanning
    // overlapping faces, and only replace the selected triangle when another
    // overlapping triangle stays within 0.05000000074505806 (0x45c4c0) of prev_ground_z.
    constexpr double kMultilayerSnapTolerance = 0.05000000074505806;
    state.prev_ground_z = static_cast<double>(static_cast<float>(state.ground_z));

    const auto& verts = world.vertices();
    const auto& faces = world.faces();
    std::int32_t best_face_idx = -1;
    double best_ground_z = -std::numeric_limits<double>::infinity();
    const float px = static_cast<float>(state.pos_x);
    const float py = static_cast<float>(state.pos_y);

    for (const std::uint32_t fi : ground_candidates) {
        const auto& f = faces[fi];
        const auto& v0 = verts[static_cast<std::size_t>(f.vertices[0])];
        const auto& v1 = verts[static_cast<std::size_t>(f.vertices[1])];
        const auto& v2 = verts[static_cast<std::size_t>(f.vertices[2])];
        if (original_car_point_in_triangle_2d(px, py, v0, v1, v2)) {
            const float cand_z_f =
                store_x87_float(triangle_height(HeightQuery::car, px, py, v0, v1, v2));
            const double z = static_cast<double>(cand_z_f);
            if (best_face_idx < 0 ||
                std::abs(z - state.prev_ground_z) < kMultilayerSnapTolerance) {
                best_face_idx = static_cast<std::int32_t>(fi);
                best_ground_z = z;
            }
        }
    }

    // 0x40a263..275 and 0x40a423..435 call the x87 cosine/sine helpers
    // before spilling to DWORD. The float overload can round differently.
    const auto trig = [](double angle) {
        return std::array<double, 2>{store_x87_float(dmath::cos(angle)),
                                     store_x87_float(dmath::sin(angle))};
    };
    const auto [cos_az, sin_az] = best_face_idx >= 0
        ? trig(faces[static_cast<std::size_t>(best_face_idx)].slope_azimuth)
        : std::array<double, 2>{};
    if (best_face_idx >= 0) {
        const auto& f = faces[static_cast<std::size_t>(best_face_idx)];
        state.ground_z = best_ground_z;
        state.last_face_id = state.face_id = f.face_id;
        state.face_flags = f.flags;
        state.surface_material = f.layer;
        state.current_layer = f.layer;
        state.slope_azimuth = f.slope_azimuth;
        state.slope_magnitude = f.slope_magnitude;

        // 0x40a25f..0x40a2f9: trig, forward vector and both atan
        // arguments are individually stored, the dot products are not.
        const double fx = static_cast<float>(state.forward_x);
        const double fy = static_cast<float>(state.forward_y);
        state.target_pitch = -dmath::atan(store_x87_float(
            (fx * cos_az + fy * sin_az) * f.slope_magnitude));
        state.target_roll = -dmath::atan(store_x87_float(
            (fx * sin_az - fy * cos_az) * f.slope_magnitude));
    } else {
        // FUN_0044cf80 interpolates unordered XY to an unordered height.
        // 0x40a5c3..0x40a621 then takes the same fatal path as a fall.
        if (state.barrier_pose == BarrierPose::valid)
            state.ground_z = world.sample_heightfield(state.pos_x, state.pos_y);
        else
            state.barrier_pose = BarrierPose::undefined_ground;
        state.face_id = -1;
        state.face_flags = 0U;
        if (!world.empty_geometry() &&
            (state.barrier_pose == BarrierPose::undefined_ground || state.pos_z < state.ground_z)) {
            // Matches 0x40a5c3..0x40a637: falling below off-mesh heightfield
            // stores the fatal destruction state (+0x908 = -1 at 0x40a621,
            // +0xa0c and +0x9ec bookkeeping at 0x40a62b..0x40a631) for
            // FUN_0040d380 / FUN_0040d380-driven freeze in the coordinator.
            state.current_health = -1;
            state.fun_last_damage_source = state.fun_self_index;
            state.fun_self_damage_penalty = false;
            state.fun_self_source_this_tick = true;
        }
        // 0x40a5c3..0x40a637 (heightfield fallback) NEVER runs the
        // landing/downhill block: 0x40a385..0x40a5c1 (the landing transform,
        // the pos_z = ground_z snap and the vel_z 0.85/1.1 factors) is
        // reachable only through the face-found compare at 0x40a2fd. The
        // fallback stores ground_z, applies the fatal destruction when pos_z
        // is below it, clears the +0xa15 flag at 0x40a637 and falls straight
        // to the common tail, so pos_z keeps its integrated value and the
        // destroyed driver freezes on the next coordinator step
        // (+0x795 == 0 skips the update). The c4-bounce capture shows the
        // original at ticks 2801-2819 frozen at z = 0.0238 / vel_z = -3.2799
        // under the off-map heightfield with health -1 and no landing bounce.
    }

    if (best_face_idx < 0) {
        // Common tail 0x40a63e reached directly from 0x40a637: the existing
        // airborne pitch rate (+0x7bc) is applied to pitch (+0x780) unchanged.
        // No landing block, no rate recompute at 0x40a324..0x40a373, no
        // contact-state transition, no airborne_flag change.
        state.pitch += static_cast<double>(state.airborne_pitch_rate);
    } else if (state.pos_z <= state.ground_z) {
        if (state.contact_state == GroundContactState::airborne) {
            // Landing event (0x40a0a0).
            state.grip_state = 0U;
            state.contact_state = GroundContactState::landing;
            // 0x40a385..0x40a506: the landing angle is the ground slope seen along
            // the velocity direction, ang = -((v . (cos az, sin az)) / |v|) * mag
            // (|v| = 1 when zero), NOT the car's pitch.
            // 0x40a3cc..0x40a4ae: preserve DWORD intermediates
            // including the projection before the restitution average.
            const double hypot_v = store_x87_float(dmath::hypot(state.vel_x, state.vel_y));
            const double v_horiz = hypot_v > 0.0 ? hypot_v : 1.0;
            const float ang = store_x87_float(
                -((static_cast<float>(state.vel_y) * sin_az +
                   static_cast<float>(state.vel_x) * cos_az) / v_horiz) *
                state.slope_magnitude);
            const auto [cp, sp] = trig(ang);
            const double vz = static_cast<float>(state.vel_z);
            const double f7 = store_x87_float(vz * sp + v_horiz * cp);
            const double f8 = store_x87_float(vz * cp - v_horiz * sp) / -3.0F;
            const double projected = store_x87_float(f7 * cp - f8 * sp);
            const double new_horiz = store_x87_float((projected + v_horiz) / 2.0);
            state.vel_z = f7 * sp + f8 * cp;
            state.vel_x = (state.vel_x / v_horiz) * new_horiz;
            state.vel_y = (state.vel_y / v_horiz) * new_horiz;
            state.pitch = static_cast<double>(state.target_pitch);
            state.roll = static_cast<double>(state.target_roll);
        } else {
            // 0x40a508..0x40a52e uses the same binary32 sine and
            // cosine, then stores the vertical slope speed as binary32.
            const double v_slope = -store_x87_float(
                (cos_az * state.vel_x + sin_az * state.vel_y) * state.slope_magnitude);
            if (state.vel_z < v_slope) {
                state.vel_z = v_slope;
                state.pitch = static_cast<double>(state.target_pitch);
                state.roll = static_cast<double>(state.target_roll);
            }
            state.contact_state = GroundContactState::on_ground;
        }
        if (state.vel_z > 0.0) {
            // QWORDs 0x45c4b0 and 0x45c4a8 hold widened binary32 constants.
            state.vel_z *= static_cast<double>(0.85F);
        }
        state.vel_z *= static_cast<double>(1.10F);
        state.pos_z = state.ground_z;
        state.airborne_flag = 0U;
        state.airborne_pitch_rate = 0.0F;
    } else {
        if (state.contact_state != GroundContactState::airborne) {
            const float rate = kAirbornePitchRateNumerator /
                               static_cast<float>(kOriginalIntegrationDivisor);
            // FUN_0040a0a0 airborne-entry block: the rate starts positive and
            // flips when the planar velocity has a positive forward component
            // (0 < vel_y * fwd_y + vel_x * fwd_x), not by signed speed.
            const double fwd_dot = state.vel_y * state.forward_y +
                                   state.vel_x * state.forward_x;
            state.airborne_pitch_rate = (fwd_dot > 0.0) ? -rate : rate;
        }
        state.contact_state = GroundContactState::airborne;
        state.airborne_flag = 1U;
        state.pitch += static_cast<double>(state.airborne_pitch_rate);
    }

    // 0x40a64a..0x40a666 publishes the newly selected face this tick.
    state.surface_index = (state.face_flags & 1U) ? 1 : 0;
    original_barrier_pass(state, params, world, barrier_candidates, fun_protection);

    const auto self_damage = [&](std::int32_t amount) {
        apply_fun_self_sourced_damage(state, fun_protection, amount);
    };
    // Object pass (FUN_0040f900 -> FUN_0040cf60 -> FUN_0040fcd0): a hazard
    // record touching the driver's ellipse and within 0.02 of its up axis acts.
    // Type 0 (kind 10): `+0x878 = 180` recovery; type 2 (kind 12, FUN_0040e550):
    // 20 damage when the cooldown is 0, then cooldown 24. Types 1 and 5 have
    // known stores (`+0x7a6`, spin) but unverified consumers and are skipped.
    const auto recovery_before_hazards = state.recovery_timer;
    const auto emit_hazard_sound = [&](audio::SoundId id) {
        if (state.hazard_sound_count < state.hazard_sounds_this_tick.size())
            state.hazard_sounds_this_tick[state.hazard_sound_count++] = id;
    };
    if (!world.hazards().empty()) {
        for (const auto& hazard : world.hazards()) {
            if (hazard.record_type != 0U && hazard.record_type != 1U &&
                hazard.record_type != 2U && hazard.record_type != 5U) continue;
            // An object evicted from the shared pool is no longer linked in the original.
            if (!hazard.pool_active) continue;
            // Shared-pool records are contacted by the unified object pass instead.
            if (hazard.in_object_pass) continue;
            // Preserve the existing hazard caller eligibility; the original
            // contact helper also supports an explicit car_active gate.
            const double object_radius = hazard.record_type == 5U ? 0.14 : 0.0;
            if (!original_object_contact(state, params, hazard.x, hazard.y, hazard.z,
                                         object_radius, false, 1, -1)) continue;
            if (hazard.record_type == 1U) {
                if (!state.glue_prev) emit_hazard_sound(audio::SoundId::glue);
                state.glue_active = true;  // kind 11 handler 0x40fda1: +0x7a6 = 1
                continue;
            }
            if (hazard.record_type == 5U) {
                // FUN_0040efd0 (0x40efd0): direction chosen only on the first
                // overlapping tick, from the sign of the smoothed steering, or the
                // parity of ftol(forward.x * 65536) when it is exactly zero.
                apply_course_oil_spin_contact(state);
                continue;
            }
            if (hazard.record_type == 0U) {
                if (recovery_before_hazards == 0) emit_hazard_sound(audio::SoundId::oil);
                state.recovery_timer = 3 * static_cast<std::int32_t>(
                                               kOriginalIntegrationDivisor) / 2;
            } else if (state.hazard_cooldown == 0) {
                self_damage(20);
                // FUN_0040e550 passes the car's own participant index.
                state.hazard_cooldown = static_cast<std::int32_t>(
                    kOriginalIntegrationDivisor) / 5;
            }
        }
    }

    if (wheels == WheelEffects::immediate) {
        if (smoke_pool && emitter_base == 0U) smoke_pool->step_lifetimes(1);
        emit_original_wheel_effects(state, world, skid_marks, smoke_pool, emitter_base, state.tick);
    }
    // 0x409600..0x40963f ages active electronics counters after dynamics.
    state.emp.tick();
    ++state.tick;
}

void apply_course_oil_spin_contact(OriginalVehicleState& state) noexcept {
    if (!state.spin_prev) {
        if (state.hazard_sound_count < state.hazard_sounds_this_tick.size())
            state.hazard_sounds_this_tick[state.hazard_sound_count++] = audio::SoundId::oil;
        if (state.ctrl_steer < 0.0F) {
            state.oil_spin_dir = -1.0F;
        } else if (state.ctrl_steer > 0.0F) {
            state.oil_spin_dir = 1.0F;
        } else {
            const auto trunc = static_cast<std::int64_t>(state.forward_x * 65536.0);
            state.oil_spin_dir = (trunc & 1) != 0 ? -1.0F : 1.0F;
        }
    }
    state.spin_active = true;
}

} // namespace mcr::simulation
