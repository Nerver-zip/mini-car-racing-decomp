#pragma once

#include "mcr/simulation/fun_gameplay_rng.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace mcr::simulation {

// FUN_004200d9..0x42018a allocates definitions 6, 7, 8 and 12 for
// course record kinds 0, 1, 2 and 5. Their captured descriptors have
// +0x1cc == 0: FUN_0040f630 calls the shared cosmetic RNG at 0x40f839
// even when the frame count is zero. Pool saturation/eviction is not
// reconstructed here; reject that case without advancing the stream.
[[nodiscard]] inline bool advance_original_course_object_rng(
    std::span<const CourseHazard> hazards, std::size_t existing_objects,
    std::uint32_t& rng) noexcept {
    std::size_t count = 0U;
    for (const auto& hazard : hazards)
        if (hazard.record_type == 0U || hazard.record_type == 1U ||
            hazard.record_type == 2U || hazard.record_type == 5U) ++count;
    if (existing_objects > 600U || count > 600U - existing_objects) return false;
    for (std::size_t i = 0U; i < count; ++i) (void)next_fun_cosmetic_random(rng);
    return true;
}

} // namespace mcr::simulation
