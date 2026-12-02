#include "mcr/formats/asphalt_duell_msd_decoder.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace mcr::formats {
namespace {

constexpr std::size_t width = msd_intro_width;
constexpr std::size_t height = msd_intro_height;
constexpr std::size_t luma_block_columns = width / 4U;
constexpr std::size_t luma_block_rows = height / 4U;
constexpr std::size_t luma_block_count = luma_block_columns * luma_block_rows;
constexpr std::size_t chroma_block_columns = width / 8U;
constexpr std::size_t chroma_block_rows = height / 8U;
constexpr std::size_t chroma_block_count =
    chroma_block_columns * chroma_block_rows;
constexpr std::size_t block_count = luma_block_count + 2U * chroma_block_count;
constexpr std::size_t samples_per_block = 16U;
constexpr std::size_t decoded_sample_count = block_count * samples_per_block;
constexpr std::size_t coefficient_levels = 2048U;
constexpr std::size_t transform_table_size =
    16U * coefficient_levels * samples_per_block;
constexpr std::size_t color_table_size = 64U * 64U * 128U;

// Natural (row * 4 + column) position of each scan index, from the decoder
// constructor's table at VA 0x405c30..0x405cf7.
constexpr std::array<std::uint32_t, 16U> scan_to_natural{
    0U, 1U, 4U, 8U, 5U, 2U, 3U, 6U,
    9U, 12U, 7U, 10U, 13U, 11U, 14U, 15U};

[[nodiscard]] std::uint16_t read_u16(std::span<const std::byte> bytes,
                                     std::size_t offset) noexcept {
    return static_cast<std::uint16_t>(
        std::to_integer<std::uint16_t>(bytes[offset]) |
        (std::to_integer<std::uint16_t>(bytes[offset + 1U]) << 8U));
}

[[nodiscard]] std::int32_t signed_u16(std::uint16_t value) noexcept {
    return value < 0x8000U ? static_cast<std::int32_t>(value)
                           : static_cast<std::int32_t>(value) - 65536;
}

[[nodiscard]] std::int32_t arithmetic_shift_right(std::int32_t value,
                                                  unsigned shift) noexcept {
    if (shift == 0U) return value;
    if (value >= 0) return value >> shift;
    const auto magnitude = -static_cast<std::int64_t>(value);
    const auto divisor = std::int64_t{1} << shift;
    return static_cast<std::int32_t>(-((magnitude + divisor - 1) / divisor));
}

class MsbBitReader {
public:
    explicit MsbBitReader(std::span<const std::byte> bytes) noexcept
        : bytes_(bytes), bit_position_(6U * 8U) {}

    [[nodiscard]] bool read(unsigned count, std::uint32_t& value) noexcept {
        if (!peek(count, value)) return false;
        bit_position_ += count;
        return true;
    }

    [[nodiscard]] bool peek(unsigned count, std::uint32_t& value) const noexcept {
        if (count > 32U || bit_position_ > bytes_.size() * 8U ||
            count > bytes_.size() * 8U - bit_position_) {
            return false;
        }
        value = 0U;
        for (unsigned index = 0U; index < count; ++index) {
            const auto bit = bit_position_ + index;
            const auto byte = std::to_integer<std::uint32_t>(bytes_[bit / 8U]);
            value = (value << 1U) | ((byte >> (7U - bit % 8U)) & 1U);
        }
        return true;
    }

    [[nodiscard]] bool peek_padded(unsigned count, std::uint32_t& value,
                                   unsigned& available) const noexcept {
        if (count > 32U || bit_position_ > bytes_.size() * 8U) return false;
        available = static_cast<unsigned>(std::min<std::size_t>(
            count, bytes_.size() * 8U - bit_position_));
        if (available == 0U || !peek(available, value)) return false;
        value <<= count - available;
        return true;
    }

