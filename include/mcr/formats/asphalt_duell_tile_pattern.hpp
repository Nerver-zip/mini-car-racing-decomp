#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

namespace mcr::formats {

inline constexpr std::size_t asphalt_duell_tile_pattern_group_count = 24U;
inline constexpr std::size_t asphalt_duell_tile_pattern_max_size = 1024U * 1024U;

struct AsphaltDuellTilePatternGroup {
    std::int16_t seed_value{};
    std::uint8_t run_count{};
    std::vector<std::int16_t> residual_values;
};

struct AsphaltDuellTilePattern {
    std::uint8_t prefix_word_count{};
    std::vector<std::uint16_t> prefix_words;
    std::vector<AsphaltDuellTilePatternGroup> groups;
    std::size_t bits_consumed{};
};

enum class AsphaltDuellTilePatternErrorCode {
    pattern_too_large,
    truncated_prefix,
    truncated_prefix_words,
    truncated_bitstream,
};

struct AsphaltDuellTilePatternError {
    AsphaltDuellTilePatternErrorCode code{};
    std::size_t offset{};
};

using AsphaltDuellTilePatternResult =
    std::variant<AsphaltDuellTilePattern, AsphaltDuellTilePatternError>;

// Decodes the fixed 24-group bitstream consumed by FUN_00406b20. Group
// semantics remain unnamed; the function's later consumers reinterpret the
// values in several stages.
[[nodiscard]] AsphaltDuellTilePatternResult decode_asphalt_duell_tile_pattern(
    std::span<const std::byte> encoded);

} // namespace mcr::formats
