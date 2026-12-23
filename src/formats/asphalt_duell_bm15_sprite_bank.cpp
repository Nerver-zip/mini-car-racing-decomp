#include "mcr/formats/asphalt_duell_bm15_sprite_bank.hpp"

namespace mcr::formats {
namespace {

[[nodiscard]] std::uint16_t read_u16_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    return static_cast<std::uint16_t>(
        std::to_integer<std::uint8_t>(bytes[offset]) |
        (std::to_integer<std::uint8_t>(bytes[offset + 1]) << 8U));
}

[[nodiscard]] std::uint32_t read_u32_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    const auto b0 = std::to_integer<std::uint32_t>(bytes[offset]);
    const auto b1 = std::to_integer<std::uint32_t>(bytes[offset + 1]);
    const auto b2 = std::to_integer<std::uint32_t>(bytes[offset + 2]);
    const auto b3 = std::to_integer<std::uint32_t>(bytes[offset + 3]);
    return b0 | (b1 << 8U) | (b2 << 16U) | (b3 << 24U);
}

[[nodiscard]] bool fits(std::span<const std::byte> bytes, std::size_t offset,
                        std::size_t length) noexcept {
    return offset <= bytes.size() && length <= bytes.size() - offset;
}

[[nodiscard]] std::uint16_t convert_rgb555_to_rgb565(
    std::uint16_t value) noexcept {
    const auto r5 = (value >> 10U) & 0x1fU;
    const auto g6 = (value >> 4U) & 0x3eU;
    const auto b5 = value & 0x1fU;
    return static_cast<std::uint16_t>((r5 << 11U) | (g6 << 5U) | b5);
}

} // namespace

Bm15SpriteBankParseResult parse_bm15_sprite_bank(
    std::span<const std::byte> bytes) noexcept {
    if (bytes.size() < bm15_header_size) {
        return Bm15SpriteBankError{Bm15SpriteBankErrorCode::too_small, 0U};
    }
    if (read_u32_le(bytes, 0U) != bm15_magic) {
        return Bm15SpriteBankError{Bm15SpriteBankErrorCode::bad_magic, 0U};
    }

    Bm15SpriteBank bank;
    bank.frame_count = read_u16_le(bytes, 4U);
    const auto palette_count = read_u16_le(bytes, 0x0eU);
    if (palette_count == 0U || palette_count > 256U) {
        return Bm15SpriteBankError{
            Bm15SpriteBankErrorCode::invalid_palette, 0x0eU};
    }
    const auto palette_bytes = static_cast<std::size_t>(palette_count) * 2U;
    if (!fits(bytes, bm15_header_size, palette_bytes)) {
        return Bm15SpriteBankError{
            Bm15SpriteBankErrorCode::invalid_palette, bm15_header_size};
    }

    bank.palette.resize(palette_count);
    for (std::size_t i = 0; i < palette_count; ++i) {
        bank.palette[i] =
            convert_rgb555_to_rgb565(read_u16_le(bytes, bm15_header_size + i * 2U));
    }

    std::size_t offset = bm15_header_size + palette_bytes;
    bank.frames.reserve(bank.frame_count);
    for (std::size_t frame = 0; frame < bank.frame_count; ++frame) {
        if (!fits(bytes, offset, 8U)) {
            return Bm15SpriteBankError{
                Bm15SpriteBankErrorCode::invalid_frame, offset};
        }
        const auto width = read_u16_le(bytes, offset);
        const auto height = read_u16_le(bytes, offset + 2U);
        const auto x_offset = static_cast<std::int16_t>(
            read_u16_le(bytes, offset + 4U));
        const auto y_offset = static_cast<std::int16_t>(
            read_u16_le(bytes, offset + 6U));
        offset += 8U;
        if (width == 0U || height == 0U || width > 512U || height > 512U) {
            return Bm15SpriteBankError{
                Bm15SpriteBankErrorCode::invalid_frame, offset - 8U};
        }
        const auto pixel_count =
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
        const auto alpha_count = (pixel_count + 1U) / 2U;
        if (!fits(bytes, offset, pixel_count) ||
            !fits(bytes, offset + pixel_count, alpha_count)) {
            return Bm15SpriteBankError{
                Bm15SpriteBankErrorCode::invalid_frame, offset};
        }
        Bm15SpriteFrame value;
        value.width = width;
        value.height = height;
        value.x_offset = x_offset;
        value.y_offset = y_offset;
        value.color_indices = bytes.subspan(offset, pixel_count);
        value.alpha_nibbles =
            bytes.subspan(offset + pixel_count, alpha_count);
        bank.frames.push_back(value);
        offset += pixel_count + alpha_count;
    }
    return bank;
}

