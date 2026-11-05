#pragma once

#include "mcr/formats/asphalt_duell_tile_pattern.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

namespace mcr::render {

inline constexpr std::size_t asphalt_duell_tile_working_color_count =
    mcr::formats::asphalt_duell_tile_pattern_group_count * 8U;
inline constexpr std::size_t asphalt_duell_tile_lookup_table_size = 0x20000U;
inline constexpr std::size_t asphalt_duell_tile_pixel_lookup_table_size =
    0x100000U;
inline constexpr std::size_t asphalt_duell_tile_pixel_dimension = 16U;
inline constexpr std::size_t asphalt_duell_tile_pixel_count =
    asphalt_duell_tile_pixel_dimension * asphalt_duell_tile_pixel_dimension;

using AsphaltDuellTileWorkingColors =
    std::array<std::uint32_t, asphalt_duell_tile_working_color_count>;
using AsphaltDuellRgb565Tile =
    std::array<std::uint16_t, asphalt_duell_tile_pixel_count>;

struct AsphaltDuellPixelFormatFields {
    // FUN_00407770 stores each mask's trailing-zero position first, then its
    // contiguous bit width, at helper offsets +0x6fc..+0x714.
    std::array<std::uint32_t, 3U> channel_left_shifts{};
    std::array<std::uint32_t, 3U> channel_bit_widths{};
};

enum class AsphaltDuellPixelFormatFieldErrorCode {
    non_contiguous_channel_mask,
};

struct AsphaltDuellPixelFormatFieldError {
    AsphaltDuellPixelFormatFieldErrorCode code{};
    std::size_t channel_index{};
};

using AsphaltDuellPixelFormatFieldResult =
    std::variant<AsphaltDuellPixelFormatFields,
                 AsphaltDuellPixelFormatFieldError>;

// Resolves the three RGB masks using the bit-position and contiguous-width
// rules in FUN_00407770, FUN_004256f0 and FUN_00425710. A zero mask retains
// the original result (position 32, width 0).
[[nodiscard]] AsphaltDuellPixelFormatFieldResult
make_asphalt_duell_pixel_format_fields(
    const std::array<std::uint32_t, 3U>& channel_masks) noexcept;

struct AsphaltDuellTilePaletteInputs {
    std::array<std::uint32_t, 16U> palette_indices{};
    std::int32_t palette_parameter{};
};

// Reconstructs the default 4 x 4 palette swizzle written by FUN_00406990
// during the scene-owner constructor's tile-helper initialization.
[[nodiscard]] std::array<std::uint32_t, 16U>
make_asphalt_duell_tile_palette_indices() noexcept;

enum class AsphaltDuellTilePatternLookupErrorCode {
    palette_indices_not_a_permutation,
    unsupported_x87_host,
    ftol_value_out_of_range,
};

struct AsphaltDuellTilePatternLookupError {
    AsphaltDuellTilePatternLookupErrorCode code{};
    std::size_t input_index{};
};

using AsphaltDuellTilePatternLookupResult =
    std::variant<std::vector<std::byte>, AsphaltDuellTilePatternLookupError>;

// Reproduces the palette remap setup in FUN_00406ed0 and lookup fill in
// FUN_00406bf0. GNU x86 builds use x87 with the observed 53-bit precision mode;
// other hosts report an explicit unsupported-host result.
[[nodiscard]] AsphaltDuellTilePatternLookupResult
make_asphalt_duell_tile_pattern_lookup_table(
    const AsphaltDuellTilePaletteInputs& inputs);

// Reproduces the 1 MiB pixel-format lookup fill loop in FUN_004070a0. The
// caller supplies the channel fields resolved by FUN_00407770.
[[nodiscard]] std::vector<std::byte>
make_asphalt_duell_tile_pixel_format_lookup_table(
    const AsphaltDuellPixelFormatFields& fields);

enum class AsphaltDuellTileColorErrorCode {
    group_count_mismatch,
    run_count_mismatch,
    lookup_table_too_small,
    lookup_offset_out_of_range,
    prefix_count_mismatch,
    prefix_target_out_of_range,
};

struct AsphaltDuellTileColorError {
    AsphaltDuellTileColorErrorCode code{};
    std::size_t group_index{};
};

using AsphaltDuellTileWorkingColorsResult =
    std::variant<AsphaltDuellTileWorkingColors, AsphaltDuellTileColorError>;

[[nodiscard]] AsphaltDuellTileWorkingColorsResult
make_asphalt_duell_tile_working_colors(
    const mcr::formats::AsphaltDuellTilePattern& pattern,
    std::span<const std::byte> lookup_table);

enum class AsphaltDuellTileRasterErrorCode {
    pixel_lookup_table_too_small,
    pixel_lookup_index_out_of_range,
};

struct AsphaltDuellTileRasterError {
    AsphaltDuellTileRasterErrorCode code{};
    std::size_t sample_index{};
};

using AsphaltDuellRgb565TileResult =
    std::variant<AsphaltDuellRgb565Tile, AsphaltDuellTileRasterError>;

// Reproduces the full-tile RGB565 conversion in FUN_004073c0. Clipped draws
// use a separate original routine and are not covered by this API.
[[nodiscard]] AsphaltDuellRgb565TileResult rasterize_asphalt_duell_tile_rgb565(
    const AsphaltDuellTileWorkingColors& working_colors,
    std::span<const std::byte> pixel_lookup_table);

struct AsphaltDuellTileClipBounds {
    // Half-open coordinates within the 16 x 16 tile.
    std::size_t left{};
    std::size_t top{};
    std::size_t right{asphalt_duell_tile_pixel_dimension};
    std::size_t bottom{asphalt_duell_tile_pixel_dimension};
};

enum class AsphaltDuellTileClippedDrawErrorCode {
    pixel_lookup_table_too_small,
    pixel_lookup_index_out_of_range,
    invalid_clip_bounds,
    invalid_target_dimensions,
    target_storage_too_small,
    clip_outside_target,
};

struct AsphaltDuellTileClippedDrawError {
    AsphaltDuellTileClippedDrawErrorCode code{};
    std::size_t sample_index{};
};

using AsphaltDuellTileClippedDrawResult =
    std::variant<std::monostate, AsphaltDuellTileClippedDrawError>;

// Composes the selected half-open tile rectangle into an RGB565 surface.
// Tile origins may be negative when the original draw is clipped by the
// surface boundary. Pitch is measured in uint16_t pixels.
[[nodiscard]] AsphaltDuellTileClippedDrawResult
draw_asphalt_duell_tile_rgb565_clipped(
    const AsphaltDuellTileWorkingColors& working_colors,
    std::span<const std::byte> pixel_lookup_table,
    std::span<std::uint16_t> target, std::size_t target_width,
    std::size_t target_height, std::size_t target_pitch_words,
    std::int32_t tile_origin_x, std::int32_t tile_origin_y,
    AsphaltDuellTileClipBounds clip_bounds);

} // namespace mcr::render
