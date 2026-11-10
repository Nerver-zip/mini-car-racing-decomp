#include "mcr/render/asphalt_duell_tile_renderer.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <variant>
#include <vector>

#if (defined(__GNUC__) || defined(__clang__)) && \
    (defined(__i386__) || defined(__x86_64__)) && \
    defined(__LDBL_MANT_DIG__) && __LDBL_MANT_DIG__ == 64
#define MCR_HAS_X87_EXTENDED 1
#else
#define MCR_HAS_X87_EXTENDED 0
#endif

namespace mcr::render {
namespace {

#if MCR_HAS_X87_EXTENDED
class X87PrecisionScope {
public:
    X87PrecisionScope() noexcept {
        __asm__ volatile("fnstcw %0" : "=m"(previous_control_word_));
        const auto requested_control_word = static_cast<std::uint16_t>(
            (previous_control_word_ & static_cast<std::uint16_t>(~0x0f00U)) |
            0x0200U);
        __asm__ volatile("fldcw %0" : : "m"(requested_control_word));
    }

    ~X87PrecisionScope() {
        __asm__ volatile("fldcw %0" : : "m"(previous_control_word_));
    }

    X87PrecisionScope(const X87PrecisionScope&) = delete;
    X87PrecisionScope& operator=(const X87PrecisionScope&) = delete;

private:
    std::uint16_t previous_control_word_{};
};

[[nodiscard]] long double x87_pi() noexcept {
    long double result{};
    __asm__ volatile("fld1\n\t"
                     "fld1\n\t"
                     "fpatan\n\t"
                     "fadd %%st(0), %%st(0)\n\t"
                     "fadd %%st(0), %%st(0)\n\t"
                     "fstpt %0"
                     : "=m"(result)
                     :
                     : "st", "memory");
    return result;
}

[[nodiscard]] long double x87_sqrt_two() noexcept {
    const long double two = 2.0L;
    long double result{};
    __asm__ volatile("fldt %1\n\t"
                     "fsqrt\n\t"
                     "fstpt %0"
                     : "=m"(result)
                     : "m"(two)
                     : "st", "memory");
    return result;
}

[[nodiscard]] long double x87_cos(long double angle) noexcept {
    long double result{};
    __asm__ volatile("fldt %1\n\t"
                     "fcos\n\t"
                     "fstpt %0"
                     : "=m"(result)
                     : "m"(angle)
                     : "st", "memory");
    return result;
}
#endif

[[nodiscard]] std::uint32_t read_u32_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    return std::to_integer<std::uint32_t>(bytes[offset]) |
           (std::to_integer<std::uint32_t>(bytes[offset + 1U]) << 8U) |
           (std::to_integer<std::uint32_t>(bytes[offset + 2U]) << 16U) |
           (std::to_integer<std::uint32_t>(bytes[offset + 3U]) << 24U);
}

[[nodiscard]] std::uint16_t read_u16_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    return static_cast<std::uint16_t>(
        std::to_integer<std::uint16_t>(bytes[offset]) |
        (std::to_integer<std::uint16_t>(bytes[offset + 1U]) << 8U));
}

[[nodiscard]] bool contains_color_row(std::span<const std::byte> bytes,
                                      std::int64_t offset) noexcept {
    return offset >= 0 &&
           static_cast<std::uint64_t>(offset) +
                   8U * sizeof(std::uint32_t) <=
               bytes.size();
}

[[nodiscard]] std::int32_t wrap_add(std::int32_t left,
                                    std::int32_t right) noexcept {
    return std::bit_cast<std::int32_t>(
        std::bit_cast<std::uint32_t>(left) +
        std::bit_cast<std::uint32_t>(right));
}

[[nodiscard]] std::int32_t wrap_subtract(std::int32_t left,
                                         std::int32_t right) noexcept {
    return std::bit_cast<std::int32_t>(
        std::bit_cast<std::uint32_t>(left) -
        std::bit_cast<std::uint32_t>(right));
}

[[nodiscard]] std::int32_t wrap_multiply(std::int32_t left,
                                         std::int32_t right) noexcept {
    return std::bit_cast<std::int32_t>(
        std::bit_cast<std::uint32_t>(left) *
        std::bit_cast<std::uint32_t>(right));
}

