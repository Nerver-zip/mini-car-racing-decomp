#include "mcr/simulation/vehicle_collision.hpp"
#include "mcr/simulation/deterministic_math.hpp"

#include <cmath>

// Each step below cites the original instruction group in FUN_0040d9b0 (or the
// helper it calls). Comparisons follow the x86 flag tests: an unordered (NaN)
// result sets C0, C2 and C3, so each test is written in the form the branch
// takes, not in the mathematically inverted form.

namespace mcr::simulation {
namespace {

[[nodiscard]] float f32(double value) noexcept {
    return static_cast<float>(value);
}

// Float32 constants from .rdata: 0x45c370, 0x45c590, 0x45c588, 0x45c584, 0x45c498,
// 0x45c3a8, 0x45c494. The original loads them with `fadd/fsub DWORD`, so they
// are float values, not the nearest doubles.
constexpr float kLambdaLow = -0.01F;   // 0x45c370
constexpr float kLambdaHigh = 1.01F;   // 0x45c590
constexpr float kRestitutionBase = 0.95F;  // 0x45c588
constexpr float kIntensityScale = 0.9F;    // 0x45c498
constexpr float kIntensityOffset = 0.1F;   // 0x45c3a8
constexpr float kImpulseScale = 1.2F;      // 0x45c584
constexpr float kImpulseDrag = 0.3F;       // 0x45c3c0

// __ftol: truncation toward zero. Callers pass finite values in [0, 46).
[[nodiscard]] std::int32_t ftol32(double value) noexcept {
    return static_cast<std::int32_t>(std::trunc(value));
}

// One (A edge, B edge) pair from the first pass. Index = 4 * a_edge + b_edge.
struct PairRecord {
    bool flagged{};
    float cross{};  // [esp+0x7c+4n]: e x b (A edge x B edge), not inverted
    float s{};      // [esp+0xbc+4n]: parameter along the A edge
    float t{};      // [esp+0xfc+4n]: parameter along the B edge
};

}  // namespace

// FUN_0040d850 (0x40d850..0x40d9ab).
void refresh_vehicle_collision_geometry(VehicleCollisionBody& body) noexcept {
    // The original stores u = (float)+0x750 and v = (float)+0x758.
    const float u = f32(body.cos_yaw);
    const float v = f32(body.sin_yaw);
    const float pos_x = f32(body.pos_x);  // fstp DWORD of +0x6f8
    const float pos_y = f32(body.pos_y);  // fstp DWORD of +0x700
    for (std::size_t k = 0; k < 4; ++k) {
        // k = 1, 2 use +0x808 (extents[2]); k = 0, 3 use +0x80c (extents[3]).
        const float h = (k == 1 || k == 2) ? body.extents[2] : body.extents[3];
        // k = 0, 1 use +0x804 (extents[1]); k = 2, 3 use +0x800 (extents[0]).
        const float w = (k == 0 || k == 1) ? body.extents[1] : body.extents[0];
        const double dx = static_cast<double>(h) * u - static_cast<double>(w) * v;
        const double dy = static_cast<double>(h) * v + static_cast<double>(w) * u;
        body.corners[k] = {f32(dx + pos_x), f32(dy + pos_y)};
    }
    // Min/max update rules copied from the branch senses at 0x40d8f0..0x40d997:
    // the min store also fires for NaN (C0 set), the max store does not.
    body.aabb = {body.corners[0][0], body.corners[0][0], body.corners[0][1],
                 body.corners[0][1]};
    for (std::size_t k = 1; k < 4; ++k) {
        const float x = body.corners[k][0];
        const float y = body.corners[k][1];
        if (!(x >= body.aabb[0])) body.aabb[0] = x;
        if (x > body.aabb[1]) body.aabb[1] = x;
        if (!(y >= body.aabb[2])) body.aabb[2] = y;
        if (y > body.aabb[3]) body.aabb[3] = y;
    }
    body.geometry_dirty = false;
}

// FUN_0040d9b0 (0x40d9b0..0x40e47d).
VehicleCollisionResult resolve_vehicle_collision(VehicleCollisionBody& first,
                                                 VehicleCollisionBody& second) noexcept {
    VehicleCollisionResult out;

    // 0x40d9bc..0x40d9d9: both cars must be alive (+0x795 != 0).
    if (!first.alive || !second.alive) return out;

    // 0x40d9df..0x40da06: refresh cached geometry when the dirty latch is set.
    if (first.geometry_dirty) refresh_vehicle_collision_geometry(first);
    if (second.geometry_dirty) refresh_vehicle_collision_geometry(second);

    // 0x40da0d..0x40da63: AABB overlap, exit on separation. The exit senses are
    // ordered comparisons, except the two "A max < B min" tests, which exit on NaN.
    const auto& a = first.aabb;
    const auto& b = second.aabb;
    if (a[0] > b[1]) return out;          // A min x > B max x
    if (!(a[1] >= b[0])) return out;      // A max x < B min x
    if (a[2] > b[3]) return out;          // A min y > B max y
    if (!(a[3] >= b[2])) return out;      // A max y < B min y

    // 0x40da69..0x40dc65: test all 4 x 4 edge pairs for a proper crossing.
    // A edge c runs P = V[c] to Q = V[(c + 1) & 3]; B edge j runs R = B[j] to
    // S = B[(j + 1) & 3]. Each crossing contributes to the count and to the sums
    // that give the contact centroid.
    std::array<PairRecord, 16> pairs{};
    float sum_x = 0.0F;  // [esp+0x58], float accumulator
    float sum_y = 0.0F;  // [esp+0x5c]
    std::size_t count = 0;
    for (std::size_t c = 0; c < 4; ++c) {
        const auto p = first.corners[c];
        const auto q = first.corners[(c + 1) & 3];
        const float ex = f32(static_cast<double>(q[0]) - p[0]);  // [esp+0x54]
        const float ey = f32(static_cast<double>(q[1]) - p[1]);  // [esp+0x34]
        for (std::size_t j = 0; j < 4; ++j) {
            const auto r = second.corners[j];
            const auto s_pt = second.corners[(j + 1) & 3];
            const float bx = f32(static_cast<double>(s_pt[0]) - r[0]);  // [esp+0x20]
            const float by = f32(static_cast<double>(s_pt[1]) - r[1]);  // [esp+0x14]
            // 0x40db16..0x40db28: cross = by * ex - bx * ey, stored as float.
            const float cross = f32(static_cast<double>(by) * ex - static_cast<double>(bx) * ey);
            const std::size_t n = 4 * c + j;
            // 0x40db2c..0x40db3b: skip when cross == 0 or unordered (C3 set).
            if (cross == 0.0F || std::isnan(cross)) continue;
            const float inv = f32(1.0 / static_cast<double>(cross));  // [esp+0x1c]
            // 0x40db57..0x40db71: s = ((R - P) x b) * inv, stored as float.
            const double s_num = (static_cast<double>(r[0]) - p[0]) * by -
                                 (static_cast<double>(r[1]) - p[1]) * bx;
            const float s = f32(s_num * inv);
            if (!(s >= 0.0F)) continue;   // 0x40db7d: skip when s < 0 or unordered
            if (s > 1.0F) continue;       // 0x40db8e: skip when s > 1
            // 0x40dba3..0x40dbc1: t = -(((P - R) x e) * inv), stored as float.
            const double t_num = (static_cast<double>(p[0]) - r[0]) * ey -
                                 (static_cast<double>(p[1]) - r[1]) * ex;
            const float t = f32(-(t_num * inv));
            if (!(t >= 0.0F)) continue;   // 0x40dbc7
            if (t > 1.0F) continue;       // 0x40dbd8
            ++count;
            // 0x40dbe9..0x40dc2f: accumulate the crossing point in float sums.
            const double x_at = static_cast<double>(s) * ex + p[0];
            const double y_at = static_cast<double>(s) * ey + p[1];
            sum_x = f32(x_at + sum_x);
            sum_y = f32(y_at + sum_y);
            pairs[n] = {true, cross, s, t};
        }
    }
    out.crossings = count;
    if (count == 0) return out;  // 0x40dc69..0x40dc6d

    // 0x40dc73..0x40dc8c: height gate |A.z - B.z| < 0.05 (double). Exit when
    // the difference is ordered and >= 0.05. NaN passes.
    const double dz = std::fabs(first.pos_z - second.pos_z);
    if (dz >= 0.05) return out;

    // 0x40dc92..0x40dca6: centroid = sum / count (float).
    const float count_f = static_cast<float>(count);
    const float avg_x = f32(static_cast<double>(sum_x) / count_f);
    const float avg_y = f32(static_cast<double>(sum_y) / count_f);

    // 0x40dcb6..0x40dce0: normal from first to second, stored as floats.
    //   nx = float(B.x - A.x), ny = float(B.y - A.y), using the negated
    //   float of (A - B) as the original does.
    const float diff_x = f32(first.pos_x - second.pos_x);
    const float diff_y = f32(first.pos_y - second.pos_y);
    float nx = -diff_x;  // [esp+0x48]
    float ny = -diff_y;  // [esp+0x2c]
    // 0x40dcea..0x40dd05: dist = sqrt(nx^2 + ny^2), stored as float.
    const float dist = f32(dmath::sqrt(static_cast<double>(nx) * nx +
                                     static_cast<double>(ny) * ny));
    // 0x40dd05..0x40dd2e: a zero (or unordered) distance selects (1, 0);
    // otherwise divide.
    if (dist == 0.0F || std::isnan(dist)) {
        nx = 1.0F;
        ny = 0.0F;
    } else {
        nx = f32(static_cast<double>(nx) / dist);
        ny = f32(static_cast<double>(ny) / dist);
    }

    // 0x40dd3c: the depth accumulator starts at -1.0 (stored at [esp+0x18]).
    float best = -1.0F;

    // 0x40dd44..0x40df84: second pass over the flagged pairs.
    for (std::size_t c = 0; c < 4; ++c) {
        const auto p = first.corners[c];
        const auto q = first.corners[(c + 1) & 3];
        const float ex = f32(static_cast<double>(q[0]) - p[0]);  // [esp+0x34]
        const float ey = f32(static_cast<double>(q[1]) - p[1]);  // [esp+0x1c]
        for (std::size_t j = 0; j < 4; ++j) {
            const std::size_t n = 4 * c + j;
            if (!pairs[n].flagged) continue;
            const auto r = second.corners[j];
            const auto s_pt = second.corners[(j + 1) & 3];
            const float bx = f32(static_cast<double>(s_pt[0]) - r[0]);  // [esp+0x20]
            const float by = f32(static_cast<double>(s_pt[1]) - r[1]);  // [esp+0x14]
            const float cross = pairs[n].cross;
            const float s = pairs[n].s;
            const float t = pairs[n].t;

            // 0x40ddeb..0x40ddfd: k1 = n x b = nx*by - ny*bx, stored as float.
            const float k1 = f32(static_cast<double>(nx) * by - static_cast<double>(ny) * bx);
            float lambda = -1.0F;  // 0x40de63: k1 == 0 or unordered
            if (!(k1 == 0.0F || std::isnan(k1))) {
                // 0x40de0e..0x40de2f: lambda1 = (-0.01 - s) * cross / k1.
                const float tmp1 = f32(static_cast<double>(kLambdaLow) - s);
                lambda = f32(static_cast<double>(tmp1) * cross / k1);
                // 0x40de40..0x40de61: fall back to lambda2 = (1.01 - s) * cross / k1
                // when lambda1 is not positive.
                if (!(lambda > 0.0F)) {
                    const float tmp2 = f32(static_cast<double>(kLambdaHigh) - s);
                    lambda = f32(static_cast<double>(tmp2) * cross / k1);
                }
            }

            // 0x40de81..0x40de8b: k2 = ey' * nx - ex' * ny, stored as float.
            const float k2 = f32(static_cast<double>(ey) * nx - static_cast<double>(ex) * ny);
            bool main_branch = false;
            float mu = 0.0F;
            if (!(k2 == 0.0F || std::isnan(k2))) {
                // 0x40de96..0x40debb: mu1 = (-0.01 - t) * cross / k2.
                const float tmp3 = f32(static_cast<double>(kLambdaLow) - t);
                mu = f32(static_cast<double>(tmp3) * cross / k2);
                // 0x40dec8..0x40defa: fall back to mu2 = (1.01 - t) * cross / k2.
                if (!(mu > 0.0F)) {
                    const float tmp4 = f32(static_cast<double>(kLambdaHigh) - t);
                    mu = f32(static_cast<double>(tmp4) * cross / k2);
                    main_branch = mu > 0.0F;
                } else {
                    main_branch = true;
                }
            }

            float res = 0.0F;
            if (main_branch) {
                // 0x40defa..0x40df1a: res = lambda when 0 < lambda <= mu, else mu.
                res = (lambda > 0.0F && !(lambda > mu)) ? lambda : mu;
            } else {
                // 0x40df24..0x40df3f: res = lambda when positive, else -1.
                res = (lambda > 0.0F) ? lambda : -1.0F;
            }
            // 0x40df47..0x40df5a: best = max(best, res); NaN never replaces best.
            if (res > best) best = res;
        }
    }

    // 0x40df84..0x40dfaf: displacement I = best * n when best > 0, else zero.
    float ix = 0.0F;  // [esp+0x44]
    float iy = 0.0F;  // [esp+0x50]
    if (best > 0.0F) {
        ix = f32(static_cast<double>(best) * nx);
        iy = f32(static_cast<double>(best) * ny);
    }
    out.best_depth = best;
    out.normal = {nx, ny};
    out.displacement = {ix, iy};

    // 0x40dfb9..0x40dff9: average velocity of the two cars (float, halved).
    const float avg_vx = f32(static_cast<double>(f32(second.vel_x + first.vel_x)) / 2.0);
    const float avg_vy = f32(static_cast<double>(f32(second.vel_y + first.vel_y)) / 2.0);

    // The second car in the original (k = 1) uses the same averages and the
    // normal toward it. The first car (k = 0) receives -I/2 and the negated normal.
    float max_j = 0.0F;  // [esp+0x54], starts at 0
    out.contact = true;
    for (std::size_t k = 0; k < 2; ++k) {
        VehicleCollisionBody& victim = (k == 0) ? first : second;
        const VehicleCollisionBody& source = (k == 0) ? second : first;

        // 0x40e005..0x40e06a and 0x40e065..0x40e0bf: displace the victim by
        // -I/2 (first car) or +I/2 (second car) in double precision.
        const float half_x = (k == 0) ? f32(static_cast<double>(ix) / -2.0)
                                      : f32(static_cast<double>(ix) / 2.0);
        const float half_y = (k == 0) ? f32(static_cast<double>(iy) / -2.0)
                                      : f32(static_cast<double>(iy) / 2.0);
        victim.pos_x = victim.pos_x + static_cast<double>(half_x);
        victim.pos_y = victim.pos_y + static_cast<double>(half_y);
        // 0x40e0bf: the victim is marked for geometry refresh.
        victim.geometry_dirty = true;

        // Victim normal: first car gets -n, second car gets +n.
        const float vnx = (k == 0) ? -nx : nx;  // [esp+0x14]
        const float vny = (k == 0) ? -ny : ny;  // [esp+0x20]

        // 0x40e0bf..0x40e0f6: relative velocity and its speed.
        const float rel_x = f32(static_cast<double>(f32(victim.vel_x)) - avg_vx);  // [esp+0x18]
        const float rel_y = f32(static_cast<double>(f32(victim.vel_y)) - avg_vy);  // [esp+0x38]
        const float speed = f32(dmath::sqrt(static_cast<double>(rel_y) * rel_y +
                                          static_cast<double>(rel_x) * rel_x));  // [esp+0x28]

        // 0x40e10d..0x40e13d: victim position relative to the centroid, float.
        const float xf = f32(victim.pos_x);
        const float yf = f32(victim.pos_y);
        const float rx = f32(static_cast<double>(xf) - avg_x);  // [esp+0x34]
        const float ry = f32(static_cast<double>(yf) - avg_y);  // [esp+0x1c]
        const float radius = f32(dmath::sqrt(static_cast<double>(rx) * rx +
                                           static_cast<double>(ry) * ry));  // [esp+0x24]

        // 0x40e158..0x40e1a8: spin term added to yaw (+0x770) as
        // lateral * (u . r) / |r| / 6 with lateral = u x rel.
        const float ux = f32(victim.cos_yaw);  // [esp+0x10]
        const float uy = f32(victim.sin_yaw);  // [esp+0x30]
        const float lateral = f32(static_cast<double>(rel_y) * ux -
                                  static_cast<double>(rel_x) * uy);  // [esp+0x3c]
        const double along = (static_cast<double>(uy) * ry) / radius +
                             (static_cast<double>(ux) * rx) / radius;
        const float spin = f32(static_cast<double>(lateral) * along);
        victim.yaw = victim.yaw + static_cast<double>(spin) / 6.0;

        // 0x40e1ba..0x40e1e2: a = rel_x * Nx, b = rel_y * Ny (floats), and the
        // normal relative speed c = (a + b) / speed.
        const float a_term = f32(static_cast<double>(rel_x) * vnx);  // [esp+0x24]
        const float b_term = f32(static_cast<double>(rel_y) * vny);  // [esp+0x30]
        const float c = f32((static_cast<double>(a_term) + b_term) / speed);  // [esp+0x10]

        // 0x40e1e2..0x40e22f: restitution e = 0.95 + 0.5 * x, with x from
        // original_restitution_term. Runtime evidence (MCR-13 original contact at
        // tick 468, fitted e = 0.585366 for c = -0.729268) fixes x = c for c < 0.
        // Round 13 decode: x = -1 also for c < -1 (fcomp with -1.0 at 0x45c390),
        // and x = 0 for c > 0 (the victim separates; no capture exercises it).
        const float x_term = original_restitution_term(c);
        const float e = f32(static_cast<double>(x_term) * 0.5 + kRestitutionBase);

        // 0x40e0c5 and 0x40e228: the victim loses grip.
        victim.grip = false;

        // 0x40e239..0x40e247: jn = (-a - b) * e, float.
        const float jn = f32((-static_cast<double>(a_term) - b_term) * e);  // [esp+0x24]
        // 0x40e249..0x40e26f: w = -e * (rel_x*Ny - rel_y*Nx), float.
        const float et = f32((static_cast<double>(rel_x) * vny -
                              static_cast<double>(rel_y) * vnx) * e);
        const float w = -et;  // [esp+0x18]
        // 0x40e26f..0x40e29f: dvx = jn*Nx - w*Ny, dvy = jn*Ny + w*Nx (floats).
        const float dvx = f32(static_cast<double>(jn) * vnx - static_cast<double>(w) * vny);
        const float dvy = f32(static_cast<double>(jn) * vny + static_cast<double>(w) * vnx);
        // 0x40e2a3 / 0x40e2b1: the velocity is replaced by avg + dv (double store).
        // FLD and FADD use DWORD operands. The sum goes directly into a
        // QWORD without another binary32 spill (Versus tick 404).
        victim.vel_x = static_cast<double>(avg_vx) + dvx;
        victim.vel_y = static_cast<double>(avg_vy) + dvy;

        // 0x40e2b7..0x40e2e5: q = 1 + (u . N), clamped to [0, 0.5].
        const double dot = static_cast<double>(uy) * vny + static_cast<double>(ux) * vnx;
        float q = f32(dot + 1.0);
        if (!(q >= 0.0F)) q = 0.0F;   // 0x40e2ef
        if (q > 0.5F) q = 0.5F;       // 0x40e30a
        // 0x40e323..0x40e335: weight w = q + 0.5 in [0.5, 1.0].
        const float weight = f32(static_cast<double>(q) + 0.5);

        // 0x40e339..0x40e35b: source flag from +0xb08 of the other car.
        const bool booster = source.ram_booster;
        // impulse = -(weight * c * speed) / (mass / 2) * 1.2, then -0.3 unless the
        // source flag is set. -w*c*speed equals -w*(rel . N).
        const double num = -(static_cast<double>(weight) * c) * static_cast<double>(speed);
        const double quotient = num / (static_cast<double>(victim.nominal_mass) / 2.0);
        double impulse_d = static_cast<double>(kImpulseScale) * quotient;
        if (!booster) impulse_d -= static_cast<double>(kImpulseDrag);  // 0x40e35d
        float impulse = f32(impulse_d);                         // [esp+0x14]

        // 0x40e363..0x40e39b: clamp to [0, 1.5].
        if (!(impulse >= 0.0F)) impulse = 0.0F;
        if (impulse > 1.5F) impulse = 1.5F;
        // 0x40e39b..0x40e3a9: the source flag triples the clamped impulse.
        if (booster) impulse = f32(static_cast<double>(impulse) * 3.0);

        // 0x40e3ad..0x40e3ca: amount = trunc(10 * impulse + 0.5), then
        // FUN_0040ef00(amount, cause) on the victim. The cause is the other car's
        // +0xaa4 and is passed even when the amount is zero.
        const std::int32_t amount = ftol32(static_cast<double>(impulse) * 10.0 + 0.5);
        out.damage[out.damage_count++] = {k, amount, source.participant};

        // 0x40e3cf..0x40e3e8: store the impulse on the victim (+0xb7c) and keep the
        // running maximum over both victims.
        victim.last_impulse = impulse;
        if (impulse > max_j) max_j = impulse;
    }
    out.max_impulse = max_j;

    // 0x40e3fe..0x40e40d: no spark when the maximum impulse is not positive.
    if (!(max_j > 0.0F)) return out;

    // 0x40e40f..0x40e46c: spark at the first car's position, then intensity.
    VehicleCollisionEffect effect;
    effect.x = f32(first.pos_x);
    effect.y = f32(first.pos_y);
    effect.intensity = ftol32((static_cast<double>(max_j) * kIntensityScale +
                               kIntensityOffset) * 255.0);
    out.effect = effect;
    return out;
}

}  // namespace mcr::simulation
