#include "mcr/app/enhancements.hpp"

#include "mcr/platform/files.hpp"
#include "nlohmann/json.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <system_error>

namespace mcr::app {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::json;

constexpr std::size_t max_bytes = 128 * 1024;
constexpr int schema = 1;

static_assert(
    [] {
        FeatureSet seen;
        std::size_t ordinal = 0;
        for (const auto &feature : feature_definitions) {
            if (static_cast<std::size_t>(feature.id) != ordinal++ || seen[feature.id] ||
                !valid_feature_key(feature.key) || find_feature(feature.key) != feature.id ||
                (feature.dependency && !seen[*feature.dependency]))
                return false;
            seen[feature.id] = true;
        }
        return feature_definitions.size() == static_cast<std::size_t>(Feature::count);
    }(),
    "Register each feature once, with a unique key and after its prerequisite");

Json parse_document(std::string_view text) {
    if (text.size() > max_bytes)
        throw std::invalid_argument("Settings file too large");
    return Json::parse(text, [](int depth, Json::parse_event_t, Json &) {
        if (depth > 24)
            throw std::invalid_argument("Settings nested too deeply");
        return true;
    });
}

bool compatible(const Json &doc) {
    if (doc.contains("schema") && (!doc["schema"].is_number_unsigned() || doc["schema"] != schema))
        return false;
    if (doc.contains("players") && doc["players"].is_array()) {
        for (const auto &seat : doc["players"])
            if (seat.contains("version") &&
                (!seat["version"].is_number_unsigned() || seat["version"] != 1))
                return false;
    }
    return true;
}

constexpr std::array<std::string_view, gamepad_action_count> action_keys{
    "steering",       "steer_left",     "steer_right", "accelerate", "brake",     "front_weapon_1",
    "front_weapon_2", "front_weapon_3", "rear_weapon", "extra",      "pause",     "confirm",
    "cancel",         "menu_up",        "menu_down",   "menu_left",  "menu_right"};

[[nodiscard]] std::string_view binding_type_name(GamepadBindingType type) noexcept {
    switch (type) {
    case GamepadBindingType::none:
        return "none";
    case GamepadBindingType::button:
        return "button";
    case GamepadBindingType::axis:
        return "axis";
    }
    return "none";
}
[[nodiscard]] std::string_view axis_mode_name(GamepadAxisMode mode) noexcept {
    switch (mode) {
    case GamepadAxisMode::signed_axis:
        return "signed";
    case GamepadAxisMode::positive:
        return "positive";
    case GamepadAxisMode::negative:
        return "negative";
    }
    return "signed";
}
[[nodiscard]] float finite_number(const Json &object, const char *key, float fallback,
                                  float minimum, float maximum) {
    if (!object.contains(key))
        return fallback;
    const Json &value = object.at(key);
    if (!value.is_number())
        throw std::invalid_argument(std::string("invalid gamepad field: ") + key);
    const float number = value.get<float>();
    if (!std::isfinite(number) || number < minimum || number > maximum)
        throw std::invalid_argument(std::string("gamepad field out of range: ") + key);
    return number;
}
[[nodiscard]] GamepadBinding parse_binding(const Json &value) {
    if (value.is_null())
        return {};
    if (!value.is_object())
        throw std::invalid_argument("gamepad binding must be object or null");
    GamepadBinding result;
    const auto type = value.value("type", std::string("none"));
    if (type == "none")
        return {};
    if (type == "button")
        result.type = GamepadBindingType::button;
    else if (type == "axis")
        result.type = GamepadBindingType::axis;
    else
        throw std::invalid_argument("unknown gamepad binding type");
    if (!value.contains("index") || !value.at("index").is_number_unsigned())
        throw std::invalid_argument("gamepad binding index must be unsigned");
    const auto raw_index = value.at("index").get<std::uint64_t>();
    const auto limit =
        result.type == GamepadBindingType::axis ? gamepad_axis_count : gamepad_button_count;
    if (raw_index >= limit)
        throw std::invalid_argument("gamepad binding index out of range");
    result.index = static_cast<std::uint8_t>(raw_index);
    if (result.type == GamepadBindingType::axis) {
        const auto mode = value.value("mode", std::string("signed"));
        if (mode == "signed")
            result.mode = GamepadAxisMode::signed_axis;
        else if (mode == "positive")
            result.mode = GamepadAxisMode::positive;
        else if (mode == "negative")
            result.mode = GamepadAxisMode::negative;
        else
            throw std::invalid_argument("unknown gamepad axis mode");
    }
    return result;
}
[[nodiscard]] Json binding_json(const GamepadBinding &binding) {
    if (binding.type == GamepadBindingType::none)
        return nullptr;
    Json out{{"type", binding_type_name(binding.type)}, {"index", binding.index}};
    if (binding.type == GamepadBindingType::axis)
        out["mode"] = axis_mode_name(binding.mode);
    return out;
}

Json encode_player(const GamepadSettings &settings) {
    Json out{{"version", 1}, {"device_id", settings.device_id}, {"bindings", Json::object()}};
    for (std::size_t action = 0U; action < gamepad_action_count; ++action) {
        out["bindings"][std::string(action_keys[action])] =
            Json::array({binding_json(settings.bindings[action][0]),
                         binding_json(settings.bindings[action][1])});
    }
    const auto &c = settings.calibration;
    out["calibration"] = {{"stick_deadzone", c.stick_deadzone},
                          {"trigger_deadzone", c.trigger_deadzone},
                          {"sensitivity", c.sensitivity},
                          {"digital_press_threshold", c.digital_press_threshold},
                          {"digital_release_threshold", c.digital_release_threshold},
                          {"stick_center", c.stick_center},
                          {"invert_steering", c.invert_steering}};
    return out;
}

GamepadSettings decode_player(const Json &root, GamepadSettings result) {
    if (!root.is_object())
        throw std::invalid_argument("gamepad settings must be an object");
    if (root.contains("device_id")) {
        if (!root["device_id"].is_string())
            throw std::invalid_argument("gamepad device_id must be text");
        result.device_id = root["device_id"].get<std::string>();
        if (result.device_id.size() > 512U)
            throw std::invalid_argument("gamepad device_id is too long");
    }
    if (root.contains("bindings")) {
        const Json &bindings = root["bindings"];
        if (!bindings.is_object())
            throw std::invalid_argument("gamepad bindings must be an object");
        for (std::size_t action = 0U; action < gamepad_action_count; ++action) {
            const auto key = std::string(action_keys[action]);
            if (!bindings.contains(key))
                continue;
            const Json &entries = bindings.at(key);
            if (entries.is_array()) {
                if (entries.size() > 2U)
                    throw std::invalid_argument("too many bindings for gamepad action");
                for (std::size_t slot = 0U; slot < entries.size(); ++slot)
                    result.bindings[action][slot] = parse_binding(entries[slot]);
            } else {
                // A single binding fills the primary slot.
                result.bindings[action][0] = parse_binding(entries);
            }
        }
    }
    if (root.contains("calibration")) {
        const Json &c = root["calibration"];
        if (!c.is_object())
            throw std::invalid_argument("gamepad calibration must be an object");
        auto &out = result.calibration;
        out.stick_deadzone = finite_number(c, "stick_deadzone", out.stick_deadzone, 0.0F, 0.8F);
        out.trigger_deadzone =
            finite_number(c, "trigger_deadzone", out.trigger_deadzone, 0.0F, 0.8F);
        out.sensitivity = finite_number(c, "sensitivity", out.sensitivity, 0.25F, 4.0F);
        out.digital_press_threshold =
            finite_number(c, "digital_press_threshold", out.digital_press_threshold, 0.1F, 1.0F);
        out.digital_release_threshold = finite_number(c, "digital_release_threshold",
                                                      out.digital_release_threshold, 0.02F, 0.95F);
        if (out.digital_release_threshold >= out.digital_press_threshold)
            throw std::invalid_argument("gamepad release threshold must be below press threshold");
        if (c.contains("stick_center")) {
            const Json &centers = c["stick_center"];
            if (!centers.is_array() || centers.size() != out.stick_center.size())
                throw std::invalid_argument("gamepad stick_center must have four numbers");
            for (std::size_t i = 0U; i < out.stick_center.size(); ++i) {
                if (!centers[i].is_number())
                    throw std::invalid_argument("gamepad stick center must be numeric");
                const double value = centers[i].get<double>();
                if (!std::isfinite(value) || value < -0.5 || value > 0.5)
                    throw std::invalid_argument("gamepad stick center out of range");
                out.stick_center[i] = static_cast<float>(value);
            }
        }
        if (c.contains("invert_steering")) {
            if (!c["invert_steering"].is_boolean())
                throw std::invalid_argument("invert_steering must be boolean");
            out.invert_steering = c["invert_steering"].get<bool>();
        }
    }
    return result;
}

Json encode(const EnhancementSettings &settings) {
    Json requested = Json::object();
    for (const auto &feature : feature_definitions)
        requested[feature.key] = settings.requested[feature.id];
    Json players = Json::array();
    for (const auto &player : settings.players)
        players.push_back(encode_player(player));
    return {{"schema", schema},
            {"experience", settings.experience == Experience::enhanced ? "enhanced" : "classic"},
            {"features", requested},
            {"vibration_strength", std::clamp(settings.vibration_strength, 0, 100)},
            {"texture_scale", settings.texture_scale == 4 ? 4 : 2},
            {"progress", settings.progress == EnhancedProgress::classic ? "classic" : "separate"},
            {"players", players}};
}

void merge_known_fields(Json &old, const Json &updated) {
    if (!old.is_object() || !updated.is_object()) {
        old = updated;
        return;
    }
    for (const auto &[key, value] : updated.items())
        merge_known_fields(old[key], value);
}
} // namespace

