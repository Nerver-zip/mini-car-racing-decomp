#pragma once

#include "mcr/render/pinned_wheel_texture.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::hd {

// What an archive entry holds, and so how it can be shown at high resolution.
enum class ArtClass : std::uint8_t {
    course,        // ground picture, visibility and geometry: course_art.hpp
    route,         // animated route line of a course preview
    landscape,     // painted background of a course preview
    scene,         // full 640x480 menu picture
    widget,        // window frames, buttons, tabs and small controls
    emblem,        // player and rating emblems
    item,          // animated garage items
    icon,          // equipment icons and status bars
    letters,       // digits, labels and banners stored as coverage
    pointer,       // animated mouse pointer
    car,           // body mesh with its textures
    effects,       // sprite banks and projectile meshes of the race
    movie,         // intro and ending
    data,          // no picture
    sound
};

struct ArtRange {
    std::uint16_t first{}, last{};
    ArtClass kind{};
    std::string_view what;
};

// Every entry of the archive, in order and without gaps.
[[nodiscard]] std::span<const ArtRange> art_ranges() noexcept;
[[nodiscard]] const ArtRange *art_range(std::size_t resource) noexcept;
[[nodiscard]] std::string_view art_class_name(ArtClass kind) noexcept;
[[nodiscard]] bool is_picture(ArtClass kind) noexcept;

// Pictures inside the program file instead of the archive: the textures of
// wreck parts and of the wreck sphere.
inline constexpr std::size_t program_art = 1000;
// The ground of a course of this project. The SHA-256 of the course says which.
inline constexpr std::size_t own_course_art = 1001;
// How the Track Studio makes it: from the scene itself, not from a small picture.
inline constexpr std::string_view own_course_recipe = "studio-1";

// One original picture with premultiplied colour. Its placement is the offset
// from its anchor in game pixels.
struct Picture {
    // Unique in the game, for example "214", "158/12" or "357/103390/4".
    std::string id;
    ArtClass kind{};
    int width{}, height{}, x{}, y{};
    bool translucent{}; // has pixels that are not fully opaque
    bool repeats{};     // car textures wrap around
    std::vector<std::uint8_t> rgba;
};

// The bytes of an archive entry as pictures. Empty for classes without any,
// and for courses and movies, which have their own readers. A car also takes
// the wheel texture of the program file, which its material shares. Throws
// std::runtime_error for damaged bytes.
[[nodiscard]] std::vector<Picture>
decode_pictures(std::size_t resource, std::span<const std::byte> bytes,
                const std::optional<render::PinnedWheelTexture> &wheel = std::nullopt);

// Route pictures keep the moment at which each pixel changes colour: red holds
// the opacity (0..128 scaled to 0..255) and green the threshold.
} // namespace mcr::hd
