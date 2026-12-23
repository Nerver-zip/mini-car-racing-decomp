#pragma once

#include "mcr/simulation/extended.hpp"
#include "mcr/simulation/deterministic_math.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace mcr::simulation {

inline constexpr float fun_projectile_manager_rate = 120.0F;

// Positional part of a projectile record in the original manager. Direction
// and speed are separate fields; collision, expiry and rendering are not yet
// modeled by this type.
struct FunProjectileMotion {
    formats::AsphaltDuellCoursePoint position{};
    formats::AsphaltDuellCoursePoint direction{};
    float speed{};
};

// The original's x87 control word is 53-bit (CRT `_controlfp(_PC_53)`, set at
// 0x4533ad; MCR-13-PROJECTILE-SLOT-STATE.md section 8.1), so every x87
// intermediate of the projectile routines is an IEEE double. Only DWORD stores
// round to float. The native code therefore uses `double` for intermediates and
// `float` at the same stores; `Extended` (64-bit significand) is wider
// than the original and is not used here.
//
// FUN_00412ad0 0x412aea..0x412b17: the step stored by the edge routine. The
// advance below uses the same quotient in double without the float store.
[[nodiscard]] inline float fun_projectile_step(float speed) noexcept {
    return static_cast<float>(static_cast<double>(speed) /
                              static_cast<double>(fun_projectile_manager_rate));
}

// FUN_00411b40 0x411d9a..0x411dc2 (x87): step = speed / rate in double, then
// pos = float(step * dir + pos) with one rounding to float on store.
inline void advance_fun_projectile(FunProjectileMotion& shot) noexcept {
    const double step = static_cast<double>(shot.speed) /
                        static_cast<double>(fun_projectile_manager_rate);
    shot.position.x = static_cast<float>(step * shot.direction.x + shot.position.x);
    shot.position.y = static_cast<float>(step * shot.direction.y + shot.position.y);
    shot.position.z = static_cast<float>(step * shot.direction.z + shot.position.z);
}

// FUN_00411b40 turns toward a selected forward target before acceleration.
// x87 transcendental rounding and exact angular boundaries remain unverified.
inline void steer_fun_homing_projectile(FunProjectileMotion& shot,
                                       double target_x, double target_y) noexcept {
    constexpr double pi = static_cast<double>(0x1.921fb4p+1F);
    constexpr double two_pi = static_cast<double>(0x1.921fb4p+2F);
    constexpr float turn_rate = 0x1.41b2f6p-1F;
    const double heading = dmath::atan2(static_cast<double>(shot.direction.y),
                                      static_cast<double>(shot.direction.x));
    double delta = dmath::atan2(target_y - shot.position.y, target_x - shot.position.x) - heading;
    while (delta > pi) delta -= two_pi;
    while (delta < -pi) delta += two_pi;
    const float max_turn = (turn_rate / fun_projectile_manager_rate) * shot.speed;
    delta = std::clamp(delta, -static_cast<double>(max_turn), static_cast<double>(max_turn));
    shot.direction.x = static_cast<float>(dmath::cos(heading + delta));
    shot.direction.y = static_cast<float>(dmath::sin(heading + delta));
}

// FUN_0040afc5..0x40b08b transforms local muzzle (+0x7f0) using the
// unscaled vehicle orientation. FUN_00408110 sets its longitudinal offset
// from the model half-extent; the constructor initializes its height to 0.04.
struct FunWeaponMuzzle {
    formats::AsphaltDuellCoursePoint origin{};
    formats::AsphaltDuellCoursePoint lateral_reference{};
    formats::AsphaltDuellCoursePoint direction{};
};

// For isolated updates without a movement step, callers provide the
// orientation that would have been available at the movement boundary.
struct FunMuzzleOrientation {
    double yaw{};
    double pitch{};
    double roll{};
};

