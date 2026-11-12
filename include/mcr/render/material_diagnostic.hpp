#pragma once

#include "mcr/formats/asphalt_duell_mesh_payload.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

namespace mcr::render {

struct DiagnosticTexture {
    std::uint32_t width{};
    std::uint32_t height{};
    std::uint32_t opaque_word{};
    std::uint32_t palette_base{};
    std::uint32_t palette_count{};
    std::vector<std::uint8_t> sample_bytes;
};

struct DiagnosticMaterial {
    // Palette values and texture samples are copied verbatim. Static evidence
    // confirms sample-to-palette lookup and high/middle/low byte order as
    // red/green/blue. Channel widths and shifts come from DirectDraw masks.
    std::vector<std::uint32_t> raw_palette_words;
    std::vector<DiagnosticTexture> textures;
};

// DirectDraw supplies these masks at runtime. FUN_00440fd0 extracts each
// channel's shift and width, and the conversion functions consume those
// values. The original renderer stores its output in 16-bit pixels.
struct NativePixelFormat {
    std::uint32_t red_mask{};
    std::uint32_t green_mask{};
    std::uint32_t blue_mask{};
    std::uint8_t red_shift{};
    std::uint8_t green_shift{};
    std::uint8_t blue_shift{};
    std::uint8_t red_width{};
    std::uint8_t green_width{};
    std::uint8_t blue_width{};
};

namespace detail {

template <std::size_t ChannelBits>
[[nodiscard]] consteval auto make_rgb565_channel_table() {
    std::array<std::uint8_t, 1U << ChannelBits> result{};
    constexpr std::uint32_t maximum = (1U << ChannelBits) - 1U;
    for (std::size_t value = 0U; value < result.size(); ++value) {
        result[value] = static_cast<std::uint8_t>(
            (value * 255U + maximum / 2U) / maximum);
    }
    return result;
}

inline constexpr auto rgb565_channel_5_to_8 =
    make_rgb565_channel_table<5U>();
inline constexpr auto rgb565_channel_6_to_8 =
    make_rgb565_channel_table<6U>();

} // namespace detail

// Fast, exact expansion for the fixed RGB565 pixels used by the native
// scanline framebuffer. The lookup tables preserve the generic converter's
// round-to-nearest channel expansion.
[[nodiscard]] inline std::array<std::uint8_t, 3>
unpack_observed_rgb565_from_16(std::uint16_t pixel) noexcept {
    return {
        detail::rgb565_channel_5_to_8[(pixel >> 11U) & 0x1fU],
        detail::rgb565_channel_6_to_8[(pixel >> 5U) & 0x3fU],
        detail::rgb565_channel_5_to_8[pixel & 0x1fU],
    };
}

// Returns no format for empty, overlapping, non-contiguous, or wider-than-
// 16-bit RGB masks. This mirrors the mask geometry accepted by the native
// 16-bit palette/face converters while keeping the helper platform independent.
[[nodiscard]] std::optional<NativePixelFormat> native_pixel_format_from_masks(
    std::uint32_t bit_count, std::uint32_t red_mask,
    std::uint32_t green_mask, std::uint32_t blue_mask) noexcept;

// Captured in the isolated Wine run at 640x480x16; see MCR-06 evidence.
[[nodiscard]] NativePixelFormat observed_wine_rgb565_pixel_format() noexcept;

// Packs one RGB8 color using the observed DirectDraw channel widths and
// shifts, including the native low-bit fallback for a zero face color.
[[nodiscard]] std::uint16_t pack_native_rgb_to_16(
    const NativePixelFormat& format,
    const std::array<std::uint8_t, 3>& source_rgb) noexcept;

// Expands a packed 16-bit DirectDraw pixel back to RGB8 without applying the
// face-color zero fallback. This is used after the native 2x resolve.
[[nodiscard]] std::array<std::uint8_t, 3> unpack_native_rgb_from_16(
    const NativePixelFormat& format, std::uint16_t pixel) noexcept;

// Exact native face-color conversion for a face already assigned an intensity
// level by the renderer. The source bytes are red, green, blue; each channel
// is reduced to its DirectDraw width, multiplied by level/32, then shifted into
// the corresponding mask. The native low-bit fallback is retained.
[[nodiscard]] std::array<std::uint8_t, 3> expand_native_face_color(
    const NativePixelFormat& format,
    const std::array<std::uint8_t, 3>& source_rgb,
    std::uint32_t level) noexcept;

// Resolves the picker's 2x software-rendered buffer into its locked 16-bit
// DirectDraw target. FUN_00414d00 averages each 2x2 sample group using the
// channel masks; zero samples retain the destination pixel for span coverage.
// This models the observed compositor stage, not projection or edge coverage.
[[nodiscard]] bool resolve_native_2x_rgb16(
    std::span<const std::uint16_t> source,
    std::size_t source_width, std::size_t source_height,
    std::span<std::uint16_t> destination,
    std::size_t destination_pitch_pixels,
    std::size_t destination_x, std::size_t destination_y,
    const NativePixelFormat& format) noexcept;

// Resolves FUN_00414d00's mode-1 branch (object field +0x174). Each 32-bit
// source word packs two 16-bit horizontal samples for one target pixel;
// packed_width counts words, matching the native loop. Zero samples use the
// destination underlay when the packed word contains any coverage.
[[nodiscard]] bool resolve_native_2x1_rgb16(
    std::span<const std::uint32_t> packed_source,
    std::size_t packed_width, std::size_t source_height,
    std::span<std::uint16_t> destination,
    std::size_t destination_pitch_pixels,
    std::size_t destination_x, std::size_t destination_y,
    const NativePixelFormat& format) noexcept;

enum class MaterialDiagnosticErrorCode {
    missing_palette_entry,
    missing_texture_face,
    invalid_texture_selector,
    palette_index_out_of_range,
};

struct MaterialDiagnosticError {
    MaterialDiagnosticErrorCode code{};
    // Associated palette, face, or texture index, depending on code.
    std::size_t index{};
    // Texture sample offset for palette_index_out_of_range errors.
    std::size_t sample_index{};
};

using MaterialDiagnosticResult =
    std::variant<DiagnosticMaterial, MaterialDiagnosticError>;

// Copies and bounds-checks source palette/texture data. Every indexed sample
// must address the retained palette; each nonnegative signed selector must
// resolve to a texture descriptor. Negative selectors use the flat-color path.
[[nodiscard]] MaterialDiagnosticResult prepare_material_diagnostic(
    const formats::AsphaltDuellMeshPayloadView& payload);

// Diagnostic-only byte-order view; unlike the native palette ramp, it displays
// the first three palette bytes in their source storage order.
[[nodiscard]] std::vector<std::uint8_t> expand_indexed_texture_raw_byte_order(
    const DiagnosticMaterial& material, std::size_t texture_index);

// Alternative diagnostic view that shows sample magnitudes as grayscale.
[[nodiscard]] std::vector<std::uint8_t> expand_texture_indices_grayscale(
    const DiagnosticMaterial& material, std::size_t texture_index);

// Compatibility wrapper for the captured Wine RGB565 format.
[[nodiscard]] std::vector<std::uint8_t> expand_native_rgb565_intensity_ramp(
    std::span<const std::uint32_t> palette_words);

// Builds the native 32-level palette ramp for any supported 16-bit RGB mask
// layout, then expands packed values back to RGB8 for the OpenGL preview.
[[nodiscard]] std::vector<std::uint8_t> expand_native_intensity_ramp(
    std::span<const std::uint32_t> palette_words,
    const NativePixelFormat& format);

} // namespace mcr::render
