#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_tile_pattern.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/asphalt_duell_course_tile_map_renderer.hpp"
#include "mcr/render/asphalt_duell_tile_renderer.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace {

using namespace mcr;

constexpr std::array<std::uint32_t, 3U> rgb565_masks{
    0xf800U, 0x07e0U, 0x001fU};

int fail(const char* message) {
    std::cerr << "FAIL: " << message << '\n';
    return 1;
}

void write_u32_le(std::span<std::byte> bytes, std::size_t offset,
                  std::uint32_t value) {
    for (std::size_t i = 0U; i < sizeof(value); ++i) {
        bytes[offset + i] = static_cast<std::byte>((value >> (i * 8U)) & 0xffU);
    }
}

[[nodiscard]] std::uint16_t read_u16_le(std::span<const std::byte> bytes,
                                        std::size_t offset) {
    const auto low = std::to_integer<std::uint16_t>(bytes[offset]);
    const auto high = std::to_integer<std::uint16_t>(bytes[offset + 1U]);
    return static_cast<std::uint16_t>(low | (high << 8U));
}

[[nodiscard]] std::vector<std::byte> make_zero_pattern_resource() {
    // One signed 32-bit pattern offset followed by a zero-prefix pattern.
    // Twenty-four zero-seed/zero-run groups require 24 * 14 bits = 42 bytes.
    std::vector<std::byte> encoded(4U + 43U);
    write_u32_le(encoded, 0U, 4U);
    encoded[4U] = std::byte{0};
    return encoded;
}

[[nodiscard]] render::AsphaltDuellPixelFormatFields rgb565_fields() {
    const auto result = render::make_asphalt_duell_pixel_format_fields(
        rgb565_masks);
    return std::get<render::AsphaltDuellPixelFormatFields>(result);
}

[[nodiscard]] std::vector<std::uint16_t> direct_tile(
    std::span<const std::byte> encoded,
    const render::AsphaltDuellPixelFormatFields& fields) {
    render::AsphaltDuellTilePaletteInputs inputs;
    inputs.palette_indices = render::make_asphalt_duell_tile_palette_indices();
    inputs.palette_parameter = 64;
    const auto pattern_lookup_result =
        render::make_asphalt_duell_tile_pattern_lookup_table(inputs);
    const auto& pattern_lookup =
        std::get<std::vector<std::byte>>(pattern_lookup_result);
    const auto decoded_result = formats::decode_asphalt_duell_tile_pattern(
        encoded.subspan(4U));
    const auto& pattern = std::get<formats::AsphaltDuellTilePattern>(
        decoded_result);
    const auto working_result = render::make_asphalt_duell_tile_working_colors(
        pattern, pattern_lookup);
    const auto& working = std::get<render::AsphaltDuellTileWorkingColors>(
        working_result);
    const auto pixel_lookup =
        render::make_asphalt_duell_tile_pixel_format_lookup_table(fields);
    const auto tile_result = render::rasterize_asphalt_duell_tile_rgb565(
        working, pixel_lookup);
    const auto& tile =
        std::get<render::AsphaltDuellRgb565Tile>(tile_result);
    return {tile.begin(), tile.end()};
}

