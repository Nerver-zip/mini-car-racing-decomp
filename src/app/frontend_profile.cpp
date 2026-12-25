#include "mcr/app/frontend_profile.hpp"

#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace mcr::app {
namespace {

// {SDL scancode, DirectInput scan code}
constexpr std::array<std::pair<std::uint16_t, std::uint8_t>, 100U> key_codes{{
    {4, 30},    {5, 48},    {6, 46},    {7, 32},    {8, 18},    {9, 33},
    {10, 34},   {11, 35},   {12, 23},   {13, 36},   {14, 37},   {15, 38},
    {16, 50},   {17, 49},   {18, 24},   {19, 25},   {20, 16},   {21, 19},
    {22, 31},   {23, 20},   {24, 22},   {25, 47},   {26, 17},   {27, 45},
    {28, 21},   {29, 44},   {30, 2},    {31, 3},    {32, 4},    {33, 5},
    {34, 6},    {35, 7},    {36, 8},    {37, 9},    {38, 10},   {39, 11},
    {40, 28},   {41, 1},    {42, 14},   {43, 15},   {44, 57},   {45, 12},
    {46, 13},   {47, 26},   {48, 27},   {49, 43},   {51, 39},   {52, 40},
    {53, 41},   {54, 51},   {55, 52},   {56, 53},   {57, 58},   {58, 59},
    {59, 60},   {60, 61},   {61, 62},   {62, 63},   {63, 64},   {64, 65},
    {65, 66},   {66, 67},   {67, 68},   {68, 87},   {69, 88},   {71, 70},
    {73, 0xd2}, {74, 0xc7}, {75, 0xc9}, {76, 0xd3}, {77, 0xcf}, {78, 0xd1},
    {79, 0xcd}, {80, 0xcb}, {81, 0xd0}, {82, 0xc8}, {83, 69},   {84, 0xb5},
    {85, 55},   {86, 74},   {87, 78},   {88, 0x9c}, {89, 79},   {90, 80},
    {91, 81},   {92, 75},   {93, 76},   {94, 77},   {95, 71},   {96, 72},
    {97, 73},   {98, 82},   {99, 83},   {224, 29},  {225, 42},  {226, 56},
    {228, 0x9d}, {229, 54}, {230, 0xb8}, {100, 86}}};

// File binding index for each frontend binding index (up, left, right, down,
// Space, left Alt, left Ctrl, left Shift, Caps Lock).
constexpr std::array<std::size_t, 9U> file_binding_index{1U, 2U, 0U, 3U, 7U,
                                                         8U, 4U, 5U, 6U};

// 0..100 in the file, 0..255 in the frontend slider.
[[nodiscard]] std::uint8_t state_volume(std::uint8_t file) noexcept {
    return static_cast<std::uint8_t>((std::min<unsigned>(file, 100U) * 255U +
                                      50U) / 100U);
}
[[nodiscard]] std::uint8_t file_volume(std::uint8_t state) noexcept {
    return static_cast<std::uint8_t>((unsigned{state} * 100U + 127U) / 255U);
}

// Keep the complete snapshot alongside the garage projection.
[[nodiscard]] SavedChampionship project_championship(
    bool present, std::optional<formats::AsphaltDuellSavedChampionship> snapshot) {
    SavedChampionship result;
    result.present = present;
    result.roster = std::move(snapshot);
    const auto& save = result.roster;
    if (!save) return result;
    const auto& car = save->cars[0];
    // Decoding historical bytes and launching an eight-car race have
    // different requirements. A vacant saved row has no CPU profile.
    result.usable = save->driver_ids[0] == -1 &&
                    std::all_of(save->driver_ids.begin() + 1, save->driver_ids.end(),
                                [](auto id) { return id >= 0; });
    result.league = save->league;
    result.difficulty = save->difficulty == 0U ? ChampionshipDifficulty::easy
                        : save->difficulty == 1U
                            ? ChampionshipDifficulty::medium
                            : ChampionshipDifficulty::hard;
    result.credits = save->money[0];
    result.emblem = static_cast<std::uint8_t>(car.emblem);
    result.loadout = championship_loadout(car);
    return result;
}

[[nodiscard]] SavedChampionship saved_championship(
    const formats::AsphaltDuellSaveFile& file, std::size_t slot) {
    return project_championship(file.has_championship(slot), file.championship(slot));
}

[[nodiscard]] bool same_championship(const SavedChampionship& left,
                                     const SavedChampionship& right) {
    return left.roster == right.roster &&
           left.present == right.present && left.usable == right.usable &&
           left.league == right.league && left.credits == right.credits &&
           left.difficulty == right.difficulty &&
           left.emblem == right.emblem &&
           left.loadout.model == right.loadout.model;
}

}  // namespace

