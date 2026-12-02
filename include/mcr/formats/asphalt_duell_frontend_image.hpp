#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

namespace mcr::formats {

struct FrontendImage {
    std::uint32_t width{};
    std::uint32_t height{};
    std::uint32_t palette_entries{};
    std::size_t encoded_pixel_count{};
    std::vector<std::uint16_t> rgb565;
};

enum class FrontendImageError {
    short_header,
    unsupported_type,
    invalid_dimensions,
    size_mismatch,
    invalid_reserved_word,
    invalid_palette_size,
    truncated_palette,
    truncated_token,
    invalid_palette_index,
    run_exceeds_image,
    unsupported_trailing_run_count,
};

using FrontendImageResult = std::variant<FrontendImage, FrontendImageError>;

// Inferred bounded decoder for the type-1 DAT images used by the observed
// English frontend. The index/run split is inferred from resources 140-144
// and 153 in the pinned DAT; it is not yet tied to an original decode routine.
[[nodiscard]] FrontendImageResult decode_asphalt_duell_frontend_image(
    std::span<const std::byte> bytes) noexcept;

}  // namespace mcr::formats