RuntimeEnhancements resolve_enhancements(const EnhancementSettings &settings,
                                         FeatureSet supported) {
    RuntimeEnhancements result;
    if (settings.experience != Experience::enhanced)
        return result;
    result.experience = settings.experience;
    result.effective = compatible_features(settings.requested, supported);
    if (result.effective[Feature::gamepad])
        result.players = settings.players;
    if (result.effective[Feature::vibration])
        result.vibration_strength = std::clamp(settings.vibration_strength, 0, 100);
    const auto &on = result.effective;
    result.graphics.native = on[Feature::native_rendering];
    result.graphics.wide = on[Feature::widescreen];
    result.graphics.art = on[Feature::enhanced_textures];
    result.graphics.filtered = on[Feature::texture_filtering];
    if (result.graphics.art) result.graphics.scale = settings.texture_scale == 4 ? 4U : 2U;
    return result;
}

EnhancementFile parse_enhancements(std::string_view text) {
    EnhancementFile result;
    try {
        const auto doc = parse_document(text);
        if (!doc.is_object())
            throw std::invalid_argument("Expected an object");
        if (!compatible(doc))
            return {{},
                    "This version cannot edit these controller settings. Use a newer launcher.",
                    true};

        auto &settings = result.settings;
        if (doc.contains("experience")) {
            if (doc["experience"] == "enhanced")
                settings.experience = Experience::enhanced;
            else if (doc["experience"] != "classic")
                return {{}, "This version cannot read the selected experience.", true, true};
        }
        if (doc.contains("progress")) {
            if (doc["progress"] == "classic")
                settings.progress = EnhancedProgress::classic;
            else if (doc["progress"] != "separate")
                return {{}, "This version cannot read which save Enhanced uses.", true, true};
        }
        // One bad preference must not switch a player to another save file
        // or reset the bindings on an unrelated seat.
        if (doc.contains("features")) {
            const auto &features = doc["features"];
            if (!features.is_object()) {
                settings.requested = {};
                result.problem = "Could not read feature choices. Enhancements are off.";
            } else {
                for (const auto &feature : feature_definitions) {
                    if (!features.contains(feature.key))
                        continue;
                    const auto &value = features.at(feature.key);
                    if (!value.is_boolean())
                        result.problem = "An invalid enhancement was turned off.";
                    settings.requested[feature.id] = value == true;
                }
            }
        }
        if (doc.contains("vibration_strength")) {
            const auto &strength = doc["vibration_strength"];
            if (strength.is_number_unsigned() && strength <= 100)
                settings.vibration_strength = strength.get<int>();
            else {
                settings.vibration_strength = 0;
                result.problem = "Invalid vibration strength. Vibration is muted.";
            }
        }
        // Any other size means the standard one.
        if (doc.contains("texture_scale") && doc["texture_scale"] == 4) settings.texture_scale = 4;
        if (doc.contains("players")) {
            const auto &players = doc["players"];
            if (!players.is_array()) {
                settings.players = {};
                result.problem = "Could not read controller assignments. Using the keyboard.";
            } else {
                for (std::size_t i = 0; i < std::min(players.size(), settings.players.size());
                     ++i) {
                    try {
                        settings.players[i] = decode_player(players[i], settings.players[i]);
                    } catch (const std::exception &) {
                        settings.players[i] = {};
                        result.problem =
                            "Using keyboard controls for Player " + std::to_string(i + 1) + ".";
                    }
                }
            }
        }
    } catch (const std::exception &) {
        result = {};
        result.settings.requested = {};
        result.problem = "Could not read enhancement settings. Choose an experience to continue.";
        result.save_choice_unknown = true;
        return result;
    }
    return result;
}