[[nodiscard]] inline FunWeaponMuzzle fun_weapon_muzzle_from_matrix(
    const OriginalVehicleState& car, float model_half_extent,
    const OriginalVehicleRotation& matrix) noexcept {
    // 0x40b006..88 reads the movement matrix but adds the post-contact
    // position. Only the position and final results are rounded to float.
    const auto component = [&](std::size_t i, double pos, bool lateral) {
        const auto& row = matrix[i];
        const double offset = static_cast<double>(row[2]) * 0.04F +
                              static_cast<double>(row[0]) * model_half_extent + row[3];
        return static_cast<float>(offset + (lateral ? row[1] : 0.0F) + static_cast<float>(pos));
    };
    const auto point = [&](bool lateral) {
        return formats::AsphaltDuellCoursePoint{component(0, car.pos_x, lateral),
                                                component(1, car.pos_y, lateral),
                                                component(2, car.pos_z, lateral)};
    };
    return {point(false), point(true), {matrix[0][0], matrix[1][0], matrix[2][0]}};
}

[[nodiscard]] inline FunWeaponMuzzle fun_weapon_muzzle(
    const OriginalVehicleState& car, float model_half_extent,
    const FunMuzzleOrientation& orientation) noexcept {
    return fun_weapon_muzzle_from_matrix(car, model_half_extent,
        original_vehicle_rotation_matrix(orientation.yaw, orientation.pitch, orientation.roll));
}

// The muzzle from the car's current orientation (the same step's values).
[[nodiscard]] inline FunWeaponMuzzle fun_weapon_muzzle(
    const OriginalVehicleState& car, float model_half_extent) noexcept {
    return fun_weapon_muzzle(car, model_half_extent,
                             FunMuzzleOrientation{car.yaw, car.pitch, car.roll});
}

// FUN_00411390 non-homing branch: expand the two muzzle endpoints around
// the origin using definition spread, then interpolate evenly. Direction is
// normalized independently of speed. The caller supplies transformed muzzle
// inputs and manages the shared 500-slot pool, lifetimes and effects.
[[nodiscard]] inline std::vector<FunProjectileMotion> spawn_fun_straight_projectiles(
    const formats::AsphaltDuellCoursePoint& origin,
    const formats::AsphaltDuellCoursePoint& lateral_reference,
    const formats::AsphaltDuellCoursePoint& direction,
    float spread, float speed, std::size_t count, bool directional_spread = false) {
    std::vector<FunProjectileMotion> shots;
    // 0x411492..0x4114ae keeps all three products on the x87 stack.
    // Only the norm after fsqrt is rounded to a DWORD before division.
    const float length = static_cast<float>(dmath::sqrt(
        static_cast<double>(direction.x) * direction.x +
        static_cast<double>(direction.y) * direction.y +
        static_cast<double>(direction.z) * direction.z));
    if (!(length > 0.0F) || !std::isfinite(length)) return shots;
    count = std::min<std::size_t>(count, 500U);
    shots.reserve(count);
    // 0x41140c..434 stores the two endpoints before interpolation.
    // The fraction at 0x411474 stays on the 53-bit x87 stack.
    const auto endpoint = [&](float origin_axis, float lateral_axis, double sign) {
        const double extent = (static_cast<double>(lateral_axis) - origin_axis) * spread * 0.5;
        return static_cast<float>(origin_axis + sign * extent);
    };
    const std::array<float, 3> low{
        endpoint(origin.x, lateral_reference.x, -1.0),
        endpoint(origin.y, lateral_reference.y, -1.0),
        endpoint(origin.z, lateral_reference.z, -1.0)};
    const std::array<float, 3> high{
        endpoint(origin.x, lateral_reference.x, 1.0),
        endpoint(origin.y, lateral_reference.y, 1.0),
        endpoint(origin.z, lateral_reference.z, 1.0)};
    for (std::size_t i = 0; i < count; ++i) {
        const double blend = count == 1U ? 0.0
            : static_cast<double>(i) / static_cast<double>(count - 1U);
        const auto axis = [&](std::size_t k) {
            return blend * low[k] + (1.0 - blend) * high[k];
        };
        if (directional_spread) {
            const float x = static_cast<float>((axis(0) - origin.x) + static_cast<double>(direction.x) / length);
            const float y = static_cast<float>((axis(1) - origin.y) + static_cast<double>(direction.y) / length);
            const float z = static_cast<float>((axis(2) - origin.z) + static_cast<double>(direction.z) / length);
            // 0x411541 spills each component. The norm at 0x41156d
            // remains in x87 until the final float direction stores.
            const double fan_length = dmath::sqrt(static_cast<double>(z) * z +
                                                static_cast<double>(y) * y +
                                                static_cast<double>(x) * x);
            if (!(fan_length > 0.0) || !std::isfinite(fan_length)) continue;
            shots.push_back({origin, {static_cast<float>(x / fan_length),
                                     static_cast<float>(y / fan_length),
                                     static_cast<float>(z / fan_length)}, speed});
        } else {
            shots.push_back({{static_cast<float>(axis(0)), static_cast<float>(axis(1)),
                              static_cast<float>(axis(2))},
                             {direction.x / length, direction.y / length, direction.z / length}, speed});
        }
    }
    return shots;
}