    void consume(unsigned count) noexcept { bit_position_ += count; }
    [[nodiscard]] std::size_t bit_position() const noexcept { return bit_position_; }

private:
    std::span<const std::byte> bytes_;
    std::size_t bit_position_{};
};

using TransformTable = std::array<std::uint16_t, transform_table_size>;

[[nodiscard]] std::int32_t arithmetic_shift_right_8(std::int32_t value) noexcept {
    return arithmetic_shift_right(value, 8U);
}

[[nodiscard]] const TransformTable& transform_table() {
    static const TransformTable table = [] {
        TransformTable result{};
        const long double pi = std::atan(1.0L) * 4.0L;
        // Tables are indexed by scan order, the order coefficients arrive in.
        for (std::size_t coefficient = 0U; coefficient < 16U; ++coefficient) {
            const auto natural = scan_to_natural[coefficient];
            const auto frequency_x = natural % 4U;
            const auto frequency_y = natural / 4U;
            const long double alpha_x = frequency_x == 0U
                                            ? 1.0L / std::sqrt(2.0L)
                                            : 1.0L;
            const long double alpha_y = frequency_y == 0U
                                            ? 1.0L / std::sqrt(2.0L)
                                            : 1.0L;
            for (std::size_t y = 0U; y < 4U; ++y) {
                for (std::size_t x = 0U; x < 4U; ++x) {
                    const long double basis =
                        0.5L * alpha_x * alpha_y *
                        std::cos(static_cast<long double>(frequency_x) *
                                 static_cast<long double>(2U * x + 1U) * pi / 8.0L) *
                        std::cos(static_cast<long double>(frequency_y) *
                                 static_cast<long double>(2U * y + 1U) * pi / 8.0L);
                    const auto base = static_cast<std::int32_t>(
                        std::trunc(basis * -33554432.0L));
                    const auto step = static_cast<std::int32_t>(
                        std::trunc(basis * 32768.0L));
                    for (std::size_t level = 0U; level < coefficient_levels; ++level) {
                        const auto scaled = static_cast<std::int32_t>(
                            static_cast<std::int64_t>(base) +
                            static_cast<std::int64_t>(level) * step);
                        const auto output = static_cast<std::uint16_t>(
                            arithmetic_shift_right_8(scaled));
                        const auto offset =
                            (coefficient * coefficient_levels + level) *
                                samples_per_block +
                            y * 4U + x;
                        result[offset] = output;
                    }
                }
            }
        }
        return result;
    }();
    return table;
}

using ColorTable = std::array<std::uint16_t, color_table_size>;

[[nodiscard]] std::int32_t clamp_color_input(std::int64_t value) noexcept {
    return static_cast<std::int32_t>(
        std::clamp<std::int64_t>(value, 0, 0x1fffffff));
}

[[nodiscard]] std::uint16_t pack_rgb565(std::int32_t red,
                                        std::int32_t green,
                                        std::int32_t blue) noexcept {
    // FUN_004068d0 maps these standard SDL target masks to shifts 11/5/0 and
    // channel widths 5/6/5. The original DirectDraw mask values were not
    // dynamically captured; RGB565 is the native target format.
    const auto r = (clamp_color_input(red) >> 24) << 11U;
    const auto g = (clamp_color_input(green) >> 23) << 5U;
    const auto b = clamp_color_input(blue) >> 24;
    return static_cast<std::uint16_t>(r | g | b);
}

[[nodiscard]] const ColorTable& color_table() {
    static const ColorTable table = [] {
        ColorTable result{};
        std::int32_t local_8 = 0;
        std::int32_t local_c = 0;
        std::int32_t local_10 = 0;
        std::int32_t local_14 = 0x102ad7e0;
        for (std::size_t u = 0U; u < 64U; ++u) {
            std::int32_t local_1c = 0;
            std::int32_t local_20 = 0;
            std::int32_t local_24 = 0;
            std::int32_t local_28 = local_14;
            for (std::size_t v = 0U; v < 64U; ++v) {
                std::int64_t blue = static_cast<std::int64_t>(local_c) + local_20 -
                                    local_10 + local_28 - 0x17a493a0LL + local_24;
                std::int64_t red = static_cast<std::int64_t>(local_c) + local_20 +
                                   local_8 + local_28 - 0x2d0ea020LL + local_1c;
                std::int64_t green = local_28;
                const auto base = (u * 64U + v) * 128U;
                for (std::size_t y = 0U; y < 128U; ++y) {
                    result[base + y] = pack_rgb565(
                        static_cast<std::int32_t>(red),
                        static_cast<std::int32_t>(green),
                        static_cast<std::int32_t>(blue));
                    red += 0x400000;
                    green += 0x400000;
                    blue += 0x400000;
                }
                local_24 += 0xe697e1;
                local_28 -= 0x577bc7;
                local_20 += 0x577bc7;
                local_1c += 0x53d473;
            }
            local_10 += 0xaaca03;
            local_14 -= 0x29daf8;
            local_c += 0x29daf8;
            local_8 += 0x9349cf;
        }
        return result;
    }();
    return table;
}

[[nodiscard]] std::uint8_t high_byte(std::span<const std::uint16_t> samples,
                                    std::size_t byte_offset) noexcept {
    if (byte_offset == 0U || (byte_offset & 1U) == 0U) return 0U;
    const auto sample_index = (byte_offset - 1U) / 2U;
    if (sample_index >= samples.size()) return 0U;
    return static_cast<std::uint8_t>(samples[sample_index] >> 8U);
}

[[nodiscard]] bool expand_luma_plane(
    std::span<const std::uint16_t> decoded,
    std::vector<std::uint8_t>& y_raster) {
    constexpr std::size_t tiles_x = width / 8U;
    constexpr std::size_t tiles_y = height / 8U;
    constexpr std::size_t blocks_per_row = width / 4U;
    std::array<std::size_t, 16U> offsets{
        0U, 2U, 16U, 18U, 8U, 10U, 24U, 26U,
        0U, 2U, 16U, 18U, 8U, 10U, 24U, 26U};
    for (std::size_t index = 8U; index < offsets.size(); ++index) {
        offsets[index] += blocks_per_row * 16U;
    }
    for (auto& offset : offsets) offset = offset * 2U + 1U;

    std::size_t destination_dword = 0U;
    std::size_t source_byte_base = 0U;
    for (std::size_t tile_y = 0U; tile_y < tiles_y; ++tile_y) {
        for (std::size_t tile_x = 0U; tile_x < tiles_x; ++tile_x) {
            (void)tile_x;
            auto destination = destination_dword;
            for (std::size_t sample = 0U; sample < 16U; ++sample) {
                const auto source = source_byte_base + offsets[sample];
                const std::array<std::uint8_t, 4U> values{
                    high_byte(decoded, source),
                    high_byte(decoded, source + 2U),
                    high_byte(decoded, source + 8U),
                    high_byte(decoded, source + 10U)};
                const auto pixel = destination * 2U;
                const std::array<std::size_t, 4U> destinations{
                    pixel, pixel + 1U, pixel + width, pixel + width + 1U};
                for (std::size_t i = 0U; i < destinations.size(); ++i) {
                    if (destinations[i] >= y_raster.size()) return false;
                    y_raster[destinations[i]] = values[i];
                }
                ++destination;
                if (((sample + 1U) & 3U) == 0U) {
                    destination = destination_dword +
                                  (sample / 4U + 1U) * width;
                }
            }
            destination_dword += 4U;
            source_byte_base += 0x40U;
        }
        destination_dword += (width - tiles_x) * 4U;
        source_byte_base += (blocks_per_row - tiles_x) * 0x40U;
    }
    return true;
}

[[nodiscard]] std::vector<std::uint8_t> expand_chroma_plane(
    std::span<const std::uint16_t> decoded, std::size_t first_block) {
    constexpr std::size_t chroma_width = width / 2U;
    constexpr std::size_t chroma_height = height / 2U;
    std::vector<std::uint8_t> result(chroma_width * chroma_height);
    for (std::size_t block = 0U; block < chroma_block_count; ++block) {
        const auto block_x = block % chroma_block_columns;
        const auto block_y = block / chroma_block_columns;
        for (std::size_t y = 0U; y < 4U; ++y) {
            for (std::size_t x = 0U; x < 4U; ++x) {
                const auto sample = first_block * samples_per_block +
                                    block * samples_per_block + y * 4U + x;
                const auto raster = (block_y * 4U + y) * chroma_width +
                                    block_x * 4U + x;
                result[raster] = static_cast<std::uint8_t>(decoded[sample] >> 8U);
            }
        }
    }
    return result;
}

} // namespace

