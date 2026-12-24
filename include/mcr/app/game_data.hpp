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
    std::optional<std::filesystem::path> executable;       // --exe
    // <root>/data/original of the installation that owns this program.
    std::optional<std::filesystem::path> installed_dir;
};

// The player's own files, read by menus and races. The original executable is
// only a data source (wheel texture, smoke noise, weapon palettes, debris
// meshes, computer names) and is never started.
struct GameFiles {
    std::filesystem::path dat;
    std::filesystem::path font8; // FONT6 is looked up beside it
    // Empty when it was not found; those visuals then use their fallbacks.
    std::filesystem::path executable;
    // The folder of the asset packages, which are not the original's.
    std::filesystem::path assets;
};

struct GameData : GameFiles {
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
//
// `executable` is the pinned build found beside that data or, in a checkout,
// under original/asphalt-duell. An unknown build still supplies fonts but is
// left out, so its offsets are never read.
//
// An installed game (installed_dir) uses that directory alone unless --data,
// --dat or --font8 is given: no environment, package or checkout fallback.
// Both files must be present and the executable must match its SHA-256.
[[nodiscard]] GameData resolve_game_data(const GameDataRequest &request);

// Whether the file is the hash-pinned AsphaltDuell.exe.
[[nodiscard]] bool is_original_executable(const std::filesystem::path &path);

}  // namespace mcr::app
