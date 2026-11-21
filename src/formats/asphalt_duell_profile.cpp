#include "mcr/formats/asphalt_duell_profile.hpp"

namespace mcr::formats {
namespace {

[[nodiscard]] std::uint32_t read_u32_le(std::span<const std::byte> bytes,
                                        std::size_t offset) noexcept {
    const auto b0 = std::to_integer<std::uint32_t>(bytes[offset]);
    const auto b1 = std::to_integer<std::uint32_t>(bytes[offset + 1]);
    const auto b2 = std::to_integer<std::uint32_t>(bytes[offset + 2]);
    const auto b3 = std::to_integer<std::uint32_t>(bytes[offset + 3]);
    return b0 | (b1 << 8U) | (b2 << 16U) | (b3 << 24U);
}

[[nodiscard]] std::int32_t read_i32_le(std::span<const std::byte> bytes,
                                       std::size_t offset) noexcept {
    return static_cast<std::int32_t>(read_u32_le(bytes, offset));
}

} // namespace

std::optional<std::int32_t> AsphaltDuellProfile::tick(
    std::size_t index) const noexcept {
    if (index >= ticks.size()) return std::nullopt;
    return ticks[index];
}

std::int64_t asphalt_duell_profile_tick_index(
    std::int32_t selector) noexcept {
    // x86 IDIV truncates toward zero; the original adds the sign bit after
    // the magic-number shift to reproduce that truncation.
    const auto quotient = static_cast<std::int64_t>(selector) / 10;
    const auto remainder = static_cast<std::int64_t>(selector) % 10;
    return (quotient + 0x20) * 5 + remainder;
}

std::int32_t asphalt_duell_profile_course_selector(
    std::size_t course_id) noexcept {
    const auto row = course_id / 5U;
    const auto slot = course_id % 5U;
    return static_cast<std::int32_t>(10U * row + slot);
}

std::optional<std::int32_t> asphalt_duell_profile_course_tick(
    const AsphaltDuellProfile& profile, std::size_t course_id) noexcept {
    if (course_id >= asphalt_duell_profile_course_count) return std::nullopt;
    const auto selector = asphalt_duell_profile_course_selector(course_id);
    const auto index = asphalt_duell_profile_tick_index(selector);
    if (index < 0 ||
        static_cast<std::uint64_t>(index) >= profile.ticks.size()) {
        return std::nullopt;
    }
    return profile.ticks[static_cast<std::size_t>(index)];
}

std::optional<int> asphalt_duell_profile_best_centis(
    const AsphaltDuellProfile& profile, std::size_t course_id) noexcept {
    const auto tick = asphalt_duell_profile_course_tick(profile, course_id);
    if (!tick || *tick < 0) return std::nullopt;
    return static_cast<int>(static_cast<std::int64_t>(*tick) * 100 / 120);
}

AsphaltDuellProfileParseResult parse_asphalt_duell_profile(
    std::span<const std::byte> bytes) noexcept {
    if (bytes.size() < asphalt_duell_profile_size) {
        return AsphaltDuellProfileError{
            AsphaltDuellProfileErrorCode::too_small, 0U};
    }
    const auto version =
        read_u32_le(bytes, asphalt_duell_profile_version_offset);
    if (version != asphalt_duell_profile_version) {
        return AsphaltDuellProfileError{
            AsphaltDuellProfileErrorCode::unsupported_version, version};
    }

    AsphaltDuellProfile profile;
    profile.version = version;
    for (std::size_t i = 0; i < asphalt_duell_profile_tick_count; ++i) {
        profile.ticks[i] = read_i32_le(
            bytes, asphalt_duell_profile_tick_table_offset + i * 4U);
    }
    return profile;
}

} // namespace mcr::formats