[[nodiscard]] std::optional<std::int32_t> truncate_x87_ftol(
    long double value) noexcept {
    if (!std::isfinite(value)) return std::nullopt;
    constexpr long double minimum = -9223372036854775808.0L;
    constexpr long double exclusive_maximum = 9223372036854775808.0L;
    if (value < minimum || value >= exclusive_maximum) {
        return std::nullopt;
    }
    // Floating-to-integer conversion truncates toward zero, matching the
    // original FISTP after FUN_00451f30 forces x87 RC=truncate.
    const auto wide = static_cast<std::int64_t>(value);
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(wide));
}

[[nodiscard]] std::uint32_t clamp_pixel_channel(std::int32_t value) noexcept {
    if (value < 0) return 0U;
    if (value >= 0x20000000) return 0x1fffffffU;
    return static_cast<std::uint32_t>(value);
}

[[nodiscard]] std::uint32_t x86_shift_count(std::uint32_t value) noexcept {
    return value & 0x1fU;
}

[[nodiscard]] std::uint32_t encode_pixel_channel(
    std::uint32_t value, std::uint32_t input_right_shift,
    std::uint32_t output_left_shift) noexcept {
    const auto right_shift = x86_shift_count(
        0x1dU - (input_right_shift & 0xffU));
    const auto left_shift =
        x86_shift_count(output_left_shift & 0xffU);
    return (value >> right_shift) << left_shift;
}

[[nodiscard]] std::int32_t add_terms(std::int32_t first,
                                     std::int32_t second,
                                     std::int32_t third,
                                     std::int32_t fourth,
                                     std::int32_t fifth,
                                     std::int32_t sixth) noexcept {
    auto result = wrap_add(first, second);
    result = wrap_add(result, third);
    result = wrap_add(result, fourth);
    result = wrap_add(result, fifth);
    return wrap_add(result, sixth);
}

[[nodiscard]] AsphaltDuellTileWorkingColorsResult color_error(
    AsphaltDuellTileColorErrorCode code, std::size_t group = 0U) noexcept {
    return AsphaltDuellTileColorError{code, group};
}

[[nodiscard]] AsphaltDuellRgb565TileResult raster_error(
    AsphaltDuellTileRasterErrorCode code, std::size_t sample = 0U) noexcept {
    return AsphaltDuellTileRasterError{code, sample};
}

} // namespace

std::array<std::uint32_t, 16U>
make_asphalt_duell_tile_palette_indices() noexcept {
    // The constructor's local 32-dword coordinate table, consumed as
    // (x, y) pairs by FUN_00406990. The helper stores each sequence index at
    // y + 4*x in its +0x334 palette-index array.
    constexpr std::array<std::array<std::uint32_t, 2U>, 16U> coordinates{{
        {0U, 0U}, {0U, 1U}, {1U, 0U}, {2U, 0U},
        {1U, 1U}, {0U, 2U}, {0U, 3U}, {1U, 2U},
        {2U, 1U}, {3U, 0U}, {1U, 3U}, {2U, 2U},
        {3U, 1U}, {2U, 3U}, {3U, 2U}, {3U, 3U},
    }};

    std::array<std::uint32_t, 16U> palette_indices{};
    for (std::size_t index = 0U; index < coordinates.size(); ++index) {
        const auto x = coordinates[index][0U];
        const auto y = coordinates[index][1U];
        const auto slot = y + x * 4U;
        palette_indices[slot] = static_cast<std::uint32_t>(index);
    }
    return palette_indices;
}

AsphaltDuellPixelFormatFieldResult make_asphalt_duell_pixel_format_fields(
    const std::array<std::uint32_t, 3U>& channel_masks) noexcept {
    AsphaltDuellPixelFormatFields fields;
    for (std::size_t channel = 0U; channel < channel_masks.size(); ++channel) {
        const auto mask = channel_masks[channel];
        std::uint32_t first_set_bit{};
        while (first_set_bit < 32U &&
               ((mask >> first_set_bit) & 1U) == 0U) {
            ++first_set_bit;
        }

        auto position = first_set_bit;
        std::uint32_t bit_width{};
        while (position < 32U && ((mask >> position) & 1U) != 0U) {
            ++position;
            ++bit_width;
        }
        for (; position < 32U; ++position) {
            if (((mask >> position) & 1U) != 0U) {
                return AsphaltDuellPixelFormatFieldError{
                    AsphaltDuellPixelFormatFieldErrorCode::
                        non_contiguous_channel_mask,
                    channel};
            }
        }

        fields.channel_left_shifts[channel] = first_set_bit;
        fields.channel_bit_widths[channel] = bit_width;
    }
    return fields;
}

