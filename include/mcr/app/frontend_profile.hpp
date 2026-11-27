#pragma once

#include "mcr/app/frontend_navigation.hpp"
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
// Replaces the file through a temporary sibling. Returns false on I/O failure.
[[nodiscard]] bool write_frontend_profile(
    const std::filesystem::path& path,
    const formats::AsphaltDuellSaveFile& file);

}  // namespace mcr::app
