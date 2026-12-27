#pragma once

#include "mcr/app/gamepad.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace mcr::app {

// The execution profile owns the save namespace, even with all features off.
enum class Experience : std::uint8_t { classic, enhanced };
// Which progress an Enhanced session opens. Classic always opens Classic
// progress. `classic` shares that one save between both experiences; the
// default keeps Enhanced progress separate. Only the launch command decides
// (`--progress classic`); the preference never redirects a running game.
enum class EnhancedProgress : std::uint8_t { separate, classic };

// Launch capabilities that a game build advertises in --build-info and its
// package's feature list alongside the feature keys, without a switch of
// their own. "classic-progress": the game accepts `--progress classic`.
// "assets-<name>-<layout>": the game reads this asset package.
// "optional-assets-<name>-<layout>": the same, but the package is large, so it
// comes only when the player asks the launcher for it.
inline constexpr std::string_view classic_progress_capability = "classic-progress";
inline constexpr std::string_view championship_tour_assets = "assets-championship-tour-1";
inline constexpr std::string_view optional_assets = "optional-";
inline constexpr std::string_view experimental_league_capability =
    "optional-assets-experimental-league-1";
inline constexpr std::string_view experimental_league_hd_capability =
    "optional-assets-experimental-league-hd-1";
inline constexpr std::string_view experimental_league_assets =
    experimental_league_capability.substr(optional_assets.size());
inline constexpr std::string_view experimental_league_hd_assets =
    experimental_league_hd_capability.substr(optional_assets.size());
inline constexpr std::array launch_capabilities{
    classic_progress_capability, championship_tour_assets, experimental_league_capability,
    experimental_league_hd_capability};
enum class Feature : std::uint8_t {
    gamepad,
    steering,
    pedals,
    vibration,
    graphics,
    native_rendering,
    widescreen,
    enhanced_textures,
    texture_filtering,
    custom_modes,
    championship_tour,
    driver_stats,
    shortcut_warning,
    experimental_league,
    count
};

struct FeatureDefinition {
    Feature id;
    std::string_view key; // stable identifier in packages and preferences
    std::string_view name;
    std::string_view description;
    std::optional<Feature> dependency;
    bool default_on;
    // Released games had this feature before the one it now depends on.
    bool older_than_dependency{};
};

// Put prerequisites first. The resolver visits each definition once. A feature
// that others depend on is a category: the launcher shows the others below it
// while it is on. New features start on, so a category that is off is also how
// a player says no to what later versions add to it.
inline constexpr std::array feature_definitions{
    FeatureDefinition{Feature::gamepad, "gamepad", "Gamepad support",
                      "Drive and navigate menus with a controller.", std::nullopt, true},
    FeatureDefinition{Feature::steering, "steering", "Analog steering",
                      "Move the stick a little for gentle turns.", Feature::gamepad, true},
    FeatureDefinition{Feature::pedals, "pedals", "Analog throttle and brake",
                      "Squeeze the triggers to vary acceleration and braking.", Feature::gamepad,
                      true},
    FeatureDefinition{Feature::vibration, "vibration", "Controller vibration",
                      "Feel impacts and other race events on supported controllers.",
                      Feature::gamepad, true},
    FeatureDefinition{Feature::graphics, "graphics", "Enhanced graphics",
                      "Use the whole screen and finer artwork. Switched off, you see the "
                      "original's 640x480 picture.",
                      std::nullopt, true},
    FeatureDefinition{Feature::native_rendering, "hd-rendering", "High resolution rendering",
                      "Draw cars, text and menus with every pixel of your screen.",
                      Feature::graphics, true, true},
    FeatureDefinition{Feature::widescreen, "widescreen", "Widescreen",
                      "Show more of the course on wide screens.", Feature::graphics, true, true},
    FeatureDefinition{Feature::enhanced_textures, "enhanced-textures", "Enhanced textures",
                      "Use sharper artwork: made on this computer from your own game, or "
                      "downloaded for Off the Road.",
                      Feature::graphics, true, true},
    FeatureDefinition{Feature::texture_filtering, "texture-filtering",
                      "Enhanced texture filtering",
                      "Keep artwork smooth and steady when it is enlarged or seen at an angle.",
                      Feature::graphics, true, true},
    // Everything to play that the original game did not have.
    FeatureDefinition{Feature::custom_modes, "custom-modes", "Custom modes",
                      "Play what the original never had. Switched off, Enhanced is the original "
                      "game with your picture and controller features. Nothing you did in the new "
                      "modes is lost.",
                      std::nullopt, true},
    FeatureDefinition{Feature::championship_tour, "championship-tour", "World Tour",
                      "Race around the world and to the Moon at your own pace. Every world you "
                      "complete stays open.",
                      Feature::custom_modes, true, true},
    FeatureDefinition{Feature::driver_stats, "driver-stats", "Driver Statistics",
                      "Keep a career history and personal records for each of your drivers.",
                      std::nullopt, true},
    FeatureDefinition{Feature::shortcut_warning, "shortcut-warning", "Shortcut warning",
                      "See \"Illegal Shortcut!\" when a shortcut does not count and you should go "
                      "back.",
                      std::nullopt, true},
    FeatureDefinition{Feature::experimental_league, "experimental-league", "Off the Road",
                      "Race 21 new tracks in the Time Trial, after League G.",
                      Feature::custom_modes, true},
};

