#pragma once

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/render/asphalt_duell_tile_renderer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <variant>
#include <vector>

namespace mcr::render {

struct AsphaltDuellCourseTileMapRequest {
    std::size_t width{};
    std::size_t height{};
    std::int32_t camera_x{};
    std::int32_t camera_y{};
    std::uint16_t clear_pixel{};
};

struct AsphaltDuellCourseTileMapCoverage {
    std::size_t visible_tile_cells{};
    std::size_t referenced_tile_cells{};
    std::size_t unpopulated_map_cells{};
    std::size_t empty_pattern_reference_cells{};
    std::size_t pixels_with_tiles{};
    std::size_t pixels_without_tiles{};
    std::size_t black_pixels_from_tiles{};
    std::size_t black_pixels_without_tiles{};
    bool viewport_fully_outside_map_grid{};
};

struct AsphaltDuellCourseTileMapImage {
    std::size_t width{};
    std::size_t height{};
    std::vector<std::uint16_t> pixels;
    AsphaltDuellCourseTileMapCoverage coverage;
};

// Caller-owned lookup and working-color cache for repeated renders of the
// same decoded course. The payload storage must outlive this cache's use.
struct AsphaltDuellCourseTileMapRenderCache {
    const std::byte* course_data{};
    std::size_t course_data_size{};
    std::int32_t palette_parameter{};
    AsphaltDuellPixelFormatFields pixel_format{};
    std::vector<std::byte> pattern_lookup_table;
    std::vector<std::byte> pixel_format_lookup_table;
    std::unordered_map<std::size_t, AsphaltDuellTileWorkingColors>
        working_colors;
};

inline constexpr std::uint16_t asphalt_duell_overview_unpopulated_pixel =
    0x39e7U;
inline constexpr std::uint16_t asphalt_duell_overview_empty_reference_pixel =
    0xf81fU;

// One source-derived average color per DAT tile cell. Empty references are
// magenta and cells outside a row's map bounds are gray so missing data stays
// visible in the compact map view.
struct AsphaltDuellCourseTileMapOverview {
    std::size_t width{};
    std::size_t height{};
    std::int32_t minimum_column{};
    std::size_t minimum_row{};
    std::vector<std::uint16_t> pixels;
    // RGB565 source-tile pixels in row-major map order, used by the detailed
    // whole-course overview and free-camera map. The output resolution per map
    // cell is recorded below (16, 8, 4, 2, or 1 pixels per side) and is reduced
    // as needed to stay within the bounded texture size.
    std::size_t tile_texture_width{};
    std::size_t tile_texture_height{};
    std::size_t tile_texture_pixels_per_cell{};
    std::vector<std::uint16_t> tile_texture_pixels;
    // One for decoded tile references; zero for empty references and cells
    // outside the row bounds. Kept separate because a real tile may average
    // to either diagnostic marker color.
    std::vector<std::uint8_t> tile_cell_coverage;
    std::size_t referenced_tile_cells{};
    std::size_t empty_pattern_reference_cells{};
    std::size_t unpopulated_map_cells{};
};

enum class AsphaltDuellCourseTileMapErrorCode {
    invalid_dimensions,
    camera_extent_overflow,
    unsupported_pattern_lookup,
    tile_pattern_decode_failed,
    tile_color_expansion_failed,
    tile_rasterization_failed,
};

struct AsphaltDuellCourseTileMapError {
    AsphaltDuellCourseTileMapErrorCode code{};
    std::size_t row{};
    std::int32_t column{};
    std::size_t resource_offset{};
    std::size_t detail_code{};
};

using AsphaltDuellCourseTileMapResult =
    std::variant<AsphaltDuellCourseTileMapImage,
                 AsphaltDuellCourseTileMapError>;
using AsphaltDuellCourseTileMapOverviewResult =
    std::variant<AsphaltDuellCourseTileMapOverview,
                 AsphaltDuellCourseTileMapError>;

// Reconstructs the visible RGB565 course background through the tile-map
// traversal in FUN_0044bd80. Coordinates are course-raster pixels; the target
// is tightly packed with pitch equal to width. The palette parameter comes
// from resource header word 2. The caller supplies display fields resolved
// from a supported pixel format.
[[nodiscard]] AsphaltDuellCourseTileMapResult
render_asphalt_duell_course_tile_map_rgb565(
    const mcr::formats::AsphaltDuellCoursePayloadView& course,
    const AsphaltDuellPixelFormatFields& pixel_format,
    const AsphaltDuellCourseTileMapRequest& request);

[[nodiscard]] AsphaltDuellCourseTileMapResult
render_asphalt_duell_course_tile_map_rgb565(
    const mcr::formats::AsphaltDuellCoursePayloadView& course,
    const AsphaltDuellPixelFormatFields& pixel_format,
    const AsphaltDuellCourseTileMapRequest& request,
    AsphaltDuellCourseTileMapRenderCache& cache);

// Updates a previously rendered viewport after a small camera move. Existing
// pixels are shifted and only newly exposed RGB565 strips are reconstructed.
// Large moves and invalid prior images fall back to a full viewport render.
[[nodiscard]] AsphaltDuellCourseTileMapResult
scroll_asphalt_duell_course_tile_map_rgb565(
    const mcr::formats::AsphaltDuellCoursePayloadView& course,
    const AsphaltDuellPixelFormatFields& pixel_format,
    const AsphaltDuellCourseTileMapImage& previous,
    std::array<std::int32_t, 2U> previous_camera,
    std::array<std::int32_t, 2U> next_camera,
    std::uint16_t clear_pixel = 0U);

[[nodiscard]] AsphaltDuellCourseTileMapResult
scroll_asphalt_duell_course_tile_map_rgb565(
    const mcr::formats::AsphaltDuellCoursePayloadView& course,
    const AsphaltDuellPixelFormatFields& pixel_format,
    const AsphaltDuellCourseTileMapImage& previous,
    std::array<std::int32_t, 2U> previous_camera,
    std::array<std::int32_t, 2U> next_camera,
    AsphaltDuellCourseTileMapRenderCache& cache,
    std::uint16_t clear_pixel = 0U);

// Builds a whole-course tile overview with average RGB565 cells and a bounded
// source-pixel texture. This is a navigation aid, not an original game render.
[[nodiscard]] AsphaltDuellCourseTileMapOverviewResult
render_asphalt_duell_course_tile_map_overview_rgb565(
    const mcr::formats::AsphaltDuellCoursePayloadView& course,
    const AsphaltDuellPixelFormatFields& pixel_format);

} // namespace mcr::render
