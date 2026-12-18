#include "mcr/launcher/semver.hpp"

#include <algorithm>
#include <charconv>

namespace mcr::launcher {
namespace {

bool numeric(std::string_view text) {
    return !text.empty() && std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; });
}

std::optional<std::uint32_t> number(std::string_view text) {
    std::uint32_t value{};
    if (!numeric(text) || (text.size() > 1 && text.front() == '0'))
        return std::nullopt;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size())
        return std::nullopt;
    return value;
}

std::vector<std::string_view> split(std::string_view text) {
    std::vector<std::string_view> parts;
    for (;;) {
        const auto dot = text.find('.');
        parts.push_back(text.substr(0, dot));
        if (dot == std::string_view::npos)
            return parts;
        text.remove_prefix(dot + 1);
    }
}

std::strong_ordering compare(const std::string &a, const std::string &b) {
    const bool na = numeric(a), nb = numeric(b);
    if (na && nb) {
        // Without leading zeros the longer number is larger.
        if (a.size() != b.size())
            return a.size() <=> b.size();
    } else if (na != nb) {
        return na ? std::strong_ordering::less : std::strong_ordering::greater;
    }
    return a.compare(b) <=> 0;
}

} // namespace

std::optional<SemVer> SemVer::parse(std::string_view text) {
    if (text.size() > 64)
        return std::nullopt;
    SemVer result;
    const auto dash = text.find('-');
    const auto core = split(text.substr(0, dash));
    if (core.size() != 3)
        return std::nullopt;
    const auto major = number(core[0]), minor = number(core[1]), patch = number(core[2]);
    if (!major || !minor || !patch)
        return std::nullopt;
    result.major = *major;
    result.minor = *minor;
    result.patch = *patch;
    if (dash != std::string_view::npos) {
        for (const auto part : split(text.substr(dash + 1))) {
            const bool valid = !part.empty() && std::ranges::all_of(part, [](char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                       c == '-';
            });
            if (!valid || (numeric(part) && part.size() > 1 && part.front() == '0'))
                return std::nullopt;
            result.prerelease.emplace_back(part);
        }
    }
    return result;
}

std::string SemVer::text() const {
    auto result = std::to_string(major) + '.' + std::to_string(minor) + '.' + std::to_string(patch);
    for (std::size_t i = 0; i < prerelease.size(); ++i)
        result += (i == 0 ? '-' : '.') + prerelease[i];
    return result;
}

std::strong_ordering operator<=>(const SemVer &a, const SemVer &b) {
    if (const auto c = a.major <=> b.major; c != 0)
        return c;
    if (const auto c = a.minor <=> b.minor; c != 0)
        return c;
    if (const auto c = a.patch <=> b.patch; c != 0)
        return c;
    if (a.prerelease.empty() != b.prerelease.empty())
        return a.prerelease.empty() ? std::strong_ordering::greater : std::strong_ordering::less;
    for (std::size_t i = 0; i < std::min(a.prerelease.size(), b.prerelease.size()); ++i)
        if (const auto c = compare(a.prerelease[i], b.prerelease[i]); c != 0)
            return c;
    return a.prerelease.size() <=> b.prerelease.size();
}

bool older(std::string_view a, std::string_view b) {
    const auto x = SemVer::parse(a), y = SemVer::parse(b);
    if (!x || !y)
        return !x && y;
    return *x < *y;
}

} // namespace mcr::launcher