// Boolean contact predicate from FUN_0040a680: the current endpoint must
// be between 0 and 0.05 above the vehicle plane, then the swept XY segment
// must cross the model ellipse.
//
// The original stores the car position (0x40a696..0x40a6aa, `fstp DWORD`), the
// forward vector (0x40a717..0x40a725), the vertical coefficients at car+0x798..
// +0x7a0 and every intermediate of the segment test as float32. The decision is
// therefore taken on float-rounded values. This matters at the muzzle: the spawn
// point sits on the ellipse's front vertex (half extent times stretch equals the
// radius), so the float rounding of the car position decides whether the owner's
// first pass is a contact. A double model gives the opposite answer for the
// Quantumtorpedo bank pose (DEVIATIONS D-32, mcr13-t-w43-quantum-bank): the Original
// leaves owner immunity at 6 on tick 504 and the double model drops it to 5.
// Arithmetic between two stores is carried in double, which is at least as wide as
// the x87 expression it stands for; the stores are the decision points.
//
// The lateral term is asymmetric in the original (D-29): FUN_0040a680 divides the
// previous point's lateral term by 1.3 (0x40a78f..0x40a7a7; the constant is the float
// 1.3 at 0x45c4cc) but not the current point's (0x40a7f3..0x40a805). Probe-verified
// on all 392 predicate calls of the Swarmer volley (`mcr13-swarmer-m4-c`,
// FUN_CONTACT_PROBE); a symmetric divide accepts four edge shots at tick 535 that
// the original rejects. The optional local impact point follows the quadratic
// at 0x40a947..0x40aace; its observed Laser samples are documented in MCR-13.
[[nodiscard]] inline bool original_projectile_vehicle_contact(
    const OriginalVehicleState& car, const OriginalVehicleParameters& params,
    const formats::AsphaltDuellCoursePoint& previous,
    const formats::AsphaltDuellCoursePoint& current,
    formats::AsphaltDuellCoursePoint* local_impact = nullptr) noexcept {
    if (!car.car_active) return false;
    const auto f32 = [](double v) noexcept { return static_cast<double>(static_cast<float>(v)); };
    // FUN_0040a680 reads +0x798..+0x7a0, published by movement before
    // ground contact can change pitch or roll. Isolated queries without
    // a movement update can derive the basis from the supplied pose.
    auto up = car.original_contact_up;
    if (!car.original_contact_up_valid) {
        const double cr = dmath::cos(car.roll), sr = dmath::sin(car.roll);
        const double cp = dmath::cos(car.pitch), sp = dmath::sin(car.pitch);
        up = {static_cast<float>(-cr * sp * dmath::cos(car.yaw) + sr * dmath::sin(car.yaw)),
              static_cast<float>(-cr * sp * dmath::sin(car.yaw) - sr * dmath::cos(car.yaw)),
              static_cast<float>(cr * cp)};
    }
    // 0x40a6c9..0x40a6eb: the position words, coefficients (car+0x798..+0x7a0)
    // and the running sum are float32; the sum is compared with 0 and 0.05.
    const double cx = f32(car.pos_x), cy = f32(car.pos_y), cz = f32(car.pos_z);
    double vertical = f32((current.x - cx) * up[0]);
    vertical = f32((current.y - cy) * up[1] + vertical);
    vertical = f32((current.z - cz) * up[2] + vertical);
    if (vertical < 0.0 || vertical > 0.05) return false;

    // 0x40a717..0x40a7ef: forward vector and planar offsets, all float32.
    const double fx = f32(car.forward_x), fy = f32(car.forward_y);
    const double aspect = static_cast<double>(params.aspect_scale);
    const double dxp = f32(previous.x - cx), dyp = f32(previous.y - cy);
    const double dxc = f32(current.x - cx), dyc = f32(current.y - cy);
    const double a0 = f32((dxp * fx + dyp * fy) * aspect);
    const double lp = f32((dxp * fy - dyp * fx) / static_cast<double>(1.3F));
    const double xp = f32(lp * fy + a0 * fx), yp = f32(-lp * fx + a0 * fy);
    const double b0 = f32((dyc * fy + dxc * fx) * aspect);
    const double lc = f32(dxc * fy - dyc * fx);
    // 0x40a809..0x40a839: the segment vector in the rotated frame.
    const double vx = f32(lc * fy + b0 * fx - xp);
    const double vy = f32((-lc * fx + b0 * fy) - yp);
    const double len2 = f32(vx * vx + vy * vy);
    // 0x40a892..0x40a941: closest point of the segment to the origin. Before the
    // previous point (d < 0) or at zero length, the previous point is the closest;
    // beyond the current point (d > len) the current point is; otherwise the
    // perpendicular distance.
    double r2 = 0.0;
    const double len = f32(dmath::sqrt(len2));
    const double nx = len2 > 0.0 ? f32(vx / len) : 0.0;
    const double ny = len2 > 0.0 ? f32(vy / len) : 0.0;
    const double d = f32(-yp * ny - xp * nx);
    if (len2 <= 0.0 || d < 0.0) {
        r2 = f32(yp * yp + xp * xp);
    } else if (d <= len) {
        const double h = f32(std::fabs(ny * xp - nx * yp));
        r2 = f32(h * h);
    } else {
        const double end_x = f32(len * nx + xp), end_y = f32(len * ny + yp);
        r2 = f32(end_y * end_y + end_x * end_x);
    }
    const double radius_squared = f32(static_cast<double>(params.bounding_radius) *
                                      static_cast<double>(params.bounding_radius));
    if (!(r2 < radius_squared)) return false;
    if (local_impact) {
        // The quadratic uses the transformed segment but publishes a point in
        // the car's local planar axes and a height relative to the car.
        const double b = f32(2.0 * (vx * xp + vy * yp));
        const double c = f32(xp * xp + yp * yp - radius_squared);
        const double disc = f32(b * b - 4.0 * c * len2);
        double t = 1.0;
        if (disc >= 0.0) {
            const double root = f32(dmath::sqrt(disc));
            const double a = len2 == 0.0 ? f32(1e-10) : len2;
            const double denom = f32(2.0 * a);
            double t0 = f32((-b - root) / denom);
            double t1 = f32((root - b) / denom);
            if (t0 < 0.0) t0 = 1.0;
            if (t1 < 0.0) t1 = 1.0;
            t = std::min(t0, t1);
            if (t > 1.0) t = 1.0;
        }
        const double ix = f32((static_cast<double>(current.x) - previous.x) * t + dxp);
        const double iy = f32((static_cast<double>(current.y) - previous.y) * t + dyp);
        local_impact->x = static_cast<float>(f32(iy * fy + ix * fx));
        local_impact->y = static_cast<float>(f32(-(iy * -fx + ix * fy)));
        local_impact->z = static_cast<float>(f32((static_cast<double>(current.z) - previous.z) * t + previous.z - cz));
    }
    return true;
}