int test_single_tile_composition() {
    auto encoded = make_zero_pattern_resource();
    formats::AsphaltDuellCoursePayloadView course;
    course.encoded = encoded;
    course.header_words[2U] = 64U;
    course.tile_map_rows[0U] = {0, 0, 0U, 1U};
    course.tile_map_cell_count = 1U;

    const auto fields = rgb565_fields();
    const auto expected = direct_tile(encoded, fields);
    const auto result = render::render_asphalt_duell_course_tile_map_rgb565(
        course, fields, {16U, 16U, 0, 0, 0U});
    const auto* image = std::get_if<render::AsphaltDuellCourseTileMapImage>(
        &result);
    const auto expected_black_pixels = static_cast<std::size_t>(std::count(
        expected.begin(), expected.end(), std::uint16_t{0U}));
    if (image == nullptr || image->width != 16U || image->height != 16U ||
        image->pixels != expected ||
        image->coverage.visible_tile_cells != 1U ||
        image->coverage.referenced_tile_cells != 1U ||
        image->coverage.unpopulated_map_cells != 0U ||
        image->coverage.empty_pattern_reference_cells != 0U ||
        image->coverage.pixels_with_tiles != 256U ||
        image->coverage.pixels_without_tiles != 0U ||
        image->coverage.black_pixels_from_tiles != expected_black_pixels ||
        image->coverage.black_pixels_without_tiles != 0U) {
        return fail("one-cell tile map should match direct full-tile rendering");
    }

    const auto clipped = render::render_asphalt_duell_course_tile_map_rgb565(
        course, fields, {16U, 16U, 7, 5, 0U});
    const auto* clipped_image =
        std::get_if<render::AsphaltDuellCourseTileMapImage>(&clipped);
    if (clipped_image == nullptr) {
        return fail("a partially visible tile should compose successfully");
    }
    for (std::size_t y = 0U; y < 16U; ++y) {
        for (std::size_t x = 0U; x < 16U; ++x) {
            const auto destination = y * 16U + x;
            std::uint16_t expected_pixel{};
            if (x < 9U && y < 11U) {
                expected_pixel = expected[(y + 5U) * 16U + (x + 7U)];
            }
            if (clipped_image->pixels[destination] != expected_pixel) {
                return fail("partial tile should clip to the viewport edges");
            }
        }
    }
    const auto clipped_black_pixels = static_cast<std::size_t>(
        std::count_if(clipped_image->pixels.begin(), clipped_image->pixels.end(),
                      [](std::uint16_t pixel) { return pixel == 0U; }));
    if (clipped_image->coverage.visible_tile_cells != 4U ||
        clipped_image->coverage.referenced_tile_cells != 1U ||
        clipped_image->coverage.unpopulated_map_cells != 3U ||
        clipped_image->coverage.pixels_with_tiles != 99U ||
        clipped_image->coverage.pixels_without_tiles != 157U ||
        clipped_image->coverage.black_pixels_from_tiles > clipped_black_pixels ||
        clipped_image->coverage.black_pixels_without_tiles !=
            clipped_black_pixels - clipped_image->coverage.black_pixels_from_tiles) {
        return fail("clipped coverage should separate tile pixels from clear pixels");
    }
    return 0;
}

int test_incremental_course_scroll_matches_full_render() {
    auto encoded = make_zero_pattern_resource();
    formats::AsphaltDuellCoursePayloadView course;
    course.encoded = encoded;
    course.header_words[2U] = 64U;
    course.tile_map_rows[0U] = {0, 0, 0U, 1U};
    course.tile_map_cell_count = 1U;
    const auto fields = rgb565_fields();
    constexpr std::size_t width = 24U;
    constexpr std::size_t height = 20U;
    std::array<std::array<std::int32_t, 2U>, 5U> cameras{{
        {1, 0}, {1, 1}, {-1, 2}, {-2, -1}, {23, 19}}};
    render::AsphaltDuellCourseTileMapRenderCache scroll_cache;
    const auto initial_result = render::render_asphalt_duell_course_tile_map_rgb565(
        course, fields, {width, height, 0, 0, 0U}, scroll_cache);
    const auto* initial =
        std::get_if<render::AsphaltDuellCourseTileMapImage>(&initial_result);
    if (initial == nullptr) return fail("initial incremental-scroll raster failed");
    auto previous = *initial;
    std::array<std::int32_t, 2U> previous_camera{0, 0};
    for (const auto camera : cameras) {
        const auto scrolled = render::scroll_asphalt_duell_course_tile_map_rgb565(
            course, fields, previous, previous_camera, camera, scroll_cache);
        const auto* scrolled_image =
            std::get_if<render::AsphaltDuellCourseTileMapImage>(&scrolled);
        const auto full = render::render_asphalt_duell_course_tile_map_rgb565(
            course, fields, {width, height, camera[0], camera[1], 0U});
        const auto* full_image =
            std::get_if<render::AsphaltDuellCourseTileMapImage>(&full);
        if (scrolled_image == nullptr || full_image == nullptr ||
            scrolled_image->pixels != full_image->pixels) {
            return fail("strip-updated raster should match a full camera render");
        }
        previous = *scrolled_image;
        previous_camera = camera;
    }
    if (scroll_cache.pattern_lookup_table.size() !=
            render::asphalt_duell_tile_lookup_table_size ||
        scroll_cache.pixel_format_lookup_table.size() !=
            render::asphalt_duell_tile_pixel_lookup_table_size ||
        scroll_cache.working_colors.size() != 1U) {
        return fail("incremental renders should retain the course lookup cache");
    }
    return 0;
}

