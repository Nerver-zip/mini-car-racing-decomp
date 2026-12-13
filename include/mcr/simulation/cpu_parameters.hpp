#pragma once

#include <cstdint>
#include <optional>

namespace mcr::simulation {

// The numeric selectors stored by the original Versus setup are 0, 1 and 2.
enum class CpuDifficulty : std::uint32_t {
    easy = 0,
    medium = 1,
    hard = 2,
};

// Controller fields copied from one 0x38-byte row at Original VA 0x46d000,
// then adjusted by FUN_00403530. Names stay tied to offsets because their
// meanings inside the decision algorithm are still being reconstructed.
struct OriginalCpuParameters {
    float value_110{};
    std::uint32_t value_114{};
    float value_118{};
    std::uint32_t value_11c{};
    float value_120{};
    float value_124{};
    float value_128{};
    float value_12c{};
    std::int32_t value_130{};
    std::int32_t value_134{};
    float value_138{};
    float value_13c{};
    std::uint32_t value_140{};
    std::uint32_t value_144{};

    std::int32_t interval_1ac{30};
    float multiplier_1b8{};
};

// Returns the modeled profile and difficulty-adjusted subset of the controller
// parameters for one source profile (0..63) and one Versus difficulty. Rows
// 32..63 and each runtime +0x144 word are synthesized by the original startup
// routine. Other
// controller fields are initialized elsewhere. Invalid selectors return
// std::nullopt so malformed descriptors cannot index outside the data table.
[[nodiscard]] std::optional<OriginalCpuParameters> original_cpu_parameters(
    std::uint32_t profile, CpuDifficulty difficulty) noexcept;

} // namespace mcr::simulation
