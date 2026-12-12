#pragma once

#include "mcr/simulation/fun_refill_placement.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace mcr::simulation {

struct FunInitialPickup {
    FunRefillPlacement placement;
    std::uint8_t definition{}; // 9 = repair, 10 = ammunition
    std::uint64_t creation_order{};
    std::size_t pool_slot{600U};
};

// FUN_00421920 creates definition 9 before 10 in Deathmatch/CTF; Keep
// uses only definition 10. Candidates are rejected near
// participants or already-created objects. The original retries indefinitely;
// the native bound avoids hanging on malformed or fully occupied geometry.
[[nodiscard]] inline std::vector<FunInitialPickup> initial_fun_pickups(
    const CourseCollisionWorld& world,
    std::span<const formats::AsphaltDuellCoursePoint> cars,
    std::uint32_t& rng, bool keep_flag, PickupObserver observer = {}) {
    std::vector<FunInitialPickup> result;
    const auto per_type = initial_fun_refill_count(world, keep_flag);
    result.reserve(std::min(per_type * 2U, std::size_t{600}));
    const auto near = [](const auto& a, const auto& b) {
        const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
        return std::abs(dz) < 0.15F && dx * dx + dy * dy < 1.0F;
    };
    for (std::uint8_t definition : {std::uint8_t{9}, std::uint8_t{10}}) {
        if (keep_flag && definition == 9U) continue;
        for (std::size_t i = 0; i < per_type; ++i) {
            if (result.size() >= 600U) return result;
            bool placed = false;
            for (unsigned attempt = 0; attempt < 4096U; ++attempt) {
                const auto candidate = place_fun_refill(world, {}, rng, observer);
                if (!candidate) continue;
                bool occupied = false;
                for (const auto& car : cars) occupied |= near(candidate->position, car);
                for (const auto& item : result) {
                    auto prior = item.placement.position;
                    if (item.definition == 10U) prior.z += 0.01F;
                    occupied |= near(candidate->position, prior);
                }
                if (!occupied) {
                    result.push_back({*candidate, definition, 0U});
                    placed = true;
                    break;
                }
            }
            if (!placed) return result;
        }
    }
    return result;
}

} // namespace mcr::simulation
