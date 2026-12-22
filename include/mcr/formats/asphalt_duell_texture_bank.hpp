#pragma once

#include "mcr/formats/art_id.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::formats {

// Bounded decoder for the `AR` texture banks used by the pinned Asphalt Duell
// archive. Evidence: DAT 138 is a 13-frame 16x16 bank whose type-0 frames
// decode as raw RGB565 particles (gray smoke, orange/red flame, yellow glow);
// DAT 230 is a 9-frame 16x16 gray bank with the same layout. The banks are
// loaded by the scene/particle object path (see the MCR-11.1 evidence note and
// the DAT 138 lead for the destruction billboard art).
//
// Observed layout (little-endian):
//   bytes 0..1   "AR"
//   bytes 2..3   format/version tag (not interpreted; 0x0203 and 0x3a3b seen)
//   u32 at 4      frame count
//   count * u32  a per-frame table (unused; resource 138 stores zeros)
//   then          `count` sequential frames
//
// Each frame consists of:
//   u32 type, u32 width, u32 height, u32 size
//   `size - 16` payload bytes
//
// Type 0 payloads begin with a 4-byte prefix (observed zero) followed by
// width * height little-endian RGB565 pixels. Type 1 (and any other type) is
// preserved as metadata only; its payload format is not decoded here.
//
// Limits: the bank's semantic role and the particle-type -> frame mapping are
// not established by this decoder. It validates only the sequential bank
// structure and the type-0 pixel payload.
struct TextureBankFrame {
    std::uint32_t type{};
    std::uint32_t width{};
    std::uint32_t height{};
    // Empty for unsupported frame types; width * height RGB565 values for
    // type 0.
    std::vector<std::uint16_t> pixels;
    ArtId art{};
};

struct TextureBank {
    std::vector<TextureBankFrame> frames;
};

[[nodiscard]] inline std::optional<TextureBank> decode_texture_bank(
    std::span<const std::byte> blob) {
    if (blob.size() < 8) return std::nullopt;
    const auto u8 = [&](std::size_t off) {
        return std::to_integer<std::uint8_t>(blob[off]);
    };
    const auto u32 = [&](std::size_t off) {
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            v |= static_cast<std::uint32_t>(u8(off + static_cast<std::size_t>(i)))
                 << (8 * i);
        }
        return v;
    };
    if (u8(0) != 'A' || u8(1) != 'R') return std::nullopt;
    const std::uint32_t count = u32(4);
    if (count == 0U || count > 256U) return std::nullopt;
    std::size_t off = 8U + static_cast<std::size_t>(count) * 4U;
    if (off > blob.size()) return std::nullopt;
    TextureBank bank;
    bank.frames.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        if (off + 16U > blob.size()) return std::nullopt;
        TextureBankFrame frame;
        frame.type = u32(off);
        frame.width = u32(off + 4U);
        frame.height = u32(off + 8U);
        const std::uint32_t size = u32(off + 12U);
        if (size < 16U || static_cast<std::size_t>(size) > blob.size() - off) {
            return std::nullopt;
        }
        if (frame.width == 0U || frame.width > 1024U ||
            frame.height == 0U || frame.height > 1024U) {
            return std::nullopt;
        }
        const std::size_t payload = static_cast<std::size_t>(size) - 16U;
        if (frame.type == 0U) {
            const std::size_t pixel_bytes =
                static_cast<std::size_t>(frame.width) * frame.height * 2U;
            if (payload < 4U + pixel_bytes) return std::nullopt;
            frame.pixels.resize(static_cast<std::size_t>(frame.width) *
                                frame.height);
            const std::size_t start = off + 16U + 4U;
            for (std::size_t p = 0; p < frame.pixels.size(); ++p) {
                const std::size_t q = start + p * 2U;
                frame.pixels[p] = static_cast<std::uint16_t>(
                    u8(q) | (static_cast<std::uint16_t>(u8(q + 1U)) << 8U));
            }
        }
        bank.frames.push_back(std::move(frame));
        off += size;
    }
    return bank;
}

}  // namespace mcr::formats
