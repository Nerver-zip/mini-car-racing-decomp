#include "mcr/render/asphalt_duell_course_tile_map_renderer.hpp"

#include "mcr/formats/asphalt_duell_tile_pattern.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mcr::render {
namespace {

[[nodiscard]] AsphaltDuellCourseTileMapResult fail(
    AsphaltDuellCourseTileMapErrorCode code, std::size_t row = 0U,
    std::int32_t column = 0, std::size_t resource_offset = 0U,
    std::size_t detail_code = 0U) {
    return AsphaltDuellCourseTileMapError{
        code, row, column, resource_offset, detail_code};
}

[[nodiscard]] std::int64_t truncate_divide_by_16(
    std::int64_t value) noexcept {
    // The x86 sequence at 0x44bdcf–0x44bde4 adds 15 for negative inputs
    // before SAR. That implements signed division rounded toward zero.
    return value / 16;
}

[[nodiscard]] std::int32_t resource_palette_parameter(
    const mcr::formats::AsphaltDuellCoursePayloadView& course) noexcept {
    const auto low_word = static_cast<std::uint16_t>(course.header_words[2]);
    return static_cast<std::int32_t>(std::bit_cast<std::int16_t>(low_word));
}

[[nodiscard]] std::size_t bounded_pattern_size(
    const mcr::formats::AsphaltDuellCourseTilePatternView& pattern) noexcept {
    return std::min(pattern.encoded.size(),
                    mcr::formats::asphalt_duell_tile_pattern_max_size);
}

void classify_covered_and_black_pixels(
    AsphaltDuellCourseTileMapImage& image,
    const std::vector<std::uint8_t>& covered_pixels) noexcept {
    for (std::size_t pixel_index = 0U;
         pixel_index < image.pixels.size(); ++pixel_index) {
        if (covered_pixels[pixel_index] != 0U) {
            ++image.coverage.pixels_with_tiles;
            if (image.pixels[pixel_index] == 0U)
                ++image.coverage.black_pixels_from_tiles;
        } else {
            ++image.coverage.pixels_without_tiles;
            if (image.pixels[pixel_index] == 0U)
                ++image.coverage.black_pixels_without_tiles;
        }
    }
}

} // namespace