int test_source_derived_tile_map_overview() {
    std::vector<std::byte> encoded(12U + 43U);
    write_u32_le(encoded, 0U, 12U);
    write_u32_le(encoded, 4U, 0xffffffffU);
    write_u32_le(encoded, 8U, 12U);
    encoded[12U] = std::byte{0};
    formats::AsphaltDuellCoursePayloadView course;
    course.encoded = encoded;
    course.header_words[2U] = 64U;
    course.tile_map_rows[0U] = {0, 1, 0U, 2U};
    course.tile_map_rows[2U] = {0, 0, 8U, 1U};

    const auto fields = rgb565_fields();
    const auto direct_encoded = make_zero_pattern_resource();
    const auto tile = direct_tile(direct_encoded, fields);
    std::uint32_t red_sum{};
    std::uint32_t green_sum{};
    std::uint32_t blue_sum{};
    for (const auto pixel : tile) {
        red_sum += (pixel >> 11U) & 0x1fU;
        green_sum += (pixel >> 5U) & 0x3fU;
        blue_sum += pixel & 0x1fU;
    }
    const auto average = static_cast<std::uint16_t>(
        (((red_sum + 128U) / 256U) << 11U) |
        (((green_sum + 128U) / 256U) << 5U) |
        ((blue_sum + 128U) / 256U));

    const auto result = render::render_asphalt_duell_course_tile_map_overview_rgb565(
        course, fields);
    const auto* overview = std::get_if<render::AsphaltDuellCourseTileMapOverview>(
        &result);
    if (overview == nullptr || overview->width != 2U || overview->height != 3U ||
        overview->minimum_column != 0 || overview->minimum_row != 0U ||
        overview->pixels.size() != 6U || overview->pixels[0U] != average ||
        overview->pixels[1U] !=
            render::asphalt_duell_overview_empty_reference_pixel ||
        overview->pixels[2U] !=
            render::asphalt_duell_overview_unpopulated_pixel ||
        overview->pixels[3U] !=
            render::asphalt_duell_overview_unpopulated_pixel ||
        overview->pixels[4U] != average ||
        overview->pixels[5U] !=
            render::asphalt_duell_overview_unpopulated_pixel ||
        overview->referenced_tile_cells != 2U ||
        overview->empty_pattern_reference_cells != 1U ||
        overview->unpopulated_map_cells != 3U) {
        return fail("overview should average valid tiles and expose empty or unpopulated cells");
    }
    if (overview->tile_texture_width != 32U ||
        overview->tile_texture_height != 48U ||
        overview->tile_texture_pixels_per_cell != 16U ||
        overview->tile_texture_pixels.size() != 1536U) {
        return fail("overview should retain full-resolution RGB565 tile pixels");
    }
    for (std::size_t y = 0U; y < 16U; ++y) {
        for (std::size_t x = 0U; x < 16U; ++x) {
            if (overview->tile_texture_pixels[y * 32U + x] !=
                tile[y * 16U + x]) {
                return fail("full tile texture should preserve decoded source pixels");
            }
        }
    }
    if (overview->tile_texture_pixels[16U] !=
            render::asphalt_duell_overview_empty_reference_pixel ||
        overview->tile_texture_pixels[32U * 16U] !=
            render::asphalt_duell_overview_unpopulated_pixel ||
        overview->tile_texture_pixels[32U * 32U] != tile[0U]) {
        return fail("full tile texture should mark empty cells and preserve map row order");
    }
    return 0;
}