std::vector<std::byte> make_asphalt_duell_tile_pixel_format_lookup_table(
    const AsphaltDuellPixelFormatFields& fields) {
    constexpr std::int32_t initial_diagonal = 0x102ad7e0;
    constexpr std::int32_t diagonal_step = 0x29daf8;
    constexpr std::int32_t diagonal_limit = 0x05b419e0;
    constexpr std::int32_t row_step = 0x00e697e1;
    constexpr std::int32_t row_limit = 0x39a5f840;
    constexpr std::int32_t format_bias_a = 0x17a493a0;
    constexpr std::int32_t format_bias_b = 0x2d0ea020;
    constexpr std::size_t major_axis_count = 64U;
    constexpr std::size_t minor_axis_count = 64U;
    constexpr std::size_t channel_steps = 128U;
    constexpr std::uint32_t channel_step = 0x00400000U;
    static_assert(initial_diagonal -
                      static_cast<std::int32_t>(major_axis_count) *
                          diagonal_step ==
                  diagonal_limit);
    static_assert(static_cast<std::int32_t>(minor_axis_count) * row_step ==
                  row_limit);

    std::vector<std::byte> result(asphalt_duell_tile_pixel_lookup_table_size);
    std::int32_t local_ten = 0;
    std::int32_t local_c = 0;
    std::int32_t local_eight = 0;
    std::int32_t diagonal = initial_diagonal;

    for (std::size_t major = 0; major < major_axis_count; ++major) {
        std::int32_t local_one_c = 0;
        std::int32_t local_twenty = 0;
        std::int32_t local_twenty_four = 0;
        std::int32_t local_twenty_eight = diagonal;

        for (std::size_t minor = 0; minor < minor_axis_count; ++minor) {
            std::int32_t channel_two = add_terms(
                local_c, local_twenty, wrap_subtract(0, local_ten),
                local_twenty_eight, wrap_subtract(0, format_bias_a),
                local_twenty_four);
            std::int32_t channel_one = add_terms(
                local_c, local_twenty, local_eight, local_twenty_eight,
                wrap_subtract(0, format_bias_b), local_one_c);
            std::int32_t channel_three = local_twenty_eight;

            for (std::size_t channel_step_index = 0;
                 channel_step_index < channel_steps; ++channel_step_index) {
                const auto first = clamp_pixel_channel(channel_one);
                const auto second = clamp_pixel_channel(channel_three);
                const auto third = clamp_pixel_channel(channel_two);
                const auto packed = static_cast<std::uint16_t>(
                    encode_pixel_channel(
                        first, fields.channel_bit_widths[0],
                        fields.channel_left_shifts[0]) |
                    encode_pixel_channel(
                        second, fields.channel_bit_widths[1],
                        fields.channel_left_shifts[1]) |
                    encode_pixel_channel(
                        third, fields.channel_bit_widths[2],
                        fields.channel_left_shifts[2]));
                const auto output_index =
                    ((major * minor_axis_count + minor) * channel_steps) +
                    channel_step_index;
                const auto output_offset = output_index * sizeof(packed);
                result[output_offset] = static_cast<std::byte>(packed & 0xffU);
                result[output_offset + 1U] =
                    static_cast<std::byte>((packed >> 8U) & 0xffU);

                const auto step =
                    std::bit_cast<std::int32_t>(channel_step);
                channel_one = wrap_add(channel_one, step);
                channel_three = wrap_add(channel_three, step);
                channel_two = wrap_add(channel_two, step);
            }

            local_twenty_four = wrap_add(local_twenty_four, row_step);
            local_twenty_eight = wrap_subtract(local_twenty_eight, 0x00577bc7);
            local_twenty = wrap_add(local_twenty, 0x00577bc7);
            local_one_c = wrap_add(local_one_c, 0x0053d473);
        }

        local_ten = wrap_add(local_ten, 0x00aaca03);
        diagonal = wrap_subtract(diagonal, diagonal_step);
        local_c = wrap_add(local_c, diagonal_step);
        local_eight = wrap_add(local_eight, 0x009349cf);
    }

    return result;
}

