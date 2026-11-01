#include "mcr/render/catalog_selection.hpp"

#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"

#include <cstdint>

namespace mcr::render {

std::optional<std::size_t>
VehicleCatalogSelection::dat_resource_id() const noexcept {
    return formats::asphalt_duell_vehicle_model_resource_id(model_index_, variant_);
}

bool VehicleCatalogSelection::select_model(std::size_t model_index) noexcept {
    if (model_index >= formats::asphalt_duell_vehicle_model_count) return false;
    model_index_ = model_index;
    return true;
}

bool VehicleCatalogSelection::select_variant(std::int32_t variant) noexcept {
    if (variant < formats::asphalt_duell_default_vehicle_variant ||
        variant >= static_cast<std::int32_t>(formats::asphalt_duell_vehicle_variant_count)) {
        return false;
    }
    variant_ = variant;
    return true;
}

void VehicleCatalogSelection::cycle_model(int direction) noexcept {
    constexpr auto count = static_cast<std::int64_t>(
        formats::asphalt_duell_vehicle_model_count);
    const auto step = static_cast<std::int64_t>(direction) % count;
    auto next = (static_cast<std::int64_t>(model_index_) + step) % count;
    if (next < 0) next += count;
    model_index_ = static_cast<std::size_t>(next);
}

void VehicleCatalogSelection::cycle_variant(int direction) noexcept {
    constexpr auto count = static_cast<std::int64_t>(
        formats::asphalt_duell_vehicle_variant_count);
    const auto current = variant_ < 0 ? std::int64_t{0} : variant_;
    const auto step = static_cast<std::int64_t>(direction) % count;
    auto next = (current + step) % count;
    if (next < 0) next += count;
    variant_ = static_cast<std::int32_t>(next);
}

} // namespace mcr::render
