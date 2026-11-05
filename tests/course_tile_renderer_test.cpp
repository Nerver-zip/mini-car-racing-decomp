#include "mcr/render/asphalt_duell_tile_renderer.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace {

using mcr::formats::AsphaltDuellTilePattern;
using mcr::formats::AsphaltDuellTilePatternGroup;
using mcr::formats::decode_asphalt_duell_tile_pattern;
using mcr::render::AsphaltDuellRgb565Tile;
using mcr::render::AsphaltDuellPixelFormatFields;
using mcr::render::AsphaltDuellTilePaletteInputs;
using mcr::render::AsphaltDuellTilePatternLookupError;
using mcr::render::AsphaltDuellTilePatternLookupErrorCode;
using mcr::render::AsphaltDuellTileColorError;
using mcr::render::AsphaltDuellTileColorErrorCode;
using mcr::render::AsphaltDuellTileRasterError;
using mcr::render::AsphaltDuellTileRasterErrorCode;
using mcr::render::AsphaltDuellTileWorkingColors;
using mcr::render::asphalt_duell_tile_lookup_table_size;
using mcr::render::asphalt_duell_tile_pixel_lookup_table_size;
using mcr::render::make_asphalt_duell_tile_working_colors;
using mcr::render::make_asphalt_duell_tile_pattern_lookup_table;
using mcr::render::make_asphalt_duell_tile_pixel_format_lookup_table;
using mcr::render::rasterize_asphalt_duell_tile_rgb565;

int fail(const char* message) {
    std::cerr << "FAIL: " << message << '\n';
    return 1;
}

[[nodiscard]] std::optional<std::vector<std::byte>> read_bytes(
    const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return std::nullopt;
    std::vector<char> raw((std::istreambuf_iterator<char>(input)),
                          std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        bytes[i] = static_cast<std::byte>(
            static_cast<unsigned char>(raw[i]));
    }
    return bytes;
}

[[nodiscard]] std::optional<std::uint64_t> parse_field(
    std::string_view line, std::string_view name) {
    const auto key = std::string(name) + "=";
    const auto start = line.find(key);
    if (start == std::string_view::npos) return std::nullopt;
    const auto value_start = start + key.size();
    const auto value_end = line.find(' ', value_start);
    const auto token = line.substr(
        value_start, value_end == std::string_view::npos
                         ? line.size() - value_start
                         : value_end - value_start);
    try {
        return std::stoull(std::string(token), nullptr, 0);
    } catch (...) {
        return std::nullopt;
    }
}

void write_u32_le(std::vector<std::byte>& bytes, std::size_t offset,
                  std::uint32_t value) {
    for (std::size_t i = 0; i < 4U; ++i) {
        bytes[offset + i] = static_cast<std::byte>((value >> (8U * i)) & 0xffU);
    }
}

void write_u16_le(std::vector<std::byte>& bytes, std::size_t offset,
                  std::uint16_t value) {
    bytes[offset] = static_cast<std::byte>(value & 0xffU);
    bytes[offset + 1U] = static_cast<std::byte>((value >> 8U) & 0xffU);
}

std::uint32_t read_u32_le(std::span<const std::byte> bytes,
                          std::size_t offset) {
    return std::to_integer<std::uint32_t>(bytes[offset]) |
           (std::to_integer<std::uint32_t>(bytes[offset + 1U]) << 8U) |
           (std::to_integer<std::uint32_t>(bytes[offset + 2U]) << 16U) |
           (std::to_integer<std::uint32_t>(bytes[offset + 3U]) << 24U);
}

std::uint16_t read_u16_le(std::span<const std::byte> bytes,
                          std::size_t offset) {
    return static_cast<std::uint16_t>(
        std::to_integer<std::uint16_t>(bytes[offset]) |
        (std::to_integer<std::uint16_t>(bytes[offset + 1U]) << 8U));
}

