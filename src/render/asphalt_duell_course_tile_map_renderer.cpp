#include "mcr/render/asphalt_duell_course_tile_map_renderer.hpp"

#include "mcr/formats/asphalt_duell_tile_pattern.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mcr::render {
namespace {

[[nodiscard]] AsphaltDuellCourseTileMapError make_error(
    AsphaltDuellCourseTileMapErrorCode code, std::size_t row = 0U,
    std::int32_t column = 0, std::size_t resource_offset = 0U,
    std::size_t detail_code = 0U) {
    return AsphaltDuellCourseTileMapError{
        code, row, column, resource_offset, detail_code};
}

[[nodiscard]] AsphaltDuellCourseTileMapResult fail(
    AsphaltDuellCourseTileMapErrorCode code, std::size_t row = 0U,
    std::int32_t column = 0, std::size_t resource_offset = 0U,
    std::size_t detail_code = 0U) {
    return make_error(code, row, column, resource_offset, detail_code);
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

[[nodiscard]] std::optional<AsphaltDuellCourseTileMapError>
prepare_render_cache(
    AsphaltDuellCourseTileMapRenderCache& cache,
    const mcr::formats::AsphaltDuellCoursePayloadView& course,
    const AsphaltDuellPixelFormatFields& pixel_format) {
    const auto palette_parameter = resource_palette_parameter(course);
    const bool matches = cache.course_data == course.encoded.data() &&
        cache.course_data_size == course.encoded.size() &&
        cache.palette_parameter == palette_parameter &&
        cache.pixel_format.channel_left_shifts ==
            pixel_format.channel_left_shifts &&
        cache.pixel_format.channel_bit_widths ==
            pixel_format.channel_bit_widths &&
        !cache.pattern_lookup_table.empty() &&
        !cache.pixel_format_lookup_table.empty();
    if (matches) return std::nullopt;

    cache = {};
    AsphaltDuellTilePaletteInputs palette_inputs;
    palette_inputs.palette_indices = make_asphalt_duell_tile_palette_indices();
    palette_inputs.palette_parameter = palette_parameter;
    auto pattern_lookup_result =
        make_asphalt_duell_tile_pattern_lookup_table(palette_inputs);
    auto* pattern_lookup =
        std::get_if<std::vector<std::byte>>(&pattern_lookup_result);
    if (pattern_lookup == nullptr) {
        const auto& error =
            std::get<AsphaltDuellTilePatternLookupError>(pattern_lookup_result);
        return make_error(
            AsphaltDuellCourseTileMapErrorCode::unsupported_pattern_lookup,
            0U, 0, 0U, static_cast<std::size_t>(error.code));
    }

    cache.pattern_lookup_table = std::move(*pattern_lookup);
    cache.pixel_format_lookup_table =
        make_asphalt_duell_tile_pixel_format_lookup_table(pixel_format);
    cache.working_colors.clear();
    cache.course_data = course.encoded.data();
    cache.course_data_size = course.encoded.size();
    cache.palette_parameter = palette_parameter;
    cache.pixel_format = pixel_format;
    return std::nullopt;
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

[[nodiscard]] std::uint16_t average_rgb565_tile(
    const AsphaltDuellRgb565Tile& tile) noexcept {
    std::uint32_t red_sum{};
    std::uint32_t green_sum{};
    std::uint32_t blue_sum{};
    for (const auto pixel : tile) {
        red_sum += (pixel >> 11U) & 0x1fU;
        green_sum += (pixel >> 5U) & 0x3fU;
        blue_sum += pixel & 0x1fU;
    }
    constexpr auto sample_count =
        static_cast<std::uint32_t>(asphalt_duell_tile_pixel_count);
    const auto red = (red_sum + sample_count / 2U) / sample_count;
    const auto green = (green_sum + sample_count / 2U) / sample_count;
    const auto blue = (blue_sum + sample_count / 2U) / sample_count;
    return static_cast<std::uint16_t>((red << 11U) | (green << 5U) | blue);
}

void fill_overview_texture_cell(
    AsphaltDuellCourseTileMapOverview& overview,
    std::size_t cell_x, std::size_t cell_y, std::uint16_t pixel) {
    if (overview.tile_texture_pixels.empty()) return;
    const auto scale = overview.tile_texture_pixels_per_cell;
    for (std::size_t y = 0U; y < scale; ++y) {
        const auto row_offset = (cell_y * scale + y) *
                                overview.tile_texture_width + cell_x * scale;
        std::fill_n(overview.tile_texture_pixels.begin() +
                        static_cast<std::ptrdiff_t>(row_offset),
                    scale, pixel);
    }
}

void copy_overview_texture_cell(
    AsphaltDuellCourseTileMapOverview& overview,
    std::size_t cell_x, std::size_t cell_y,
    const AsphaltDuellRgb565Tile& tile) {
    if (overview.tile_texture_pixels.empty()) return;
    const auto scale = overview.tile_texture_pixels_per_cell;
    const auto source_block = asphalt_duell_tile_pixel_dimension / scale;
    const auto source_pixels_per_output = source_block * source_block;
    for (std::size_t y = 0U; y < scale; ++y) {
        const auto destination_offset = (cell_y * scale + y) *
                                        overview.tile_texture_width + cell_x * scale;
        for (std::size_t x = 0U; x < scale; ++x) {
            std::uint32_t red_sum{};
            std::uint32_t green_sum{};
            std::uint32_t blue_sum{};
            for (std::size_t block_y = 0U; block_y < source_block; ++block_y) {
                for (std::size_t block_x = 0U; block_x < source_block; ++block_x) {
                    const auto source_x = x * source_block + block_x;
                    const auto source_y = y * source_block + block_y;
                    const auto pixel = tile[source_y *
                                                asphalt_duell_tile_pixel_dimension +
                                            source_x];
                    red_sum += (pixel >> 11U) & 0x1fU;
                    green_sum += (pixel >> 5U) & 0x3fU;
                    blue_sum += pixel & 0x1fU;
                }
            }
            const auto red =
                (red_sum + source_pixels_per_output / 2U) /
                source_pixels_per_output;
            const auto green =
                (green_sum + source_pixels_per_output / 2U) /
                source_pixels_per_output;
            const auto blue =
                (blue_sum + source_pixels_per_output / 2U) /
                source_pixels_per_output;
            overview.tile_texture_pixels[destination_offset + x] =
                static_cast<std::uint16_t>((red << 11U) | (green << 5U) |
                                           blue);
        }
    }
}

} // namespace

AsphaltDuellCourseTileMapResult render_asphalt_duell_course_tile_map_rgb565(
    const mcr::formats::AsphaltDuellCoursePayloadView& course,
    const AsphaltDuellPixelFormatFields& pixel_format,
    const AsphaltDuellCourseTileMapRequest& request) {
    AsphaltDuellCourseTileMapRenderCache cache;
    return render_asphalt_duell_course_tile_map_rgb565(
        course, pixel_format, request, cache);
}

AsphaltDuellCourseTileMapResult render_asphalt_duell_course_tile_map_rgb565(
    const mcr::formats::AsphaltDuellCoursePayloadView& course,
    const AsphaltDuellPixelFormatFields& pixel_format,
    const AsphaltDuellCourseTileMapRequest& request,
    AsphaltDuellCourseTileMapRenderCache& cache) {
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

    if (const auto cache_error = prepare_render_cache(
            cache, course, pixel_format)) {
        return *cache_error;
    }
    const auto* pattern_lookup = &cache.pattern_lookup_table;
    const auto& pixel_lookup = cache.pixel_format_lookup_table;
    auto& working_color_cache = cache.working_colors;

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

AsphaltDuellCourseTileMapResult scroll_asphalt_duell_course_tile_map_rgb565(
    const mcr::formats::AsphaltDuellCoursePayloadView& course,
    const AsphaltDuellPixelFormatFields& pixel_format,
    const AsphaltDuellCourseTileMapImage& previous,
    std::array<std::int32_t, 2U> previous_camera,
    std::array<std::int32_t, 2U> next_camera,
    std::uint16_t clear_pixel) {
    AsphaltDuellCourseTileMapRenderCache cache;
    return scroll_asphalt_duell_course_tile_map_rgb565(
        course, pixel_format, previous, previous_camera, next_camera,
        cache, clear_pixel);
}

AsphaltDuellCourseTileMapResult scroll_asphalt_duell_course_tile_map_rgb565(
    const mcr::formats::AsphaltDuellCoursePayloadView& course,
    const AsphaltDuellPixelFormatFields& pixel_format,
    const AsphaltDuellCourseTileMapImage& previous,
    std::array<std::int32_t, 2U> previous_camera,
    std::array<std::int32_t, 2U> next_camera,
    AsphaltDuellCourseTileMapRenderCache& cache,
    std::uint16_t clear_pixel) {
    const auto valid_previous = previous.width > 0U && previous.height > 0U &&
        previous.width <= std::numeric_limits<std::size_t>::max() /
                              previous.height &&
        previous.pixels.size() == previous.width * previous.height &&
        previous.width <= static_cast<std::size_t>(
                              std::numeric_limits<std::int32_t>::max()) &&
        previous.height <= static_cast<std::size_t>(
                               std::numeric_limits<std::int32_t>::max());
    const auto dx = static_cast<std::int64_t>(next_camera[0]) -
                    previous_camera[0];
    const auto dy = static_cast<std::int64_t>(next_camera[1]) -
                    previous_camera[1];
    if (!valid_previous || dx >= static_cast<std::int64_t>(previous.width) ||
        dx <= -static_cast<std::int64_t>(previous.width) ||
        dy >= static_cast<std::int64_t>(previous.height) ||
        dy <= -static_cast<std::int64_t>(previous.height)) {
        return render_asphalt_duell_course_tile_map_rgb565(
            course, pixel_format,
            {previous.width, previous.height, next_camera[0], next_camera[1],
             clear_pixel},
            cache);
    }

    if (dx == 0 && dy == 0) return previous;
    AsphaltDuellCourseTileMapImage image = previous;
    const auto width = previous.width;
    const auto height = previous.height;
    const auto delta_x = static_cast<std::size_t>(dx < 0 ? -dx : dx);
    const auto delta_y = static_cast<std::size_t>(dy < 0 ? -dy : dy);

    if (dx > 0) {
        for (std::size_t y = 0U; y < height; ++y) {
            auto* row = image.pixels.data() + y * width;
            std::memmove(row, row + delta_x,
                         (width - delta_x) * sizeof(std::uint16_t));
            std::fill(row + width - delta_x, row + width, clear_pixel);
        }
    } else if (dx < 0) {
        for (std::size_t y = 0U; y < height; ++y) {
            auto* row = image.pixels.data() + y * width;
            std::memmove(row + delta_x, row,
                         (width - delta_x) * sizeof(std::uint16_t));
            std::fill(row, row + delta_x, clear_pixel);
        }
    }
    if (dy > 0) {
        std::memmove(image.pixels.data(),
                     image.pixels.data() + delta_y * width,
                     (height - delta_y) * width * sizeof(std::uint16_t));
        std::fill(image.pixels.end() -
                      static_cast<std::ptrdiff_t>(delta_y * width),
                  image.pixels.end(), clear_pixel);
    } else if (dy < 0) {
        std::memmove(image.pixels.data() + delta_y * width,
                     image.pixels.data(),
                     (height - delta_y) * width * sizeof(std::uint16_t));
        std::fill(image.pixels.begin(),
                  image.pixels.begin() +
                      static_cast<std::ptrdiff_t>(delta_y * width),
                  clear_pixel);
    }

    std::optional<AsphaltDuellCourseTileMapError> strip_error;
    const auto render_strip = [&](std::size_t strip_width,
                                  std::size_t strip_height,
                                  std::int32_t camera_x,
                                  std::int32_t camera_y,
                                  std::size_t destination_x,
                                  std::size_t destination_y) {
        const auto rendered = render_asphalt_duell_course_tile_map_rgb565(
            course, pixel_format,
            {strip_width, strip_height, camera_x, camera_y, clear_pixel},
            cache);
        const auto* strip =
            std::get_if<AsphaltDuellCourseTileMapImage>(&rendered);
        if (strip == nullptr) {
            strip_error = std::get<AsphaltDuellCourseTileMapError>(rendered);
            return;
        }
        for (std::size_t y = 0U; y < strip_height; ++y) {
            std::copy_n(
                strip->pixels.begin() +
                    static_cast<std::ptrdiff_t>(y * strip_width),
                strip_width,
                image.pixels.begin() + static_cast<std::ptrdiff_t>(
                    (destination_y + y) * width + destination_x));
        }
    };

    if (dx != 0) {
        const auto strip_width = delta_x;
        const auto destination_x = dx > 0 ? width - delta_x : 0U;
        const auto camera_x = static_cast<std::int64_t>(next_camera[0]) +
            (dx > 0 ? static_cast<std::int64_t>(width - delta_x) : 0);
        if (camera_x < std::numeric_limits<std::int32_t>::min() ||
            camera_x > std::numeric_limits<std::int32_t>::max()) {
            return fail(AsphaltDuellCourseTileMapErrorCode::camera_extent_overflow);
        }
        render_strip(strip_width, height, static_cast<std::int32_t>(camera_x),
                     next_camera[1], destination_x, 0U);
        if (strip_error) return *strip_error;
    }
    if (dy != 0) {
        const auto strip_height = delta_y;
        const auto destination_y = dy > 0 ? height - delta_y : 0U;
        const auto camera_y = static_cast<std::int64_t>(next_camera[1]) +
            (dy > 0 ? static_cast<std::int64_t>(height - delta_y) : 0);
        if (camera_y < std::numeric_limits<std::int32_t>::min() ||
            camera_y > std::numeric_limits<std::int32_t>::max()) {
            return fail(AsphaltDuellCourseTileMapErrorCode::camera_extent_overflow);
        }
        render_strip(width, strip_height, next_camera[0],
                     static_cast<std::int32_t>(camera_y), 0U, destination_y);
        if (strip_error) return *strip_error;
    }
    // Coverage counters describe the original full render and are not
    // recomputed by this strip update. Pixel output remains exact.
    return image;
}

AsphaltDuellCourseTileMapOverviewResult
render_asphalt_duell_course_tile_map_overview_rgb565(
    const mcr::formats::AsphaltDuellCoursePayloadView& course,
    const AsphaltDuellPixelFormatFields& pixel_format) {
    constexpr std::size_t maximum_overview_pixels = 16U * 1024U * 1024U;
    constexpr std::size_t maximum_overview_texture_pixels =
        16U * 1024U * 1024U;
    auto minimum_row = course.tile_map_rows.size();
    std::size_t maximum_row{};
    auto minimum_column = std::numeric_limits<std::int32_t>::max();
    auto maximum_column = std::numeric_limits<std::int32_t>::min();
    for (std::size_t row_index = 0U;
         row_index < course.tile_map_rows.size(); ++row_index) {
        const auto row = course.tile_map_row(row_index);
        if (!row || !row->has_cells()) continue;
        minimum_row = std::min(minimum_row, row_index);
        maximum_row = std::max(maximum_row, row_index);
        minimum_column = std::min(minimum_column, row->minimum_column);
        maximum_column = std::max(maximum_column, row->maximum_column);
    }
    if (minimum_row == course.tile_map_rows.size())
        return make_error(AsphaltDuellCourseTileMapErrorCode::invalid_dimensions);

    const auto width64 = static_cast<std::int64_t>(maximum_column) -
                         minimum_column + 1;
    const auto height64 = static_cast<std::int64_t>(maximum_row) -
                          static_cast<std::int64_t>(minimum_row) + 1;
    if (width64 <= 0 || height64 <= 0 ||
        width64 > static_cast<std::int64_t>(maximum_overview_pixels) ||
        height64 > static_cast<std::int64_t>(maximum_overview_pixels) ||
        width64 > static_cast<std::int64_t>(maximum_overview_pixels) /
                      height64) {
        return make_error(AsphaltDuellCourseTileMapErrorCode::invalid_dimensions);
    }

    AsphaltDuellTilePaletteInputs palette_inputs;
    palette_inputs.palette_indices = make_asphalt_duell_tile_palette_indices();
    palette_inputs.palette_parameter = resource_palette_parameter(course);
    const auto pattern_lookup_result =
        make_asphalt_duell_tile_pattern_lookup_table(palette_inputs);
    const auto* pattern_lookup =
        std::get_if<std::vector<std::byte>>(&pattern_lookup_result);
    if (pattern_lookup == nullptr) {
        const auto& error =
            std::get<AsphaltDuellTilePatternLookupError>(pattern_lookup_result);
        return make_error(AsphaltDuellCourseTileMapErrorCode::
                        unsupported_pattern_lookup,
                    0U, 0, 0U, static_cast<std::size_t>(error.code));
    }
    const auto pixel_lookup =
        make_asphalt_duell_tile_pixel_format_lookup_table(pixel_format);

    AsphaltDuellCourseTileMapOverview overview;
    overview.width = static_cast<std::size_t>(width64);
    overview.height = static_cast<std::size_t>(height64);
    overview.minimum_column = minimum_column;
    overview.minimum_row = minimum_row;
    overview.pixels.assign(
        overview.width * overview.height,
        asphalt_duell_overview_unpopulated_pixel);
    overview.tile_cell_coverage.assign(overview.width * overview.height, 0U);
    for (auto scale = asphalt_duell_tile_pixel_dimension; scale > 0U;
         scale /= 2U) {
        if (overview.width > std::numeric_limits<std::size_t>::max() / scale ||
            overview.height > std::numeric_limits<std::size_t>::max() / scale) {
            continue;
        }
        const auto texture_width = overview.width * scale;
        const auto texture_height = overview.height * scale;
        if (texture_width > std::numeric_limits<std::size_t>::max() /
                                texture_height ||
            texture_width * texture_height > maximum_overview_texture_pixels) {
            continue;
        }
        overview.tile_texture_width = texture_width;
        overview.tile_texture_height = texture_height;
        overview.tile_texture_pixels_per_cell = scale;
        overview.tile_texture_pixels.assign(
            texture_width * texture_height,
            asphalt_duell_overview_unpopulated_pixel);
        break;
    }
    std::unordered_map<std::size_t, std::uint16_t> average_color_cache;
    std::unordered_map<std::size_t, AsphaltDuellRgb565Tile> tile_raster_cache;

    for (std::size_t row_index = minimum_row;
         row_index <= maximum_row; ++row_index) {
        const auto row = course.tile_map_row(row_index);
        const auto overview_y = row_index - minimum_row;
        if (!row || !row->has_cells()) {
            overview.unpopulated_map_cells += overview.width;
            continue;
        }
        if (row->cell_count > overview.width)
            return make_error(AsphaltDuellCourseTileMapErrorCode::invalid_dimensions,
                        row_index);
        overview.unpopulated_map_cells += overview.width - row->cell_count;

        for (auto column = static_cast<std::int64_t>(row->minimum_column);
             column <= row->maximum_column; ++column) {
            const auto overview_x = static_cast<std::size_t>(
                column - minimum_column);
            const auto destination = overview_y * overview.width + overview_x;
            const auto pattern = course.tile_pattern(
                row_index, static_cast<std::int32_t>(column));
            if (!pattern) {
                overview.pixels[destination] =
                    asphalt_duell_overview_empty_reference_pixel;
                fill_overview_texture_cell(
                    overview, overview_x, overview_y,
                    asphalt_duell_overview_empty_reference_pixel);
                ++overview.empty_pattern_reference_cells;
                continue;
            }
            ++overview.referenced_tile_cells;
            overview.tile_cell_coverage[destination] = 1U;

            auto cached = average_color_cache.find(pattern->resource_offset);
            if (cached == average_color_cache.end()) {
                const auto decoded = mcr::formats::decode_asphalt_duell_tile_pattern(
                    pattern->encoded.first(bounded_pattern_size(*pattern)));
                const auto* decoded_pattern =
                    std::get_if<mcr::formats::AsphaltDuellTilePattern>(&decoded);
                if (decoded_pattern == nullptr) {
                    const auto& error =
                        std::get<mcr::formats::AsphaltDuellTilePatternError>(
                            decoded);
                    return make_error(
                        AsphaltDuellCourseTileMapErrorCode::
                            tile_pattern_decode_failed,
                        row_index, static_cast<std::int32_t>(column),
                        pattern->resource_offset,
                        static_cast<std::size_t>(error.code));
                }

                const auto working_result =
                    make_asphalt_duell_tile_working_colors(*decoded_pattern,
                                                           *pattern_lookup);
                const auto* working =
                    std::get_if<AsphaltDuellTileWorkingColors>(&working_result);
                if (working == nullptr) {
                    const auto& error =
                        std::get<AsphaltDuellTileColorError>(working_result);
                    return make_error(
                        AsphaltDuellCourseTileMapErrorCode::
                            tile_color_expansion_failed,
                        row_index, static_cast<std::int32_t>(column),
                        pattern->resource_offset,
                        static_cast<std::size_t>(error.code));
                }
                const auto raster_result = rasterize_asphalt_duell_tile_rgb565(
                    *working, pixel_lookup);
                const auto* raster =
                    std::get_if<AsphaltDuellRgb565Tile>(&raster_result);
                if (raster == nullptr) {
                    const auto& error =
                        std::get<AsphaltDuellTileRasterError>(raster_result);
                    return make_error(
                        AsphaltDuellCourseTileMapErrorCode::
                            tile_rasterization_failed,
                        row_index, static_cast<std::int32_t>(column),
                        pattern->resource_offset,
                        static_cast<std::size_t>(error.code));
                }
                cached = average_color_cache
                             .emplace(pattern->resource_offset,
                                      average_rgb565_tile(*raster))
                             .first;
                if (!overview.tile_texture_pixels.empty()) {
                    tile_raster_cache.emplace(pattern->resource_offset,
                                              *raster);
                }
            }
            overview.pixels[destination] = cached->second;
            if (!overview.tile_texture_pixels.empty()) {
                const auto tile = tile_raster_cache.find(pattern->resource_offset);
                if (tile == tile_raster_cache.end())
                    return make_error(
                        AsphaltDuellCourseTileMapErrorCode::
                            tile_rasterization_failed,
                        row_index, static_cast<std::int32_t>(column),
                        pattern->resource_offset);
                copy_overview_texture_cell(
                    overview, overview_x, overview_y, tile->second);
            }
        }
    }
    return overview;
}

} // namespace mcr::render
