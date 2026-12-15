#pragma once

#include "mcr/core/vehicle_catalog.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

// Static vehicle tables of the hash-pinned executable (SHA-256
// 75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af) used by
// the car selector and garage. Index order is the vehicle model index.
namespace mcr::app {

inline constexpr auto& frontend_vehicle_prices = vehicle_catalog::car_prices;
inline constexpr auto& frontend_vehicle_front_mounts = vehicle_catalog::front_mounts;
inline constexpr auto& frontend_vehicle_equipment = vehicle_catalog::equipment;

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
