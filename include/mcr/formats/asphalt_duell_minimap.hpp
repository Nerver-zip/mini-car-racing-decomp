#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::formats {

// Course minimap slice (`AsphaltDuellCoursePayloadView::minimap_rle_bytes()`).
//
// Observed layout (course 0: 1,667 bytes; course 5: 2,567 bytes): `u32 width`,
// `u32 height` (155 x 155), `height` little-endian u32 row offsets (from the start
// of the slice), then per-row byte pairs `(x, mask)`; a row's data ends at the
// next row's offset (empty rows share one offset). Rendering one pixel per
// pair draws a clean track-outline figure; the exact meaning of the mask bits
// (anti-aliasing / sub-pixel coverage) is UNVERIFIED, so the decoder keeps the
// raw mask.
struct CourseMinimapMask {
    std::uint32_t width{};
    std::uint32_t height{};
    // width * height bytes: 0 = empty, otherwise the raw mask byte of the pair.
    std::vector<std::uint8_t> pixels;
};

[[nodiscard]] std::optional<CourseMinimapMask> decode_course_minimap_mask(
    std::span<const std::byte> slice);

} // namespace mcr::formats
