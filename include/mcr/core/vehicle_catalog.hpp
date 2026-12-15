#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

// Pinned Asphalt Duell catalog. The garage uses list positions for display.
// CPU purchases and saved cars address the same tables by original item ID.
namespace mcr::vehicle_catalog {

// Table built by FUN_0044f770 (VA 0x44f770).
inline constexpr std::array<std::int32_t, 8U> car_prices{
    9800, 10000, 15000, 20000, 27000, 40000, 52000, 64000};

// Table built by FUN_0044f730: front weapon mounts.
inline constexpr std::array<std::uint8_t, 8U> front_mounts{
    1U, 1U, 2U, 3U, 3U, 2U, 2U, 2U};

// FUN_0044f380: [model][category][item]; '1' means the car can mount it.
// Categories: weapons (9 ids), defense (5 used), special (4 used).
inline constexpr std::array<std::array<std::string_view, 3U>, 8U>
    equipment{{
        {"101110000", "010000000", "001000000"},
        {"101110000", "011000000", "101000000"},
        {"101100001", "100000000", "111000000"},
        {"101111001", "111010000", "101100000"},
        {"111111100", "111100000", "110100000"},
        {"110101110", "100110000", "111100000"},
        {"111111110", "111110000", "011000000"},
        {"111010011", "100110000", "010100000"},
    }};

// FUN_0044f080, FUN_0044f1b0 and FUN_0044f240..FUN_0044f360.
inline constexpr std::array front_prices{1200, 4000, 1100, 1000, 750, 3500, 3000, 3500, 1200};
inline constexpr std::array rear_prices{1500, 1200, 1200, 2500, 3500};
inline constexpr std::array special_prices{3300, 4000, 1000, 2000};
using UpgradePrices = std::array<std::int32_t, 5>;
inline constexpr UpgradePrices motor_prices{5000, 6000, 7000, 8000, 9000};
inline constexpr UpgradePrices armor_prices{2000, 2500, 3000, 3500, 4000};
inline constexpr UpgradePrices tire_prices{2500, 3000, 3500, 4000, 4500};
inline constexpr UpgradePrices nitro_prices{2000, 2500, 3000, 3500, 4000};

// 0x41b9b3..ca replaces the candidate level even for an installed rear item.
[[nodiscard]] constexpr std::uint32_t rear_queue_start(std::int32_t id) noexcept {
    return id == 1 || id == 2 ? 3U : 0U;
}

// A restored CPU with up to four installed levels can buy a fresh queue.
// Only the first four IDs have a following price row in the 25-word table.
[[nodiscard]] constexpr std::uint32_t cpu_rear_limit(std::int32_t id) noexcept {
    return id >= 0 && id < 4 ? 4U + (5U - rear_queue_start(id)) : 5U;
}

// FUN_0044f1b0 indexes the flat table at 5 * id + current level. The
// Championship shop and equipment valuation use this same lookup. Never
// read beyond the table for the final ID, even on malformed input.
[[nodiscard]] constexpr std::optional<std::int32_t> rear_price(
    std::int32_t id, std::uint32_t level) noexcept {
    if (id < 0 || static_cast<std::size_t>(id) >= rear_prices.size() ||
        level >= cpu_rear_limit(id)) return std::nullopt;
    return rear_prices[static_cast<std::size_t>(id) + level / 5U];
}

} // namespace mcr::vehicle_catalog
