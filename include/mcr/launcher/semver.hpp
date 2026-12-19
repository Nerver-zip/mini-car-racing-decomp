#pragma once

#include <compare>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::launcher {

// Semantic Versioning 2.0.0. Build metadata ("+commit") is refused in
// release versions, because it cannot order them.
struct SemVer {
    std::uint32_t major{}, minor{}, patch{};
    std::vector<std::string> prerelease;

    [[nodiscard]] static std::optional<SemVer> parse(std::string_view text);
    [[nodiscard]] std::string text() const;
    friend bool operator==(const SemVer &, const SemVer &) = default;
    friend std::strong_ordering operator<=>(const SemVer &a, const SemVer &b);
};

// Both must be valid release versions; an invalid one sorts first.
[[nodiscard]] bool older(std::string_view a, std::string_view b);

} // namespace mcr::launcher
