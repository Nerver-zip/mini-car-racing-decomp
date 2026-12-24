#pragma once

#include "mcr/formats/art_id.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::formats {

// Asphalt Duell run-coded alpha sprite used for the race-HUD digits, labels
// and banners (DAT resources 198..252; see formats/ASPHALT-DUELL-HUD-SPRITE.md).
// `coverage` holds 0..8 per pixel (8 = solid colour, 0 = transparent).
//
// Header (little-endian u32 words): `rows`, `width`, one word `X`
// (unexplained, preserved in the loader), then `rows` row start offsets; the
// last row ends at the end of the resource.
// Evidence: the prepared runtime struct for resource 198 packs the header as
// `{38, 25}` with a 38-entry row table; the blit loop of `FUN_0043f760` runs
// over that row count; resource 218 is `{18, 31}` and the original frame draws
// its 18th row at half coverage (FRONTEND-RACE-BOXES evidence). An earlier
// reading, `height == word0 - 1`, dropped that row.
//
// Each row is a list of byte pairs `(x, v)`: `x` is the first pixel and
// `v = alpha << 5 | (run - 1)` with a 3-bit alpha code
// (0 = solid colour, otherwise colour weight (8 - alpha) / 8 over the background).
// The routine that draws it is `FUN_0043f760` (`0x43f760..0x43f9a0`).
struct HudSprite {
    std::uint32_t width{};
    std::uint32_t height{};
    std::vector<std::uint8_t> coverage;
    ArtId art{};
    // A sprite put together from others has no `art` of its own. It names the
    // leaning strips that it took: `left` is the edge at the height of row 0,
    // and each row lies `lean` columns further left. In this sprite a strip is
    // moved by `shift_x` and `shift_y`.
    struct Slice {
        ArtId art{};
        float left{}, top{}, width{}, height{};
        float shift_x{}, shift_y{};
        float lean{};
    };
    std::vector<Slice> slices{};
};

// Palette run-coded HUD image of type 1 (DAT 227 is the 640x20 status strip),
// as drawn by FUN_0043e710 (0x43e7c1..0x43e8da). Header: u32 type, width,
// height, size and a conversion flag, then a u16 palette count, the RGB565
// palette and u16 words holding the palette index in the low bits (as many as
// the count needs) and the run length minus one above them. Rows end once they
// reach the width.
struct HudImage {
    std::uint32_t width{};
    std::uint32_t height{};
    std::vector<std::uint16_t> pixels;
    ArtId art{};
};

[[nodiscard]] inline std::optional<HudImage> decode_hud_image(
    std::span<const std::byte> blob) {
    const auto u16 = [&](std::size_t off) {
        return static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(blob[off])) |
               (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(blob[off + 1U])) << 8U);
    };
    const auto u32 = [&](std::size_t off) { return u16(off) | (u16(off + 2U) << 16U); };
    if (blob.size() < 22U || u32(0U) != 1U) return std::nullopt;
    HudImage image{u32(4U), u32(8U), {}};
    const std::uint32_t colours = u16(20U);
    if (image.width == 0U || image.width > 640U || image.height == 0U ||
        image.height > 480U || colours == 0U || colours > 256U ||
        blob.size() - 22U < static_cast<std::size_t>(colours) * 2U) {
        return std::nullopt;
    }
    std::uint32_t bits = 0U;
    for (std::uint32_t value = colours; value != 0U; value >>= 1U) ++bits;
    std::size_t cursor = 22U + static_cast<std::size_t>(colours) * 2U;
    image.pixels.assign(static_cast<std::size_t>(image.width) * image.height, 0U);
    for (std::uint32_t y = 0U; y < image.height; ++y) {
        for (std::uint32_t x = 0U; x < image.width;) {
            if (blob.size() - cursor < 2U) return std::nullopt;
            const auto word = u16(cursor);
            cursor += 2U;
            const auto index = word & ((1U << bits) - 1U);
            if (index >= colours) return std::nullopt;
            const auto colour = static_cast<std::uint16_t>(u16(22U + index * 2U));
            for (std::uint32_t left = (word >> bits) + 1U;
                 left != 0U && x < image.width; --left, ++x) {
                image.pixels[static_cast<std::size_t>(y) * image.width + x] = colour;
            }
        }
    }
    return image;
}