AsphaltDuellTilePatternLookupResult
make_asphalt_duell_tile_pattern_lookup_table(
    const AsphaltDuellTilePaletteInputs& inputs) {
#if !MCR_HAS_X87_EXTENDED
    return AsphaltDuellTilePatternLookupError{
        AsphaltDuellTilePatternLookupErrorCode::unsupported_x87_host, 0U};
#else
    if constexpr (std::numeric_limits<long double>::digits != 64) {
        return AsphaltDuellTilePatternLookupError{
            AsphaltDuellTilePatternLookupErrorCode::
                unsupported_x87_host,
            0U};
    }

    const X87PrecisionScope x87_precision_scope;
    std::array<std::int16_t, 16U> mapped_palette{};
    std::array<bool, 16U> seen_indices{};
    for (std::size_t index = 0; index < inputs.palette_indices.size(); ++index) {
        const auto palette_index = inputs.palette_indices[index];
        if (palette_index >= mapped_palette.size() ||
            seen_indices[palette_index]) {
            return AsphaltDuellTilePatternLookupError{
                AsphaltDuellTilePatternLookupErrorCode::
                    palette_indices_not_a_permutation,
                index};
        }
        seen_indices[palette_index] = true;

        const auto row = static_cast<std::int32_t>(index / 4U);
        const auto column = static_cast<std::int32_t>(index % 4U);
        auto mapped = wrap_multiply(
            wrap_add(wrap_add(row, column), 1), inputs.palette_parameter);
        mapped = wrap_add(mapped, 0x20);
        mapped_palette[palette_index] = std::bit_cast<std::int16_t>(
            static_cast<std::uint16_t>(mapped));
    }

    constexpr std::size_t dimension = 4U;
    constexpr std::size_t output_value_count = 256U;
    constexpr std::size_t output_row_stride = 0x20U;
    const auto pi = x87_pi();
    const auto inverse_sqrt_two = 1.0L / x87_sqrt_two();
    std::vector<std::byte> result(asphalt_duell_tile_lookup_table_size);

    for (std::size_t spatial_a = 0; spatial_a < dimension; ++spatial_a) {
        const auto spatial_a_odd =
            static_cast<long double>(spatial_a * 2U + 1U);
        for (std::size_t spatial_b = 0; spatial_b < dimension; ++spatial_b) {
            const auto spatial_b_odd =
                static_cast<long double>(spatial_b * 2U + 1U);
            for (std::size_t frequency_c = 0; frequency_c < dimension;
                 ++frequency_c) {
                auto angle_c =
                    static_cast<long double>(frequency_c) * spatial_b_odd;
                angle_c = angle_c * pi;
                angle_c = angle_c * 0.125L;
                const auto cosine_c = x87_cos(angle_c);
                const auto normalization_c =
                    frequency_c == 0U ? inverse_sqrt_two : 1.0L;

                for (std::size_t frequency_d = 0; frequency_d < dimension;
                     ++frequency_d) {
                    const auto input_index = frequency_d + frequency_c * 4U;
                    const auto plane = inputs.palette_indices[input_index];
                    const auto coefficient = static_cast<long double>(
                        mapped_palette[plane]);
                    auto angle_d = static_cast<long double>(frequency_d) *
                                   spatial_a_odd;
                    angle_d = angle_d * pi;
                    angle_d = angle_d * 0.125L;
                    const auto cosine_d = x87_cos(angle_d);
                    const auto normalization_d =
                        frequency_d == 0U ? inverse_sqrt_two : 1.0L;

                    auto scale = cosine_d;
                    scale = scale * 0.5L;
                    scale = scale * cosine_c;
                    scale = scale * normalization_d;
                    scale = scale * normalization_c;
                    scale = scale * coefficient;
                    scale = scale * 0.0625L;
                    const auto base_value =
                        truncate_x87_ftol(scale * -4194304.0L);
                    const auto step_value =
                        truncate_x87_ftol(scale * 32768.0L);
                    if (!base_value || !step_value) {
                        return AsphaltDuellTilePatternLookupError{
                            AsphaltDuellTilePatternLookupErrorCode::
                                ftol_value_out_of_range,
                            input_index};
                    }

                    auto value = *base_value;
                    const auto row_offset =
                        static_cast<std::size_t>(plane) * 0x2000U +
                        spatial_b * 8U + spatial_a * 2U;
                    for (std::size_t output_index = 0;
                         output_index < output_value_count; ++output_index) {
                        const auto word = static_cast<std::uint16_t>(
                            std::bit_cast<std::uint32_t>(value) >> 8U);
                        const auto byte_offset =
                            row_offset + output_index * output_row_stride;
                        result[byte_offset] =
                            static_cast<std::byte>(word & 0xffU);
                        result[byte_offset + 1U] =
                            static_cast<std::byte>((word >> 8U) & 0xffU);
                        value = wrap_add(value, *step_value);
                    }
                }
            }
        }
    }

    return result;
#endif
}

