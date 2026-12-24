#pragma once

#include "mcr/app/asset_package.hpp"
#include "mcr/app/enhancements.hpp"
#include "nlohmann/json.hpp"

#include <cstdint>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::launcher {

using Json = nlohmann::json;

// Bounded nesting: a hostile document cannot exhaust the stack.
[[nodiscard]] inline Json parse_json(std::string_view text) {
    return Json::parse(text, [](int depth, Json::parse_event_t, Json &) {
        if (depth > 24)
            throw std::runtime_error("JSON is nested too deeply");
        return true;
    });
}

// Typed access that names the field when it is missing or has another type.
template <typename T> [[nodiscard]] T field(const Json &object, const char *key) {
    const auto at = object.is_object() ? object.find(key) : object.end();
    if (!object.is_object() || at == object.end())
        throw std::runtime_error(std::string("missing field \"") + key + '"');
    if constexpr (std::is_same_v<T, std::uint64_t> || std::is_same_v<T, std::uint32_t>) {
        if (!at->is_number_unsigned() ||
            at->template get<std::uint64_t>() > std::numeric_limits<T>::max())
            throw std::runtime_error(std::string("field \"") + key + "\" is not a valid number");
    } else if constexpr (std::is_same_v<T, std::string>) {
        if (!at->is_string())
            throw std::runtime_error(std::string("field \"") + key + "\" is not text");
    }
    return at->template get<T>();
}

template <typename T>
[[nodiscard]] T field_or(const Json &object, const char *key, const T &fallback) {
    return object.is_object() && object.contains(key) ? field<T>(object, key) : fallback;
}

[[nodiscard]] inline std::vector<std::string> feature_keys(const Json &object) {
    if (!object.contains("features"))
        return {};
    const auto values = field<Json>(object, "features");
    if (!values.is_array() || values.size() > 256)
        throw std::runtime_error("invalid feature list");
    std::set<std::string> unique;
    std::vector<std::string> result;
    for (const auto &value : values) {
        if (!value.is_string())
            throw std::runtime_error("feature identifiers must be text");
        auto key = value.get<std::string>();
        if (!app::valid_feature_key(key) || !unique.insert(key).second)
            throw std::runtime_error("invalid or repeated feature identifier");
        result.push_back(std::move(key));
    }
    return result;
}

// What an asset package is, in its manifest and in the feed.
[[nodiscard]] inline app::AssetNeed asset_field(const Json &object) {
    const auto name = field<std::string>(object, "name");
    auto need = app::parse_asset_need("assets-" + name + '-' +
                                      std::to_string(field<std::uint32_t>(object, "layout")));
    if (!need || need->name != name)
        throw std::runtime_error("invalid name or layout of an asset package");
    return *std::move(need);
}

} // namespace mcr::launcher