int test_large_course_overview_downsamples_source_tiles() {
    constexpr std::size_t map_width = 2048U;
    constexpr std::size_t map_height = 33U;
    constexpr std::size_t map_cell_count = map_width * map_height;
    constexpr std::size_t pattern_offset = map_cell_count * sizeof(std::uint32_t);
    const auto direct_encoded = make_zero_pattern_resource();
    std::vector<std::byte> encoded(pattern_offset + direct_encoded.size() - 4U);
    auto encoded_span = std::span<std::byte>(encoded);
    for (std::size_t cell = 0U; cell < map_cell_count; ++cell) {
        write_u32_le(encoded_span, cell * sizeof(std::uint32_t),
                     static_cast<std::uint32_t>(pattern_offset));
    }
    std::copy(direct_encoded.begin() + 4U, direct_encoded.end(),
              encoded.begin() + static_cast<std::ptrdiff_t>(pattern_offset));
    const auto empty_cell = map_width - 1U;
    write_u32_le(encoded_span, empty_cell * sizeof(std::uint32_t), 0xffffffffU);

    formats::AsphaltDuellCoursePayloadView course;
    course.encoded = encoded;
    course.header_words[2U] = 64U;
    for (std::size_t row = 0U; row < map_height; ++row) {
        const auto row_cell_count = row + 1U == map_height
                                        ? map_width - 1U
                                        : map_width;
        course.tile_map_rows[row] = {
            0, static_cast<std::int32_t>(row_cell_count - 1U),
            row * map_width * sizeof(std::uint32_t), row_cell_count};
        course.tile_map_cell_count += row_cell_count;
    }

    const auto fields = rgb565_fields();
    const auto source_tile = direct_tile(direct_encoded, fields);
    const auto result = render::render_asphalt_duell_course_tile_map_overview_rgb565(
        course, fields);
    const auto* overview =
        std::get_if<render::AsphaltDuellCourseTileMapOverview>(&result);
    constexpr std::size_t expected_scale = 8U;
    constexpr std::size_t expected_width = map_width * expected_scale;
    constexpr std::size_t expected_height = map_height * expected_scale;
    if (overview == nullptr ||
        overview->tile_texture_pixels_per_cell != expected_scale ||
        overview->tile_texture_width != expected_width ||
        overview->tile_texture_height != expected_height ||
        overview->tile_texture_pixels.size() != expected_width * expected_height ||
        overview->empty_pattern_reference_cells != 1U ||
        overview->unpopulated_map_cells != 1U) {
        return fail("large tile maps should select a bounded 8x8 source-tile texture");
    }

    for (std::size_t y = 0U; y < expected_scale; ++y) {
        for (std::size_t x = 0U; x < expected_scale; ++x) {
            std::uint32_t red_sum{};
            std::uint32_t green_sum{};
            std::uint32_t blue_sum{};
            for (std::size_t block_y = 0U; block_y < 2U; ++block_y) {
                for (std::size_t block_x = 0U; block_x < 2U; ++block_x) {
                    const auto pixel = source_tile[(y * 2U + block_y) * 16U +
                                                   x * 2U + block_x];
                    red_sum += (pixel >> 11U) & 0x1fU;
                    green_sum += (pixel >> 5U) & 0x3fU;
                    blue_sum += pixel & 0x1fU;
                }
            }
            const auto expected = static_cast<std::uint16_t>(
                (((red_sum + 2U) / 4U) << 11U) |
                (((green_sum + 2U) / 4U) << 5U) |
                ((blue_sum + 2U) / 4U));
            if (overview->tile_texture_pixels[y * expected_width + x] !=
                expected) {
                return fail("downsampled texture should average source RGB565 blocks");
            }
        }
    }

    const auto empty_cell_offset = map_width * expected_scale - expected_scale;
    const auto last_row_offset = (map_height - 1U) * expected_scale * expected_width +
                                 empty_cell_offset;
    if (overview->tile_texture_pixels[empty_cell_offset] !=
            render::asphalt_duell_overview_empty_reference_pixel ||
        overview->tile_texture_pixels[last_row_offset] !=
            render::asphalt_duell_overview_unpopulated_pixel) {
        return fail("downsampled texture should retain empty and unpopulated markers");
    }
    return 0;
}

int test_empty_references_and_unpopulated_map_cells() {
    std::vector<std::byte> encoded(12U + 43U);
    write_u32_le(encoded, 0U, 12U);
    write_u32_le(encoded, 4U, 0xffffffffU);
    write_u32_le(encoded, 8U, 12U);
    encoded[12U] = std::byte{0};
    formats::AsphaltDuellCoursePayloadView course;
    course.encoded = encoded;
    course.header_words[2U] = 64U;
    course.tile_map_rows[0U] = {0, 2, 0U, 3U};
    const auto fields = rgb565_fields();

    const auto row_result = render::render_asphalt_duell_course_tile_map_rgb565(
        course, fields, {48U, 16U, 0, 0, 0U});
    const auto* row_image = std::get_if<render::AsphaltDuellCourseTileMapImage>(
        &row_result);
    if (row_image == nullptr || row_image->coverage.visible_tile_cells != 3U ||
        row_image->coverage.referenced_tile_cells != 2U ||
        row_image->coverage.empty_pattern_reference_cells != 1U ||
        row_image->coverage.unpopulated_map_cells != 0U ||
        row_image->coverage.pixels_with_tiles != 512U ||
        row_image->coverage.pixels_without_tiles != 256U ||
        row_image->coverage.black_pixels_without_tiles != 256U) {
        return fail("negative pattern offsets should count as empty references");
    }

    const auto outside_x_result =
        render::render_asphalt_duell_course_tile_map_rgb565(
            course, fields, {32U, 16U, -16, 0, 0U});
    const auto* outside_x_image =
        std::get_if<render::AsphaltDuellCourseTileMapImage>(&outside_x_result);
    if (outside_x_image == nullptr ||
        outside_x_image->coverage.visible_tile_cells != 2U ||
        outside_x_image->coverage.referenced_tile_cells != 1U ||
        outside_x_image->coverage.unpopulated_map_cells != 1U ||
        outside_x_image->coverage.empty_pattern_reference_cells != 0U ||
        outside_x_image->coverage.pixels_with_tiles != 256U ||
        outside_x_image->coverage.pixels_without_tiles != 256U ||
        outside_x_image->coverage.viewport_fully_outside_map_grid) {
        return fail("columns outside populated row bounds should count as unpopulated");
    }

    const auto outside_all_x_result =
        render::render_asphalt_duell_course_tile_map_rgb565(
            course, fields, {16U, 16U, 100000, 0, 0U});
    const auto* outside_all_x_image =
        std::get_if<render::AsphaltDuellCourseTileMapImage>(
            &outside_all_x_result);
    if (outside_all_x_image == nullptr ||
        !outside_all_x_image->coverage.viewport_fully_outside_map_grid ||
        outside_all_x_image->coverage.referenced_tile_cells != 0U ||
        outside_all_x_image->coverage.unpopulated_map_cells != 1U ||
        outside_all_x_image->coverage.pixels_with_tiles != 0U ||
        outside_all_x_image->coverage.pixels_without_tiles != 256U) {
        return fail("a viewport beyond all populated row bounds should be outside the map");
    }

    const auto outside_y_result =
        render::render_asphalt_duell_course_tile_map_rgb565(
            course, fields, {16U, 16U, 0, 8192, 0U});
    const auto* outside_y_image =
        std::get_if<render::AsphaltDuellCourseTileMapImage>(&outside_y_result);
    if (outside_y_image == nullptr ||
        !outside_y_image->coverage.viewport_fully_outside_map_grid ||
        outside_y_image->coverage.referenced_tile_cells != 0U ||
        outside_y_image->coverage.pixels_without_tiles != 256U ||
        outside_y_image->coverage.black_pixels_without_tiles != 256U) {
        return fail("camera outside the indexed rows should be reported as outside");
    }
    return 0;
}

