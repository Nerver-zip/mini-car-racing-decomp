#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace mcr::simulation {

inline constexpr std::size_t kOriginalVehicleModelCount = 8U;

// Static per-model attribute record recovered from AsphaltDuell.exe
// (SHA-256 75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af)
// table at VA 0x0046c8b0 (28-byte stride via FUN_0044edf0, consumed by
// FUN_00407ce0) and UI stat metric table in FUN_0044fc20.
struct OriginalVehicleAttributes {
    std::size_t model_index{};
    std::string_view name_de;
    std::string_view name_en;
    float drive_power_or_speed{};   // +0x00 -> driver +0x848 (double)
    float raw_acceleration{};       // +0x04 -> driver +0x868 (float)
    float drag_coefficient{};       // +0x08 -> driver +0x850 (double)
    float rolling_resistance{};     // +0x0c -> driver +0x858 (double)
    float steering_sensitivity{};   // +0x10 -> driver +0x86c (float)
    float engine_pitch_parameter{}; // +0x14 -> driver +0xaac (int32)
    std::int32_t armor_units{};     // +0x18 -> driver +0x904 (20 * armor)
    double ui_speed_metric{};       // FUN_0044fc20(model_index)
};

// Normalized [0, 1] UI gauge values computed by FUN_00401a80 / FUN_004029ae
// for the vehicle selection screen.
struct OriginalVehicleUiStats {
    double armor_norm{};
    double traction_norm{};
    double acceleration_norm{};
    double speed_norm{};
};

[[nodiscard]] std::optional<OriginalVehicleAttributes>
original_vehicle_attributes(std::size_t model_index) noexcept;

[[nodiscard]] std::optional<OriginalVehicleUiStats>
compute_original_vehicle_ui_stats(std::size_t model_index) noexcept;

} // namespace mcr::simulation