std::optional<Bm15SpriteBank> find_bm15_fire_bank(
    std::span<const std::byte> resource) noexcept {
    for (std::size_t offset = 0; offset + 4U <= resource.size(); ++offset) {
        if (std::to_integer<std::uint8_t>(resource[offset]) != 'B' ||
            std::to_integer<std::uint8_t>(resource[offset + 1U]) != 'M' ||
            std::to_integer<std::uint8_t>(resource[offset + 2U]) != '1' ||
            std::to_integer<std::uint8_t>(resource[offset + 3U]) != '5') {
            continue;
        }
        auto parsed = parse_bm15_sprite_bank(resource.subspan(offset));
        if (auto* bank = std::get_if<Bm15SpriteBank>(&parsed)) {
            if (bank->frame_count == 25U && bank->frames.size() >= 8U &&
                bank->frames[4U].width == 74U &&
                bank->frames[4U].height == 81U &&
                bank->frames[7U].width == 96U &&
                bank->frames[7U].height == 96U) {
                bank->offset = offset;
                return std::move(*bank);
            }
        }
    }
    return std::nullopt;
}

std::optional<Bm15SpriteBank> find_bm15_lamp_bank(
    std::span<const std::byte> resource) noexcept {
    for (std::size_t offset = 0; offset + 4U <= resource.size(); ++offset) {
        if (std::to_integer<std::uint8_t>(resource[offset]) != 'B' ||
            std::to_integer<std::uint8_t>(resource[offset + 1U]) != 'M' ||
            std::to_integer<std::uint8_t>(resource[offset + 2U]) != '1' ||
            std::to_integer<std::uint8_t>(resource[offset + 3U]) != '5') {
            continue;
        }
        auto parsed = parse_bm15_sprite_bank(resource.subspan(offset));
        if (auto* bank = std::get_if<Bm15SpriteBank>(&parsed)) {
            const auto lamp = [](const Bm15SpriteFrame& frame) {
                return frame.width == 14U && frame.height == 13U &&
                       frame.x_offset == -7 && frame.y_offset == -6;
            };
            if (bank->frames.size() == 2U && lamp(bank->frames[0]) &&
                lamp(bank->frames[1])) {
                bank->offset = offset;
                return std::move(*bank);
            }
        }
    }
    return std::nullopt;
}

std::optional<Bm15SpriteBank> find_bm15_spark_bank(
    std::span<const std::byte> resource) noexcept {
    for (std::size_t offset = 0; offset + 4U <= resource.size(); ++offset) {
        if (std::to_integer<std::uint8_t>(resource[offset]) != 'B' ||
            std::to_integer<std::uint8_t>(resource[offset + 1U]) != 'M' ||
            std::to_integer<std::uint8_t>(resource[offset + 2U]) != '1' ||
            std::to_integer<std::uint8_t>(resource[offset + 3U]) != '5') {
            continue;
        }
        auto parsed = parse_bm15_sprite_bank(resource.subspan(offset));
        if (auto* bank = std::get_if<Bm15SpriteBank>(&parsed)) {
            if (bank->frame_count == 10U && bank->frames.size() == 10U &&
                bank->frames[0].width == 12U && bank->frames[0].height == 9U &&
                bank->frames[0].x_offset == -5 && bank->frames[0].y_offset == -4 &&
                bank->frames[1].width == 14U && bank->frames[1].height == 13U &&
                bank->frames[1].x_offset == -6 && bank->frames[1].y_offset == -9 &&
                bank->frames[9].width == 26U && bank->frames[9].height == 28U) {
                bank->offset = offset;
                return std::move(*bank);
            }
        }
    }
    return std::nullopt;
}

} // namespace mcr::formats