// The picture of an Enhanced session. Classic never uses any of it.
struct EnhancedGraphics {
    bool native{};   // draw at the resolution of the output instead of 640x480
    bool wide{};     // fill pictures wider than 4:3
    bool art{};      // use the generated artwork where it exists
    bool filtered{}; // better sampling of enlarged and slanted art
    std::filesystem::path cache; // generated artwork, empty without any
    std::string recipe;
    std::uint32_t scale{}; // preferred; art of the other size is used too
    [[nodiscard]] bool any() const noexcept { return native || wide || art || filtered; }
    bool operator==(const EnhancedGraphics &) const = default;
};

struct FeatureSet {
    std::array<bool, static_cast<std::size_t>(Feature::count)> values{};
    constexpr bool &operator[](Feature id) noexcept { return values[static_cast<std::size_t>(id)]; }
    constexpr bool operator[](Feature id) const noexcept {
        return values[static_cast<std::size_t>(id)];
    }
    bool operator==(const FeatureSet &) const = default;
};

[[nodiscard]] constexpr FeatureSet supported_features() noexcept {
    FeatureSet result;
    for (const auto &feature : feature_definitions)
        result[feature.id] = true;
    return result;
}

[[nodiscard]] constexpr FeatureSet default_features() noexcept {
    FeatureSet result;
    for (const auto &feature : feature_definitions)
        result[feature.id] = feature.default_on;
    return result;
}

// Also used to preview a configuration while the active profile is Classic.
// Request every feature to find which switches this version can support.
[[nodiscard]] constexpr FeatureSet compatible_features(FeatureSet requested,
                                                       FeatureSet supported) noexcept {
    FeatureSet result;
    for (const auto &feature : feature_definitions)
        result[feature.id] =
            requested[feature.id] && supported[feature.id] &&
            (!feature.dependency || result[*feature.dependency] ||
             (feature.older_than_dependency && !supported[*feature.dependency]));
    return result;
}

[[nodiscard]] constexpr std::optional<Feature> find_feature(std::string_view key) noexcept {
    for (const auto &feature : feature_definitions)
        if (feature.key == key)
            return feature.id;
    return std::nullopt;
}

// Build-info and package manifests carry these keys without localization.
// Unknown keys remain valid when produced by a newer version.
[[nodiscard]] constexpr bool valid_feature_key(std::string_view key) noexcept {
    if (key.empty() || key.size() > 64)
        return false;
    for (const auto c : key)
        if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '-')
            return false;
    return true;
}

struct EnhancementSettings {
    Experience experience{Experience::classic};
    FeatureSet requested{default_features()};
    // One controller works out of the box. Other seats require an explicit
    // choice so plugging in a second pad never takes over a keyboard player.
    std::array<GamepadSettings, 4> players = [] {
        std::array<GamepadSettings, 4> slots{};
        slots.front().device_id = automatic_gamepad_device_id;
        return slots;
    }();
    int vibration_strength{80};
    // Size of generated artwork: enhanced pixels per original pixel, 2 or 4.
    int texture_scale{2};
    // Missing in older files: separate progress, the default for everyone.
    EnhancedProgress progress{EnhancedProgress::separate};
    bool operator==(const EnhancementSettings &) const = default;
};

// A session receives a single snapshot. No code in the game consults the
// launcher's settings again or individually reinterprets dependencies.
struct RuntimeEnhancements {
    Experience experience{Experience::classic};
    FeatureSet effective{};
    std::array<GamepadSettings, 4> players{};
    int vibration_strength{};
    EnhancedGraphics graphics;
    bool operator==(const RuntimeEnhancements &) const = default;
};

[[nodiscard]] RuntimeEnhancements resolve_enhancements(const EnhancementSettings &settings,
                                                       FeatureSet supported = supported_features());

struct EnhancementFile {
    EnhancementSettings settings;
    std::string problem;
    bool read_only{}; // e.g. written by a later, incompatible launcher
    // The file exists but its experience or progress choice cannot be read.
    // The launcher must not guess a save: Play waits for an explicit choice.
    bool save_choice_unknown{};
};

[[nodiscard]] EnhancementFile parse_enhancements(std::string_view text);
[[nodiscard]] std::string format_enhancements(const EnhancementSettings &settings);
[[nodiscard]] EnhancementFile load_enhancements(const std::filesystem::path &user_dir);
void save_enhancements(const std::filesystem::path &user_dir, const EnhancementSettings &settings);
[[nodiscard]] std::filesystem::path game_profile(const std::filesystem::path &user_dir,
                                                 Experience experience);
// The save a session opens: Classic's for Classic and for shared Enhanced
// progress, otherwise the separate Enhanced save.
[[nodiscard]] std::filesystem::path session_profile(const std::filesystem::path &user_dir,
                                                    Experience experience,
                                                    EnhancedProgress progress);
// The namespace a session leaves alone, still backed up on version changes.
[[nodiscard]] std::filesystem::path unused_profile(const std::filesystem::path &user_dir,
                                                   Experience experience,
                                                   EnhancedProgress progress);
[[nodiscard]] constexpr bool shares_classic_progress(Experience experience,
                                                     EnhancedProgress progress) noexcept {
    return experience == Experience::enhanced && progress == EnhancedProgress::classic;
}

// Check both namespaces before Enhanced play or a paired backup. Paths can
// be spelled differently and still refer to the same directory or file.
[[nodiscard]] bool independent_profiles(const std::filesystem::path &first,
                                        const std::filesystem::path &second);

} // namespace mcr::app