AsphaltDuellCourseTileMapResult render_asphalt_duell_course_tile_map_rgb565(
    const mcr::formats::AsphaltDuellCoursePayloadView& course,
    const AsphaltDuellPixelFormatFields& pixel_format,
    const AsphaltDuellCourseTileMapRequest& request) {
    if (request.width == 0U || request.height == 0U ||
        request.width > static_cast<std::size_t>(
                            std::numeric_limits<std::int32_t>::max()) ||
        request.height > static_cast<std::size_t>(
                             std::numeric_limits<std::int32_t>::max()) ||
        request.width > std::numeric_limits<std::size_t>::max() /
                            request.height) {
        return fail(AsphaltDuellCourseTileMapErrorCode::invalid_dimensions);
    }

    const auto last_x = static_cast<std::int64_t>(request.camera_x) +
                        static_cast<std::int64_t>(request.width) - 1;
    const auto last_y = static_cast<std::int64_t>(request.camera_y) +
                        static_cast<std::int64_t>(request.height) - 1;
    if (last_x < std::numeric_limits<std::int32_t>::min() ||
        last_x > std::numeric_limits<std::int32_t>::max() ||
        last_y < std::numeric_limits<std::int32_t>::min() ||
        last_y > std::numeric_limits<std::int32_t>::max()) {
        return fail(AsphaltDuellCourseTileMapErrorCode::
                        camera_extent_overflow);
    }

    AsphaltDuellTilePaletteInputs palette_inputs;
    palette_inputs.palette_indices = make_asphalt_duell_tile_palette_indices();
    palette_inputs.palette_parameter = resource_palette_parameter(course);
    auto pattern_lookup_result =
        make_asphalt_duell_tile_pattern_lookup_table(palette_inputs);
    const auto* pattern_lookup =
        std::get_if<std::vector<std::byte>>(&pattern_lookup_result);
    if (pattern_lookup == nullptr) {
        const auto& error =
            std::get<AsphaltDuellTilePatternLookupError>(pattern_lookup_result);
        return fail(AsphaltDuellCourseTileMapErrorCode::
                        unsupported_pattern_lookup,
                    0U, 0, 0U, static_cast<std::size_t>(error.code));
    }
    const auto pixel_lookup =
        make_asphalt_duell_tile_pixel_format_lookup_table(pixel_format);

    AsphaltDuellCourseTileMapImage image;
    image.width = request.width;
    image.height = request.height;
    image.pixels.assign(request.width * request.height, request.clear_pixel);
    std::vector<std::uint8_t> covered_pixels(image.pixels.size(), 0U);

    const auto first_column = truncate_divide_by_16(request.camera_x);
    const auto last_column = truncate_divide_by_16(last_x);
    const bool outside_vertical_grid =
        last_y < 0 || request.camera_y >= static_cast<std::int64_t>(
            mcr::formats::asphalt_duell_course_tile_map_row_count * 16U);
    image.coverage.viewport_fully_outside_map_grid = outside_vertical_grid;
    const auto first_row = std::max<std::int64_t>(
        0, truncate_divide_by_16(request.camera_y));
    const auto last_row = std::min<std::int64_t>(
        static_cast<std::int64_t>(
            mcr::formats::asphalt_duell_course_tile_map_row_count - 1U),
        truncate_divide_by_16(last_y));
    if (first_row > last_row || first_column > last_column) {
        classify_covered_and_black_pixels(image, covered_pixels);
        return image;
    }

    std::unordered_map<std::size_t, AsphaltDuellTileWorkingColors>
        working_color_cache;
    const auto visible_column_count = static_cast<std::size_t>(
        last_column - first_column + 1);
    bool overlaps_populated_map_bounds = false;
    for (auto row_index = first_row; row_index <= last_row; ++row_index) {
        image.coverage.visible_tile_cells += visible_column_count;
        const auto row = course.tile_map_row(
            static_cast<std::size_t>(row_index));
        if (!row || !row->has_cells()) {
            image.coverage.unpopulated_map_cells += visible_column_count;
            continue;
        }

        const auto first_visible_column = std::max<std::int64_t>(
            first_column, row->minimum_column);
        const auto last_visible_column = std::min<std::int64_t>(
            last_column, row->maximum_column);
        if (first_visible_column > last_visible_column) {
            image.coverage.unpopulated_map_cells += visible_column_count;
            continue;
        }
        overlaps_populated_map_bounds = true;
        image.coverage.unpopulated_map_cells += static_cast<std::size_t>(
            first_visible_column - first_column + last_column - last_visible_column);
        for (auto column = first_visible_column;
             column <= last_visible_column; ++column) {
            const auto pattern = course.tile_pattern(
                static_cast<std::size_t>(row_index),
                static_cast<std::int32_t>(column));
            if (!pattern) {
                ++image.coverage.empty_pattern_reference_cells;
                continue;
            }
            ++image.coverage.referenced_tile_cells;

            auto cached = working_color_cache.find(pattern->resource_offset);
            if (cached == working_color_cache.end()) {
                const auto pattern_size = bounded_pattern_size(*pattern);
                const auto decoded = mcr::formats::decode_asphalt_duell_tile_pattern(
                    pattern->encoded.first(pattern_size));
                const auto* decoded_pattern =
                    std::get_if<mcr::formats::AsphaltDuellTilePattern>(&decoded);
                if (decoded_pattern == nullptr) {
                    const auto& error =
                        std::get<mcr::formats::AsphaltDuellTilePatternError>(
                            decoded);
                    return fail(
                        AsphaltDuellCourseTileMapErrorCode::
                            tile_pattern_decode_failed,
                        static_cast<std::size_t>(row_index),
                        static_cast<std::int32_t>(column),
                        pattern->resource_offset,
                        static_cast<std::size_t>(error.code));
                }

                const auto working_colors = make_asphalt_duell_tile_working_colors(
                    *decoded_pattern, *pattern_lookup);
                const auto* colors =
                    std::get_if<AsphaltDuellTileWorkingColors>(
                        &working_colors);
                if (colors == nullptr) {
                    const auto& error =
                        std::get<AsphaltDuellTileColorError>(working_colors);
                    return fail(
                        AsphaltDuellCourseTileMapErrorCode::
                            tile_color_expansion_failed,
                        static_cast<std::size_t>(row_index),
                        static_cast<std::int32_t>(column),
                        pattern->resource_offset,
                        static_cast<std::size_t>(error.code));
                }
                cached = working_color_cache
                             .emplace(pattern->resource_offset, *colors)
                             .first;
            }

            const auto origin_x = column * 16 - request.camera_x;
            const auto origin_y = row_index * 16 - request.camera_y;
            const auto clip_left = std::max<std::int64_t>(0, -origin_x);
            const auto clip_top = std::max<std::int64_t>(0, -origin_y);
            const auto clip_right = std::min<std::int64_t>(
                16, static_cast<std::int64_t>(request.width) - origin_x);
            const auto clip_bottom = std::min<std::int64_t>(
                16, static_cast<std::int64_t>(request.height) - origin_y);
            if (clip_left >= clip_right || clip_top >= clip_bottom) continue;

            const auto draw_result = draw_asphalt_duell_tile_rgb565_clipped(
                cached->second, pixel_lookup, image.pixels, request.width,
                request.height, request.width,
                static_cast<std::int32_t>(origin_x),
                static_cast<std::int32_t>(origin_y),
                {static_cast<std::size_t>(clip_left),
                 static_cast<std::size_t>(clip_top),
                 static_cast<std::size_t>(clip_right),
                 static_cast<std::size_t>(clip_bottom)});
            if (!std::holds_alternative<std::monostate>(draw_result)) {
                const auto& error =
                    std::get<AsphaltDuellTileClippedDrawError>(draw_result);
                return fail(
                    AsphaltDuellCourseTileMapErrorCode::
                        tile_rasterization_failed,
                    static_cast<std::size_t>(row_index),
                    static_cast<std::int32_t>(column),
                    pattern->resource_offset,
                    static_cast<std::size_t>(error.code));
            }
            const auto covered_x_begin = static_cast<std::size_t>(
                origin_x + clip_left);
            const auto covered_y_begin = static_cast<std::size_t>(
                origin_y + clip_top);
            const auto covered_x_end = static_cast<std::size_t>(
                origin_x + clip_right);
            const auto covered_y_end = static_cast<std::size_t>(
                origin_y + clip_bottom);
            for (auto y = covered_y_begin; y < covered_y_end; ++y) {
                const auto row_offset = y * request.width;
                for (auto x = covered_x_begin; x < covered_x_end; ++x) {
                    covered_pixels[row_offset + x] = 1U;
                }
            }
        }
    }

    image.coverage.viewport_fully_outside_map_grid =
        !overlaps_populated_map_bounds;
    classify_covered_and_black_pixels(image, covered_pixels);
    return image;
}

} // namespace mcr::render