// Image set (DAT 228 holds the eleven 50x6 health-bar frames): the word
// 0x03025241, a frame count, that many runtime pointers, then the images, each
// with its byte size in its fourth header word (FUN_0043fd70, 0x43fd70).
[[nodiscard]] inline std::optional<std::vector<HudImage>> decode_hud_image_set(
    std::span<const std::byte> blob) {
    const auto u32 = [&](std::size_t off) {
        std::uint32_t value = 0U;
        for (std::size_t i = 0U; i < 4U; ++i) {
            value |= static_cast<std::uint32_t>(
                         std::to_integer<std::uint8_t>(blob[off + i])) << (8U * i);
        }
        return value;
    };
    if (blob.size() < 8U || u32(0U) != 0x03025241U) return std::nullopt;
    const std::size_t count = u32(4U);
    if (count == 0U || count > 64U || blob.size() < 8U + 4U * count) {
        return std::nullopt;
    }
    std::size_t offset = 8U + 4U * count;
    std::vector<HudImage> frames;
    for (std::size_t i = 0U; i < count; ++i) {
        if (blob.size() - offset < 16U) return std::nullopt;
        const std::size_t size = u32(offset + 12U);
        if (size < 16U || size > blob.size() - offset) return std::nullopt;
        auto frame = decode_hud_image(blob.subspan(offset, size));
        if (!frame) return std::nullopt;
        frames.push_back(std::move(*frame));
        offset += size;
    }
    return frames;
}

[[nodiscard]] inline std::optional<HudSprite> decode_hud_sprite(std::span<const std::byte> blob) {
    auto u32 = [&](std::size_t off) -> std::uint32_t {
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i)
            v |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(blob[off + i])) << (8 * i);
        return v;
    };
    if (blob.size() < 16) return std::nullopt;
    const std::uint32_t rows = u32(0);
    const std::uint32_t width = u32(4);
    if (rows < 1U || rows > 256U || width < 1U || width > 256U) {
        return std::nullopt;
    }
    std::vector<std::uint32_t> offs;
    {
        std::uint32_t prev = 0;
        for (std::size_t k = 12; k + 4 <= blob.size(); k += 4) {
            const std::uint32_t v = u32(k);
            if (v < prev || v > blob.size() || v < k) break;
            offs.push_back(v);
            prev = v;
        }
    }
    // Row data starts after the table, so the scan cannot stop short of it.
    if (offs.size() < rows) return std::nullopt;
    offs.resize(rows);
    offs.push_back(static_cast<std::uint32_t>(blob.size()));
    const std::uint32_t height = rows;
    HudSprite s;
    s.width = width;
    s.height = height;
    s.coverage.assign(static_cast<std::size_t>(width) * height, 0);
    for (std::uint32_t r = 0; r < height; ++r) {
        const std::size_t begin = offs[r];
        const std::size_t end = offs[r + 1U];
        for (std::size_t k = begin; k + 1 < end; k += 2) {
            const std::uint32_t x = std::to_integer<std::uint8_t>(blob[k]);
            const std::uint32_t v = std::to_integer<std::uint8_t>(blob[k + 1]);
            const std::uint32_t alpha = v >> 5;
            const std::uint32_t run = (v & 0x1fU) + 1U;
            for (std::uint32_t t = 0; t < run; ++t) {
                if (x + t < width) s.coverage[static_cast<std::size_t>(r) * width + x + t] = static_cast<std::uint8_t>(8U - alpha);
            }
        }
    }
    return s;
}

}  // namespace mcr::formats
