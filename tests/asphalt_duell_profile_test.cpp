#include "mcr/formats/asphalt_duell_profile.hpp"

#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

namespace {

using mcr::formats::AsphaltDuellProfile;
using mcr::formats::AsphaltDuellSaveFile;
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

bool save_file_checks() {
    bool ok = true;
    auto file = AsphaltDuellSaveFile::defaults(0U);
    ok &= check(file.driver_count() == 0U && file.volume() == 100U);
    ok &= check(!file.selected_driver() && !file.alpha_shadows());
    ok &= check(file.antialiasing() == 1U && file.course_ticks(0U) == -1);
    ok &= check(file.course_holder(0U).empty());

    ok &= check(file.add_driver("A") == 0U && file.add_driver("B") == 1U);
    ok &= check(file.add_driver("C") == 2U && !file.add_driver(""));
    ok &= check(file.bindings(1U) ==
                mcr::formats::asphalt_duell_default_bindings);
    ok &= check(file.bytes()[0x330U + 0x11U] == std::byte{4});
    ok &= check(file.bytes()[0x330U + 0x15U] == std::byte{0xcd});
    ok &= check(file.bytes()[0x330U + 0x7dU] == std::byte{0xff});

    file.select_driver(2U);
    ok &= check(file.delete_driver(0U) && file.driver_count() == 2U);
    ok &= check(file.driver_name(0U) == "B" && file.driver_name(1U) == "C");
    ok &= check(file.selected_driver() == 1U);
    ok &= check(file.delete_driver(1U) && !file.selected_driver());

    ok &= check(file.record_course_time(34U, 500, "B"));
    ok &= check(!file.record_course_time(34U, 500, "C"));
    ok &= check(!file.record_course_time(34U, 501, "C"));
    ok &= check(file.record_course_time(34U, 499, "C"));
    ok &= check(file.course_ticks(34U) == 499 && file.course_holder(34U) == "C");
    // A zero or negative entry never blocks a new record.
    ok &= check(file.record_course_time(0U, 0, "B"));
    ok &= check(file.record_course_time(0U, 900, "C"));
    for (int i = 0; i < 10; ++i) static_cast<void>(file.add_driver("X"));
    ok &= check(file.driver_count() == 8U);

    const auto loaded = AsphaltDuellSaveFile::load(file.bytes());
    ok &= check(loaded && loaded->bytes() == file.bytes());
    auto wrong = file.bytes();
    wrong[0x1a50U] = std::byte{3};
    ok &= check(!AsphaltDuellSaveFile::load(wrong));
    return ok;
}

} // namespace

int main() {
    bool ok = true;
    ok &= save_file_checks();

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
