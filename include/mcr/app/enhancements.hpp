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
enum class Feature : std::uint8_t { gamepad, steering, pedals, vibration, count };

struct FeatureDefinition {
    Feature id;
    std::string_view key; // stable identifier in packages and preferences
    std::string_view name;
    std::string_view description;
    std::optional<Feature> dependency;
    bool default_on;
};

// Put prerequisites first. The resolver visits each definition once.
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
        result[feature.id] = requested[feature.id] && supported[feature.id] &&
                             (!feature.dependency || result[*feature.dependency]);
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
    bool operator==(const EnhancementSettings &) const = default;
};

// A session receives a single snapshot. No code in the game consults the
// launcher's settings again or individually reinterprets dependencies.
struct RuntimeEnhancements {
    Experience experience{Experience::classic};
    FeatureSet effective{};
    std::array<GamepadSettings, 4> players{};
    int vibration_strength{};
    bool operator==(const RuntimeEnhancements &) const = default;
};

[[nodiscard]] RuntimeEnhancements resolve_enhancements(const EnhancementSettings &settings,
                                                       FeatureSet supported = supported_features());

struct EnhancementFile {
    EnhancementSettings settings;
    std::string problem;
    bool read_only{}; // e.g. written by a later, incompatible launcher
};

[[nodiscard]] EnhancementFile parse_enhancements(std::string_view text);
[[nodiscard]] std::string format_enhancements(const EnhancementSettings &settings);
[[nodiscard]] EnhancementFile load_enhancements(const std::filesystem::path &user_dir);
void save_enhancements(const std::filesystem::path &user_dir, const EnhancementSettings &settings);
[[nodiscard]] std::filesystem::path game_profile(const std::filesystem::path &user_dir,
                                                 Experience experience);

// Check both namespaces before Enhanced play or a paired backup. Paths can
// be spelled differently and still refer to the same directory or file.
[[nodiscard]] bool independent_profiles(const std::filesystem::path &first,
                                        const std::filesystem::path &second);

} // namespace mcr::app