AsphaltDuellTileWorkingColorsResult make_asphalt_duell_tile_working_colors(
    const mcr::formats::AsphaltDuellTilePattern& pattern,
    std::span<const std::byte> lookup_table) {
    using mcr::formats::asphalt_duell_tile_pattern_group_count;

    if (pattern.groups.size() != asphalt_duell_tile_pattern_group_count) {
        return color_error(AsphaltDuellTileColorErrorCode::group_count_mismatch);
    }
    if (pattern.prefix_words.size() != pattern.prefix_word_count) {
        return color_error(AsphaltDuellTileColorErrorCode::prefix_count_mismatch);
    }
    if (lookup_table.size() < asphalt_duell_tile_lookup_table_size) {
        return color_error(AsphaltDuellTileColorErrorCode::lookup_table_too_small);
    }

    AsphaltDuellTileWorkingColors result{};
    constexpr std::uint32_t baseline = 0x40804080U;

    for (std::size_t group_index = 0;
         group_index < asphalt_duell_tile_pattern_group_count; ++group_index) {
        const auto& group = pattern.groups[group_index];
        if (group.run_count != group.residual_values.size()) {
            return color_error(
                AsphaltDuellTileColorErrorCode::run_count_mismatch,
                group_index);
        }

        auto table_offset = std::int64_t{0x1000} +
                            static_cast<std::int64_t>(group.seed_value) * 0x20;
        if (!contains_color_row(lookup_table, table_offset)) {
            return color_error(
                AsphaltDuellTileColorErrorCode::lookup_offset_out_of_range,
                group_index);
        }
        const auto output_offset = group_index * 8U;
        for (std::size_t value_index = 0; value_index < 8U; ++value_index) {
            const auto source_offset = static_cast<std::size_t>(table_offset) +
                                       value_index * sizeof(std::uint32_t);
            result[output_offset + value_index] =
                read_u32_le(lookup_table, source_offset) + baseline;
        }

        for (std::size_t residual_index = 0;
             residual_index < group.residual_values.size(); ++residual_index) {
            const auto residual_value = group.residual_values[residual_index];
            if (residual_value == 0) continue;
            const auto residual_offset =
                std::int64_t{0x3000} +
                static_cast<std::int64_t>(residual_index) * 0x2000 +
                static_cast<std::int64_t>(residual_value) * 0x20;
            if (!contains_color_row(lookup_table, residual_offset)) {
                return color_error(
                    AsphaltDuellTileColorErrorCode::lookup_offset_out_of_range,
                    group_index);
            }
            for (std::size_t value_index = 0; value_index < 8U; ++value_index) {
                const auto source_offset =
                    static_cast<std::size_t>(residual_offset) +
                    value_index * sizeof(std::uint32_t);
                result[output_offset + value_index] +=
                    read_u32_le(lookup_table, source_offset);
            }
        }
    }

    // The original advances its destination even for a negative (no-write)
    // entry: AsphaltDuell.exe RVA 0x6e91-0x6eb8.
    std::size_t output_index = 0U;
    for (const auto remap_word : pattern.prefix_words) {
        output_index += static_cast<std::size_t>(remap_word & 0x3fffU);
        if (output_index >= result.size() * 2U) {
            return color_error(
                AsphaltDuellTileColorErrorCode::prefix_target_out_of_range);
        }
        if ((remap_word & 0x8000U) != 0U) continue;
        auto& output_word = result[output_index / 2U];
        const auto remap_value =
            (remap_word & 0x4000U) != 0U ? 0xffffU : 0U;
        if ((output_index & 1U) == 0U) {
            output_word = (output_word & 0xffff0000U) | remap_value;
        } else {
            output_word = (output_word & 0x0000ffffU) |
                          (remap_value << 16U);
        }
    }

    return result;
}

