#pragma once

#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <cmath>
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

// FUN_00411b40 0x411d9a..0x411dc2 (x87): step = speed / rate, then
// pos += dir * step, with the step, product and sum in extended precision and
// one rounding to float on store. `long double` is the 80-bit x87 format on
// GCC/Clang x86 targets; where it is wider than float only in value, not in
// format (MSVC long double == double), the rounding may differ by an ulp.
inline void advance_fun_projectile(FunProjectileMotion& shot) noexcept {
    const long double step = static_cast<long double>(shot.speed) /
                             static_cast<long double>(fun_projectile_manager_rate);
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
    const double heading = std::atan2(static_cast<double>(shot.direction.y),
                                      static_cast<double>(shot.direction.x));
    double delta = std::atan2(target_y - shot.position.y, target_x - shot.position.x) - heading;
    while (delta > pi) delta -= two_pi;
    while (delta < -pi) delta += two_pi;
    const float max_turn = (turn_rate / fun_projectile_manager_rate) * shot.speed;
    delta = std::clamp(delta, -static_cast<double>(max_turn), static_cast<double>(max_turn));
    shot.direction.x = static_cast<float>(std::cos(heading + delta));
    shot.direction.y = static_cast<float>(std::sin(heading + delta));
}

// FUN_0040afc5..0x40b08b transforms local muzzle (+0x7f0) using the
// unscaled vehicle orientation. FUN_00408110 sets its longitudinal offset
// from the model half-extent; the constructor initializes its height to 0.04.
struct FunWeaponMuzzle {
    formats::AsphaltDuellCoursePoint origin{};
    formats::AsphaltDuellCoursePoint lateral_reference{};
    formats::AsphaltDuellCoursePoint direction{};
};

