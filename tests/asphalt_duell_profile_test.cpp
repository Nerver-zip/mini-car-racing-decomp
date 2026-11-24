#include "mcr/formats/asphalt_duell_profile.hpp"

#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

namespace {

using mcr::formats::AsphaltDuellProfile;
using mcr::formats::AsphaltDuellProfileError;
using mcr::formats::AsphaltDuellProfileErrorCode;
using mcr::formats::AsphaltDuellProfileParseResult;
using mcr::formats::asphalt_duell_profile_best_centis;
using mcr::formats::asphalt_duell_profile_course_selector;
using mcr::formats::asphalt_duell_profile_course_tick;
using mcr::formats::asphalt_duell_profile_size;
using mcr::formats::asphalt_duell_profile_tick_count;
using mcr::formats::asphalt_duell_profile_tick_index;
using mcr::formats::asphalt_duell_profile_tick_table_offset;
using mcr::formats::asphalt_duell_profile_version;
using mcr::formats::asphalt_duell_profile_version_offset;
using mcr::formats::parse_asphalt_duell_profile;

void write_u32_le(std::vector<std::byte>& bytes, std::size_t offset,
                  std::uint32_t value) {
    for (std::size_t i = 0; i < 4; ++i) {
        bytes[offset + i] =
            static_cast<std::byte>((value >> (8U * i)) & 0xffU);
    }
}

void write_i32_le(std::vector<std::byte>& bytes, std::size_t offset,
                  std::int32_t value) {
    write_u32_le(bytes, offset, static_cast<std::uint32_t>(value));
}

std::vector<std::byte> make_profile() {
    std::vector<std::byte> bytes(asphalt_duell_profile_size);
    write_u32_le(bytes, 0U, 1U);   // observed profile header word 0
    write_u32_le(bytes, 4U, 2U);   // observed profile header word 1
    write_u32_le(bytes, asphalt_duell_profile_version_offset,
                 asphalt_duell_profile_version);
    return bytes;
}

bool check(bool condition) { return condition; }

} // namespace

int main() {
    bool ok = true;

    ok &= check(asphalt_duell_profile_tick_index(0) == 160);
    ok &= check(asphalt_duell_profile_tick_index(4) == 164);
    ok &= check(asphalt_duell_profile_tick_index(9) == 169);
    // The original formula aliases selector slots 5..9 onto the next page:
    // selector 10 -> (1 + 0x20) * 5 + 0 = 165, the same index as selector 5.
    ok &= check(asphalt_duell_profile_tick_index(10) == 165);
    ok &= check(asphalt_duell_profile_tick_index(34) == 179);
    ok &= check(asphalt_duell_profile_tick_index(64) == 194);
    ok &= check(asphalt_duell_profile_tick_index(69) == 199);
    // C++ truncation matches the original's sign-corrected x86 division.
    ok &= check(asphalt_duell_profile_tick_index(-1) == 159);

    ok &= check(asphalt_duell_profile_course_selector(0) == 0);
    ok &= check(asphalt_duell_profile_course_selector(4) == 4);
    ok &= check(asphalt_duell_profile_course_selector(5) == 10);
    ok &= check(asphalt_duell_profile_course_selector(34) == 64);
    for (std::size_t course = 0; course < 35U; ++course) {
        ok &= check(asphalt_duell_profile_tick_index(
                        asphalt_duell_profile_course_selector(course)) ==
                    160 + static_cast<std::int64_t>(course));
    }

    auto bytes = make_profile();
    write_i32_le(bytes, asphalt_duell_profile_tick_table_offset + 160U * 4U,
                 4770);
    write_i32_le(bytes, asphalt_duell_profile_tick_table_offset + 194U * 4U,
                 6000);
    write_i32_le(bytes, asphalt_duell_profile_tick_table_offset + 161U * 4U,
                 -1);
    write_i32_le(bytes, asphalt_duell_profile_tick_table_offset + 162U * 4U,
                 1);

    const auto parsed = parse_asphalt_duell_profile(bytes);
    const auto* profile = std::get_if<AsphaltDuellProfile>(&parsed);
    ok &= check(profile != nullptr);
    if (profile == nullptr) return 1;

    ok &= check(profile->version == 2U);
    ok &= check(profile->tick(160U) == 4770);
    ok &= check(profile->tick(200U) == std::nullopt);

    ok &= check(asphalt_duell_profile_course_tick(*profile, 0U) == 4770);
    ok &= check(asphalt_duell_profile_course_tick(*profile, 34U) == 6000);
    ok &= check(asphalt_duell_profile_course_tick(*profile, 35U) ==
                std::nullopt);

    ok &= check(asphalt_duell_profile_best_centis(*profile, 0U) == 3975);
    ok &= check(asphalt_duell_profile_best_centis(*profile, 1U) ==
                std::nullopt);
    // 1 tick * 100 / 120 truncates to 0 centiseconds in the original.
    ok &= check(asphalt_duell_profile_best_centis(*profile, 2U) == 0);
    ok &= check(asphalt_duell_profile_best_centis(*profile, 34U) == 5000);

    std::vector<std::byte> short_bytes(asphalt_duell_profile_size - 1U);
    const auto short_result = parse_asphalt_duell_profile(short_bytes);
    const auto* short_error =
        std::get_if<AsphaltDuellProfileError>(&short_result);
    ok &= check(short_error != nullptr &&
                short_error->code ==
                    AsphaltDuellProfileErrorCode::too_small);

    auto wrong_version = make_profile();
    write_u32_le(wrong_version, asphalt_duell_profile_version_offset, 3U);
    const auto wrong_result = parse_asphalt_duell_profile(wrong_version);
    const auto* wrong_error =
        std::get_if<AsphaltDuellProfileError>(&wrong_result);
    ok &= check(wrong_error != nullptr &&
                wrong_error->code ==
                    AsphaltDuellProfileErrorCode::unsupported_version &&
                wrong_error->version == 3U);

    return ok ? 0 : 1;
}