void write_row(std::vector<std::byte>& table, std::size_t offset,
               std::uint32_t first_value) {
    for (std::size_t i = 0; i < 8U; ++i) {
        write_u32_le(table, offset + i * 4U,
                     first_value + static_cast<std::uint32_t>(i));
    }
}

int test_pixel_format_lookup_generation() {
    const AsphaltDuellPixelFormatFields fields{
        {11U, 5U, 0U},
        {5U, 6U, 5U},
    };
    const auto lookup = make_asphalt_duell_tile_pixel_format_lookup_table(fields);
    if (lookup.size() != asphalt_duell_tile_pixel_lookup_table_size) {
        return fail("pixel-format lookup should contain 1 MiB");
    }
    if (read_u16_le(lookup, 0U) != 0x0400U) {
        return fail("first pixel-format lookup entry should pack the initial channel values");
    }
    if (read_u16_le(lookup, lookup.size() - 2U) == 0U) {
        return fail("pixel-format lookup should populate the final table entry");
    }
    return 0;
}

int test_pattern_lookup_generation() {
    AsphaltDuellTilePaletteInputs inputs;
    inputs.palette_indices = {0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U,
                              8U, 9U, 10U, 11U, 12U, 13U, 14U, 15U};
    inputs.palette_parameter = 64;
    const auto result = make_asphalt_duell_tile_pattern_lookup_table(inputs);
    const auto* lookup =
        std::get_if<std::vector<std::byte>>(&result);
    if (lookup == nullptr) {
        const auto* error =
            std::get_if<AsphaltDuellTilePatternLookupError>(&result);
        if (error != nullptr &&
            error->code ==
                AsphaltDuellTilePatternLookupErrorCode::unsupported_x87_host) {
            std::cerr << "SKIP: x87 palette generation requires GNU x86 extended precision\n";
            return 0;
        }
        return fail("palette lookup should build for the identity remap");
    }
    if (lookup->size() != asphalt_duell_tile_lookup_table_size) {
        return fail("palette lookup should contain 128 KiB");
    }
    if (read_u16_le(*lookup, 0U) == 0U ||
        read_u16_le(*lookup, lookup->size() - 2U) == 0U) {
        return fail("palette lookup should populate both ends of its table");
    }

    inputs.palette_indices[15U] = inputs.palette_indices[14U];
    const auto invalid = make_asphalt_duell_tile_pattern_lookup_table(inputs);
    const auto* error =
        std::get_if<AsphaltDuellTilePatternLookupError>(&invalid);
    if (error == nullptr ||
        error->code != AsphaltDuellTilePatternLookupErrorCode::
                           palette_indices_not_a_permutation) {
        return fail("palette remap indices should be a complete permutation");
    }
    return 0;
}

AsphaltDuellTilePattern make_color_pattern() {
    AsphaltDuellTilePattern pattern;
    pattern.prefix_word_count = 3U;
    pattern.prefix_words = {3U, 0x4004U, 0x8005U};
    pattern.groups.resize(24U);
    pattern.groups[0] = AsphaltDuellTilePatternGroup{
        -35, 3U, {-1, -2, 1}};
    pattern.groups[1] = AsphaltDuellTilePatternGroup{64, 0U, {}};
    pattern.groups[2] = AsphaltDuellTilePatternGroup{0, 1U, {0}};
    return pattern;
}