VehicleLoadout championship_loadout(const formats::AsphaltDuellSavedCar& car) {
    VehicleLoadout loadout;
    const auto level = [](std::int32_t value) {
        return static_cast<std::uint8_t>(value);
    };
    // The file stores item ids; the garage keeps list positions.
    const auto item = [&](const formats::AsphaltDuellSavedItem& saved,
                          std::size_t cell) {
        return saved.id < 0 || saved.level == 0
                   ? GarageItem{}
                   : GarageItem{static_cast<std::uint8_t>(cell),
                                level(saved.level)};
    };
    loadout.model = level(car.model);
    loadout.armor = level(car.armor);
    loadout.motor = level(car.motor);
    loadout.tires = level(car.tires);
    for (std::size_t i = 0U; i < car.front.size(); ++i) {
        const auto cell = std::find(frontend_weapon_order.begin(),
                                    frontend_weapon_order.end(),
                                    car.front[i].id);
        loadout.front[i] = item(
            car.front[i], static_cast<std::size_t>(
                              cell - frontend_weapon_order.begin()));
    }
    loadout.back = item(car.back, level(car.back.id));
    // Special list: Ram-Booster, Active armor, Jumpjets, Nitro.
    if (car.special >= 0)
        loadout.special = {level(car.special), 1U};
    loadout.extra = item(car.extra, level(car.extra.id) + 2U);
    return loadout;
}

formats::AsphaltDuellSavedCar championship_car(const VehicleLoadout& loadout,
                                               std::uint8_t emblem) {
    formats::AsphaltDuellSavedCar car;
    car.model = loadout.model;
    car.emblem = emblem;
    car.armor = loadout.armor;
    car.motor = loadout.motor;
    car.tires = loadout.tires;
    for (std::size_t i = 0; i < loadout.front.size(); ++i) {
        const auto item = loadout.front[i];
        if (item.level) car.front[i] = {frontend_weapon_order.at(item.cell), item.level};
    }
    if (loadout.back.level) car.back = {loadout.back.cell, loadout.back.level};
    if (loadout.special.level) car.special = loadout.special.cell;
    if (loadout.extra.level) car.extra = {loadout.extra.cell - 2, loadout.extra.level};
    return car;
}

bool stage_championship_promotion(FrontendNavigationState& state,
                                  const formats::AsphaltDuellSavedChampionship& snapshot) {
    if (state.network_session || state.local_mode_session || state.split_championship ||
        state.selected_driver_slot >= frontend_driver_count(state) || !snapshot.valid())
        return false;
    auto& save = state.saved_championships[state.selected_driver_slot];
    save = project_championship(true, snapshot);
    save.promoted = true;
    return true;
}

std::optional<std::uint32_t> directinput_from_sdl_scancode(
    std::uint16_t scancode) noexcept {
    for (const auto& [sdl, dik] : key_codes)
        if (sdl == scancode) return dik;
    return std::nullopt;
}

