#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"

#include <array>

namespace mcr::formats {
namespace {

using ResourceRow = std::array<std::size_t,
                               asphalt_duell_vehicle_variant_count>;

// Values read from DAT_0046c9c4. The native lookup lays these out as
// model_index * 13 + variant_offset.
inline constexpr std::array<ResourceRow,
                            asphalt_duell_vehicle_model_count> resource_ids{{
    ResourceRow{266, 267, 268, 269, 270, 271, 272, 273, 274, 275, 276, 277, 278},
    ResourceRow{279, 280, 281, 282, 283, 284, 285, 286, 287, 288, 289, 290, 291},
    ResourceRow{253, 254, 255, 256, 257, 258, 259, 260, 261, 262, 263, 264, 265},
    ResourceRow{292, 293, 294, 295, 296, 297, 298, 299, 300, 301, 302, 303, 304},
    ResourceRow{305, 306, 307, 308, 309, 310, 311, 312, 313, 314, 315, 316, 317},
    ResourceRow{344, 345, 346, 347, 348, 349, 350, 351, 352, 353, 354, 355, 356},
    ResourceRow{318, 319, 320, 321, 322, 323, 324, 325, 326, 327, 328, 329, 330},
    ResourceRow{331, 332, 333, 334, 335, 336, 337, 338, 339, 340, 341, 342, 343},
}};

} // namespace

std::optional<std::size_t> asphalt_duell_vehicle_model_resource_id(
    std::size_t model_index, std::int32_t variant) noexcept {
    if (model_index >= resource_ids.size() ||
        variant < asphalt_duell_default_vehicle_variant ||
        variant >= static_cast<std::int32_t>(asphalt_duell_vehicle_variant_count)) {
        return std::nullopt;
    }

    const auto variant_index =
        variant == asphalt_duell_default_vehicle_variant
            ? std::size_t{0}
            : static_cast<std::size_t>(variant);
    return resource_ids[model_index][variant_index];
}

} // namespace mcr::formats