int test_working_colors() {
    auto table = std::vector<std::byte>(asphalt_duell_tile_lookup_table_size);
    write_row(table, 0x1000U - 35U * 0x20U, 0x100U);
    write_row(table, 0x3000U - 0x20U, 0x10U);
    write_row(table, 0x3000U + 0x2000U - 2U * 0x20U, 0x20U);
    write_row(table, 0x3000U + 2U * 0x2000U + 0x20U, 0x30U);
    write_row(table, 0x3000U, 0xffffffffU);
    write_row(table, 0x1000U + 64U * 0x20U, 0x200U);

    const auto pattern = make_color_pattern();
    const auto result = make_asphalt_duell_tile_working_colors(pattern, table);
    const auto* colors = std::get_if<AsphaltDuellTileWorkingColors>(&result);
    if (colors == nullptr) return fail("working-color table should build");

    constexpr std::uint32_t baseline = 0x40804080U;
    for (std::size_t i = 0; i < 8U; ++i) {
        const auto expected = baseline + 0x160U +
                             static_cast<std::uint32_t>(4U * i);
        const auto remapped_expected =
            i == 1U ? expected & 0x0000ffffU
                    : i == 2U ? (expected & 0xffff0000U) | 0x0000ffffU
                              : expected;
        if (i != 3U && i != 4U && (*colors)[i] != remapped_expected) {
            return fail("seed and signed residual rows should add with x86 wrap semantics");
        }
        if ((*colors)[8U + i] != baseline + 0x200U +
                                     static_cast<std::uint32_t>(i)) {
            return fail("a zero-run group should contain only its seed row and baseline");
        }
        if ((*colors)[16U + i] != baseline) {
            return fail("a zero residual should leave the working color unchanged");
        }
    }
    if (((*colors)[1] & 0xffff0000U) != 0U ||
        ((*colors)[2] & 0x0000ffffU) != 0xffffU ||
        (*colors)[5] != baseline + 0x160U + 20U) {
        return fail("prefix remap words should apply signed flag and fill value");
    }

    const auto small_table = std::span<const std::byte>(table).first(
        table.size() - 1U);
    const auto small_result =
        make_asphalt_duell_tile_working_colors(pattern, small_table);
    const auto* small_error = std::get_if<AsphaltDuellTileColorError>(&small_result);
    if (small_error == nullptr ||
        small_error->code !=
            AsphaltDuellTileColorErrorCode::lookup_table_too_small) {
        return fail("short pattern lookup should be rejected");
    }

    auto bad_count = pattern;
    bad_count.prefix_word_count = 4U;
    const auto bad_count_result =
        make_asphalt_duell_tile_working_colors(bad_count, table);
    const auto* bad_count_error =
        std::get_if<AsphaltDuellTileColorError>(&bad_count_result);
    if (bad_count_error == nullptr ||
        bad_count_error->code !=
            AsphaltDuellTileColorErrorCode::prefix_count_mismatch) {
        return fail("prefix count and prefix words should agree");
    }

    auto bad_run = pattern;
    bad_run.groups[3].run_count = 1U;
    const auto bad_run_result =
        make_asphalt_duell_tile_working_colors(bad_run, table);
    const auto* bad_run_error =
        std::get_if<AsphaltDuellTileColorError>(&bad_run_result);
    if (bad_run_error == nullptr ||
        bad_run_error->code != AsphaltDuellTileColorErrorCode::run_count_mismatch ||
        bad_run_error->group_index != 3U) {
        return fail("group run metadata should be validated");
    }

    auto bad_seed = pattern;
    bad_seed.groups[0].seed_value = -512;
    const auto bad_seed_result =
        make_asphalt_duell_tile_working_colors(bad_seed, table);
    const auto* bad_seed_error =
        std::get_if<AsphaltDuellTileColorError>(&bad_seed_result);
    if (bad_seed_error == nullptr ||
        bad_seed_error->code !=
            AsphaltDuellTileColorErrorCode::lookup_offset_out_of_range) {
        return fail("negative seed offsets must stay inside the supplied lookup");
    }

    auto bad_remap = pattern;
    bad_remap.prefix_word_count = 1U;
    bad_remap.prefix_words = {0x7fffU};
    const auto bad_remap_result =
        make_asphalt_duell_tile_working_colors(bad_remap, table);
    const auto* bad_remap_error =
        std::get_if<AsphaltDuellTileColorError>(&bad_remap_result);
    if (bad_remap_error == nullptr ||
        bad_remap_error->code !=
            AsphaltDuellTileColorErrorCode::prefix_target_out_of_range) {
        return fail("prefix remaps outside the 768-byte output must be rejected");
    }
    return 0;
}