std::string format_enhancements(const EnhancementSettings &settings) {
    return encode(settings).dump(2) + '\n';
}

EnhancementFile load_enhancements(const fs::path &user_dir) {
    if (user_dir.empty())
        return {};
    const auto path = user_dir / "enhancements.json";
    std::error_code error;
    if (!fs::exists(path, error) && !error)
        return {};
    if (const auto text = platform::read_text(path, max_bytes))
        return parse_enhancements(*text);
    return {{}, "Cannot open enhancements.json or it is too large. Enhancements are off.", true,
            true};
}

void save_enhancements(const fs::path &user_dir, const EnhancementSettings &settings) {
    if (user_dir.empty())
        throw std::runtime_error("No user folder for controller settings.");
    fs::create_directories(user_dir);
    const auto path = user_dir / "enhancements.json";
    auto next = encode(settings);
    // An older launcher editing the same schema must retain future feature
    // choices. Never replace a file from an incompatible schema.
    if (fs::exists(path)) {
        const auto previous = platform::read_text(path, max_bytes);
        if (!previous)
            throw std::runtime_error("Cannot read existing controller settings.");
        Json old;
        try {
            old = parse_document(*previous);
        } catch (const std::exception &) {
            // Allow an explicit edit to recover malformed JSON.
        }
        if (!old.is_object()) {
            // An edit can recover bad JSON. Keep the original bytes first,
            // including when a previous recovery file already exists.
            for (unsigned i = 0;; ++i) {
                auto recovery = path;
                recovery += i == 0 ? ".invalid" : ".invalid-" + std::to_string(i);
                std::error_code error;
                if (fs::copy_file(path, recovery, fs::copy_options::none, error))
                    break;
                if (error != std::errc::file_exists || i == 32)
                    throw std::runtime_error("Could not preserve unreadable controller settings.");
            }
        } else {
            if (!compatible(old) ||
                (old.contains("experience") && old["experience"] != "classic" &&
                 old["experience"] != "enhanced") ||
                (old.contains("progress") && old["progress"] != "classic" &&
                 old["progress"] != "separate"))
                throw std::runtime_error("Use a newer launcher to edit these settings.");
            // Preserve fields owned by a later build of the same schema.
            // Arrays of bindings are values, but player objects have identity
            // by position and can contain future actions or calibrations.
            for (auto &[key, value] : next.items()) {
                if (key == "players" && old[key].is_array()) {
                    auto &seats = old[key];
                    for (std::size_t i = 0; i < value.size(); ++i) {
                        if (i < seats.size())
                            merge_known_fields(seats.at(i), value.at(i));
                        else
                            seats.push_back(value.at(i));
                    }
                } else {
                    merge_known_fields(old[key], value);
                }
            }
            next = std::move(old);
        }
    }
    const auto text = next.dump(2) + '\n';
    if (text.size() > max_bytes)
        throw std::runtime_error("Controller settings too large.");
    platform::write_durable(path, std::string_view(text));
}