AsphaltDuellRgb565TileResult rasterize_asphalt_duell_tile_rgb565(
    const AsphaltDuellTileWorkingColors& working_colors,
    std::span<const std::byte> pixel_lookup_table) {
    if (pixel_lookup_table.size() < asphalt_duell_tile_pixel_lookup_table_size) {
        return raster_error(
            AsphaltDuellTileRasterErrorCode::pixel_lookup_table_too_small);
    }

    std::array<std::byte, asphalt_duell_tile_working_color_count *
                              sizeof(std::uint32_t)> color_bytes{};
    for (std::size_t word_index = 0; word_index < working_colors.size();
         ++word_index) {
        const auto word = working_colors[word_index];
        for (std::size_t byte_index = 0; byte_index < 4U; ++byte_index) {
            color_bytes[word_index * 4U + byte_index] =
                static_cast<std::byte>((word >> (byte_index * 8U)) & 0xffU);
        }
    }

    std::array<std::size_t, 16U> source_offsets{
        0U, 2U, 16U, 18U, 8U, 10U, 24U, 26U,
        0U, 2U, 16U, 18U, 8U, 10U, 24U, 26U,
    };
    constexpr std::size_t pitch_words = asphalt_duell_tile_pixel_dimension;
    constexpr std::size_t groups_per_axis = 2U;
    constexpr std::size_t color_group_stride = 0x40U;
    constexpr std::size_t decoded_plane_stride = 0x80U;

    for (std::size_t i = 8U; i < source_offsets.size(); ++i) {
        source_offsets[i] += 64U;
    }
    for (auto& offset : source_offsets) {
        offset = offset * 2U + 1U;
    }

    AsphaltDuellRgb565Tile result{};
    std::size_t decoded_source_offset = 4U * decoded_plane_stride + 1U;
    std::size_t color_source_row_offset = 0U;
    std::size_t output_block_offset = 0U;

    for (std::size_t row_block = 0; row_block < groups_per_axis; ++row_block) {
        for (std::size_t column_block = 0; column_block < groups_per_axis;
             ++column_block) {
            auto output_offset = output_block_offset;
            for (std::size_t sample_index = 0; sample_index < 16U;
                 ++sample_index) {
                auto next_output_offset = output_offset + 2U;
                auto first_channel = std::to_integer<std::uint32_t>(
                    color_bytes[decoded_source_offset]);
                if (first_channel > 0x7fU) first_channel = 0x7fU;
                const auto second_channel = std::to_integer<std::uint32_t>(
                    color_bytes[decoded_source_offset + decoded_plane_stride]);
                const auto table_base_words =
                    ((second_channel & 0xfffffffeU) +
                     (first_channel & 0xfffffffeU) * 0x40U) *
                    0x40U;
                const auto channel_offset =
                    color_source_row_offset + source_offsets[sample_index];

                const std::array<std::size_t, 4U> channel_samples{
                    channel_offset,
                    channel_offset + 2U,
                    channel_offset + 8U,
                    channel_offset + 10U,
                };
                std::array<std::uint16_t, 4U> pixels{};
                for (std::size_t pixel_index = 0; pixel_index < pixels.size();
                     ++pixel_index) {
                    const auto color_index = std::to_integer<std::uint32_t>(
                        color_bytes[channel_samples[pixel_index]]);
                    const auto lookup_word_index = table_base_words + color_index;
                    const auto lookup_byte_offset = lookup_word_index * 2U;
                    if (lookup_byte_offset + sizeof(std::uint16_t) >
                        pixel_lookup_table.size()) {
                        return raster_error(
                            AsphaltDuellTileRasterErrorCode::
                                pixel_lookup_index_out_of_range,
                            sample_index);
                    }
                    pixels[pixel_index] = read_u16_le(
                        pixel_lookup_table, lookup_byte_offset);
                }

                result[output_offset] = pixels[0];
                result[output_offset + 1U] = pixels[1];
                result[output_offset + pitch_words] = pixels[2];
                result[output_offset + pitch_words + 1U] = pixels[3];

                if ((sample_index + 1U) % 4U == 0U) {
                    next_output_offset = output_offset +
                                         pitch_words * 2U - 6U;
                }
                output_offset = next_output_offset;
                decoded_source_offset += 2U;
            }

            output_block_offset += 8U;
            color_source_row_offset += color_group_stride;
        }

        output_block_offset +=
            (pitch_words - groups_per_axis) * 8U;
        color_source_row_offset +=
            (4U - groups_per_axis) * color_group_stride;
    }

    return result;
}

