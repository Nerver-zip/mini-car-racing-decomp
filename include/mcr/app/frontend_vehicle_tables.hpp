#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

// Static vehicle tables of the hash-pinned executable (SHA-256
// 75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af) used by
// the car selector and garage. Index order is the vehicle model index.
namespace mcr::app {

// Table built by FUN_0044f770 (VA 0x44f770).
inline constexpr std::array<std::int32_t, 8U> frontend_vehicle_prices{
    9800, 10000, 15000, 20000, 27000, 40000, 52000, 64000};

// Table built by FUN_0044f730: front weapon mounts.
inline constexpr std::array<std::uint8_t, 8U> frontend_vehicle_front_mounts{
    1U, 1U, 2U, 3U, 3U, 2U, 2U, 2U};

// FUN_0044f380: [model][category][item]; '1' means the car can mount it.
// Categories: weapons (9 ids), defense (5 used), special (4 used).
inline constexpr std::array<std::array<std::string_view, 3U>, 8U>
    frontend_vehicle_equipment{{
        {"101110000", "010000000", "001000000"},
        {"101110000", "011000000", "101000000"},
        {"101100001", "100000000", "111000000"},
        {"101111001", "111010000", "101100000"},
        {"111111100", "111100000", "110100000"},
        {"110101110", "100110000", "111100000"},
        {"111111110", "111110000", "011000000"},
        {"111010011", "100110000", "010100000"},
    }};

// Display order of the nine weapon ids (bytes stored at selector +0x1888).
inline constexpr std::array<std::uint8_t, 9U> frontend_weapon_order{
    4U, 0U, 3U, 2U, 8U, 6U, 5U, 1U, 7U};

// Garage art bank (DAT id) per weapon list position; matched on captures.
inline constexpr std::array<std::uint16_t, 9U> frontend_weapon_banks{
    159U, 158U, 160U, 165U, 164U, 163U, 162U, 161U, 166U};
inline constexpr std::array<std::uint16_t, 5U> frontend_defense_banks{
    167U, 170U, 171U, 169U, 168U};
inline constexpr std::array<std::uint16_t, 4U> frontend_special_banks{
    175U, 176U, 177U, 178U};
inline constexpr std::uint16_t frontend_motor_bank = 172U;
inline constexpr std::uint16_t frontend_tire_bank = 173U;
inline constexpr std::uint16_t frontend_armor_bank = 174U;
inline constexpr std::uint16_t frontend_first_garage_bank = 158U;

}  // namespace mcr::app
