#include "mcr/simulation/cpu_parameters.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace mcr::simulation {
namespace {

struct Profile {
    float value_110;
    std::uint32_t value_114;
    float value_118;
    std::uint32_t value_11c;
    float value_120;
    float value_124;
    float value_128;
    float value_12c;
    std::int32_t value_130;
    std::int32_t value_134;
    float value_138;
    float value_13c;
    std::uint32_t value_140;
    std::uint32_t value_144{};
};

// Base controller profiles recovered from the 32 records at Original VA
// 0x46d000. Each source row is 0x38 bytes and its final dword (+0x144) is
// overwritten at startup. Float literals round-trip to the source bits.
constexpr std::array<Profile, 32> kBaseProfiles{{
    {3.0F, 3U, 0.2F, 1U, 0.5F, -1.0F, 0.3F, 3.0F, 80, 60, 0.7F, 1.5F, 0U}, // profile 0
    {2.0F, 3U, 0.2F, 1U, 0.5F, -1.0F, 0.5F, 3.0F, 80, 60, 0.7F, 1.0F, 257U}, // profile 1
    {1.0F, 3U, 0.6F, 1U, 0.5F, 0.7F, 0.2F, 3.0F, 100, 40, 1.0F, 1.0F, 256U}, // profile 2
    {3.0F, 2U, 0.8F, 1U, 0.5F, -1.0F, 0.3F, 2.0F, 80, 80, 1.0F, 1.2F, 0U}, // profile 3
    {5.0F, 4U, 0.5F, 1U, 0.4F, -1.0F, 0.3F, 3.0F, 50, 50, 0.6F, 0.6F, 257U}, // profile 4
    {2.0F, 4U, 0.4F, 1U, 0.6F, -1.0F, 0.1F, 4.0F, 90, 100, 0.7F, 1.2F, 0U}, // profile 5
    {5.0F, 4U, 0.8F, 1U, 0.9F, -1.0F, 0.7F, 3.0F, 60, 100, 0.4F, 0.5F, 256U}, // profile 6
    {3.0F, 4U, 0.4F, 1U, 0.6F, -1.0F, 0.5F, 5.0F, 40, 80, 0.7F, 0.8F, 1U}, // profile 7
    {1.0F, 2U, 0.7F, 1U, 0.3F, -1.0F, -0.3F, 3.0F, 70, 40, 0.5F, 0.7F, 259U}, // profile 8
    {3.0F, 2U, 0.1F, 1U, 0.5F, -1.0F, 0.2F, 3.0F, 120, 10, 0.7F, 0.4F, 257U}, // profile 9
    {1.0F, 2U, 0.9F, 1U, 0.8F, -1.0F, 0.5F, 1.0F, 120, 60, 0.9F, 1.2F, 2U}, // profile 10
    {3.0F, 2U, 0.7F, 1U, 0.6F, -1.0F, -0.3F, 3.0F, 200, 50, 0.8F, 0.8F, 259U}, // profile 11
    {2.0F, 2U, 0.2F, 1U, 0.4F, -1.0F, -0.3F, 2.0F, 70, 90, 1.0F, 0.9F, 0U}, // profile 12
    {3.0F, 2U, 0.5F, 1U, 0.7F, -1.0F, 0.7F, 3.0F, 50, 80, 0.5F, 1.5F, 257U}, // profile 13
    {1.0F, 2U, 0.6F, 1U, 0.9F, -1.0F, -0.3F, 2.0F, 80, 40, 1.0F, 0.7F, 2U}, // profile 14
    {2.0F, 3U, 0.9F, 1U, 0.3F, -1.0F, 0.3F, 3.0F, 40, 100, 0.6F, 2.0F, 257U}, // profile 15
    {1.0F, 4U, 0.2F, 1U, 0.2F, -1.0F, -0.3F, 3.0F, 120, 60, 0.8F, 0.0F, 3U}, // profile 16
    {3.0F, 3U, 0.5F, 1U, 0.5F, -1.0F, -1.0F, 3.0F, 80, 80, 0.5F, 0.5F, 256U}, // profile 17
    {3.0F, 3U, 0.7F, 1U, 0.4F, -1.0F, 0.4F, 4.0F, 80, 60, 0.8F, 0.9F, 259U}, // profile 18
    {1.0F, 3U, 0.3F, 1U, 0.6F, -1.0F, -0.3F, 3.0F, 120, 70, 1.0F, 1.5F, 0U}, // profile 19
    {2.0F, 3U, 0.6F, 1U, 0.4F, -1.0F, 0.1F, 2.0F, 100, 40, 0.9F, 0.8F, 1U}, // profile 20
    {5.0F, 3U, 0.4F, 1U, 0.5F, -1.0F, -0.3F, 2.0F, 60, 40, 1.0F, 0.8F, 259U}, // profile 21
    {4.0F, 2U, 0.7F, 1U, 0.6F, -1.0F, 0.3F, 1.0F, 120, 70, 1.0F, 1.2F, 258U}, // profile 22
    {2.0F, 2U, 0.2F, 1U, 0.4F, -1.0F, -0.3F, 3.0F, 100, 40, 0.5F, 0.5F, 1U}, // profile 23
    {3.0F, 2U, 0.5F, 1U, 0.7F, -1.0F, -0.7F, 2.0F, 90, 30, 0.7F, 1.0F, 256U}, // profile 24
    {6.0F, 2U, 0.6F, 1U, 0.9F, -1.0F, -0.3F, 4.0F, 110, 70, 0.8F, 1.0F, 258U}, // profile 25
    {4.0F, 2U, 0.9F, 1U, 0.3F, -1.0F, 0.1F, 3.0F, 70, 70, 0.8F, 0.7F, 257U}, // profile 26
    {3.0F, 3U, 0.7F, 1U, 0.4F, -1.0F, -0.4F, 2.0F, 120, 80, 1.0F, 1.2F, 257U}, // profile 27
    {1.0F, 3U, 0.3F, 1U, 0.6F, -1.0F, -0.3F, 3.0F, 70, 90, 0.4F, 1.1F, 3U}, // profile 28
    {1.0F, 4U, 0.6F, 1U, 0.4F, -1.0F, 0.7F, 4.0F, 40, 40, 0.7F, 1.5F, 1U}, // profile 29
    {3.0F, 3U, 0.2F, 1U, 0.5F, -1.0F, 0.3F, 1.5F, 80, 100, 1.0F, 1.1F, 2U}, // profile 30
    {5.0F, 4U, 0.4F, 1U, 0.5F, -1.0F, 0.9F, 3.0F, 30, 120, 0.7F, 0.6F, 2U}, // profile 31
}};

constexpr std::uint32_t lcg_next(std::uint32_t& state) noexcept {
    state = state * 0x343fdU + 0x269ec3U;
    return (state >> 16U) & 0x7fffU;
}

constexpr std::uint32_t lcg_scaled(std::uint32_t& state,
                                   std::uint32_t count) noexcept {
    return (lcg_next(state) * count) >> 15U;
}

constexpr Profile select_profile_fields(std::uint32_t& state) noexcept {
    const auto choose = [&state](auto member) constexpr {
        return kBaseProfiles[lcg_scaled(state, 32U)].*member;
    };
    Profile result{};
    result.value_110 = choose(&Profile::value_110);
    result.value_114 = choose(&Profile::value_114);
    result.value_118 = choose(&Profile::value_118);
    result.value_11c = choose(&Profile::value_11c);
    result.value_120 = choose(&Profile::value_120);
    result.value_124 = choose(&Profile::value_124);
    result.value_128 = choose(&Profile::value_128);
    result.value_12c = choose(&Profile::value_12c);
    result.value_130 = choose(&Profile::value_130);
    result.value_134 = choose(&Profile::value_134);
    result.value_138 = choose(&Profile::value_138);
    result.value_13c = choose(&Profile::value_13c);
    const auto low = kBaseProfiles[lcg_scaled(state, 32U)].value_140 & 0xffU;
    const auto high = kBaseProfiles[lcg_scaled(state, 32U)].value_140 & 0xff00U;
    result.value_140 = low | high;
    return result;
}

constexpr std::array<Profile, 64> make_runtime_profiles() noexcept {
    std::array<Profile, 64> profiles{};
    for (std::size_t i = 0; i < kBaseProfiles.size(); ++i)
        profiles[i] = kBaseProfiles[i];

    // FUN_0044eec0 makes the second half by independently choosing each
    // field from a base row, then writes one raw LCG word to +0x144 in all 64
    // rows. FUN_00418c10 resets this state to zero before calling it.
    std::uint32_t state = 0U;
    for (std::size_t i = kBaseProfiles.size(); i < profiles.size(); ++i)
        profiles[i] = select_profile_fields(state);
    for (auto& profile : profiles)
        profile.value_144 = lcg_next(state);
    return profiles;
}

constexpr auto kRuntimeProfiles = make_runtime_profiles();

constexpr std::array<float, 3> kDifficultyMultiplier{0.89F, 0.95F, 1.0F};
constexpr std::array<std::int32_t, 3> kIntegerScale{100, 70, 35};
constexpr std::array<float, 3> kValue138Increment{-0.1F, 0.0F, 0.3F};
constexpr std::array<float, 3> kValue12cMultiplier{0.8F, 1.0F, 1.4F};
constexpr std::array<float, 3> kValue128Increment{0.3F, 0.0F, 0.1F};
constexpr std::array<float, 3> kValue110Multiplier{0.8F, 1.0F, 1.6F};

std::int32_t wrapped_multiply(std::int32_t left, std::int32_t right) noexcept {
    const auto product = static_cast<std::uint32_t>(left) *
                         static_cast<std::uint32_t>(right);
    return std::bit_cast<std::int32_t>(product);
}

std::int32_t wrapped_add(std::int32_t left, std::int32_t right) noexcept {
    const auto sum = static_cast<std::uint32_t>(left) +
                     static_cast<std::uint32_t>(right);
    return std::bit_cast<std::int32_t>(sum);
}

} // namespace

