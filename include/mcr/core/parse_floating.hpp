#pragma once

// Parse a whole decimal floating-point field. std::from_chars when the
// standard library implements the floating-point overloads; otherwise
// (for example the Android NDK r27 libc++) strtod/strtof, which also round
// correctly. Both accept the fixed and exponent forms written by the tools.

#include <charconv>
#include <cerrno>
#include <cstdlib>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>

namespace mcr::core {

template <typename T>
[[nodiscard]] bool parse_floating(std::string_view text, T &value) noexcept {
    static_assert(std::is_same_v<T, float> || std::is_same_v<T, double>);
    if (text.empty())
        return false;
#if defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value,
                                        std::chars_format::general);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
#else
    // strtod skips leading space and accepts hex; from_chars does neither.
    const char first = text.front();
    if (first == ' ' || first == '\t' || first == '\n' || first == '+' ||
        text.find_first_of("xX") != std::string_view::npos)
        return false;
    char buffer[128];
    if (text.size() >= sizeof buffer)
        return false;
    text.copy(buffer, text.size());
    buffer[text.size()] = '\0';
    char *end = nullptr;
    errno = 0;
    if constexpr (std::is_same_v<T, float>)
        value = std::strtof(buffer, &end);
    else
        value = std::strtod(buffer, &end);
    return end == buffer + text.size() && errno != ERANGE;
#endif
}

} // namespace mcr::core