int test_empty_and_malformed_cells() {
    auto encoded = make_zero_pattern_resource();
    auto fields = rgb565_fields();
    formats::AsphaltDuellCoursePayloadView course;
    course.encoded = encoded;
    course.tile_map_rows[0U] = {-1, -1, 0U, 0U};

    const auto empty = render::render_asphalt_duell_course_tile_map_rgb565(
        course, fields, {16U, 16U, 0, 0, 0x1234U});
    const auto* empty_image =
        std::get_if<render::AsphaltDuellCourseTileMapImage>(&empty);
    if (empty_image == nullptr ||
        std::any_of(empty_image->pixels.begin(), empty_image->pixels.end(),
                    [](std::uint16_t pixel) { return pixel != 0x1234U; })) {
        return fail("empty map rows should preserve the requested clear pixel");
    }

    std::vector<std::byte> truncated{std::byte{0}, std::byte{0},
                                     std::byte{0}, std::byte{0},
                                     std::byte{0}};
    formats::AsphaltDuellCoursePayloadView malformed;
    malformed.encoded = truncated;
    malformed.tile_map_rows[0U] = {0, 0, 0U, 1U};
    const auto decode_error =
        render::render_asphalt_duell_course_tile_map_rgb565(
            malformed, fields, {16U, 16U, 0, 0, 0U});
    const auto* error =
        std::get_if<render::AsphaltDuellCourseTileMapError>(&decode_error);
    if (error == nullptr ||
        error->code != render::AsphaltDuellCourseTileMapErrorCode::
                           tile_pattern_decode_failed ||
        error->row != 0U || error->column != 0 ||
        error->resource_offset != 0U) {
        return fail("truncated visible patterns should report their map cell");
    }
    return 0;
}

[[nodiscard]] std::vector<std::byte> read_file(
    const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not open " + path.string());
    file.seekg(0, std::ios::end);
    const auto end = file.tellg();
    if (end < 0) throw std::runtime_error("could not size " + path.string());
    file.seekg(0, std::ios::beg);
    std::vector<std::byte> bytes(static_cast<std::size_t>(end));
    file.read(reinterpret_cast<char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    if (file.gcount() != static_cast<std::streamsize>(bytes.size())) {
        throw std::runtime_error("could not read " + path.string());
    }
    return bytes;
}

[[nodiscard]] std::vector<std::byte> read_dat_resource(
    const std::filesystem::path& path, std::size_t resource_id) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not open " + path.string());
    const auto dat_size = std::filesystem::file_size(path);
    std::array<std::byte, formats::datfile_index_size> raw_index{};
    file.read(reinterpret_cast<char*>(raw_index.data()),
              static_cast<std::streamsize>(raw_index.size()));
    if (file.gcount() != static_cast<std::streamsize>(raw_index.size())) {
        throw std::runtime_error("could not read the DAT index");
    }
    const auto parsed = formats::parse_datfile_index(raw_index, dat_size);
    const auto* index = std::get_if<formats::DatfileIndex>(&parsed);
    if (index == nullptr) throw std::runtime_error("DAT index failed validation");
    const auto extent = index->entry(resource_id);
    if (!extent || extent->length >
                       formats::asphalt_duell_course_max_payload_size) {
        throw std::runtime_error("course resource extent is invalid");
    }
    std::vector<std::byte> payload(extent->length);
    file.seekg(static_cast<std::streamoff>(extent->offset), std::ios::beg);
    file.read(reinterpret_cast<char*>(payload.data()),
              static_cast<std::streamsize>(payload.size()));
    if (file.gcount() != static_cast<std::streamsize>(payload.size())) {
        throw std::runtime_error("could not read the course resource");
    }
    return payload;
}