fs::path game_profile(const fs::path &user_dir, Experience experience) {
    if (user_dir.empty())
        return {};
    const auto directory = experience == Experience::enhanced ? user_dir / "enhanced" : user_dir;
    return directory / "AsphaltDuell.ini";
}

fs::path session_profile(const fs::path &user_dir, Experience experience,
                         EnhancedProgress progress) {
    return game_profile(user_dir, shares_classic_progress(experience, progress)
                                      ? Experience::classic
                                      : experience);
}

fs::path unused_profile(const fs::path &user_dir, Experience experience,
                        EnhancedProgress progress) {
    return game_profile(user_dir, experience == Experience::enhanced &&
                                          !shares_classic_progress(experience, progress)
                                      ? Experience::classic
                                      : Experience::enhanced);
}

bool independent_profiles(const fs::path &first, const fs::path &second) {
    if (first.empty() || second.empty())
        return true; // no persistent profile
    using platform::distinct_paths;
    auto first_marker = first, second_marker = second;
    first_marker += ".schema";
    second_marker += ".schema";
    return distinct_paths(first.parent_path(), second.parent_path()) &&
           distinct_paths(first, second) && distinct_paths(first_marker, second_marker) &&
           distinct_paths(first.parent_path() / "backups", second.parent_path() / "backups");
}

} // namespace mcr::app
