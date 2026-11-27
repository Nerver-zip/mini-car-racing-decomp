#include "mcr/formats/asphalt_duell_frontend_image.hpp"

#include <algorithm>
#include <bit>

namespace mcr::formats {
namespace {

[[nodiscard]] std::uint32_t read_u32_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    return std::to_integer<std::uint32_t>(bytes[offset]) |
           (std::to_integer<std::uint32_t>(bytes[offset + 1U]) << 8U) |
           (std::to_integer<std::uint32_t>(bytes[offset + 2U]) << 16U) |
           (std::to_integer<std::uint32_t>(bytes[offset + 3U]) << 24U);
}

[[nodiscard]] std::uint16_t read_u16_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    return static_cast<std::uint16_t>(
        std::to_integer<std::uint16_t>(bytes[offset]) |
        (std::to_integer<std::uint16_t>(bytes[offset + 1U]) << 8U));
}

}  // namespace

FrontendImageResult decode_asphalt_duell_frontend_image(
    std::span<const std::byte> bytes) noexcept {
    constexpr std::size_t header_size = 22U;
    constexpr std::size_t maximum_pixels = 640U * 480U;
    constexpr std::uint32_t maximum_palette_entries = 16'384U;

    if (bytes.size() < header_size) return FrontendImageError::short_header;
    if (read_u32_le(bytes, 0U) != 1U) return FrontendImageError::unsupported_type;

    const std::uint32_t width = read_u32_le(bytes, 4U);
    const std::uint32_t height = read_u32_le(bytes, 8U);
    const std::uint32_t declared_size = read_u32_le(bytes, 12U);
    const std::uint32_t reserved = read_u32_le(bytes, 16U);
    const std::uint32_t palette_count = read_u16_le(bytes, 20U);
    if (width == 0U || height == 0U || width > 640U || height > 480U ||
        static_cast<std::uint64_t>(width) * height > maximum_pixels) {
        return FrontendImageError::invalid_dimensions;
    }
    if (declared_size != bytes.size()) return FrontendImageError::size_mismatch;
    if (reserved != 0U) return FrontendImageError::invalid_reserved_word;
    if (palette_count == 0U || palette_count > maximum_palette_entries) {
        return FrontendImageError::invalid_palette_size;
    }
    if (palette_count > (bytes.size() - header_size) / sizeof(std::uint16_t)) {
        return FrontendImageError::truncated_palette;
    }

    const std::size_t palette_bytes =
        static_cast<std::size_t>(palette_count) * sizeof(std::uint16_t);
    const std::size_t token_offset = header_size + palette_bytes;
    if (((bytes.size() - token_offset) % sizeof(std::uint16_t)) != 0U) {
        return FrontendImageError::truncated_token;
    }

    const unsigned index_bits = static_cast<unsigned>(
        std::max(1, std::bit_width(palette_count - 1U)));
    const std::uint32_t index_mask = (1U << index_bits) - 1U;
    const std::size_t image_pixels = static_cast<std::size_t>(width) * height;
    FrontendImage image;
    image.width = width;
    image.height = height;
    image.palette_entries = palette_count;
    image.rgb565.reserve(image_pixels);

    const std::size_t token_count =
        (bytes.size() - token_offset) / sizeof(std::uint16_t);
    for (std::size_t token_index = 0; token_index < token_count; ++token_index) {
        const std::uint16_t token =
            read_u16_le(bytes, token_offset + token_index * sizeof(std::uint16_t));
        const std::uint32_t palette_index = token & index_mask;
        if (palette_index >= palette_count) {
            return FrontendImageError::invalid_palette_index;
        }
        const std::size_t run_length =
            static_cast<std::size_t>(token >> index_bits) + 1U;
        if (run_length > image_pixels - image.rgb565.size()) {
            return FrontendImageError::run_exceeds_image;
        }
        const auto color = read_u16_le(
            bytes, header_size + static_cast<std::size_t>(palette_index) * 2U);
        image.rgb565.insert(image.rgb565.end(), run_length, color);
    }

    image.encoded_pixel_count = image.rgb565.size();
    const std::size_t tail = image_pixels - image.rgb565.size();
    if (tail != 0U) {
        return FrontendImageError::unsupported_trailing_run_count;
    }
    return image;
}

}  // namespace mcr::formats