void write_ppm_rgb565(const std::filesystem::path& path,
                      const render::AsphaltDuellCourseTileMapImage& image) {
    if (!path.parent_path().empty())
        std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not create " + path.string());
    file << "P6\n" << image.width << ' ' << image.height << "\n255\n";
    for (const auto pixel : image.pixels) {
        const auto red = static_cast<unsigned char>(
            ((pixel >> 11U) & 0x1fU) * 255U / 31U);
        const auto green = static_cast<unsigned char>(
            ((pixel >> 5U) & 0x3fU) * 255U / 63U);
        const auto blue = static_cast<unsigned char>((pixel & 0x1fU) * 255U / 31U);
        const std::array<char, 3U> rgb{static_cast<char>(red),
                                      static_cast<char>(green),
                                      static_cast<char>(blue)};
        file.write(rgb.data(), static_cast<std::streamsize>(rgb.size()));
    }
    if (!file) throw std::runtime_error("could not finish " + path.string());
}

void write_raw_rgb565(const std::filesystem::path& path,
                      const render::AsphaltDuellCourseTileMapImage& image) {
    std::ofstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not create " + path.string());
    for (const auto pixel : image.pixels) {
        const std::array<char, 2U> bytes{
            static_cast<char>(pixel & 0xffU),
            static_cast<char>((pixel >> 8U) & 0xffU)};
        file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }
    if (!file) throw std::runtime_error("could not finish " + path.string());
}

int compare_runtime_scene(const std::filesystem::path& dat_path,
                          const std::filesystem::path& capture_directory,
                          const std::filesystem::path& ppm_path) {
    constexpr std::size_t width = 640U;
    constexpr std::size_t height = 460U;
    constexpr std::size_t expected_exact_pixels = 294400U;
    constexpr std::size_t expected_size = width * height * sizeof(std::uint16_t);

    auto payload_bytes = read_dat_resource(dat_path, 0U);
    const auto parsed = formats::decode_asphalt_duell_course_payload(payload_bytes);
    const auto* course =
        std::get_if<formats::AsphaltDuellCoursePayloadView>(&parsed);
    if (course == nullptr) return fail("canonical course 0 should decode");
    const auto target_bytes =
        read_file(capture_directory / "mcr07-course-render-target.rgb565");
    if (target_bytes.size() != expected_size) {
        return fail("runtime course target should be a 640x460 RGB565 buffer");
    }
    const auto fields = rgb565_fields();
    const auto result = render::render_asphalt_duell_course_tile_map_rgb565(
        *course, fields, {width, height, 5143, 1925, 0U});
    const auto* image = std::get_if<render::AsphaltDuellCourseTileMapImage>(
        &result);
    if (image == nullptr) {
        const auto& error = std::get<render::AsphaltDuellCourseTileMapError>(
            result);
        std::cerr << "course map renderer failed code="
                  << static_cast<int>(error.code) << " row=" << error.row
                  << " column=" << error.column
                  << " resource_offset=" << error.resource_offset
                  << " detail=" << error.detail_code << '\n';
        return 1;
    }

    std::size_t exact_pixels{};
    std::size_t first_difference = image->pixels.size();
    std::map<std::pair<std::uint16_t, std::uint16_t>, std::size_t>
        differing_color_pairs;
    struct TileDifference {
        std::size_t count{};
        std::size_t min_x{width};
        std::size_t min_y{height};
        std::size_t max_x{};
        std::size_t max_y{};
        std::size_t resource_offset{};
        std::uint8_t prefix_word_count{};
    };
    std::map<std::pair<std::int32_t, std::int32_t>, TileDifference>
        differing_tiles;
    for (std::size_t i = 0U; i < image->pixels.size(); ++i) {
        const auto original = read_u16_le(target_bytes, i * 2U);
        if (image->pixels[i] == original) {
            ++exact_pixels;
        } else {
            if (first_difference == image->pixels.size()) first_difference = i;
            ++differing_color_pairs[{image->pixels[i], original}];
            const auto x = i % width;
            const auto y = i / width;
            const auto column = static_cast<std::int32_t>((x + 5143U) / 16U);
            const auto row = static_cast<std::int32_t>((y + 1925U) / 16U);
            auto& tile = differing_tiles[{row, column}];
            if (tile.count == 0U) {
                const auto pattern = course->tile_pattern(
                    static_cast<std::size_t>(row), column);
                if (pattern) {
                    tile.resource_offset = pattern->resource_offset;
                    if (!pattern->encoded.empty()) {
                        tile.prefix_word_count = std::to_integer<std::uint8_t>(
                            pattern->encoded.front());
                    }
                }
            }
            ++tile.count;
            tile.min_x = std::min(tile.min_x, x % 16U);
            tile.min_y = std::min(tile.min_y, y % 16U);
            tile.max_x = std::max(tile.max_x, x % 16U);
            tile.max_y = std::max(tile.max_y, y % 16U);
        }
    }
    if (!ppm_path.empty()) {
        write_ppm_rgb565(ppm_path, *image);
        auto raw_path = ppm_path;
        raw_path.replace_extension(".rgb565");
        write_raw_rgb565(raw_path, *image);
    }
    std::cout << "runtime_scene_pixels_exact=" << exact_pixels << '/'
              << image->pixels.size() << " expected="
              << expected_exact_pixels;
    if (first_difference != image->pixels.size()) {
        std::cout << " first_difference_xy="
                  << first_difference % width << ',' << first_difference / width
                  << " native=0x" << std::hex << image->pixels[first_difference]
                  << " original=0x"
                  << read_u16_le(target_bytes, first_difference * 2U)
                  << std::dec;
        std::cout << "\nmost_common_native_original_pairs:";
        std::vector<std::pair<std::pair<std::uint16_t, std::uint16_t>,
                              std::size_t>>
            pairs(differing_color_pairs.begin(), differing_color_pairs.end());
        std::sort(pairs.begin(), pairs.end(), [](const auto& left,
                                                 const auto& right) {
            return left.second > right.second;
        });
        for (std::size_t i = 0U; i < std::min<std::size_t>(12U, pairs.size());
             ++i) {
            std::cout << ' ' << std::hex << pairs[i].first.first << ":"
                      << pairs[i].first.second << std::dec << "="
                      << pairs[i].second;
        }
        std::vector<std::pair<std::pair<std::int32_t, std::int32_t>,
                              TileDifference>>
            tiles(differing_tiles.begin(), differing_tiles.end());
        std::sort(tiles.begin(), tiles.end(), [](const auto& left,
                                                 const auto& right) {
            return left.second.count > right.second.count;
        });
        std::cout << "\ndiffering_course_tiles=" << tiles.size();
        for (std::size_t i = 0U; i < std::min<std::size_t>(32U, tiles.size());
             ++i) {
            const auto& [position, difference] = tiles[i];
            std::cout << " [row=" << position.first << ",column="
                      << position.second << ",n=" << difference.count
                      << ",offset=0x" << std::hex
                      << difference.resource_offset << std::dec
                      << ",prefix=" << static_cast<unsigned>(
                             difference.prefix_word_count)
                      << ",local=" << difference.min_x << ':'
                      << difference.min_y << "-" << difference.max_x << ':'
                      << difference.max_y << ']';
        }
    }
    if (!ppm_path.empty()) {
        auto raw_path = ppm_path;
        raw_path.replace_extension(".rgb565");
        std::cout << " ppm=" << ppm_path.string()
                  << " raw=" << raw_path.string();
    }
    std::cout << '\n';
    return exact_pixels == expected_exact_pixels ? 0 : 1;
}

