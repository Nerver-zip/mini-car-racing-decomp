#include "mcr/simulation/deterministic_math.hpp"
#include "mcr/simulation/vehicle_attributes.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace mcr::simulation {
namespace {

[[nodiscard]] constexpr double double_from_bits(std::uint64_t bits) noexcept {
    return std::bit_cast<double>(bits);
}

// Observed 8-row x 28-byte table at VA 0x0046c8b0 (file offset 0x6c8b0)
// paired with the 8 IEEE binary64 values in FUN_0044fc20 (RVA 0x4fc20).
inline constexpr std::array<OriginalVehicleAttributes, kOriginalVehicleModelCount>
    kOriginalVehicleTable{{
        {0U, "Micro", "Micro", 5.00f, 9.00f, 0.60f, 0.14f, 15.00f, 70.00f, 3,
         double_from_bits(0x4001202c82b59649ULL)},
        {1U, "Kleinwagen", "Small car", 1.97f, 8.80f, 0.18f, 0.10f, 15.00f,
         70.00f, 3, double_from_bits(0x400432023df048ffULL)},
        {2U, "Straßenkreuzer", "Streetcruiser", 1.70f, 8.00f, 0.10f, 0.08f,
         12.00f, 70.00f, 4, double_from_bits(0x4007d36b4458169eULL)},
        {3U, "Kleinlaster", "Pickup", 3.30f, 13.00f, 0.28f, 0.15f, 20.00f,
         70.00f, 5, double_from_bits(0x400335753993fab9ULL)},
        {4U, "Transporter", "Van", 3.00f, 12.00f, 0.22f, 0.10f, 15.00f, 70.00f,
         5, double_from_bits(0x4004e7e5384c15d4ULL)},
        {5U, "Multi", "Multi", 3.50f, 10.00f, 0.16f, 0.10f, 15.00f, 70.00f, 4,
         double_from_bits(0x400831dd81cfbf64ULL)},
        {6U, "Meloreas", "Meloreas", 3.60f, 11.00f, 0.15f, 0.10f, 13.00f,
         70.00f, 4, double_from_bits(0x40099e6b2e30e129ULL)},
        {7U, "Hengst", "Stallion", 3.80f, 10.00f, 0.12f, 0.10f, 11.00f, 70.00f,
         4, double_from_bits(0x400b98d500246f79ULL)},
    }};

[[nodiscard]] double raw_ui_acceleration_score(
    const OriginalVehicleAttributes& attrs) noexcept {
    // FUN_00402aa6: table[+0x04] / pow(FUN_0044fc20(model) * 0.5, 1.1)
    return static_cast<double>(attrs.raw_acceleration) /
           dmath::pow(attrs.ui_speed_metric * 0.5, 1.1);
}

[[nodiscard]] double normalize_range(double value, double min_val,
                                     double max_val) noexcept {
    if (max_val <= min_val) return 0.0;
    return std::clamp((value - min_val) / (max_val - min_val), 0.0, 1.0);
}

} // namespace

std::optional<OriginalVehicleAttributes>
original_vehicle_attributes(std::size_t model_index) noexcept {
    if (model_index >= kOriginalVehicleTable.size()) {
        return std::nullopt;
    }
    return kOriginalVehicleTable[model_index];
}

std::optional<OriginalVehicleUiStats>
compute_original_vehicle_ui_stats(std::size_t model_index) noexcept {
    if (model_index >= kOriginalVehicleTable.size()) {
        return std::nullopt;
    }

    double min_metric = kOriginalVehicleTable[0].ui_speed_metric;
    double max_metric = min_metric;
    double min_accel = raw_ui_acceleration_score(kOriginalVehicleTable[0]);
    double max_accel = min_accel;
    double min_speed = static_cast<double>(kOriginalVehicleTable[0].drive_power_or_speed);
    double max_speed = min_speed;

    for (std::size_t i = 1U; i < kOriginalVehicleTable.size(); ++i) {
        const auto& row = kOriginalVehicleTable[i];
        min_metric = std::min(min_metric, row.ui_speed_metric);
        max_metric = std::max(max_metric, row.ui_speed_metric);
        const double accel = raw_ui_acceleration_score(row);
        min_accel = std::min(min_accel, accel);
        max_accel = std::max(max_accel, accel);
        const double spd = static_cast<double>(row.drive_power_or_speed);
        min_speed = std::min(min_speed, spd);
        max_speed = std::max(max_speed, spd);
    }

    const auto& selected = kOriginalVehicleTable[model_index];
    return OriginalVehicleUiStats{
        .armor_norm = normalize_range(
            static_cast<double>(selected.armor_units), 3.0, 5.0),
        .traction_norm = normalize_range(
            selected.ui_speed_metric, min_metric, max_metric),
        .acceleration_norm = normalize_range(
            raw_ui_acceleration_score(selected), min_accel, max_accel),
        .speed_norm = normalize_range(
            static_cast<double>(selected.drive_power_or_speed), min_speed,
            max_speed),
    };
}

} // namespace mcr::simulation
