#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>

namespace {

constexpr std::array<std::array<std::size_t, 13>, 8> expected_ids{{
    {{266, 267, 268, 269, 270, 271, 272, 273, 274, 275, 276, 277, 278}},
    {{279, 280, 281, 282, 283, 284, 285, 286, 287, 288, 289, 290, 291}},
    {{253, 254, 255, 256, 257, 258, 259, 260, 261, 262, 263, 264, 265}},
    {{292, 293, 294, 295, 296, 297, 298, 299, 300, 301, 302, 303, 304}},
    {{305, 306, 307, 308, 309, 310, 311, 312, 313, 314, 315, 316, 317}},
    {{344, 345, 346, 347, 348, 349, 350, 351, 352, 353, 354, 355, 356}},
    {{318, 319, 320, 321, 322, 323, 324, 325, 326, 327, 328, 329, 330}},
    {{331, 332, 333, 334, 335, 336, 337, 338, 339, 340, 341, 342, 343}},
}};

int fail(const char* message) {
    std::cerr << "FAIL: " << message << '\n';
    return 1;
}

} // namespace

int main() {
    using mcr::formats::asphalt_duell_default_vehicle_variant;
    using mcr::formats::asphalt_duell_vehicle_model_count;
    using mcr::formats::asphalt_duell_vehicle_model_resource_id;
    using mcr::formats::asphalt_duell_vehicle_variant_count;

    if (asphalt_duell_vehicle_model_count != expected_ids.size() ||
        asphalt_duell_vehicle_variant_count != expected_ids.front().size()) {
        return fail("the recovered vehicle lookup dimensions changed");
    }

    for (std::size_t model = 0; model < expected_ids.size(); ++model) {
        const auto default_id = asphalt_duell_vehicle_model_resource_id(
            model, asphalt_duell_default_vehicle_variant);
        if (!default_id || *default_id != expected_ids[model][0]) {
            return fail("default variant did not select the model row's first resource");
        }

        for (std::size_t variant = 0; variant < expected_ids[model].size(); ++variant) {
            const auto resource_id = asphalt_duell_vehicle_model_resource_id(
                model, static_cast<std::int32_t>(variant));
            if (!resource_id || *resource_id != expected_ids[model][variant]) {
                return fail("model/variant selection returned the wrong DAT resource ID");
            }
        }
    }

    if (asphalt_duell_vehicle_model_resource_id(expected_ids.size(), 0) ||
        asphalt_duell_vehicle_model_resource_id(0, -2) ||
        asphalt_duell_vehicle_model_resource_id(0,
            static_cast<std::int32_t>(expected_ids.front().size()))) {
        return fail("an input outside the observed lookup table was accepted");
    }

    return 0;
}
