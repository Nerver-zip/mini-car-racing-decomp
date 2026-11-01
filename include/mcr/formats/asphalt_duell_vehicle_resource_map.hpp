#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

namespace mcr::formats {

inline constexpr std::size_t asphalt_duell_vehicle_model_count = 8;
inline constexpr std::size_t asphalt_duell_vehicle_variant_count = 13;
inline constexpr std::int32_t asphalt_duell_default_vehicle_variant = -1;

// Resolves the model/variant lookup observed in Asphalt Duell's per-driver
// initialization path. Variant -1 selects the row's default resource.
// Inputs outside the observed table are rejected instead of indexing past it.
[[nodiscard]] std::optional<std::size_t>
asphalt_duell_vehicle_model_resource_id(std::size_t model_index,
                                        std::int32_t variant) noexcept;

} // namespace mcr::formats
