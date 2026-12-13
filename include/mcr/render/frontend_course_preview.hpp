#pragma once

#include "mcr/simulation/championship.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <vector>

namespace mcr::render {

struct FrontendCoursePixel {
    std::uint8_t x, y, opacity, threshold;
};

struct FrontendCourseSprite {
    int width{}, height{};
    std::vector<FrontendCoursePixel> pixels;
};

// Previews of the course selector: the 35 league courses, then the 11 Fun
// tracks.
inline constexpr std::size_t frontend_league_course_count = 35U;
inline constexpr std::size_t frontend_course_preview_count = 46U;
// Keep championship-only Moon previews after the Fun selector entries.
// Their course DAT indices 35..39 overlap the Fun preview indices.
inline constexpr std::size_t frontend_moon_preview = frontend_course_preview_count;
inline constexpr std::size_t frontend_all_previews =
    frontend_moon_preview + simulation::championship_courses_per_league;
inline constexpr std::size_t frontend_moon_sprite_id = 87U;
inline constexpr std::size_t frontend_moon_background_id = 107U;

// Overlay sprite of a preview: DAT 52..86 and 92..102 (tables VA 0x46cbb8 and
// 0x46cf78; DAT 87..91 belong to the eighth league).
[[nodiscard]] constexpr std::size_t frontend_course_sprite_id(
    std::size_t preview) noexcept {
    if (preview >= frontend_moon_preview)
        return frontend_moon_sprite_id + (preview - frontend_moon_preview);
    return preview < frontend_league_course_count
               ? 52U + preview
               : 92U + (preview - frontend_league_course_count);
}

// Landscape (DAT 103..108) under each preview, from the same tables.
inline constexpr std::array<std::uint8_t, frontend_course_preview_count>
    frontend_course_background_ids{
        103, 106, 106, 103, 106, 105, 103, 106, 108, 105, 106, 108,
        106, 104, 103, 104, 103, 104, 108, 108, 106, 104, 103, 104,
        105, 104, 104, 105, 103, 103, 105, 104, 104, 106, 108,
        104, 106, 103, 106, 104, 105, 108, 106, 106, 105, 106};

// Invalid state yields the one-past-end index, rejected by Menu::update_course.
[[nodiscard]] constexpr std::size_t frontend_championship_preview(
    std::size_t league, std::size_t race = 0) noexcept {
    const auto course = simulation::championship_course(league, race);
    if (!course) return frontend_all_previews;
    return *course < frontend_league_course_count
               ? *course
               : frontend_moon_preview + (*course - frontend_league_course_count);
}

[[nodiscard]] constexpr std::size_t frontend_course_background_id(
    std::size_t preview) noexcept {
    return preview >= frontend_moon_preview
               ? frontend_moon_background_id
               : frontend_course_background_ids[preview];
}

// Course overlay: signed 16-bit width, height and count followed by four-byte
// x/y/opacity/threshold records. See 0x43fec9..0x440007 in the pinned EXE.
[[nodiscard]] inline std::optional<FrontendCourseSprite> decode_frontend_course_sprite(
    std::span<const std::byte> bytes) {
    if (bytes.size() < 6U) return std::nullopt;
    const auto u16 = [&](std::size_t pos) {
        return static_cast<unsigned>(std::to_integer<unsigned>(bytes[pos]) |
            (std::to_integer<unsigned>(bytes[pos + 1U]) << 8U));
    };
    const auto width = u16(0), height = u16(2), count = u16(4);
    if (width == 0U || width > 257U || height == 0U || height > 128U ||
        count > 0x7fffU || bytes.size() != 6U + count * 4U) return std::nullopt;
    FrontendCourseSprite result{static_cast<int>(width), static_cast<int>(height), {}};
    result.pixels.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto at = 6U + 4U * i;
        FrontendCoursePixel pixel{std::to_integer<std::uint8_t>(bytes[at]),
            std::to_integer<std::uint8_t>(bytes[at + 1U]),
            std::to_integer<std::uint8_t>(bytes[at + 2U]),
            std::to_integer<std::uint8_t>(bytes[at + 3U])};
        if (pixel.x >= width || pixel.y >= height || pixel.opacity > 128U ||
            static_cast<int>(pixel.x) + (256 - static_cast<int>(width)) / 2 >= 256 ||
            static_cast<int>(pixel.y) + (128 - static_cast<int>(height)) / 2 >= 128)
            return std::nullopt;
        result.pixels.push_back(pixel);
    }
    return result;
}

[[nodiscard]] constexpr std::uint16_t frontend_course_pixel_rgb565(
    std::uint16_t background, std::uint16_t foreground, unsigned opacity) noexcept {
    if (opacity > 128U) opacity = 128U;
    unsigned result = 0U;
    for (const unsigned mask : {0xf800U, 0x07e0U, 0x001fU}) {
        result |= (((background & mask) * (128U - opacity) +
                    (foreground & mask) * opacity) >> 7U) & mask;
    }
    return static_cast<std::uint16_t>(result);
}

inline void overlay_frontend_course_sprite(std::span<std::uint16_t> image,
    const FrontendCourseSprite& sprite, unsigned phase, bool reverse) {
    if (image.size() != 256U * 128U) return;
    const int x0 = (256 - sprite.width) / 2;
    const int y0 = (128 - sprite.height) / 2;
    for (const auto& pixel : sprite.pixels) {
        const bool grey = (phase >= pixel.threshold) != reverse;
        const auto foreground = static_cast<std::uint16_t>(grey ? 0x4228U : 0x423bU);
        const auto index = static_cast<std::size_t>(y0 + pixel.y) * 256U +
                           static_cast<std::size_t>(x0 + pixel.x);
        image[index] = frontend_course_pixel_rgb565(image[index], foreground, pixel.opacity);
    }
}

}  // namespace mcr::render