// Geometric intersection in FUN_00412ad0 (MCR-13-PROJECTILE-SLOT-STATE.md
// sections 8.2 and 8.5). The segment is taken from the post-advance point `current`
// along P = -float(step * dir), where `step` is the stored float step and `dir`
// the shot's direction at the call, as the original does; it is not the
// difference of two rounded positions. The caller applies the weapon-specific
// reflection, effect and lifetime rules. `previous` only selects the candidate
// faces (the same swept AABB as the original's face query).
struct FunProjectileEdgeContact {
    formats::AsphaltDuellCoursePoint position{};
    std::uint32_t face_index{};
    std::uint8_t edge_index{};
    std::uint8_t face_flags{};
    float reverse_fraction{};
};

// Float32 segment vector P = -float(step * dir) in x and y (0x412b1f..0x412b37).
[[nodiscard]] inline std::array<float, 2U> fun_projectile_edge_segment(
    float step, const formats::AsphaltDuellCoursePoint& direction) noexcept {
    return {static_cast<float>(-(static_cast<double>(step) * direction.x)),
            static_cast<float>(-(static_cast<double>(step) * direction.y))};
}

// FUN_00412ad0 0x412cd2..0x412cf1 and 0x412dc8..0x412dd2: the height gate
// z - stored ground < 0.05 in double (both operands are float; the difference is
// not rounded to float first).
[[nodiscard]] inline bool fun_projectile_height_gate_open(float z, float ground) noexcept {
    return static_cast<double>(z) - static_cast<double>(ground) < 0.05;
}

