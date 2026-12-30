#include "mcr/formats/asphalt_duell_minimap.hpp"

#include <algorithm>
#include <cstring>

namespace mcr::formats {
namespace {

[[nodiscard]] std::uint32_t read_u32(std::span<const std::byte> b,
                                     std::size_t offset) noexcept {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4U; ++i) {
        value |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(b[offset + i]))
                 << (8U * i);
    }
    return value;
}

} // namespace

std::optional<CourseMinimapMask> decode_course_minimap_mask(
    std::span<const std::byte> slice) {
    if (slice.size() < 8U) return std::nullopt;
    const auto width = read_u32(slice, 0U);
    const auto height = read_u32(slice, 4U);
    if (width == 0U || height == 0U || width > 1024U || height > 1024U) {
        return std::nullopt;
    }
    const std::size_t table_end = 8U + static_cast<std::size_t>(height) * 4U;
    if (slice.size() < table_end) return std::nullopt;

    CourseMinimapMask mask;
    mask.width = width;
    mask.height = height;
    mask.pixels.assign(static_cast<std::size_t>(width) * height, 0U);

    std::size_t previous = table_end;
    for (std::uint32_t row = 0; row < height; ++row) {
        const std::size_t begin = read_u32(slice, 8U + static_cast<std::size_t>(row) * 4U);
        const std::size_t end =
            row + 1U < height
                ? static_cast<std::size_t>(
                      read_u32(slice, 8U + static_cast<std::size_t>(row + 1U) * 4U))
                : slice.size();
        // Observed: the first offset of course 0 (880) exceeds the second (787);
        // such a row is treated as empty.
        if (end > slice.size() || begin > slice.size()) return std::nullopt;
        if (begin > end) continue;
        (void)previous;
        for (std::size_t i = begin; i + 1U < end; i += 2U) {
            const auto x = std::to_integer<std::uint8_t>(slice[i]);
            const auto v = std::to_integer<std::uint8_t>(slice[i + 1U]);
            const std::uint32_t alpha = v >> 5U;
            const std::uint32_t run = (v & 0x1fU) + 1U;
            for (std::uint32_t t = 0; t < run; ++t) {
                if (x + t < width) {
                    mask.pixels[static_cast<std::size_t>(row) * width + x + t] =
                        static_cast<std::uint8_t>(8U - alpha);
                }
            }
        }
    }
    return mask;
}

MinimapInk course_minimap_ink(const CourseMinimapMask &mask) noexcept {
    std::size_t left = mask.width, top = mask.height;
    for (std::size_t i = 0; i < mask.pixels.size(); ++i) {
        if (mask.pixels[i] == 0U) continue;
        left = std::min(left, i % mask.width);
        top = std::min(top, i / mask.width);
    }
    if (left == mask.width) return {};
    return {static_cast<long>(left), static_cast<long>(top)};
}

} // namespace mcr::formats
