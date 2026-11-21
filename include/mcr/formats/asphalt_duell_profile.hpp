#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>

namespace mcr::formats {

// The pinned game loads %WindowsDirectory%\AsphaltDuell.ini as a single
// 0x1a54-byte buffer (FUN_0044fdf0). FUN_0044ed20 returns the buffer base
// DAT_0046f1f8; FUN_0044ed30 returns DAT_0046f208, i.e. base + 0x10. The HUD
// best-time lookup therefore indexes a 200-entry signed tick table starting at
// file offset 0x10, not offset 0.
inline constexpr std::size_t asphalt_duell_profile_size = 0x1a54U;
inline constexpr std::size_t asphalt_duell_profile_tick_table_offset = 0x10U;
inline constexpr std::size_t asphalt_duell_profile_tick_count = 200U;
inline constexpr std::size_t asphalt_duell_profile_version_offset = 0x1a50U;
inline constexpr std::uint32_t asphalt_duell_profile_version = 2U;
inline constexpr std::size_t asphalt_duell_profile_record_offset = 0x330U;
inline constexpr std::size_t asphalt_duell_profile_record_size = 0x2e4U;
inline constexpr std::size_t asphalt_duell_profile_record_count = 8U;
inline constexpr std::size_t asphalt_duell_profile_course_count = 35U;

struct AsphaltDuellProfile {
    std::array<std::int32_t, asphalt_duell_profile_tick_count> ticks{};
    std::uint32_t version{};

    // Negative entries mean "no record" in the original (FUN_0043bc50).
    [[nodiscard]] std::optional<std::int32_t> tick(
        std::size_t index) const noexcept;
};

enum class AsphaltDuellProfileErrorCode {
    too_small,
    unsupported_version,
};

struct AsphaltDuellProfileError {
    AsphaltDuellProfileErrorCode code{};
    std::uint32_t version{};
};

using AsphaltDuellProfileParseResult =
    std::variant<AsphaltDuellProfile, AsphaltDuellProfileError>;

// Exact HUD record index from FUN_0043bc50:
//   (selector / 10 + 0x20) * 5 + selector % 10
// where the caller supplies selector = 10 * league_row + stage_slot.
[[nodiscard]] std::int64_t asphalt_duell_profile_tick_index(
    std::int32_t selector) noexcept;

// Selector value computed by FUN_0041ac40 as 10*[+0x3054] + [+0x3058].
// The ordinary selector table maps league row 0..6 and stage slot 0..4 onto
// course IDs row*5+slot.
[[nodiscard]] std::int32_t asphalt_duell_profile_course_selector(
    std::size_t course_id) noexcept;

[[nodiscard]] std::optional<std::int32_t> asphalt_duell_profile_course_tick(
    const AsphaltDuellProfile& profile, std::size_t course_id) noexcept;

// FUN_0043bc50 converts the signed tick entry to centiseconds with
// entry * 100 / 120 and treats a negative entry as "no record".
[[nodiscard]] std::optional<int> asphalt_duell_profile_best_centis(
    const AsphaltDuellProfile& profile, std::size_t course_id) noexcept;

[[nodiscard]] AsphaltDuellProfileParseResult parse_asphalt_duell_profile(
    std::span<const std::byte> bytes) noexcept;

} // namespace mcr::formats
