// Bounded CPU setup regression for the profile table and FUN_00403530
// difficulty transform. The Easy profile-24 values are also present in the
// private CPU1 Original setup capture recorded for MCR-14.
#include "mcr/simulation/cpu_parameters.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <iostream>
#include <optional>

namespace {

int failures = 0;

void expect(bool condition, const char* label) {
    if (condition) return;
    ++failures;
    std::cerr << "FAIL " << label << '\n';
}

std::uint32_t bits(float value) {
    return std::bit_cast<std::uint32_t>(value);
}

void check_easy_profile_24() {
    const auto parameters =
        mcr::simulation::original_cpu_parameters(24U, mcr::simulation::CpuDifficulty::easy);
    expect(parameters.has_value(), "profile 24 Easy is supported");
    if (!parameters) return;

    expect(bits(parameters->value_110) == 0x4019999aU, "profile 24 Easy +110");
    expect(parameters->value_114 == 2U, "profile 24 Easy +114");
    expect(bits(parameters->value_118) == 0x3f000000U, "profile 24 Easy preserves +118");
    expect(parameters->value_11c == 1U, "profile 24 Easy preserves +11c");
    expect(bits(parameters->value_120) == 0x3f333333U, "profile 24 Easy preserves +120");
    expect(bits(parameters->value_124) == 0xbf800000U, "profile 24 Easy preserves +124");
    expect(bits(parameters->value_128) == 0xbf333333U, "negative +128 is unchanged");
    expect(bits(parameters->value_12c) == 0x3fcccccdU, "profile 24 Easy +12c");
    expect(parameters->value_130 == 57, "profile 24 Easy +130");
    expect(parameters->value_134 == 49, "profile 24 Easy +134");
    expect(bits(parameters->value_138) == 0x3f199999U, "profile 24 Easy +138");
    expect(bits(parameters->value_13c) == 0x3f800000U, "profile 24 Easy preserves +13c");
    expect(parameters->value_140 == 0x100U, "profile 24 Easy preserves +140");
    expect(parameters->value_144 == 0x7382U,
           "profile 24 +144 from startup LCG table generation");
    expect(parameters->interval_1ac == 30, "Versus setup interval +1ac");
    expect(bits(parameters->multiplier_1b8) == 0x3f63d70aU, "Easy multiplier +1b8");
}

void check_other_difficulties() {
    const auto medium =
        mcr::simulation::original_cpu_parameters(24U, mcr::simulation::CpuDifficulty::medium);
    expect(medium.has_value(), "profile 24 Medium is supported");
    if (medium) {
        expect(bits(medium->multiplier_1b8) == 0x3f733333U, "Medium multiplier +1b8");
        expect(bits(medium->value_110) == 0x40400000U, "Medium +110");
        expect(bits(medium->value_12c) == 0x40000000U, "Medium +12c");
        expect(medium->value_130 == 18, "Medium +130");
        expect(medium->value_134 == 6, "Medium +134");
        expect(bits(medium->value_138) == 0x3f333333U, "Medium +138");
        expect(medium->value_114 == 2U, "Medium leaves +114");
    }

    const auto hard =
        mcr::simulation::original_cpu_parameters(24U, mcr::simulation::CpuDifficulty::hard);
    expect(hard.has_value(), "profile 24 Hard is supported");
    if (hard) {
        expect(bits(hard->multiplier_1b8) == 0x3f800000U, "Hard multiplier +1b8");
        expect(bits(hard->value_110) == 0x4099999aU, "Hard +110");
        expect(bits(hard->value_12c) == 0x40333333U, "Hard +12c");
        expect(hard->value_130 == 9, "Hard +130");
        expect(hard->value_134 == 3, "Hard +134");
        expect(bits(hard->value_138) == 0x3f800000U, "Hard +138");
        expect(hard->value_114 == 3U, "Hard increments +114");
    }
}

void check_profile_bounds() {
    for (std::uint32_t profile = 0; profile < 64U; ++profile) {
        expect(mcr::simulation::original_cpu_parameters(
                   profile, mcr::simulation::CpuDifficulty::easy).has_value(),
               "all 64 runtime profile rows are addressable");
    }
    expect(!mcr::simulation::original_cpu_parameters(
                64U, mcr::simulation::CpuDifficulty::easy),
           "profile outside populated table is rejected");
    expect(!mcr::simulation::original_cpu_parameters(
                24U, static_cast<mcr::simulation::CpuDifficulty>(3U)),
           "unknown difficulty is rejected");
}

} // namespace

int main() {
    check_easy_profile_24();
    check_other_difficulties();
    check_profile_bounds();
    return failures == 0 ? 0 : 1;
}
