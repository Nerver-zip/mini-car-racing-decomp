#pragma once

#include "mcr/simulation/fun_cosmetic_rng.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace mcr::simulation {

// Nitro exhaust flame emitter: the boosted-car block of FUN_0040b9c0 at
// 0x40be41..0x40c0f8 (pinned SHA-256 75df2508...). Evidence:
// analysis/evidence/MCR-13-NITRO-FLAME-EMITTER.md.
//
// While car +0x874 > 0 and car +0x795 != 0, each tick builds two nozzles
// (k = 0, 1) by count samples (j). Each sample holds three world floats, one
// per matrix row (i). The draw cosmetic RNG is consumed three times per sample,
// in (k, j, i) order. A record per (k, j) is appended after its three samples.
// The original stores the records as pointers into car +0x604..+0x6f4; this
// port returns the sample values and the frame byte directly.
//
// x87 arithmetic is kept in long double (64-bit significand, the x87 default
// extended precision). Values are rounded to float at each explicit fstps. The
// operation order follows the instructions.

inline constexpr std::size_t kNitroFlameNozzles = 2U;
// car +0x604 holds 10 samples per nozzle (120 bytes); larger counts would write
// past the block into the position doubles at +0x6f8. The port refuses them.
inline constexpr std::int32_t kNitroFlameMaxCount = 10;

// 0x41ff62..0x41ff98: bank 111, signed frame count at +0x6a,
// stored at car +0x308 with a signed upper bound of ten.
[[nodiscard]] inline constexpr std::int32_t original_nitro_flame_count(
    std::uint16_t bank_frames) noexcept {
    const auto count = std::bit_cast<std::int16_t>(bank_frames);
    return count > kNitroFlameMaxCount ? kNitroFlameMaxCount : count;
}

struct FunNitroFlameInputs {
    // car +0x56c: row-major 3x4 orientation matrix. Columns 0 to 2 are the rotation. Column 3
    // is the zero translation of the identity init (FUN_004250e0); the flame reads columns 0
    // to 2 only, and the origin is `position` (round 23, not the render anchor).
    std::array<std::array<float, 4>, 3> matrix{};
    // car +0x6f8, +0x700, +0x708: world position as doubles.
    std::array<double, 3> position{};
    // car +0x5f8, +0x5fc, +0x600: nozzle base. x is the model-derived extent
    // (+0x808, FUN_00408110 0x408202), y is 0 and z is 0.03f (set at 0x407e9e).
    std::array<float, 3> nozzle_base{};
    // Per-nozzle lateral offset: nozzle 0 reads car +0x7d8, nozzle 1 reads car +0x7d4.
    // These are model-derived (equal to the extents at +0x804 and +0x800, FUN_00408110),
    // not the -/+0.09 reset values. The caller must supply them; the default is zero.
    std::array<float, kNitroFlameNozzles> nozzle_lateral{};
    std::int32_t booster_timer{};  // car +0x874
    bool car_active{};             // car +0x795 != 0
    // car +0x308, after the bank-dependent limit above.
    std::int32_t count{kNitroFlameMaxCount};
    std::uint8_t layer{};          // car +0x7b8 at emission (record +0x0c)
};

struct FunNitroFlameRecord {
    std::array<float, 3> position{};  // sample XYZ (record pointer target)
    std::uint8_t frame{};             // record +0x18: low byte of trunc(count * u)
    std::uint8_t layer{};             // record +0x0c
    std::uint8_t nozzle{};            // k
    std::uint8_t sample{};            // j
};

namespace detail {

// Rounds an extended-precision intermediate to float32 at an fstps.
[[nodiscard]] inline float nitro_store(long double value) noexcept {
    return static_cast<float>(value);
}

// FUN_0040b9c0 0x40bf0x..0x40c033 row dot product: M1*B1 + M2*B2, then + M0*B0,
// then + M3, then + T. Evaluated in that order, then stored as float.
[[nodiscard]] inline float nitro_row_point(const std::array<float, 4>& row, float bx, float by,
                                           float bz, float origin) noexcept {
    long double sum = static_cast<long double>(row[1]) * static_cast<long double>(by);
    sum = sum + static_cast<long double>(row[2]) * static_cast<long double>(bz);
    sum = sum + static_cast<long double>(row[0]) * static_cast<long double>(bx);
    sum = sum + static_cast<long double>(row[3]);
    sum = sum + static_cast<long double>(origin);
    return nitro_store(sum);
}

} // namespace detail

