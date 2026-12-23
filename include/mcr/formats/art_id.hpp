#pragma once

#include <cstdint>

namespace mcr::formats {

// Where decoded pixels came from: an archive entry and the picture inside it.
// Loaders fill it in, so that a renderer can show the same picture from a
// better source. Entry 0 is a course, so zero means unknown.
struct ArtId {
    std::uint16_t resource{};
    std::uint16_t frame{};
    [[nodiscard]] explicit constexpr operator bool() const noexcept { return resource != 0U; }
    friend constexpr bool operator==(const ArtId &, const ArtId &) = default;
};

} // namespace mcr::formats
