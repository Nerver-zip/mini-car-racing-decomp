#include "mcr/formats/asphalt_duell_tile_pattern.hpp"

#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>
#include <utility>

namespace {

class MostSignificantBitWriter {
public:
    void write(std::uint32_t value, unsigned width) {
        for (unsigned bit = width; bit > 0U; --bit) {
            if (bit_position_ % 8U == 0U) bytes_.push_back(std::byte{0});
            const auto bit_value = (value >> (bit - 1U)) & 1U;
            const auto shift = 7U - static_cast<unsigned>(bit_position_ % 8U);
            bytes_.back() |= static_cast<std::byte>(bit_value << shift);
            ++bit_position_;
        }
    }

    [[nodiscard]] const std::vector<std::byte>& bytes() const noexcept {
        return bytes_;
    }

private:
    std::vector<std::byte> bytes_;
    std::size_t bit_position_{};
};

[[nodiscard]] std::uint32_t twos_complement(std::int32_t value,
                                             unsigned width) {
    const auto mask = (std::uint32_t{1U} << width) - 1U;
    return static_cast<std::uint32_t>(value) & mask;
}

void write_group(MostSignificantBitWriter& writer, std::int16_t seed,
                 const std::vector<std::pair<std::int16_t, unsigned>>& residuals) {
    writer.write(twos_complement(seed, 10U), 10U);
    writer.write(static_cast<std::uint32_t>(residuals.size()), 4U);
    for (const auto& [value, width] : residuals) {
        writer.write((width - 2U) / 2U, 2U);
        writer.write(twos_complement(value, width), width);
    }
}

[[nodiscard]] std::vector<std::byte> make_pattern() {
    MostSignificantBitWriter writer;
    write_group(writer, -35, {{-1, 2U}, {-2, 2U}, {1, 2U}});
    write_group(writer, 64, {});
    write_group(writer, -1, {{-5, 4U}, {15, 6U}, {-70, 8U}});
    for (std::size_t i = 3U;
         i < mcr::formats::asphalt_duell_tile_pattern_group_count; ++i) {
        write_group(writer, 0, {});
    }

    std::vector<std::byte> encoded{std::byte{1}, std::byte{0xaa},
                                  std::byte{0x55}};
    encoded.insert(encoded.end(), writer.bytes().begin(), writer.bytes().end());
    return encoded;
}

} // namespace

int main() {
    using mcr::formats::AsphaltDuellTilePattern;
    using mcr::formats::AsphaltDuellTilePatternError;
    using mcr::formats::AsphaltDuellTilePatternErrorCode;
    using mcr::formats::decode_asphalt_duell_tile_pattern;

    const auto encoded = make_pattern();
    const auto decoded = decode_asphalt_duell_tile_pattern(encoded);
    const auto* pattern = std::get_if<AsphaltDuellTilePattern>(&decoded);
    if (pattern == nullptr || pattern->prefix_word_count != 1U ||
        pattern->prefix_words != std::vector<std::uint16_t>{0x55aaU} ||
        pattern->groups.size() != 24U || pattern->groups[0].seed_value != -35 ||
        pattern->groups[0].run_count != 3U ||
        pattern->groups[0].residual_values !=
            std::vector<std::int16_t>{-1, -2, 1} ||
        pattern->groups[1].seed_value != 64 || pattern->groups[1].run_count != 0U ||
        pattern->groups[2].seed_value != -1 || pattern->groups[2].run_count != 3U ||
        pattern->groups[2].residual_values !=
            std::vector<std::int16_t>{-5, 15, -70}) {
        return 1;
    }

    const auto empty = decode_asphalt_duell_tile_pattern({});
    const auto* empty_error = std::get_if<AsphaltDuellTilePatternError>(&empty);
    if (empty_error == nullptr ||
        empty_error->code != AsphaltDuellTilePatternErrorCode::truncated_prefix) {
        return 2;
    }

    const auto missing_prefix_words = decode_asphalt_duell_tile_pattern(
        std::vector<std::byte>{std::byte{2}, std::byte{0}});
    const auto* prefix_error =
        std::get_if<AsphaltDuellTilePatternError>(&missing_prefix_words);
    if (prefix_error == nullptr ||
        prefix_error->code !=
            AsphaltDuellTilePatternErrorCode::truncated_prefix_words) {
        return 3;
    }

    const auto truncated = decode_asphalt_duell_tile_pattern(
        std::vector<std::byte>{std::byte{0}});
    const auto* stream_error = std::get_if<AsphaltDuellTilePatternError>(&truncated);
    if (stream_error == nullptr ||
        stream_error->code != AsphaltDuellTilePatternErrorCode::truncated_bitstream) {
        return 4;
    }

    auto oversized = std::vector<std::byte>(
        mcr::formats::asphalt_duell_tile_pattern_max_size + 1U);
    const auto too_large = decode_asphalt_duell_tile_pattern(oversized);
    const auto* size_error = std::get_if<AsphaltDuellTilePatternError>(&too_large);
    if (size_error == nullptr ||
        size_error->code != AsphaltDuellTilePatternErrorCode::pattern_too_large) {
        return 5;
    }
    return 0;
}