int test_rgb565_raster() {
    AsphaltDuellTileWorkingColors working_colors{};
    for (std::size_t i = 0; i < working_colors.size(); ++i) {
        const std::array<std::uint32_t, 4U> channels{
            static_cast<std::uint32_t>((i * 7U) % 128U),
            static_cast<std::uint32_t>((i * 7U + 19U) % 128U),
            static_cast<std::uint32_t>((i * 7U + 38U) % 128U),
            static_cast<std::uint32_t>((i * 7U + 57U) % 128U),
        };
        working_colors[i] = channels[0] | (channels[1] << 8U) |
                            (channels[2] << 16U) | (channels[3] << 24U);
    }

    auto pixel_lookup =
        std::vector<std::byte>(asphalt_duell_tile_pixel_lookup_table_size);
    for (std::size_t i = 0; i < pixel_lookup.size() / 2U; ++i) {
        write_u16_le(pixel_lookup, i * 2U,
                     static_cast<std::uint16_t>((i ^ 0x5a5aU) & 0xffffU));
    }

    const auto result =
        rasterize_asphalt_duell_tile_rgb565(working_colors, pixel_lookup);
    const auto* tile = std::get_if<AsphaltDuellRgb565Tile>(&result);
    if (tile == nullptr) return fail("synthetic pixel table should rasterize");

    constexpr std::array<std::size_t, 15U> sample_indexes{
        0U, 1U, 7U, 8U, 15U, 16U, 31U, 32U,
        63U, 64U, 127U, 128U, 143U, 144U, 255U,
    };
    constexpr std::array<std::uint16_t, 15U> expected{
        0x66c9U, 0x66e3U, 0x5222U, 0xf0d9U, 0xcc32U,
        0x66fbU, 0xcc2cU, 0x5a75U, 0x23c8U, 0xb9a9U,
        0x7aa8U, 0x6289U, 0xc872U, 0x62bbU, 0x66e8U,
    };
    for (std::size_t i = 0; i < sample_indexes.size(); ++i) {
        if ((*tile)[sample_indexes[i]] != expected[i]) {
            return fail("RGB565 tile sample differs from the independent raster reference");
        }
    }
    std::uint32_t checksum = 0U;
    for (const auto pixel : *tile) checksum += pixel;
    if (checksum != 0x803f80U) {
        return fail("RGB565 tile traversal should cover all 256 output pixels");
    }

    const auto short_lookup = std::span<const std::byte>(pixel_lookup).first(
        pixel_lookup.size() - 1U);
    const auto short_result =
        rasterize_asphalt_duell_tile_rgb565(working_colors, short_lookup);
    const auto* short_error =
        std::get_if<AsphaltDuellTileRasterError>(&short_result);
    if (short_error == nullptr ||
        short_error->code !=
            AsphaltDuellTileRasterErrorCode::pixel_lookup_table_too_small) {
        return fail("short RGB565 lookup should be rejected");
    }

    const AsphaltDuellTileWorkingColors invalid_channels = [] {
        AsphaltDuellTileWorkingColors values{};
        values.fill(0xffffffffU);
        return values;
    }();
    const auto invalid_result =
        rasterize_asphalt_duell_tile_rgb565(invalid_channels, pixel_lookup);
    const auto* invalid_error =
        std::get_if<AsphaltDuellTileRasterError>(&invalid_result);
    if (invalid_error == nullptr ||
        invalid_error->code !=
            AsphaltDuellTileRasterErrorCode::pixel_lookup_index_out_of_range) {
        return fail("out-of-range channel pairs should not read beyond the RGB565 lookup");
    }
    return 0;
}