std::optional<OriginalCpuParameters> original_cpu_parameters(
    std::uint32_t profile, CpuDifficulty difficulty) noexcept {
    const auto difficulty_index = static_cast<std::uint32_t>(difficulty);
    if (profile >= kRuntimeProfiles.size() || difficulty_index >= kDifficultyMultiplier.size())
        return std::nullopt;

    const auto& source = kRuntimeProfiles[profile];
    OriginalCpuParameters result{
        source.value_110, source.value_114, source.value_118, source.value_11c,
        source.value_120, source.value_124, source.value_128, source.value_12c,
        source.value_130, source.value_134, source.value_138, source.value_13c,
        source.value_140, source.value_144, 30, 0.0F,
    };
    const auto index = static_cast<std::size_t>(difficulty_index);
    const auto scale = kIntegerScale[index];

    // FUN_00403530, instructions 0x4036e2..0x403776. Keep both 32-bit
    // multiply wrap points and signed division order from the original.
    auto adjust_integer = [interval = result.interval_1ac, scale](std::int32_t value) {
        auto scaled = wrapped_multiply(value, interval) / 100;
        scaled = wrapped_multiply(scaled, scale) / 100;
        return scaled;
    };
    result.value_130 = adjust_integer(result.value_130);
    result.value_134 = adjust_integer(result.value_134);
    if (difficulty == CpuDifficulty::easy) {
        result.value_130 = wrapped_add(result.value_130, 30);
        result.value_134 = wrapped_add(result.value_134, 40);
    }

    // x87 operations in FUN_00403530 store each result to binary32 memory.
    result.multiplier_1b8 = kDifficultyMultiplier[index];
    result.value_138 = result.value_138 + kValue138Increment[index];
    if (!(result.value_138 >= 0.0F)) result.value_138 = 0.0F;

    result.value_12c = result.value_12c * kValue12cMultiplier[index];
    if (result.value_128 >= 0.0F)
        result.value_128 = kValue128Increment[index] + result.value_128;
    // The original x87 unordered comparison also clamps a NaN to the cap.
    if (!(result.multiplier_1b8 >= result.value_128))
        result.value_128 = result.multiplier_1b8;

    if (difficulty == CpuDifficulty::hard)
        result.value_114 += 1U;
    result.value_110 = result.value_110 * kValue110Multiplier[index];
    return result;
}

} // namespace mcr::simulation
