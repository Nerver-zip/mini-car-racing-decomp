#pragma once

#include "mcr/render/frontend_canvas.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::render {

// The animated mouse pointer in DAT 139, registered at RVA 0x50165
// (FUN_0043f2b0) and drawn by FUN_00429380 / FUN_0043f3a0.
// Layout: u32 frames, width, height, hotspot x, hotspot y, unknown;
// u32 offsets[frames]; then per frame and row a pixel count followed by
// {u8 (alpha << 5 | x advance), u16 RGB565} entries.
inline constexpr std::size_t frontend_pointer_resource_id = 139U;
// The original advances one frame per 50 ms window timer (SetTimer at
// RVA 0x26958, message 0x469).
inline constexpr unsigned frontend_pointer_frame_ms = 50U;

struct FrontendPointerPixel {
    std::uint8_t x{};
    std::uint8_t y{};
    std::uint8_t alpha{};  // 0..7, 7 opaque
    std::uint16_t color{};
};

struct FrontendPointer {
    int hot_x{};
    int hot_y{};
    int width{};
    std::vector<std::vector<FrontendPointerPixel>> frames;
};

[[nodiscard]] inline std::optional<FrontendPointer> decode_frontend_pointer(
    std::span<const std::byte> data) {
    constexpr std::size_t header_size = 24U;
    const auto u32 = [&](std::size_t at) {
        std::uint32_t value = 0U;
        for (std::size_t i = 0U; i < 4U; ++i)
            value |= std::to_integer<std::uint32_t>(data[at + i]) << (8U * i);
        return value;
    };
    if (data.size() < header_size) return std::nullopt;
    const auto count = u32(0U);
    const auto width = u32(4U);
    const auto height = u32(8U);
    if (count == 0U || count > 64U || width == 0U || width > 64U ||
        height == 0U || height > 64U || data.size() < header_size + 4U * count)
        return std::nullopt;
    FrontendPointer pointer;
    pointer.hot_x = static_cast<int>(u32(12U));
    pointer.hot_y = static_cast<int>(u32(16U));
    pointer.width = static_cast<int>(width);
    std::size_t at = header_size + 4U * count;
    for (std::uint32_t frame = 0U; frame < count; ++frame) {
        auto& pixels = pointer.frames.emplace_back();
        for (std::uint32_t row = 0U; row < height; ++row) {
            if (at >= data.size()) return std::nullopt;
            const auto entries = std::to_integer<unsigned>(data[at++]);
            if (data.size() - at < 3U * static_cast<std::size_t>(entries))
                return std::nullopt;
            std::uint32_t x = 0U;
            for (unsigned i = 0U; i < entries; ++i, at += 3U) {
                const auto control = std::to_integer<unsigned>(data[at]);
                x += control & 31U;
                if (x >= width) return std::nullopt;
                pixels.push_back(
                    {static_cast<std::uint8_t>(x),
                     static_cast<std::uint8_t>(row),
                     static_cast<std::uint8_t>(control >> 5U),
                     static_cast<std::uint16_t>(
                         std::to_integer<unsigned>(data[at + 1U]) |
                         (std::to_integer<unsigned>(data[at + 2U]) << 8U))});
            }
        }
    }
    if (at != data.size()) return std::nullopt;
    return pointer;
}

// Per channel (source * alpha + destination * (7 - alpha)) / 7.
inline void draw_frontend_pointer(FrontendCanvas& canvas,
                                  const FrontendPointer& pointer, int mouse_x,
                                  int mouse_y, unsigned frame) noexcept {
    if (pointer.frames.empty()) return;
    canvas.note({.kind = FrontendStep::Kind::pointer, .to = {mouse_x, mouse_y, 0, 0},
                 .frame = static_cast<unsigned>(frame % pointer.frames.size())});
    const int left = mouse_x - pointer.hot_x;
    // VA 0x43f438..44b selects a separate path even for an exact fit.
    // That path reads the row origin at 0x43f601 and writes at the
    // accumulated X at 0x43f6c5. Only translucent pixels show the difference.
    const bool clipped = left < 0 || left >= frontend_width - pointer.width;
    for (const auto& pixel : pointer.frames[frame % pointer.frames.size()]) {
        const int x = left + pixel.x;
        const int y = mouse_y - pointer.hot_y + pixel.y;
        // The visible pointer update uses an exclusive rectangle ending at
        // (width-1, height-1), see 0x4414d9 and MCR-15-VIEWS.
        if (x < 0 || y < 0 || x >= frontend_width - 1 || y >= frontend_height - 1) continue;
        const unsigned under = canvas.at(clipped ? 0 : x, y);
        const unsigned alpha = pixel.alpha;
        const auto mix = [alpha](unsigned source, unsigned target) {
            return (source * alpha + target * (7U - alpha)) / 7U;
        };
        const unsigned color = pixel.color;
        canvas.put(x, y,
                   static_cast<std::uint16_t>(
                       (mix(color >> 11U, under >> 11U) << 11U) |
                       (mix((color >> 5U) & 63U, (under >> 5U) & 63U) << 5U) |
                       mix(color & 31U, under & 31U)));
    }
}

}  // namespace mcr::render