// Returns the flame records for one tick in original order (k major, then j).
// next_random15 is the process cosmetic RNG: it must return
// (state >> 16) & 0x7fff after one LCG step (FUN_0044fcb0). Returns an empty
// list when the gate, the count, or the sample capacity fails; no RNG draw is made.
template <typename NextRandom15>
[[nodiscard]] std::vector<FunNitroFlameRecord> original_nitro_flame_records(
    const FunNitroFlameInputs& in, NextRandom15&& next_random15) {
    std::vector<FunNitroFlameRecord> records;
    if (in.booster_timer <= 0 || !in.car_active) return records;
    if (in.count <= 0 || in.count > kNitroFlameMaxCount) return records;

    // T_i is float(car position component i). It is added to every row point.
    std::array<float, 3> origin{};
    for (std::size_t i = 0U; i < 3U; ++i) origin[i] = static_cast<float>(in.position[i]);

    const std::int32_t count = in.count;
    const float count_f = static_cast<float>(count);
    for (std::size_t k = 0U; k < kNitroFlameNozzles; ++k) {
        const float lateral = in.nozzle_lateral[k];
        // B: base with y += lateral / 4. A: base with x -= 0.1f, y += lateral / 3,
        // z += 0.0125f. out1 uses B and out2 uses A.
        const float bx = in.nozzle_base[0];
        const float by = detail::nitro_store(static_cast<long double>(lateral) / 4.0L +
                                             static_cast<long double>(in.nozzle_base[1]));
        const float bz = in.nozzle_base[2];
        const float ax = detail::nitro_store(static_cast<long double>(in.nozzle_base[0]) -
                                             static_cast<long double>(0.1F));
        const float ay = detail::nitro_store(static_cast<long double>(lateral) / 3.0L +
                                             static_cast<long double>(in.nozzle_base[1]));
        const float az = detail::nitro_store(static_cast<long double>(in.nozzle_base[2]) +
                                             static_cast<long double>(0.0125F));

        std::array<float, 3> out1{};
        std::array<float, 3> out2{};
        for (std::size_t i = 0U; i < 3U; ++i) {
            out1[i] = detail::nitro_row_point(in.matrix[i], bx, by, bz, origin[i]);
            out2[i] = detail::nitro_row_point(in.matrix[i], ax, ay, az, origin[i]);
        }

        for (std::int32_t j = 0; j < count; ++j) {
            // u = float(j / count); w = float(u + 0.2f); v = float(1 - u).
            const float u = detail::nitro_store(static_cast<long double>(static_cast<float>(j)) /
                                                static_cast<long double>(count_f));
            const float w = detail::nitro_store(static_cast<long double>(u) +
                                                static_cast<long double>(0.2F));
            const float v = detail::nitro_store(1.0L - static_cast<long double>(u));

            std::array<float, 3> sample{};
            for (std::size_t i = 0U; i < 3U; ++i) {
                // r = rng - 0x3fff, then float(r) exactly.
                const auto draw = static_cast<std::int32_t>(next_random15());
                const float r = static_cast<float>(draw - 0x3fff);
                // n = ((r * w) / 32767 * 0.1f) / 8, stored as float.
                long double noise = static_cast<long double>(r) * static_cast<long double>(w);
                noise = noise / 32767.0L;
                noise = noise * static_cast<long double>(0.1F);
                noise = noise / 8.0L;
                const float n = detail::nitro_store(noise);
                // sample_i = float((v * out1_i + u * out2_i) + n).
                long double value = static_cast<long double>(v) * static_cast<long double>(out1[i]);
                value = value + static_cast<long double>(u) * static_cast<long double>(out2[i]);
                value = value + static_cast<long double>(n);
                sample[i] = detail::nitro_store(value);
            }

            // Frame: low byte of the truncation of float(count) * u (fistpll with RC=truncate).
            const long double frame_value = static_cast<long double>(count_f) *
                                            static_cast<long double>(u);
            FunNitroFlameRecord record;
            record.position = sample;
            record.frame = static_cast<std::uint8_t>(static_cast<std::int64_t>(frame_value));
            record.layer = in.layer;
            record.nozzle = static_cast<std::uint8_t>(k);
            record.sample = static_cast<std::uint8_t>(j);
            records.push_back(record);
        }
    }
    return records;
}

// FUN_00420e80 builds the world records in car row order before the view
// loop. Every camera projects the same samples, including the random offsets.
inline void emit_nitro_flames(std::span<const OriginalVehicleState> cars,
                              std::uint16_t bank_frames,
                              std::uint32_t& cosmetic_state,
                              std::vector<FunNitroFlameRecord>& scene) {
    scene.clear();
    const auto count = original_nitro_flame_count(bank_frames);
    if (count <= 0) return;
    for (const auto& car : cars) {
        if (!car.car_active || car.booster_timer <= 0 ||
            !car.nitro_nozzle_base || !car.nitro_nozzle_lateral)
            continue;
        FunNitroFlameInputs inputs;
        inputs.count = count;
        // 0x40bef9..0x40bf58 transforms the nozzles with +0x56c,
        // then adds the current position, including contact displacement.
        inputs.matrix = original_movement_rotation(car);
        inputs.position = {car.pos_x, car.pos_y, car.pos_z};
        inputs.nozzle_base = *car.nitro_nozzle_base;
        inputs.nozzle_lateral = *car.nitro_nozzle_lateral;
        inputs.booster_timer = car.booster_timer;
        inputs.car_active = car.car_active;
        inputs.layer = static_cast<std::uint8_t>(car.current_layer); // +0x7b8
        const auto records = original_nitro_flame_records(inputs, [&cosmetic_state] {
            return next_fun_cosmetic_random(cosmetic_state);
        });
        scene.insert(scene.end(), records.begin(), records.end());
    }
}

} // namespace mcr::simulation