MsdFrameDecodeResult decode_msd_intro_frame(std::span<const std::byte> frame) {
    if (frame.size() < 6U) return MsdDecodeError::short_frame;
    if (frame.size() > std::numeric_limits<std::uint16_t>::max() ||
        read_u16(frame, 0U) != frame.size()) {
        return MsdDecodeError::frame_size_mismatch;
    }

    const auto signed_tail_count = signed_u16(read_u16(frame, 4U));
    const auto tail_count = signed_tail_count > 0
                                ? static_cast<std::size_t>(signed_tail_count)
                                : 0U;
    if (tail_count > (frame.size() - 6U) / 2U) return MsdDecodeError::invalid_tail;
    const auto tail_start = frame.size() - tail_count * 2U;

    const auto quantizer = signed_u16(read_u16(frame, 2U));
    std::array<std::int16_t, 16U> weights{};
    for (std::size_t scan = 0U; scan < scan_to_natural.size(); ++scan) {
        const auto row = scan_to_natural[scan] / 4U;
        const auto column = scan_to_natural[scan] % 4U;
        const auto value = static_cast<std::int16_t>(
            static_cast<std::int32_t>((row + 1U + column) * quantizer) + 0x20);
        weights[scan] = value;
    }

    const auto& lookup = transform_table();
    std::vector<std::uint16_t> decoded(decoded_sample_count);
    MsbBitReader bits(frame.first(tail_start));
    for (std::size_t block = 0U; block < block_count; ++block) {
        std::uint32_t field = 0U;
        if (!bits.read(10U, field)) return MsdDecodeError::truncated_coefficients;
        const auto dc = (field & 0x200U) != 0U
                            ? static_cast<std::int32_t>(field) - 1024
                            : static_cast<std::int32_t>(field);
        if (!bits.read(4U, field)) return MsdDecodeError::truncated_coefficients;
        const auto coefficient_count = static_cast<std::size_t>(field & 0xfU);
        std::array<std::int32_t, 16U> coefficients{};
        coefficients[0] = dc;
        for (std::size_t coefficient = 1U; coefficient <= coefficient_count;
             ++coefficient) {
            unsigned available = 0U;
            if (!bits.peek_padded(10U, field, available) || available < 2U) {
                return MsdDecodeError::truncated_coefficients;
            }
            const auto exponent = static_cast<unsigned>((field >> 8U) & 3U);
            const auto symbol_bits = 4U + exponent * 2U;
            if (available < symbol_bits) return MsdDecodeError::truncated_coefficients;
            auto value = static_cast<std::int32_t>(field & 0xffU);
            if ((value & 0x80) != 0) value -= 0x100;
            coefficients[coefficient] = arithmetic_shift_right(
                value, 6U - exponent * 2U);
            bits.consume(symbol_bits);
        }

        std::array<std::uint32_t, 8U> accumulators{};
        accumulators.fill(0x40804080U);
        for (std::size_t coefficient = 0U;
             coefficient <= coefficient_count; ++coefficient) {
            // A zero AC value adds nothing (0x406082), although the table's
            // zero level holds a truncation residue.
            if (coefficient != 0U && coefficients[coefficient] == 0) continue;
            const auto weighted = static_cast<std::int32_t>(weights[coefficient]) *
                                  coefficients[coefficient];
            const auto effective = arithmetic_shift_right(weighted, 4U);
            if (effective < -1024 || effective > 1023) {
                return MsdDecodeError::coefficient_out_of_range;
            }
            const auto table_base =
                (coefficient * coefficient_levels +
                 static_cast<std::size_t>(effective + 1024)) * samples_per_block;
            for (std::size_t lane = 0U; lane < accumulators.size(); ++lane) {
                const auto low = lookup[table_base + lane * 2U];
                const auto high = lookup[table_base + lane * 2U + 1U];
                const auto packed = static_cast<std::uint32_t>(low) |
                                    (static_cast<std::uint32_t>(high) << 16U);
                accumulators[lane] += packed;
            }
        }
        const auto output_base = block * samples_per_block;
        for (std::size_t lane = 0U; lane < accumulators.size(); ++lane) {
            decoded[output_base + lane * 2U] =
                static_cast<std::uint16_t>(accumulators[lane] & 0xffffU);
            decoded[output_base + lane * 2U + 1U] =
                static_cast<std::uint16_t>(accumulators[lane] >> 16U);
        }
    }
    if (bits.bit_position() > tail_start * 8U) {
        return MsdDecodeError::truncated_coefficients;
    }

    std::size_t output_position = 0U;
    for (std::size_t index = 0U; index < tail_count; ++index) {
        const auto command = read_u16(frame, tail_start + index * 2U);
        output_position += static_cast<std::size_t>(command & 0x3fffU);
        if ((command & 0x8000U) == 0U) {
            if (output_position >= decoded.size()) return MsdDecodeError::tail_out_of_range;
            decoded[output_position] = (command & 0x4000U) != 0U
                                           ? 0x7f00U
                                           : 0x0000U;
        }
    }

    std::vector<std::uint8_t> y(width * height);
    if (!expand_luma_plane(decoded, y)) return MsdDecodeError::tail_out_of_range;
    const auto u = expand_chroma_plane(decoded, luma_block_count);
    const auto v = expand_chroma_plane(decoded,
                                       luma_block_count + chroma_block_count);
    const auto& colors = color_table();

    MsdDecodedFrame result;
    result.rgb565.resize(width * height);
    constexpr std::size_t chroma_width = width / 2U;
    for (std::size_t row = 0U; row < height; ++row) {
        for (std::size_t column = 0U; column < width; ++column) {
            const auto pixel = row * width + column;
            const auto chroma_pixel = (row / 2U) * chroma_width + column / 2U;
            const auto u_index = std::min<std::size_t>(63U, (u[chroma_pixel] & 0xfeU) / 2U);
            const auto v_index = std::min<std::size_t>(63U, (v[chroma_pixel] & 0xfeU) / 2U);
            const auto y_value = static_cast<std::size_t>(y[pixel]);
            const auto color_index =
                (u_index * 64U + v_index) * 128U + y_value;
            result.rgb565[pixel] = colors[std::min(color_index, colors.size() - 1U)];
        }
    }
    return result;
}

} // namespace mcr::formats
