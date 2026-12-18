#pragma once

#include "nlohmann/json.hpp"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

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

} // namespace mcr::launcher
