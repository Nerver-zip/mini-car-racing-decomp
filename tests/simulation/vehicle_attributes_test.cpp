#include "mcr/simulation/vehicle_attributes.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    using namespace mcr::simulation;

    assert(!original_vehicle_attributes(kOriginalVehicleModelCount).has_value());
    assert(!compute_original_vehicle_ui_stats(kOriginalVehicleModelCount).has_value());

    const auto micro = original_vehicle_attributes(0U);
    assert(micro.has_value());
    assert(micro->name_en == "Micro");
    assert(micro->drive_power_or_speed == 5.00f);
    assert(micro->raw_acceleration == 9.00f);
    assert(micro->drag_coefficient == 0.60f);
    assert(micro->rolling_resistance == 0.14f);
    assert(micro->steering_sensitivity == 15.00f);
    assert(micro->engine_pitch_parameter == 70.00f);
    assert(micro->armor_units == 3);
    assert(std::abs(micro->ui_speed_metric - 2.1407098972002) < 1e-12);

    const auto cruiser = original_vehicle_attributes(2U);
    assert(cruiser.has_value());
    assert(cruiser->name_en == "Streetcruiser");
    assert(cruiser->drive_power_or_speed == 1.70f);
    assert(cruiser->raw_acceleration == 8.00f);
    assert(cruiser->drag_coefficient == 0.10f);
    assert(cruiser->rolling_resistance == 0.08f);
    assert(cruiser->steering_sensitivity == 12.00f);
    assert(cruiser->armor_units == 4);
    assert(std::abs(cruiser->ui_speed_metric - 2.9782319392569) < 1e-12);

    const auto stallion = original_vehicle_attributes(7U);
    assert(stallion.has_value());
    assert(stallion->name_en == "Stallion");
    assert(stallion->drive_power_or_speed == 3.80f);
    assert(std::abs(stallion->ui_speed_metric - 3.4496250163192) < 1e-12);

    for (std::size_t i = 0U; i < kOriginalVehicleModelCount; ++i) {
        const auto stats = compute_original_vehicle_ui_stats(i);
        assert(stats.has_value());
        assert(stats->armor_norm >= 0.0 && stats->armor_norm <= 1.0);
        assert(stats->traction_norm >= 0.0 && stats->traction_norm <= 1.0);
        assert(stats->acceleration_norm >= 0.0 && stats->acceleration_norm <= 1.0);
        assert(stats->speed_norm >= 0.0 && stats->speed_norm <= 1.0);
    }

    const auto micro_stats = compute_original_vehicle_ui_stats(0U);
    const auto kleinwagen_stats = compute_original_vehicle_ui_stats(1U);
    const auto cruiser_stats = compute_original_vehicle_ui_stats(2U);
    const auto pickup_stats = compute_original_vehicle_ui_stats(3U);
    const auto stallion_stats = compute_original_vehicle_ui_stats(7U);

    assert(micro_stats->armor_norm == 0.0);
    assert(micro_stats->traction_norm == 0.0);
    assert(micro_stats->speed_norm == 1.0);

    assert(cruiser_stats->speed_norm == 0.0);
    assert(cruiser_stats->acceleration_norm == 0.0);
    assert(cruiser_stats->armor_norm == 0.5);

    assert(pickup_stats->armor_norm == 1.0);
    assert(pickup_stats->acceleration_norm == 1.0);
    assert(stallion_stats->traction_norm == 1.0);
    assert(kleinwagen_stats->traction_norm < cruiser_stats->traction_norm);

    std::cout << "vehicle_attributes_test passed\n";
    return 0;
}