[[nodiscard]] inline FunWeaponMuzzle fun_weapon_muzzle(
    const OriginalVehicleState& car, float model_half_extent) noexcept {
    const float roll = static_cast<float>(car.roll);
    const float pitch = -static_cast<float>(car.pitch);
    const float yaw = static_cast<float>(car.yaw);
    const float cr = std::cos(roll), sr = std::sin(roll);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const auto rotate = [=](float x, float y, float z) {
        const float ry = cr * y - sr * z, rz = sr * y + cr * z;
        const float px = cp * x + sp * rz, pz = cp * rz - sp * x;
        return formats::AsphaltDuellCoursePoint{cy * px - sy * ry,
                                                sy * px + cy * ry, pz};
    };
    const auto local = rotate(model_half_extent, 0.0F, 0.04F);
    const auto lateral = rotate(0.0F, 1.0F, 0.0F);
    const auto direction = rotate(1.0F, 0.0F, 0.0F);
    // The muzzle is formed from the car position as float32 (the original stores
    // the position before adding the local offset). The one-ulp difference this
    // makes is visible from the first advance (w43 pose, mcr13-w43-quantum: origin
    // x -3.3376691 double versus -3.3376689 float; the Original's tick 504..511
    // positions match the float form bit for bit).
    const formats::AsphaltDuellCoursePoint origin{
        static_cast<float>(static_cast<float>(car.pos_x) + local.x),
        static_cast<float>(static_cast<float>(car.pos_y) + local.y),
        static_cast<float>(static_cast<float>(car.pos_z) + local.z)};
    return {origin, {origin.x + lateral.x, origin.y + lateral.y, origin.z + lateral.z},
            direction};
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
    const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y +
                                   direction.z * direction.z);
    if (!(length > 0.0F) || !std::isfinite(length)) return shots;
    count = std::min<std::size_t>(count, 500U);
    shots.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const float blend = count == 1U ? 0.0F :
            static_cast<float>(i) / static_cast<float>(count - 1U);
        const float offset = (0.5F - blend) * spread;
        const formats::AsphaltDuellCoursePoint delta{
            (lateral_reference.x - origin.x) * offset,
            (lateral_reference.y - origin.y) * offset,
            (lateral_reference.z - origin.z) * offset};
        if (directional_spread) {
            // FUN_00411390: all positions use the muzzle; each direction
            // normalizes the forward unit vector plus its spread offset.
            const float x = direction.x / length + delta.x;
            const float y = direction.y / length + delta.y;
            const float z = direction.z / length + delta.z;
            const float fan_length = std::sqrt(x * x + y * y + z * z);
            if (!(fan_length > 0.0F) || !std::isfinite(fan_length)) continue;
            shots.push_back({origin, {x / fan_length, y / fan_length, z / fan_length}, speed});
        } else {
            shots.push_back({{origin.x + delta.x, origin.y + delta.y, origin.z + delta.z},
                             {direction.x / length, direction.y / length, direction.z / length},
                             speed});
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
// the original rejects. The impact-vector output (0x40a94f..0x40aaba) does not
// affect the boolean and is not modelled.
[[nodiscard]] inline bool original_projectile_vehicle_contact(
    const OriginalVehicleState& car, const OriginalVehicleParameters& params,
    const formats::AsphaltDuellCoursePoint& previous,
    const formats::AsphaltDuellCoursePoint& current) noexcept {
    if (!car.car_active) return false;
    const auto f32 = [](double v) noexcept { return static_cast<double>(static_cast<float>(v)); };
    const double cr = std::cos(car.roll), sr = std::sin(car.roll);
    const double cp = std::cos(car.pitch), sp = std::sin(car.pitch);
    const double up_x = -cr * sp * std::cos(car.yaw) + sr * std::sin(car.yaw);
    const double up_y = -cr * sp * std::sin(car.yaw) - sr * std::cos(car.yaw);
    // 0x40a6c9..0x40a6eb: the position words, coefficients (car+0x798..+0x7a0)
    // and the running sum are float32; the sum is compared with 0 and 0.05.
    const double cx = f32(car.pos_x), cy = f32(car.pos_y), cz = f32(car.pos_z);
    double vertical = f32((current.x - cx) * f32(up_x));
    vertical = f32((current.y - cy) * f32(up_y) + vertical);
    vertical = f32((current.z - cz) * f32(cr * cp) + vertical);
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
    const double len = f32(std::sqrt(len2));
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
    return r2 < radius_squared;
}

// Geometric intersection in FUN_00412ad0. The caller supplies the position
// before and after the movement step and applies weapon-specific collision,
// height, reflection, effect and lifetime rules separately. Face candidates
// come from the same swept AABB and retain the grid order used by the original.
struct FunProjectileEdgeContact {
    formats::AsphaltDuellCoursePoint position{};
    std::uint32_t face_index{};
    std::uint8_t edge_index{};
    std::uint8_t face_flags{};
    float reverse_fraction{};
};

[[nodiscard]] inline std::optional<FunProjectileEdgeContact>
find_fun_projectile_edge_contact(const CourseCollisionWorld& world,
    const formats::AsphaltDuellCoursePoint& previous,
    const formats::AsphaltDuellCoursePoint& current, std::int8_t layer) {
    std::vector<std::uint32_t> candidates;
    world.collect_faces(std::min(previous.x, current.x), std::min(previous.y, current.y),
                        std::max(previous.x, current.x), std::max(previous.y, current.y),
                        candidates);
    const float dx = previous.x - current.x, dy = previous.y - current.y;
    const auto cross = [](float ax, float ay, float bx, float by) {
        return ax * by - ay * bx;
    };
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
            const float ex = b.x - a.x, ey = b.y - a.y;
            const float denominator = cross(ex, ey, dx, dy);
            if (denominator == 0.0F) continue;
            const float rx = current.x - a.x, ry = current.y - a.y;
            const float edge_fraction = cross(rx, ry, dx, dy) / denominator;
            if (edge_fraction < 0.0F || edge_fraction > 1.0F) continue;
            const float reverse_fraction = cross(rx, ry, ex, ey) / denominator;
            if (reverse_fraction < 0.0F || reverse_fraction > 1.0F) continue;
            return FunProjectileEdgeContact{{current.x + reverse_fraction * dx,
                current.y + reverse_fraction * dy,
                current.z + reverse_fraction * (previous.z - current.z)}, index,
                static_cast<std::uint8_t>(edge), face.flags, reverse_fraction};
        }
    }
    return std::nullopt;
}

} // namespace mcr::simulation
