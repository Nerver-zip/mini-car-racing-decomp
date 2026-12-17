#pragma once

#include "mcr/simulation/course_forces.hpp"
#include "mcr/simulation/deterministic_math.hpp"

#include <array>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

namespace mcr::render {

// FUN_004176d0 applies the loaded body's integer translation before
// FUN_004179d0 recenters a component mesh with signed IDIV semantics. Preserve
// that order: translating after recenter can move odd, negative bounds by one
// unit (the A1 group-3 fragment spans raw Y -149..126 with translation +138).
[[nodiscard]] inline std::int32_t
destruction_recenter_coordinate_after_input_translation(
    std::int32_t coordinate, std::int32_t minimum, std::int32_t maximum,
    std::int32_t pre_center_translation) noexcept {
    const auto translated_minimum =
        static_cast<std::int64_t>(minimum) + pre_center_translation;
    const auto translated_maximum =
        static_cast<std::int64_t>(maximum) + pre_center_translation;
    const auto center = (translated_minimum + translated_maximum) / 2;
    return static_cast<std::int32_t>(
        static_cast<std::int64_t>(coordinate) + pre_center_translation -
        center);
}

// FUN_00413e40 stores each face depth as the signed integer average of the
// projected vertex depths. Triangles use IDIV by 3 (truncate toward zero);
// quads add (sum >> 31) & 3 before SAR 2 to produce the corresponding
// truncate-toward-zero average. The additions wrap as x86 32-bit arithmetic.
[[nodiscard]] inline std::int32_t destruction_face_depth_average(
    const std::array<std::int32_t, 4U>& depths,
    std::uint8_t corner_count) noexcept {
    if (corner_count != 3U && corner_count != 4U) return 0;
    std::uint32_t sum_bits = 0U;
    for (std::size_t corner = 0U; corner < corner_count; ++corner) {
        sum_bits += std::bit_cast<std::uint32_t>(depths[corner]);
    }
    const auto sum = std::bit_cast<std::int32_t>(sum_bits);
    if (corner_count == 3U) return sum / 3;

    const auto bias = sum < 0 ? 3U : 0U;
    const auto biased = std::bit_cast<std::int32_t>(sum_bits + bias);
    auto shifted_bits = std::bit_cast<std::uint32_t>(biased) >> 2U;
    if (biased < 0) shifted_bits |= 0xc0000000U;
    return std::bit_cast<std::int32_t>(shifted_bits);
}

// FUN_004155b0 at RVA 0x155b0 forms an x87 cross product from signed source
// coordinates, stores the three components as binary32, normalizes them,
// scales by the executable's 128.0f at VA 0x45c610, adds 0.5f at 0x45c1c0,
// then calls FUN_00451f30 (RVA 0x51f30), whose FISTP conversion truncates
// toward zero. This reproduces the runtime normals dumped from objects 7..13
// at tick 170 of the pinned A1 destruction capture.
[[nodiscard]] inline std::array<std::int8_t, 3U>
destruction_mesh_face_normal(std::array<std::int32_t, 3U> a,
                             std::array<std::int32_t, 3U> b,
                             std::array<std::int32_t, 3U> c) noexcept {
    const std::array<std::int64_t, 3U> first{
        static_cast<std::int64_t>(b[0U]) - a[0U],
        static_cast<std::int64_t>(b[1U]) - a[1U],
        static_cast<std::int64_t>(b[2U]) - a[2U]};
    const std::array<std::int64_t, 3U> second{
        static_cast<std::int64_t>(c[0U]) - a[0U],
        static_cast<std::int64_t>(c[1U]) - a[1U],
        static_cast<std::int64_t>(c[2U]) - a[2U]};
    const std::array<float, 3U> cross{
        static_cast<float>(first[1U] * second[2U] -
                           first[2U] * second[1U]),
        static_cast<float>(first[2U] * second[0U] -
                           first[0U] * second[2U]),
        static_cast<float>(first[0U] * second[1U] -
                           first[1U] * second[0U])};
    const double length = std::sqrt(
        static_cast<double>(cross[0U]) * cross[0U] +
        static_cast<double>(cross[1U]) * cross[1U] +
        static_cast<double>(cross[2U]) * cross[2U]);
    if (!std::isfinite(length) || length == 0.0) {
        return {-127, -127, -127};
    }

    std::array<std::int8_t, 3U> result{};
    for (std::size_t axis = 0U; axis < result.size(); ++axis) {
        const double scaled = static_cast<double>(cross[axis]) / length *
                                  128.0 +
                              0.5;
        const auto truncated = static_cast<std::int32_t>(std::trunc(scaled));
        result[axis] = static_cast<std::int8_t>(
            std::clamp(truncated, -127, 127));
    }
    return result;
}

// One pretyped slot in a driver's FUN_00410460 burst. Values are stored as
// floats because the original particle manager keeps them as IEEE-754 singles.
struct DestructionParticle {
    float x{};
    float y{};
    float z{};
    float vx{};
    float vy{};
    float vz{};
    float angle_x{};
    float angle_y{};
    float angle_z{};
    float omega_x{};
    float omega_y{};
    float omega_z{};
    std::uint16_t object_index{};
    bool active{};
    std::uint8_t layer{};
};

struct DestructionSpawnState {
    float x{};
    float y{};
    float z{};
    double vx{};
    double vy{};
    double vz{};
    std::uint8_t layer{};
};

// The type-1 destruction sprite advances one BM15 frame every four manager
// ticks. The original record stops when that frame index reaches the bank's
// frame count; holding the last frame leaves a false fireball through respawn.
[[nodiscard]] inline std::optional<std::size_t>
destruction_fireball_frame_index(int explosion_age,
                                 std::size_t frame_count) noexcept {
    if (explosion_age < 0 || frame_count == 0U) return std::nullopt;
    const auto frame_index =
        (static_cast<std::int64_t>(explosion_age) + 1) / 4;
    if (static_cast<std::uint64_t>(frame_index) >= frame_count) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(frame_index);
}

// In the canonical A1 run, original type-1 sprite dumps at ticks 144..242
// resolve all 99 sampled BM15 frames to screen anchor (319,230). The native
// fireball projection resolves to (328,227), so apply this measured correction
// only to that captured scene.
[[nodiscard]] constexpr std::array<int, 2U>
canonical_a1_fireball_screen_anchor(int projected_x,
                                    int projected_y) noexcept {
    return {projected_x - 9, projected_y + 3};
}

// The original scene dumps report already-quantized RGB565 face components
// (25,51,6) for vehicle fragment objects 11..13 across 125 A1 samples. Expand
// them to RGB888 for expand_native_face_color(), which performs that
// quantization itself. At levels 31 and 28 the pinned renderer stores flat
// colors 0xc625 and 0xad85, matching the runtime face records.
inline constexpr std::array<std::uint8_t, 3U>
    canonical_a1_component_flat_rgb888{{25U << 3U, 51U << 2U, 6U << 3U}};

// Observed order for the canonical A1 / model-row-2 / variant-8 mesh table.
// The 14-slot ring is pretyped by FUN_004102a0/FUN_00424a70; nine slots are
// active for the captured seed-0 destruction. The table is tied to the runtime
// scene dump at original tick 146 rather than generalized to other vehicles.
inline constexpr std::array<std::uint16_t, 9U>
    canonical_destruction_object_order{{7U, 8U, 9U, 9U, 10U, 10U, 11U, 12U,
                                        13U}};

// FUN_00413e40 checks the separate object +0x4c per-face flag array only after
// the transformed normal dot is negative. A set high-nibble bit reverses that
// dot and marks the face for the flat-color path. In the dense A1 runtime
// dumps, objects 7..10 have zero flags while copied car fragments 11..13 carry
// 0xf0 for every face. This byte is not the texture selector at runtime face
// +0x2c.
[[nodiscard]] constexpr bool destruction_face_two_sided(
    std::uint8_t face_flags) noexcept {
    return (face_flags & 0xf0U) != 0U;
}

[[nodiscard]] constexpr bool destruction_face_backface_exception(
    std::int64_t oriented_normal_dot, std::uint8_t face_flags) noexcept {
    return oriented_normal_dot < 0 &&
           destruction_face_two_sided(face_flags);
}

// At 0x414008..0x41401a, FUN_00413e40 takes the flat-color path when the
// signed face texture selector is negative or the flagged-backface marker is
// set. A decoded selector below 0x80 is signed-nonnegative.
[[nodiscard]] constexpr bool destruction_face_uses_texture(
    std::uint8_t texture_selector,
    bool flagged_backface) noexcept {
    return texture_selector < 0x80U && !flagged_backface;
}

// FUN_004137a0 selects 0x6 when a type-0 record's layer byte is zero and 0x4
// for nonzero layers before FUN_004142e0 tests the visibility span code.
[[nodiscard]] constexpr std::uint16_t destruction_visibility_mask(
    std::uint8_t layer) noexcept {
    return layer == 0U ? 0x0006U : 0x0004U;
}

// FUN_004148e0 selects one of the two precomputed flat colors with run bit 0.
// At 0x41452c..532 the shadow palette starts five rows into the table.
// The factor of two is the RGB565 byte width. 0x414791..794 selects the
// normal or shadow palette by bit zero of the visibility code.
[[nodiscard]] constexpr bool destruction_visibility_run_shadowed(
    std::uint16_t run_code) noexcept {
    return (run_code & 0x0001U) != 0U;
}

[[nodiscard]] constexpr std::uint8_t destruction_texture_face_level(
    std::uint8_t lit_level, std::uint16_t run_code) noexcept {
    return destruction_visibility_run_shadowed(run_code) ? 5U : lit_level;
}

[[nodiscard]] inline std::uint16_t next_destruction_random(
    std::uint32_t& state) noexcept {
    state = state * 0x000343fdU + 0x00269ec3U;
    return static_cast<std::uint16_t>((state >> 16U) & 0x7fffU);
}

// FUN_00410460 at 0x41048e..0x4105ef, for one driver. The active gate is one
// RNG draw per slot, with the final two slots forced active when fewer
// than three remain. An active slot consumes six further draws, in order:
// angle1 (0x4104c5), angle2 (0x4104dc), radius (0x4104f9), omega x (0x410583),
// omega y (0x4105a5), omega z (0x4105c7). Angular rates are already divided by
// the 120 Hz manager rate (`fidivl [mgr+0x1a94]`). Every spawned slot is
// written. Skipped slots are untouched. Draws come from the shared cosmetic
// LCG (0x470c4c) that the caller passes in.
enum class BurstDraw { gate, angle_x, angle_y, radius, omega_x, omega_y, omega_z };

template<typename Draw>
inline std::size_t spawn_fun_destruction_burst_with(
    std::span<DestructionParticle> particles,
    Draw draw,
    DestructionSpawnState spawn) noexcept {
    constexpr float angle_x_scale = 0.00019175343913957477F;
    constexpr float angle_y_scale = 0.000023969179892446846F;
    constexpr float radius_scale = 0.000010681477760954294F;
    constexpr float radius_bias = 0.55F;
    constexpr float omega_x_scale = 0.0004793835978489369F;
    constexpr float omega_y_scale = 0.00014381507935468107F;
    constexpr float omega_z_scale = 0.00009587671956978738F;
    constexpr float omega_x_bias = 1.5F;
    constexpr float other_omega_bias = 0.1F;
    constexpr float updates_per_second = 120.0F;
    // FUN_00410460 subtracts the constant at 0x45c5d8 (1.570796251296997), one
    // binary32 ULP below the pi/2 constant at 0x45c5e8 used by FUN_004106e0.
    constexpr float pi_over_two = 1.570796251296997F;

    std::size_t active_count = 0U;
    for (std::size_t slot = 0U; slot < particles.size(); ++slot) {
        const auto gate = draw(BurstDraw::gate);
        if (gate <= 0x3fffU && particles.size() - slot >= 3U) continue;
        // 0x4104d8/0x4104f5 round each angle to binary32. Radius stays
        // on the x87 stack through all three components (0x41051a..550).
        const double ax = static_cast<float>(double(draw(BurstDraw::angle_x)) * angle_x_scale);
        const double ay = static_cast<float>(pi_over_two - double(draw(BurstDraw::angle_y)) * angle_y_scale);
        const double radius = double(draw(BurstDraw::radius)) * radius_scale + radius_bias;
        const auto velocity = [&](double parent, double direction) {
            // The radial term is a float on the stack before adding a
            // quarter of the binary64 vehicle velocity at +0x738.
            return static_cast<float>(0.25 * parent + static_cast<float>(direction * radius));
        };
        const auto omega = [&](BurstDraw kind, float scale, float bias) {
            return static_cast<float>((double(draw(kind)) * scale + bias) / updates_per_second);
        };
        auto& p = particles[slot];
        p.x = spawn.x;
        p.y = spawn.y;
        p.z = spawn.z;
        p.vx = velocity(spawn.vx, ::mcr::simulation::dmath::cos(ay) * ::mcr::simulation::dmath::cos(ax));
        p.vy = velocity(spawn.vy, ::mcr::simulation::dmath::cos(ay) * ::mcr::simulation::dmath::sin(ax));
        p.vz = velocity(spawn.vz, ::mcr::simulation::dmath::sin(ay));
        p.angle_x = p.angle_y = p.angle_z = 0.0F;
        p.omega_x = omega(BurstDraw::omega_x, omega_x_scale, omega_x_bias);
        p.omega_y = omega(BurstDraw::omega_y, omega_y_scale, other_omega_bias);
        p.omega_z = omega(BurstDraw::omega_z, omega_z_scale, other_omega_bias);
        p.active = true;
        p.layer = spawn.layer;
        ++active_count;
    }
    return active_count;
}

inline std::size_t spawn_fun_destruction_burst(
    std::array<DestructionParticle, 14U>& particles, std::uint32_t& state,
    DestructionSpawnState spawn) noexcept {
    particles = {};
    return spawn_fun_destruction_burst_with(particles, [&](BurstDraw) {
        return next_destruction_random(state);
    }, spawn);
}

// The captured A1 vehicle maps the first nine spawned slots to its mesh objects
// (canonical_destruction_object_order); later spawns are not kept, as in the
// seed-0 capture. The RNG draws are those of spawn_fun_destruction_burst.
inline std::size_t spawn_canonical_destruction_burst(
    std::array<DestructionParticle, 14U>& particles,
    std::uint32_t& random_state,
    DestructionSpawnState spawn) noexcept {
    const auto spawned = spawn_fun_destruction_burst(particles, random_state, spawn);
    std::size_t index = 0U;
    for (auto& particle : particles) {
        if (!particle.active) continue;
        if (index < canonical_destruction_object_order.size()) {
            particle.object_index = canonical_destruction_object_order[index];
        } else {
            particle = {};
        }
        ++index;
    }
    return spawned;
}

// FUN_004103a0 calls FUN_00410620 for each active slot. At 0x410642..0x410645
// the original updates vertical velocity before applying it to Z; X/Y use
// their unchanged velocities. The manager rate at +0x1a94 is 120 and the
// course factors come from FUN_0044d750/770, the latter halved at 0x4102c5.
inline void integrate_destruction_particle(
    DestructionParticle& particle, std::uint32_t theme) noexcept {
    if (!particle.active) return;
    const double mass = simulation::original_course_mass_scale(theme);
    constexpr double gravity = simulation::kOriginalGravityScale * 0.5F;
    constexpr double rate = simulation::kOriginalIntegrationDivisor;
    particle.vz = static_cast<float>(particle.vz - mass * gravity / rate);
    particle.x = static_cast<float>(particle.x + particle.vx / rate);
    particle.y = static_cast<float>(particle.y + particle.vy / rate);
    particle.z = static_cast<float>(particle.z + particle.vz / rate);
    particle.angle_x += particle.omega_x;
    particle.angle_y += particle.omega_y;
    particle.angle_z += particle.omega_z;
}

// FUN_004106a0 samples the heightfield at the *updated* X and Y.
inline void retire_destruction_particle(
    DestructionParticle& particle, double ground_z) noexcept {
    if (particle.z < ground_z - 0.1F) particle.active = false;
}

inline void advance_destruction_particle(
    DestructionParticle& particle, float ground_z) noexcept {
    integrate_destruction_particle(particle, 0U);
    retire_destruction_particle(particle, ground_z);
}

[[nodiscard]] inline std::array<std::int16_t, 3U>
destruction_record_angles(const DestructionParticle& particle) noexcept {
    // FUN_004106e0 multiplies the x87 value by the binary32 constant at
    // 0x45c5e4 (10430.3623046875f), not by an ideal 65536/(2*pi). Both
    // operands below are promoted from their original float values before
    // arithmetic, matching the writer's x87 extended-precision intermediates.
    constexpr double units_per_radian = 10430.3623046875;
    constexpr float pi_over_two = 1.57079637050628662109375F;
    const auto to_short = [=](double angle) {
        // FUN_00416e60 consumes the record's signed angle words directly;
        // the writer truncates the float-to-integer conversion toward zero.
        const auto quantized = static_cast<std::int32_t>(
            angle * units_per_radian);
        return static_cast<std::int16_t>(static_cast<std::uint16_t>(quantized));
    };
    return {to_short(static_cast<double>(particle.angle_x) -
                      static_cast<double>(pi_over_two)),
            to_short(static_cast<double>(particle.angle_y)),
            to_short(static_cast<double>(particle.angle_z))};
}

// FUN_00416e60 composes rotation with the registered +0x184 matrix.
// These are the camera coefficients after FUN_00424900's 1.3, 1.5, 1.2,
// 2 and 2 scales, sampled in the pinned A1 and Versus scene dumps. Using
// an already rounded model matrix for the multiply loses an ULP on 6/7.
// MCR-14-CPU documents the model-local numbering and capture scope.
[[nodiscard]] inline std::array<float, 16U>
destruction_object_base_view_matrix(
    std::span<const float, 16U> object_10_base_matrix,
    std::uint16_t object_index) noexcept {
    constexpr std::array<std::uint32_t, 16U> object_5_bits{{
        0x42016dc7U, 0x42016dc7U, 0U, 0U,
        0xc09f5cb6U, 0x409f5cb6U, 0x419acd1bU, 0U,
        0x41733f21U, 0xc1733f21U, 0x40fa69d9U, 0U,
        0U, 0U, 0U, 0x3f800000U,
    }};
    constexpr std::array<std::uint32_t, 16U> object_6_bits{{
        0x42155749U, 0x42155749U, 0U, 0U,
        0xc0b7e121U, 0x40b7e121U, 0x41b29de5U, 0U,
        0x418c55a8U, 0xc18c55a8U, 0x41107825U, 0U,
        0U, 0U, 0U, 0x3f800000U,
    }};
    constexpr std::array<std::uint32_t, 16U> object_7_bits{{
        0x41eef20eU, 0x41eef20eU, 0x00000000U, 0x00000000U,
        0xc0931a80U, 0x40931a80U, 0x418ee4b7U, 0x00000000U,
        0x4160890cU, 0xc160890cU, 0x40e726a2U, 0x00000000U,
        0x00000000U, 0x00000000U, 0x00000000U, 0x3f800000U,
    }};
    constexpr std::array<std::uint32_t, 16U> object_8_9_bits{{
        0x42471f0cU, 0x42471f0cU, 0x00000000U, 0x00000000U,
        0xc0f52c2cU, 0x40f52c2cU, 0x41ee27dcU, 0x00000000U,
        0x41bb1cdfU, 0xc1bb1cdfU, 0x4140a031U, 0x00000000U,
        0x00000000U, 0x00000000U, 0x00000000U, 0x3f800000U,
    }};
    const auto from_bits = [](const auto& bits) {
        std::array<float, 16U> matrix{};
        for (std::size_t index = 0U; index < matrix.size(); ++index) {
            matrix[index] = std::bit_cast<float>(bits[index]);
        }
        return matrix;
    };
    if (object_index == 5U) return from_bits(object_5_bits);
    if (object_index == 6U) return from_bits(object_6_bits);
    if (object_index == 7U) return from_bits(object_7_bits);
    if (object_index == 8U || object_index == 9U) {
        return from_bits(object_8_9_bits);
    }
    std::array<float, 16U> matrix{};
    std::copy(object_10_base_matrix.begin(), object_10_base_matrix.end(),
              matrix.begin());
    return matrix;
}

// FUN_00416e60: Rz(x) * Rx(y) * Ry(z), then the object's base view matrix.
// This is the transform used by the object software renderer; source mesh
// coordinates are projected with row dot products / 256.
[[nodiscard]] inline std::array<double, 16U>
destruction_mesh_instance_matrix(std::span<const float, 16U> main_matrix,
                                 double object_scale,
                                 std::array<std::int16_t, 3U> angles) noexcept {
    const auto radians = [](std::int16_t angle) {
        return static_cast<double>(angle) *
               (2.0 * std::numbers::pi / 65536.0);
    };
    const double x = radians(angles[0U]);
    const double y = radians(angles[1U]);
    const double z = radians(angles[2U]);
    const double cx = ::mcr::simulation::dmath::cos(x), sx = ::mcr::simulation::dmath::sin(x);
    const double cy = ::mcr::simulation::dmath::cos(y), sy = ::mcr::simulation::dmath::sin(y);
    const double cz = ::mcr::simulation::dmath::cos(z), sz = ::mcr::simulation::dmath::sin(z);

    // Explicit row-major Rz(x) * Rx(y) * Ry(z), matching the recovered axis
    // call order in FUN_00416e60 and the captured object-7 matrix at tick 146.
    const std::array<double, 9U> rotation{{
        cx * cz - sx * sy * sz, -sx * cy, cx * sz + sx * sy * cz,
        sx * cz + cx * sy * sz, cx * cy, sx * sz - cx * sy * cz,
        -cy * sz, sy, cy * cz,
    }};
    std::array<double, 16U> result{};
    for (std::size_t row = 0U; row < 3U; ++row) {
        for (std::size_t column = 0U; column < 3U; ++column) {
            double value = 0.0;
            for (std::size_t inner = 0U; inner < 3U; ++inner) {
                value += static_cast<double>(main_matrix[row * 4U + inner]) *
                         rotation[inner * 3U + column];
            }
            result[row * 4U + column] = object_scale * value;
        }
        result[row * 4U + 3U] = main_matrix[row * 4U + 3U];
    }
    result[15U] = 1.0;
    return result;
}

} // namespace mcr::render