// FUN_00412ad0 0x412d19..0x412d83: reflection of `direction` about the edge with
// vector e = (edge_x, edge_y). The normal's x component and the reflected
// direction are stored as float; the normal's y component and f1/f2 are double.
// Returns nullopt for a zero-length edge (the original keeps the shot as is).
[[nodiscard]] inline std::optional<formats::AsphaltDuellCoursePoint>
fun_projectile_reflect_direction(float edge_x, float edge_y,
                                 const formats::AsphaltDuellCoursePoint& direction) noexcept {
    const double ex = edge_x, ey = edge_y;
    const double edge_length = dmath::sqrt(ex * ex + ey * ey);
    if (!(edge_length > 0.0)) return std::nullopt;
    const float normal_x_stored = static_cast<float>(-ey / edge_length);
    const double normal_x = normal_x_stored;
    const double normal_y = ex / edge_length;
    const double dir_x = direction.x, dir_y = direction.y;
    const double f1 = normal_x * dir_y - normal_y * dir_x;
    const double f2 = -(normal_x * dir_x + normal_y * dir_y);
    return formats::AsphaltDuellCoursePoint{
        static_cast<float>(f2 * normal_x - f1 * normal_y),
        static_cast<float>(f1 * normal_x + f2 * normal_y), direction.z};
}

// FUN_00412ad0 0x412de5..0x412e33: the expiry point on the edge. x is
// cur - ((rev*step)*dir.x); y and z are cur - ((rev*dir)*step), as the original
// multiplies them. Each is a double expression stored as float.
[[nodiscard]] inline formats::AsphaltDuellCoursePoint fun_projectile_expiry_position(
    const formats::AsphaltDuellCoursePoint& current, float reverse_fraction, float step,
    const formats::AsphaltDuellCoursePoint& direction) noexcept {
    const double rev = reverse_fraction, s = step;
    return {static_cast<float>(static_cast<double>(current.x) - (rev * s) * direction.x),
            static_cast<float>(static_cast<double>(current.y) - (rev * direction.y) * s),
            static_cast<float>(static_cast<double>(current.z) - (rev * direction.z) * s)};
}

