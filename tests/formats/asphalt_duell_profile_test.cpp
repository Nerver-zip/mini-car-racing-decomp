#include "mcr/formats/asphalt_duell_profile.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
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

// Synthetic saved championship in driver record 0 (offset 0x330).
bool championship_checks() {
    bool ok = true;
    auto file = AsphaltDuellSaveFile::defaults(0U);
    ok &= check(!file.has_championship(0U));
    ok &= check(file.add_driver("A").has_value());
    ok &= check(!file.has_championship(0U) && !file.championship(0U) &&
                !file.erase_championship(0U));

    std::vector<std::byte> bytes{file.bytes().begin(), file.bytes().end()};
    constexpr std::size_t record = 0x330U;
    bytes[record + 0x7eU] = std::byte{3};
    bytes[record + 0x7fU] = std::byte{2};
    write_u32_le(bytes, record + 0x80U, 41U);
    for (std::size_t i = 0U; i < 8U; ++i) {
        write_i32_le(bytes, record + 0x84U + 4U * i,
                     static_cast<std::int32_t>(1000U + i));
        write_i32_le(bytes, record + 0xa4U + 4U * i,
                     static_cast<std::int32_t>(i) - 1);
        write_i32_le(bytes, record + 0x2c4U + 4U * i,
                     static_cast<std::int32_t>(7U - i));
        const auto car = record + 0xc4U + 0x40U * i;
        for (const std::size_t id : {3U, 6U, 8U, 10U, 12U, 14U})
            write_i32_le(bytes, car + 4U * id, -1);
    }
    constexpr std::int32_t human[16]{4, 12, 1, 1, 2, 3, 8, 5,
                                     -1, 0, 0, 2, 4, 1, 1, 4};
    for (std::size_t i = 0U; i < 16U; ++i)
        write_i32_le(bytes, record + 0xc4U + 4U * i, human[i]);

    const auto loaded = AsphaltDuellSaveFile::load(bytes);
    if (!loaded) return false;
    const auto save = loaded->championship(0U);
    if (!save) return false;
    ok &= check(save->league == 3U && save->difficulty == 2U &&
                save->next_driver == 41U);
    ok &= check(save->money[0] == 1000 && save->money[7] == 1007);
    ok &= check(save->driver_ids[0] == -1 && save->driver_ids[7] == 6);
    ok &= check(save->order[0] == 7 && save->order[7] == 0);
    const auto& car = save->cars[0];
    ok &= check(car.model == 4 && car.emblem == 12 && car.armor == 1 &&
                car.special == 1 && car.tires == 2 && car.motor == 3);
    ok &= check(car.front[0].id == 8 && car.front[0].level == 5 &&
                car.front[1].id == -1 && car.front[2].id == 0 &&
                car.front[2].level == 2);
    ok &= check(car.back.id == 4 && car.back.level == 1 &&
                car.extra.id == 1 && car.extra.level == 4);
    ok &= check(!loaded->championship(1U) && !loaded->championship(8U));

    // Compare against independently packed bytes, including untouched
    // names, bindings, options, records and neighbouring driver slots.
    ok &= check(file.set_championship(0U, *save) && file.bytes() == loaded->bytes());
    ok &= check(!file.set_championship(1U, *save) && !file.set_championship(8U, *save));
    auto invalid = *save;
    invalid.league = 7;
    invalid.cars.back().extra.level = 6;
    ok &= check(!file.set_championship(0U, invalid));
    invalid = *save;
    invalid.league = 0;
    ok &= check(!file.set_championship(0U, invalid) && file.bytes() == loaded->bytes());

    // A CPU can keep purchasing from its rebuilt queue after level five.
    // Only accept the reachable bounds, and only on a computer-owned row.
    constexpr std::array limits{9, 6, 6, 9, 5};
    for (std::size_t i = 0; i < limits.size(); ++i) {
        auto restored = *save;
        restored.driver_ids[1] = 0;
        restored.cars[1].back = {static_cast<std::int32_t>(i), limits[i]};
        auto copy = file;
        ok &= check(copy.set_championship(0U, restored));
        auto again = AsphaltDuellSaveFile::load(copy.bytes());
        if (!again || !again->championship(0U)) return 1;
        ok &= check(again->championship(0U)->cars[1].back.level == limits[i]);
        ++restored.cars[1].back.level;
        ok &= check(!copy.set_championship(0U, restored) && copy.bytes() == again->bytes());
        restored.cars[1].back.level = 6;
        restored.driver_ids[1] = -1;
        ok &= check(!restored.valid());
        restored.cars[1].back.level = 1;
        restored.cars[0].back = {static_cast<std::int32_t>(i), 6};
        ok &= check(!restored.valid());
    }

    ok &= check(file.add_driver("B").has_value());
    for (std::uint8_t league = 1; league <= 7; ++league) {
        for (std::uint8_t difficulty = 0; difficulty <= 2; ++difficulty) {
            auto promotion = *save;
            promotion.league = league;
            promotion.difficulty = difficulty;
            promotion.next_driver = 64;
            promotion.cars[7].motor = difficulty;
            promotion.money[7] = league * 1000;
            ok &= check(file.set_championship(1U, promotion));
            const auto reloaded = AsphaltDuellSaveFile::load(file.bytes());
            if (!reloaded) return false;
            const auto first = reloaded->championship(0U);
            const auto second = reloaded->championship(1U);
            ok &= check(first && first->money[7] == 1007 && first->league == 3);
            ok &= check(second && second->league == league &&
                        second->difficulty == difficulty && second->next_driver == 64 &&
                        second->cars[7].motor == difficulty && second->money[7] == league * 1000);
        }
    }

    // Out-of-range fields refuse the save but keep the flag.
    for (const std::size_t offset : {0x7eU, 0x7fU, 0x81U, 0x87U, 0xa4U + 4U,
                                     0x2c4U, 0xc4U, 0xc4U + 0x40U * 7U + 4U,
                                     0xc4U + 24U, 0xc4U + 28U}) {
        auto broken = bytes;
        broken[record + offset] = std::byte{0x80};
        const auto bad = AsphaltDuellSaveFile::load(broken);
        ok &= check(bad && bad->has_championship(0U) &&
                    !bad->championship(0U));
    }

    // Losing the save clears byte +0x7e only.
    auto erased = *loaded;
    ok &= check(erased.erase_championship(0U));
    ok &= check(!erased.has_championship(0U));
    auto expected = loaded->bytes();
    expected[record + 0x7eU] = std::byte{0};
    ok &= check(erased.bytes() == expected);
    return ok;
}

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
    ok &= check(!file.blank_record(0U));
    ok &= check(file.blank_record(7U));
    ok &= check(file.delete_driver(0U) && file.driver_count() == 2U);
    ok &= check(file.driver_name(0U) == "B" && file.driver_name(1U) == "C");
    // The pilot byte is not adjusted and now names the vacated record.
    ok &= check(file.pilot_index() == 2U && !file.selected_driver());
    // The vacated record is all zero, unlike the 0xff emblem of a record the
    // default buffer never used.
    const auto vacated = std::span{file.bytes()}.subspan(
        0x330U + 2U * 0x2e4U, 0x2e4U);
    ok &= check(std::all_of(vacated.begin(), vacated.end(), [](std::byte value) {
        return value == std::byte{0};
    }));
    ok &= check(file.bytes()[0x330U + 3U * 0x2e4U + 0x7dU] == std::byte{0xff});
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

    ok &= check(championship_checks());

    return ok ? 0 : 1;
}