template <typename Integer>
[[nodiscard]] bool parse_integer(std::string_view text, Integer& value) {
    if (text.empty()) return false;
    Integer parsed{};
    const auto result = std::from_chars(text.data(), text.data() + text.size(),
                                        parsed);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size())
        return false;
    value = parsed;
    return true;
}

int compare_runtime_target(const std::filesystem::path& dat_path,
                           std::size_t resource_id,
                           const std::filesystem::path& target_path,
                           std::int32_t camera_x,
                           std::int32_t camera_y,
                           const std::filesystem::path& ppm_path) {
    constexpr std::size_t width = 640U;
    constexpr std::size_t height = 460U;
    constexpr std::size_t row_bytes = width * sizeof(std::uint16_t);
    constexpr std::size_t compare_bytes = height * row_bytes;

    auto payload_bytes = read_dat_resource(dat_path, resource_id);
    const auto parsed = formats::decode_asphalt_duell_course_payload(payload_bytes);
    const auto* course =
        std::get_if<formats::AsphaltDuellCoursePayloadView>(&parsed);
    if (course == nullptr) return fail("selected course resource should decode");

    const auto target_bytes = read_file(target_path);
    if (target_bytes.size() < compare_bytes ||
        target_bytes.size() % row_bytes != 0U) {
        return fail("target should contain at least 460 rows at 640 RGB565 words per row");
    }
    const auto fields = rgb565_fields();
    const auto result = render::render_asphalt_duell_course_tile_map_rgb565(
        *course, fields, {width, height, camera_x, camera_y, 0U});
    const auto* image = std::get_if<render::AsphaltDuellCourseTileMapImage>(
        &result);
    if (image == nullptr) {
        const auto& error = std::get<render::AsphaltDuellCourseTileMapError>(
            result);
        std::cerr << "course map renderer failed code="
                  << static_cast<int>(error.code) << " row=" << error.row
                  << " column=" << error.column
                  << " resource_offset=" << error.resource_offset
                  << " detail=" << error.detail_code << '\n';
        return 1;
    }

    std::size_t exact_pixels{};
    std::size_t first_difference = image->pixels.size();
    std::uint16_t native_first{};
    std::uint16_t target_first{};
    for (std::size_t index = 0U; index < image->pixels.size(); ++index) {
        const auto original = read_u16_le(target_bytes, index * 2U);
        if (image->pixels[index] == original) {
            ++exact_pixels;
        } else if (first_difference == image->pixels.size()) {
            first_difference = index;
            native_first = image->pixels[index];
            target_first = original;
        }
    }

    if (!ppm_path.empty()) {
        write_ppm_rgb565(ppm_path, *image);
        auto raw_path = ppm_path;
        raw_path.replace_extension(".rgb565");
        write_raw_rgb565(raw_path, *image);
    }
    std::cout << "runtime_scene_pixels_exact=" << exact_pixels << '/'
              << image->pixels.size() << " resource=" << resource_id
              << " camera=" << camera_x << ',' << camera_y
              << " target_rows=" << target_bytes.size() / row_bytes;
    if (first_difference != image->pixels.size()) {
        std::cout << " first_difference_xy=" << first_difference % width << ','
                  << first_difference / width << " native=0x" << std::hex
                  << native_first << " original=0x" << target_first << std::dec;
    }
    if (!ppm_path.empty()) std::cout << " native_ppm=" << ppm_path.string();
    std::cout << '\n';
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    {
        // The tile pattern table reproduces x87 extended arithmetic and
        // refuses other hosts (for example ARM64 binary128 long double).
        render::AsphaltDuellTilePaletteInputs inputs;
        inputs.palette_indices = render::make_asphalt_duell_tile_palette_indices();
        inputs.palette_parameter = 64;
        const auto lookup = render::make_asphalt_duell_tile_pattern_lookup_table(inputs);
        const auto* error = std::get_if<render::AsphaltDuellTilePatternLookupError>(&lookup);
        if (error && error->code ==
                         render::AsphaltDuellTilePatternLookupErrorCode::unsupported_x87_host) {
            std::cout << "SKIP: the tile renderer requires x87 extended precision\n";
            return 77;
        }
    }
    if (test_single_tile_composition() != 0) return 1;
    if (test_incremental_course_scroll_matches_full_render() != 0) return 1;
    if (test_source_derived_tile_map_overview() != 0) return 1;
    if (test_large_course_overview_downsamples_source_tiles() != 0) return 1;
    if (test_empty_references_and_unpopulated_map_cells() != 0) return 1;
    if (test_empty_and_malformed_cells() != 0) return 1;

    if (argc == 1) {
        std::cout << "PASS: tile-map full, clipped, empty and malformed cases\n";
        return 0;
    }
    if ((argc == 4 || argc == 5) &&
        std::string_view(argv[1]) == "--runtime-compare") {
        try {
            const auto ppm_path = argc == 5
                                      ? std::filesystem::path(argv[4])
                                      : std::filesystem::path{};
            return compare_runtime_scene(argv[2], argv[3], ppm_path);
        } catch (const std::exception& error) {
            std::cerr << "FAIL: " << error.what() << '\n';
            return 1;
        }
    }
    if ((argc == 7 || argc == 8) &&
        std::string_view(argv[1]) == "--compare-target") {
        try {
            std::size_t resource_id{};
            std::int32_t camera_x{};
            std::int32_t camera_y{};
            if (!parse_integer(argv[3], resource_id) ||
                !parse_integer(argv[5], camera_x) ||
                !parse_integer(argv[6], camera_y)) {
                throw std::runtime_error(
                    "--compare-target expects a numeric resource ID and signed camera coordinates");
            }
            const auto ppm_path = argc == 8
                                      ? std::filesystem::path(argv[7])
                                      : std::filesystem::path{};
            return compare_runtime_target(argv[2], resource_id, argv[4],
                                          camera_x, camera_y, ppm_path);
        } catch (const std::exception& error) {
            std::cerr << "FAIL: " << error.what() << '\n';
            return 1;
        }
    }
    std::cerr << "usage: mcr_course_tile_map_renderer_tests"
                 " [--runtime-compare DAT_PATH CAPTURE_DIR [OUTPUT.ppm]]"
                 " [--compare-target DAT_PATH RESOURCE TARGET.rgb565"
                 " CAMERA_X CAMERA_Y [OUTPUT.ppm]]\n";
    return 2;
}