[[nodiscard]] inline std::optional<FunProjectileEdgeContact>
find_fun_projectile_edge_contact(const CourseCollisionWorld& world,
    const formats::AsphaltDuellCoursePoint& previous,
    const formats::AsphaltDuellCoursePoint& current,
    const formats::AsphaltDuellCoursePoint& direction, float step, std::int8_t layer) {
    std::vector<std::uint32_t> candidates;
    world.collect_faces(std::min(previous.x, current.x), std::min(previous.y, current.y),
                        std::max(previous.x, current.x), std::max(previous.y, current.y),
                        candidates);
    // FUN_00412ad0 0x412b0f..0x412b37: P.x, P.y (float stores).
    const auto segment = fun_projectile_edge_segment(step, direction);
    const double px = segment[0], py = segment[1];
    for (const auto index : candidates) {
        if (index >= world.faces().size()) continue;
        const auto& face = world.faces()[index];
        if (face.layer != layer) continue;
        for (std::size_t edge = 0; edge < 3; ++edge) {
            if (face.neighbors[edge] >= 0) continue;
            const auto ai = face.vertices[edge], bi = face.vertices[(edge + 1U) % 3U];
            if (ai < 0 || bi < 0 || static_cast<std::size_t>(ai) >= world.vertices().size() ||
                static_cast<std::size_t>(bi) >= world.vertices().size()) continue;
            const auto& a = world.vertices()[ai];
            const auto& b = world.vertices()[bi];
            // 0x412ba0..0x412bb5: the edge vector e, stored as float.
            const float ex = static_cast<float>(static_cast<double>(b.x) - static_cast<double>(a.x));
            const float ey = static_cast<float>(static_cast<double>(b.y) - static_cast<double>(a.y));
            // 0x412bb9..0x412bcb: V1 = ex*Py - ey*Px in double; skipped when zero.
            const double denominator = static_cast<double>(ex) * py - static_cast<double>(ey) * px;
            if (denominator == 0.0) continue;
            // 0x412bdc..0x412be4: inv = 1 / V1, stored as float and reused.
            const double inverse = static_cast<float>(1.0 / denominator);
            // 0x412bea..0x412c04: t = ((cur - a) x P) * inv in double, tested in [0, 1].
            const double rx = static_cast<double>(current.x) - static_cast<double>(a.x);
            const double ry = static_cast<double>(current.y) - static_cast<double>(a.y);
            const double edge_fraction = (rx * py - ry * px) * inverse;
            if (edge_fraction < 0.0 || edge_fraction > 1.0) continue;
            // 0x412c22..0x412c42: rev = -((a - cur) x e) * inv in double, stored as
            // float; the lower bound is tested on the double, the upper bound on the float.
            const double reverse_double = -(((static_cast<double>(a.x) - static_cast<double>(current.x)) *
                                              static_cast<double>(ey) -
                                          (static_cast<double>(a.y) - static_cast<double>(current.y)) *
                                              static_cast<double>(ex)) * inverse);
            const float reverse_fraction = static_cast<float>(reverse_double);
            if (reverse_double < 0.0 || reverse_fraction > 1.0F) continue;
            return FunProjectileEdgeContact{
                fun_projectile_expiry_position(current, reverse_fraction, step, direction),
                index, static_cast<std::uint8_t>(edge), face.flags, reverse_fraction};
        }
    }
    return std::nullopt;
}

// Two-position form for callers that hold only the positions. The step and unit
// direction are recovered from previous - current, so the segment equals the
// stepped form to float rounding (the original's segment is -float(step*dir)).
[[nodiscard]] inline std::optional<FunProjectileEdgeContact>
find_fun_projectile_edge_contact(const CourseCollisionWorld& world,
    const formats::AsphaltDuellCoursePoint& previous,
    const formats::AsphaltDuellCoursePoint& current, std::int8_t layer) {
    // previous = current - step * dir, so dir points from previous to current.
    const double dx = static_cast<double>(current.x) - static_cast<double>(previous.x);
    const double dy = static_cast<double>(current.y) - static_cast<double>(previous.y);
    const double dz = static_cast<double>(current.z) - static_cast<double>(previous.z);
    const double length = dmath::sqrt(dx * dx + dy * dy + dz * dz);
    if (length == 0.0) return std::nullopt;
    const formats::AsphaltDuellCoursePoint direction{static_cast<float>(dx / length),
        static_cast<float>(dy / length), static_cast<float>(dz / length)};
    return find_fun_projectile_edge_contact(world, previous, current, direction,
                                            static_cast<float>(length), layer);
}

} // namespace mcr::simulation
