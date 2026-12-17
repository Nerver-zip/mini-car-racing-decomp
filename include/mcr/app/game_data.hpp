#pragma once

// Locating the player's own Asphalt Duell data for a relocatable package.
// No SDL, no window: the frontend shows the returned text when data is
// missing. Nothing here copies or ships game data.

#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::app {

// Bounded PE32 resource lookup for a named GDATA resource (CGSYSTEMFONT6/8)
// in the original executable. Returns nullopt on any malformed structure.
[[nodiscard]] std::optional<std::vector<std::byte>>
extract_gdata_resource(std::span<const std::byte> image, std::string_view name);

// Per-user writable directory (profile, font cache):
// Windows %APPDATA%\mini-car-racing, otherwise $XDG_DATA_HOME/mini-car-racing
// or ~/.local/share/mini-car-racing. Empty when no location is known.
[[nodiscard]] std::filesystem::path user_data_directory();

// Directory containing the running executable, or empty.
[[nodiscard]] std::filesystem::path executable_directory();

struct GameDataRequest {
    std::optional<std::filesystem::path> data_dir;  // --data
    std::optional<std::filesystem::path> dat;       // --dat
    std::optional<std::filesystem::path> font8;     // --font8
    std::filesystem::path executable_dir;           // package root
    std::filesystem::path user_dir;                 // per-user data
    std::filesystem::path working_dir;              // checkout fallback
    std::optional<std::filesystem::path> environment_dir;  // MCR_DATA_DIR
};

struct GameData {
    std::filesystem::path dat;
    std::filesystem::path font8;   // FONT6 is looked up beside it
    std::filesystem::path origin;  // directory that supplied the DAT
    bool fonts_extracted{};        // copied from AsphaltDuell.exe to the cache
};

class GameDataMissing : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

// Candidate order: --data, MCR_DATA_DIR, <exe>/data, <exe>, <user>/data,
// then the checkout's extracted/asphalt-duell. A directory qualifies with
// datfile.dat plus either the GDATA font files (in it or resources/) or
// AsphaltDuell.exe, whose fonts are extracted to <user>/cache. File names
// match case-insensitively. Throws GameDataMissing with player guidance.
[[nodiscard]] GameData resolve_game_data(const GameDataRequest &request);

}  // namespace mcr::app