std::optional<std::uint16_t> sdl_scancode_from_directinput(
    std::uint32_t code) noexcept {
    for (const auto& [sdl, dik] : key_codes)
        if (dik == code) return sdl;
    return std::nullopt;
}

void load_frontend_profile(const formats::AsphaltDuellSaveFile& file,
                           FrontendNavigationState& state) {
    for (std::size_t slot = 0U; slot < state.driver_names.size(); ++slot) {
        state.driver_names[slot] = file.driver_name(slot);
        state.driver_emblems[slot] = file.emblem(slot);
        state.saved_championships[slot] = saved_championship(file, slot);
        auto& keys = state.driver_binding_sets[slot];
        keys = default_driver_bindings;
        if (const auto codes = file.bindings(slot)) {
            for (std::size_t i = 0U; i < keys.size(); ++i)
                if (const auto key = sdl_scancode_from_directinput(
                        (*codes)[file_binding_index[i]]))
                    keys[i] = *key;
        }
    }
    state.selected_driver_slot =
        static_cast<std::uint8_t>(file.pilot_index().value_or(0U));
    state.driver_bindings =
        state.driver_binding_sets[state.selected_driver_slot];
    for (std::size_t player = 1U; player < frontend_local_player_limit;
         ++player) {
        state.other_player_slots[player - 1U] = static_cast<std::uint8_t>(
            file.local_player(player).value_or(frontend_no_player));
    }
    state.sound_volume = state.pending_sound_volume =
        state_volume(file.volume());
    state.car_graphics_quality = state.pending_car_graphics_quality =
        static_cast<CarGraphicsQuality>(
            std::min<std::uint32_t>(file.antialiasing(), 2U));
    state.realistic_car_shadow = state.pending_realistic_car_shadow =
        file.alpha_shadows();
    for (std::size_t course = 0U; course < state.course_record_ticks.size();
         ++course) {
        const auto ticks = file.course_ticks(course);
        state.course_record_ticks[course] = ticks > 0 ? ticks : 0;
        state.course_record_drivers[course] =
            ticks > 0 ? file.course_holder(course) : std::string{};
    }
}

void store_frontend_profile(const FrontendNavigationState& state,
                            formats::AsphaltDuellSaveFile& file) {
    const auto count = frontend_driver_count(state);
    for (std::size_t slot = 0U; slot < formats::asphalt_duell_profile_record_count;
         ++slot) {
        // Between two drivers of one name only the saved championship tells
        // which record was deleted.
        const auto& saved = state.saved_championships[slot];
        const auto other_record = [&] {
            return !saved.erase && !saved.promoted && slot + 1U < file.driver_count() &&
                   file.driver_name(slot + 1U) == file.driver_name(slot) &&
                   !same_championship(saved_championship(file, slot), saved);
        };
        while (slot < file.driver_count() &&
               (slot >= count ||
                file.driver_name(slot) !=
                    state.driver_names[slot].substr(
                        0U, formats::asphalt_duell_profile_name_capacity - 1U) ||
                other_record()))
            file.delete_driver(slot);
        if (slot >= count) continue;
        if (slot >= file.driver_count() &&
            !file.add_driver(state.driver_names[slot]))
            continue;
        auto codes = *file.bindings(slot);
        auto updated = codes;
        for (std::size_t i = 0U; i < file_binding_index.size(); ++i)
            if (const auto code = directinput_from_sdl_scancode(
                    state.driver_binding_sets[slot][i]))
                updated[file_binding_index[i]] = *code;
        if (updated != codes) file.set_bindings(slot, updated);
        file.set_emblem(slot, state.driver_emblems[slot]);
        if (saved.erase) {
            file.erase_championship(slot);
        } else if (saved.promoted && saved.roster) {
            if (!file.set_championship(slot, *saved.roster))
                throw std::logic_error("invalid staged championship");
        }
    }
    if (state.blank_driver_record) file.blank_record(file.driver_count());
    file.select_driver(count == 0U ? std::nullopt
                                   : std::optional<std::size_t>{
                                         state.selected_driver_slot});
    for (std::size_t player = 1U; player < frontend_local_player_limit;
         ++player) {
        const auto slot = state.other_player_slots[player - 1U];
        file.set_local_player(player,
                              slot < formats::asphalt_duell_profile_record_count
                                  ? std::optional<std::size_t>{slot}
                                  : std::nullopt);
    }
    if (state_volume(file.volume()) != state.sound_volume)
        file.set_volume(file_volume(state.sound_volume));
    file.set_antialiasing(
        static_cast<std::uint32_t>(state.car_graphics_quality));
    file.set_alpha_shadows(state.realistic_car_shadow);
    for (std::size_t course = 0U; course < state.course_record_ticks.size();
         ++course) {
        if (state.course_record_ticks[course] > 0)
            static_cast<void>(file.record_course_time(
                course, state.course_record_ticks[course],
                state.course_record_drivers[course]));
    }
}