AsphaltDuellTileClippedDrawResult draw_asphalt_duell_tile_rgb565_clipped(
    const AsphaltDuellTileWorkingColors& working_colors,
    std::span<const std::byte> pixel_lookup_table,
    std::span<std::uint16_t> target, std::size_t target_width,
    std::size_t target_height, std::size_t target_pitch_words,
    std::int32_t tile_origin_x, std::int32_t tile_origin_y,
    AsphaltDuellTileClipBounds clip_bounds) {
    const auto error = [](AsphaltDuellTileClippedDrawErrorCode code,
                          std::size_t sample_index = 0U) {
        return AsphaltDuellTileClippedDrawResult{
            AsphaltDuellTileClippedDrawError{code, sample_index}};
    };

    if (target_width == 0U || target_height == 0U ||
        target_width > static_cast<std::size_t>(
                           std::numeric_limits<std::int64_t>::max()) ||
        target_height > static_cast<std::size_t>(
                            std::numeric_limits<std::int64_t>::max()) ||
        target_pitch_words < target_width ||
        target_pitch_words > std::numeric_limits<std::size_t>::max() /
                                 target_height) {
        return error(
            AsphaltDuellTileClippedDrawErrorCode::invalid_target_dimensions);
    }
    const auto required_target_words = target_pitch_words * target_height;
    if (target.size() < required_target_words) {
        return error(
            AsphaltDuellTileClippedDrawErrorCode::target_storage_too_small);
    }

    if (clip_bounds.left > clip_bounds.right ||
        clip_bounds.top > clip_bounds.bottom ||
        clip_bounds.right > asphalt_duell_tile_pixel_dimension ||
        clip_bounds.bottom > asphalt_duell_tile_pixel_dimension) {
        return error(AsphaltDuellTileClippedDrawErrorCode::invalid_clip_bounds);
    }
    if (clip_bounds.left == clip_bounds.right ||
        clip_bounds.top == clip_bounds.bottom) {
        return std::monostate{};
    }

    const auto destination_left =
        static_cast<std::int64_t>(tile_origin_x) +
        static_cast<std::int64_t>(clip_bounds.left);
    const auto destination_top =
        static_cast<std::int64_t>(tile_origin_y) +
        static_cast<std::int64_t>(clip_bounds.top);
    const auto destination_right =
        static_cast<std::int64_t>(tile_origin_x) +
        static_cast<std::int64_t>(clip_bounds.right - 1U);
    const auto destination_bottom =
        static_cast<std::int64_t>(tile_origin_y) +
        static_cast<std::int64_t>(clip_bounds.bottom - 1U);
    if (destination_left < 0 || destination_top < 0 ||
        destination_right >= static_cast<std::int64_t>(target_width) ||
        destination_bottom >= static_cast<std::int64_t>(target_height)) {
        return error(
            AsphaltDuellTileClippedDrawErrorCode::clip_outside_target);
    }

    const auto raster_result =
        rasterize_asphalt_duell_tile_rgb565(working_colors,
                                             pixel_lookup_table);
    const auto* tile = std::get_if<AsphaltDuellRgb565Tile>(&raster_result);
    if (tile == nullptr) {
        const auto* raster_failure =
            std::get_if<AsphaltDuellTileRasterError>(&raster_result);
        if (raster_failure != nullptr &&
            raster_failure->code ==
                AsphaltDuellTileRasterErrorCode::pixel_lookup_table_too_small) {
            return error(
                AsphaltDuellTileClippedDrawErrorCode::
                    pixel_lookup_table_too_small);
        }
        return error(AsphaltDuellTileClippedDrawErrorCode::
                         pixel_lookup_index_out_of_range,
                     raster_failure != nullptr ? raster_failure->sample_index
                                               : 0U);
    }

    for (std::size_t y = clip_bounds.top; y < clip_bounds.bottom; ++y) {
        const auto destination_y = static_cast<std::size_t>(
            static_cast<std::int64_t>(tile_origin_y) +
            static_cast<std::int64_t>(y));
        for (std::size_t x = clip_bounds.left; x < clip_bounds.right; ++x) {
            const auto destination_x = static_cast<std::size_t>(
                static_cast<std::int64_t>(tile_origin_x) +
                static_cast<std::int64_t>(x));
            const auto source_index =
                y * asphalt_duell_tile_pixel_dimension + x;
            target[destination_y * target_pitch_words + destination_x] =
                (*tile)[source_index];
        }
    }

    return std::monostate{};
}

} // namespace mcr::render