int test_runtime_capture(const std::filesystem::path& directory) {
    if (!std::filesystem::is_directory(directory)) {
        std::cerr << "SKIP: runtime evidence directory is missing: "
                  << directory << '\n';
        return 77;
    }

    const std::array<std::string_view, 8U> filenames{
        "mcr07-first-tile-pattern.bin",
        "mcr07-first-tile-decoded-samples.bin",
        "mcr07-tile-render-lookup.bin",
        "mcr07-tile-pixel-format-lookup.bin",
        "mcr07-first-tile-working-colors.bin",
        "mcr07-course-render-target.rgb565",
        "mcr07-tile-format-fields.bin",
        "mcr07-tile-palette-inputs.bin",
    };
    std::array<std::vector<std::byte>, filenames.size()> files;
    for (std::size_t i = 0; i < filenames.size(); ++i) {
        const auto loaded = read_bytes(directory / filenames[i]);
        if (!loaded) {
            std::cerr << "SKIP: runtime evidence is missing " << filenames[i]
                      << " under " << directory << '\n';
            return 77;
        }
        files[i] = *loaded;
    }

    std::ifstream log(directory / "map-call-entry.log");
    if (!log) {
        std::cerr << "SKIP: runtime map-call log is missing under "
                  << directory << '\n';
        return 77;
    }
    std::uint64_t surface_pointer{};
    std::uint64_t tile_pointer{};
    std::size_t pitch_words{};
    std::size_t surface_height{};
    std::optional<std::int32_t> palette_parameter;
    std::string line;
    while (std::getline(log, line)) {
        if (line.starts_with("MCR07_TILE_PATTERN_ENTRY function=0x406f10 ")) {
            if (const auto value = parse_field(line, "target")) {
                tile_pointer = *value;
            }
        } else if (line.starts_with("MCR07_COURSE_RENDER_TARGET pointer=")) {
            const auto pointer = parse_field(line, "pointer");
            const auto pitch = parse_field(line, "pitch_words");
            const auto height = parse_field(line, "height");
            if (pointer && pitch && height) {
                surface_pointer = *pointer;
                pitch_words = static_cast<std::size_t>(*pitch);
                surface_height = static_cast<std::size_t>(*height);
            }
        } else if (line.starts_with("MCR07_RENDER_TABLES ")) {
            if (const auto value = parse_field(line, "course_palette_parameter")) {
                if (*value <= static_cast<std::uint64_t>(
                                  std::numeric_limits<std::int32_t>::max())) {
                    palette_parameter = static_cast<std::int32_t>(*value);
                }
            }
        }
    }
    if (surface_pointer == 0U || tile_pointer == 0U || pitch_words == 0U ||
        surface_height == 0U || tile_pointer < surface_pointer ||
        ((tile_pointer - surface_pointer) & 1U) != 0U || !palette_parameter) {
        return fail("runtime log does not contain a valid full-tile target");
    }

    const auto target_word_offset =
        static_cast<std::size_t>((tile_pointer - surface_pointer) / 2U);
    const auto origin_x = target_word_offset % pitch_words;
    const auto origin_y = target_word_offset / pitch_words;
    if (origin_x + mcr::render::asphalt_duell_tile_pixel_dimension > pitch_words ||
        origin_y + mcr::render::asphalt_duell_tile_pixel_dimension >
            surface_height ||
        files[5].size() != pitch_words * surface_height * 2U) {
        return fail("runtime target dimensions do not contain the captured tile");
    }

    const auto decoded = decode_asphalt_duell_tile_pattern(files[0]);
    const auto* pattern =
        std::get_if<mcr::formats::AsphaltDuellTilePattern>(&decoded);
    if (pattern == nullptr) {
        return fail("captured tile pattern did not decode");
    }

    if (files[6].size() != 6U * sizeof(std::uint32_t)) {
        return fail("captured pixel-format fields must contain six dwords");
    }
    AsphaltDuellPixelFormatFields fields;
    for (std::size_t i = 0; i < 3U; ++i) {
        fields.channel_left_shifts[i] = read_u32_le(files[6], i * 4U);
        fields.channel_right_shifts[i] = read_u32_le(files[6], (i + 3U) * 4U);
    }
    const auto generated_pixel_lookup =
        make_asphalt_duell_tile_pixel_format_lookup_table(fields);
    if (generated_pixel_lookup.size() != files[3].size()) {
        return fail("generated pixel-format lookup has the wrong size");
    }
    const auto lookup_mismatch = std::mismatch(
        generated_pixel_lookup.begin(), generated_pixel_lookup.end(),
        files[3].begin());
    if (lookup_mismatch.first != generated_pixel_lookup.end()) {
        const auto byte_offset = static_cast<std::size_t>(
            lookup_mismatch.first - generated_pixel_lookup.begin());
        std::cerr << "FAIL: generated pixel-format lookup differs from runtime at byte "
                  << byte_offset << " generated=0x" << std::hex
                  << std::to_integer<unsigned int>(*lookup_mismatch.first)
                  << " runtime=0x"
                  << std::to_integer<unsigned int>(files[3][byte_offset])
                  << std::dec << '\n';
        return 1;
    }

    if (files[7].size() != 16U * sizeof(std::uint32_t)) {
        return fail("captured palette inputs must contain sixteen dwords");
    }
    AsphaltDuellTilePaletteInputs palette_inputs;
    for (std::size_t i = 0; i < palette_inputs.palette_indices.size(); ++i) {
        palette_inputs.palette_indices[i] = read_u32_le(files[7], i * 4U);
    }
    palette_inputs.palette_parameter = *palette_parameter;
    const auto pattern_lookup_result =
        make_asphalt_duell_tile_pattern_lookup_table(palette_inputs);
    const auto* generated_pattern_lookup =
        std::get_if<std::vector<std::byte>>(&pattern_lookup_result);
    if (generated_pattern_lookup == nullptr ||
        generated_pattern_lookup->size() != files[2].size()) {
        return fail("runtime palette inputs should generate the 128 KiB lookup");
    }
    const auto pattern_lookup_mismatch = std::mismatch(
        generated_pattern_lookup->begin(), generated_pattern_lookup->end(),
        files[2].begin());
    if (pattern_lookup_mismatch.first != generated_pattern_lookup->end()) {
        const auto byte_offset = static_cast<std::size_t>(
            pattern_lookup_mismatch.first - generated_pattern_lookup->begin());
        std::size_t mismatch_count{};
        for (std::size_t i = 0; i < generated_pattern_lookup->size(); ++i) {
            if ((*generated_pattern_lookup)[i] != files[2][i]) ++mismatch_count;
        }
        std::cerr << "FAIL: generated palette lookup differs from runtime at byte "
                  << byte_offset << " mismatches=" << mismatch_count
                  << " generated=0x" << std::hex
                  << std::to_integer<unsigned int>(
                         *pattern_lookup_mismatch.first)
                  << " runtime=0x"
                  << std::to_integer<unsigned int>(files[2][byte_offset])
                  << std::dec << '\n';
        const auto first_word = byte_offset / 2U;
        for (std::size_t i = first_word > 4U ? first_word - 4U : 0U;
             i < first_word + 5U && i * 2U + 1U < generated_pattern_lookup->size();
             ++i) {
            std::cerr << "  word[" << i << "]=0x" << std::hex
                      << read_u16_le(*generated_pattern_lookup, i * 2U)
                      << "/0x" << read_u16_le(files[2], i * 2U) << std::dec
                      << '\n';
        }
        return 1;
    }
    std::vector<std::int16_t> decoded_words;
    for (const auto& group : pattern->groups) {
        decoded_words.push_back(group.seed_value);
        decoded_words.push_back(group.run_count);
        decoded_words.insert(decoded_words.end(), group.residual_values.begin(),
                             group.residual_values.end());
    }
    if (files[1].size() != 512U ||
        files[1].size() > decoded_words.size() * 2U) {
        return fail("decoded capture must contain the complete 512-byte prefix");
    }
    for (std::size_t i = 0; i < files[1].size() / 2U; ++i) {
        const auto expected_word = static_cast<std::uint16_t>(decoded_words[i]);
        const auto expected_low = static_cast<std::byte>(expected_word & 0xffU);
        const auto expected_high =
            static_cast<std::byte>((expected_word >> 8U) & 0xffU);
        if (files[1][i * 2U] != expected_low ||
            files[1][i * 2U + 1U] != expected_high) {
            return fail("portable decoded prefix differs from the runtime buffer");
        }
    }
    const auto working_result =
        make_asphalt_duell_tile_working_colors(*pattern,
                                               *generated_pattern_lookup);
    const auto* working =
        std::get_if<AsphaltDuellTileWorkingColors>(&working_result);
    if (working == nullptr) {
        return fail("captured pattern lookup did not build working colors");
    }
    if (files[4].size() != working->size() * sizeof(std::uint32_t)) {
        return fail("captured working-color buffer has the wrong size");
    }
    for (std::size_t i = 0; i < working->size(); ++i) {
        const auto expected = read_u32_le(files[4], i * 4U);
        if ((*working)[i] != expected) {
            std::cerr << "FAIL: portable working colors differ from the runtime "
                      << "buffer at word " << i << " expected=0x" << std::hex
                      << expected << " actual=0x" << (*working)[i]
                      << std::dec << '\n';
            return 1;
        }
    }

    const auto raster_result =
        rasterize_asphalt_duell_tile_rgb565(*working, generated_pixel_lookup);
    const auto* tile = std::get_if<AsphaltDuellRgb565Tile>(&raster_result);
    if (tile == nullptr) {
        return fail("captured pixel lookup did not rasterize the full tile");
    }
    std::size_t mismatches{};
    std::size_t first_x{};
    std::size_t first_y{};
    for (std::size_t y = 0;
         y < mcr::render::asphalt_duell_tile_pixel_dimension; ++y) {
        for (std::size_t x = 0;
             x < mcr::render::asphalt_duell_tile_pixel_dimension; ++x) {
            const auto surface_word =
                (origin_y + y) * pitch_words + origin_x + x;
            const auto byte_offset = surface_word * 2U;
            const auto expected = static_cast<std::uint16_t>(
                std::to_integer<std::uint16_t>(files[5][byte_offset]) |
                (std::to_integer<std::uint16_t>(files[5][byte_offset + 1U])
                 << 8U));
            const auto actual =
                (*tile)[y * mcr::render::asphalt_duell_tile_pixel_dimension + x];
            if (actual != expected) {
                if (mismatches == 0U) {
                    first_x = x;
                    first_y = y;
                }
                ++mismatches;
            }
        }
    }
    if (mismatches != 0U) {
        std::cerr << "FAIL: tile pixels differ from original at origin "
                  << origin_x << ',' << origin_y << "; mismatches="
                  << mismatches << " first=" << first_x << ',' << first_y
                  << '\n';
        return 1;
    }
    std::cout << "PASS: runtime lookup and tile matched pattern_lookup="
              << generated_pattern_lookup->size() << " bytes pixel_lookup="
              << generated_pixel_lookup.size() << " bytes decoded_prefix="
              << files[1].size()
              << " bytes working_colors=768 bytes "
              << "rgb565_pixels=256 origin=" << origin_x << ',' << origin_y
              << " pitch=" << pitch_words << '\n';
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 3 && std::string_view(argv[1]) == "--runtime-capture") {
        return test_runtime_capture(argv[2]);
    }
    if (argc != 1) {
        std::cerr << "usage: mcr_course_tile_renderer_tests [--runtime-capture DIR]\n";
        return 2;
    }
    if (test_pattern_lookup_generation() != 0) return 1;
    if (test_pixel_format_lookup_generation() != 0) return 1;
    if (test_working_colors() != 0) return 2;
    if (test_rgb565_raster() != 0) return 3;
    return 0;
}