std::optional<formats::AsphaltDuellSaveFile> read_frontend_profile(
    const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    formats::AsphaltDuellSaveFile::Bytes content{};
    if (!stream.read(reinterpret_cast<char*>(content.data()),
                     static_cast<std::streamsize>(content.size())) ||
        stream.peek() != std::char_traits<char>::eof() || !stream.eof())
        return std::nullopt;
    return formats::AsphaltDuellSaveFile::load(content);
}

std::filesystem::path profile_schema_file(const std::filesystem::path& profile) {
    auto path = profile;
    path += ".schema";
    return path;
}

std::filesystem::path world_tour_file(const std::filesystem::path& profile) {
    return profile.parent_path() / "WorldTour.json";
}

std::filesystem::path championship_tour_file(const std::filesystem::path& profile) {
    return profile.parent_path() / "ChampionshipTour.json";
}

std::filesystem::path driver_stats_file(const std::filesystem::path& profile) {
    return profile.parent_path() / "DriverStats.json";
}

int read_profile_schema(const std::filesystem::path& profile) {
    std::error_code error;
    const auto path = profile_schema_file(profile);
    if (std::filesystem::symlink_status(path, error).type() ==
        std::filesystem::file_type::not_found)
        return 1;
    // Only an absent marker implies schema 1. A partial number, an I/O
    // failure or an unreadable marker must not authorize an older game.
    constexpr int unknown = std::numeric_limits<int>::max();
    if (!std::filesystem::is_regular_file(path, error)) return unknown;
    std::ifstream stream(path);
    int schema{};
    if (!(stream >> schema) || schema < 1) return unknown;
    stream >> std::ws;
    return stream.eof() && !stream.bad() ? schema : unknown;
}

bool write_frontend_profile(const std::filesystem::path& path,
                            const formats::AsphaltDuellSaveFile& file) {
    std::error_code error;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), error);
        if (error) return false;
    }

    // Reserving a directory atomically keeps concurrent writers from sharing
    // a temporary file. Keep it next to the destination for the final rename.
    std::filesystem::path stage;
    for (unsigned attempt = 0; attempt < 64; ++attempt) {
        auto candidate = path;
        candidate += ".tmp." + std::to_string(attempt);
        if (std::filesystem::create_directory(candidate, error)) {
            stage = std::move(candidate);
            break;
        }
        if (error && error != std::errc::file_exists) return false;
    }
    if (stage.empty()) return false;

    const auto temporary = stage / "profile";
    bool saved = false;
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        stream.write(reinterpret_cast<const char*>(file.bytes().data()),
                     static_cast<std::streamsize>(file.bytes().size()));
        stream.close();
        if (stream) {
            std::filesystem::rename(temporary, path, error);
            saved = !error;
        }
    }
    std::filesystem::remove(temporary, error);
    std::filesystem::remove(stage, error);
    return saved;
}

}  // namespace mcr::app
