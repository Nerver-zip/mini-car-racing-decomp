#pragma once

#include <algorithm>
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

// DAT 52..86: signed 16-bit width, height and count followed by four-byte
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
