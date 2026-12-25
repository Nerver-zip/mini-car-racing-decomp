#pragma once

#include "mcr/app/frontend_state.hpp"
#include "mcr/formats/asphalt_duell_profile.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>

namespace mcr::app {

// Keyboard code translation between SDL scancodes (frontend state) and the
// DirectInput scan codes stored in the original profile.
[[nodiscard]] std::optional<std::uint32_t> directinput_from_sdl_scancode(
    std::uint16_t scancode) noexcept;
[[nodiscard]] std::optional<std::uint16_t> sdl_scancode_from_directinput(
    std::uint32_t code) noexcept;

[[nodiscard]] VehicleLoadout championship_loadout(const formats::AsphaltDuellSavedCar& car);
// Convert the garage list positions back to the profile's installed IDs.
[[nodiscard]] formats::AsphaltDuellSavedCar championship_car(
    const VehicleLoadout& loadout, std::uint8_t emblem);
// Stage one complete single-player promotion before the New League dialog.
// A rejected snapshot leaves the old save and its menu projection intact.
[[nodiscard]] bool stage_championship_promotion(
    FrontendNavigationState& state, const formats::AsphaltDuellSavedChampionship& snapshot);

// Copy drivers, bindings, pilot, options and Time Trial records from the
// profile into the frontend state.
void load_frontend_profile(const formats::AsphaltDuellSaveFile& file,
                           FrontendNavigationState& state);
// Write the same fields back, preserving every unrecovered byte.
void store_frontend_profile(const FrontendNavigationState& state,
                            formats::AsphaltDuellSaveFile& file);

// nullopt when the file is missing or is not a version 2 profile.
[[nodiscard]] std::optional<formats::AsphaltDuellSaveFile>
read_frontend_profile(const std::filesystem::path& path);
// The layout version stored beside the profile as "<profile>.schema". Absent
// means 1, the original format. A game older than the file must not open it.
[[nodiscard]] std::filesystem::path profile_schema_file(const std::filesystem::path& profile);
[[nodiscard]] int read_profile_schema(const std::filesystem::path& profile);
// The World Tours of the same drivers, in a file beside the profile, and the
// file of the Championship Tour that came before it.
[[nodiscard]] std::filesystem::path world_tour_file(const std::filesystem::path& profile);
[[nodiscard]] std::filesystem::path championship_tour_file(const std::filesystem::path& profile);
// The statistics of the same drivers, also beside the profile.
[[nodiscard]] std::filesystem::path driver_stats_file(const std::filesystem::path& profile);
// Replaces the file by renaming a private staged write. Returns false on I/O failure.
[[nodiscard]] bool write_frontend_profile(
    const std::filesystem::path& path,
    const formats::AsphaltDuellSaveFile& file);

}  // namespace mcr::app
