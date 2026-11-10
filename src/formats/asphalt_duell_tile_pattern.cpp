#include "mcr/formats/asphalt_duell_tile_pattern.hpp"

#include <utility>

namespace mcr::formats {
namespace {

class MostSignificantBitReader {
public:
    explicit MostSignificantBitReader(std::span<const std::byte> bytes)
        : bytes_(bytes) {}

    [[nodiscard]] bool read(unsigned bit_count, std::uint32_t& value) noexcept {
        if (bit_count == 0U || bit_count > 16U ||
            bit_position_ > bytes_.size() * 8U ||
            bit_count > bytes_.size() * 8U - bit_position_) {
            return false;
        }

        value = 0U;
        for (unsigned i = 0; i < bit_count; ++i) {
            const auto byte_index = bit_position_ / 8U;
            const auto bit_in_byte = static_cast<unsigned>(bit_position_ % 8U);
            const auto byte = std::to_integer<std::uint32_t>(bytes_[byte_index]);
            value = (value << 1U) | ((byte >> (7U - bit_in_byte)) & 1U);
            ++bit_position_;
        }
        return true;
    }

    [[nodiscard]] std::size_t bits_consumed() const noexcept {
        return bit_position_;
    }

private:
    std::span<const std::byte> bytes_;
    std::size_t bit_position_{};
};

[[nodiscard]] std::int16_t sign_extend(std::uint32_t value,
                                       unsigned width) noexcept {
    const auto sign_bit = std::uint32_t{1U} << (width - 1U);
    const auto signed_value = (value & sign_bit) != 0U
                                  ? static_cast<std::int32_t>(value) -
                                        static_cast<std::int32_t>(
                                            std::uint32_t{1U} << width)
                                  : static_cast<std::int32_t>(value);
    return static_cast<std::int16_t>(signed_value);
}

[[nodiscard]] AsphaltDuellTilePatternError fail(
    AsphaltDuellTilePatternErrorCode code, std::size_t offset) noexcept {
    return {code, offset};
}

} // namespace

AsphaltDuellTilePatternResult decode_asphalt_duell_tile_pattern(
    std::span<const std::byte> encoded) {
    if (encoded.size() > asphalt_duell_tile_pattern_max_size) {
        return fail(AsphaltDuellTilePatternErrorCode::pattern_too_large, 0U);
    }
    if (encoded.empty()) {
        return fail(AsphaltDuellTilePatternErrorCode::truncated_prefix, 0U);
    }

    const auto prefix_words = std::to_integer<std::uint8_t>(encoded[0]);
    const auto bitstream_offset = 1U + static_cast<std::size_t>(prefix_words) * 2U;
    if (bitstream_offset > encoded.size()) {
        return fail(AsphaltDuellTilePatternErrorCode::truncated_prefix_words,
                    encoded.size());
    }

    MostSignificantBitReader reader(encoded.subspan(bitstream_offset));
    AsphaltDuellTilePattern result;
    result.prefix_word_count = prefix_words;
    result.prefix_words.reserve(prefix_words);
    for (std::size_t i = 0; i < prefix_words; ++i) {
        const auto byte_index = 1U + i * 2U;
        const auto low = std::to_integer<std::uint16_t>(encoded[byte_index]);
        const auto high = std::to_integer<std::uint16_t>(encoded[byte_index + 1U]);
        result.prefix_words.push_back(
            static_cast<std::uint16_t>(low | (high << 8U)));
    }
    result.groups.reserve(asphalt_duell_tile_pattern_group_count);

    for (std::size_t group_index = 0;
         group_index < asphalt_duell_tile_pattern_group_count; ++group_index) {
        std::uint32_t seed_bits{};
        std::uint32_t run_count{};
        if (!reader.read(10U, seed_bits) || !reader.read(4U, run_count)) {
            return fail(AsphaltDuellTilePatternErrorCode::truncated_bitstream,
                        bitstream_offset + reader.bits_consumed() / 8U);
        }

        AsphaltDuellTilePatternGroup group;
        group.seed_value = sign_extend(seed_bits, 10U);
        group.run_count = static_cast<std::uint8_t>(run_count);
        group.residual_values.reserve(run_count);
        for (std::uint32_t residual_index = 0; residual_index < run_count;
             ++residual_index) {
            std::uint32_t width_prefix{};
            if (!reader.read(2U, width_prefix)) {
                return fail(AsphaltDuellTilePatternErrorCode::truncated_bitstream,
                            bitstream_offset + reader.bits_consumed() / 8U);
            }
            const auto width = 2U + width_prefix * 2U;
            std::uint32_t residual_bits{};
            if (!reader.read(width, residual_bits)) {
                return fail(AsphaltDuellTilePatternErrorCode::truncated_bitstream,
                            bitstream_offset + reader.bits_consumed() / 8U);
            }
            group.residual_values.push_back(sign_extend(residual_bits, width));
        }
        result.groups.push_back(std::move(group));
    }

    result.bits_consumed = reader.bits_consumed();
    return result;
}

} // namespace mcr::formats
