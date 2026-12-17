#pragma once

#include "mcr/simulation/deterministic_math.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/fun_rear_pool.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace mcr::simulation {

// FUN_0040f900 scans ascending buckets, newest object first in each.
template<class Entry>
[[nodiscard]] constexpr bool fun_object_precedes(const Entry& a, const Entry& b) noexcept {
    return a.bucket != b.bucket ? a.bucket < b.bucket : a.order > b.order;
}

// Shared allocation and creation chronology for all live world objects.
struct FunObjectClock {
    struct Handle {
        std::size_t slot;
        std::uint64_t order;
        bool evicted;
    };
    std::uint64_t next{};
    FunRearObjectPool pool;
    std::array<std::uint64_t, FunRearObjectPool::capacity> generations{};
    [[nodiscard]] std::uint64_t issue() noexcept { return next++; }
    [[nodiscard]] std::optional<Handle> allocate(const FunRearObjectPool::Placement& placement) noexcept {
        const auto result = pool.allocate(placement);
        if (!result) return std::nullopt;
        const auto order = issue();
        generations[result->slot] = order + 1U;
        return Handle{result->slot, order, result->evicted.has_value()};
    }
    [[nodiscard]] bool owns(std::size_t slot, std::uint64_t order) const noexcept {
        return slot < generations.size() && pool.is_active(slot) && generations[slot] == order + 1U;
    }
    void release(std::size_t slot, std::uint64_t order) noexcept {
        if (owns(slot, order)) {
            pool.release(slot);
            generations[slot] = 0U;
        }
    }
};

// FUN_0040f630 inserts at the head of this spatial bucket. Native fixtures
// outside the world are clamped; original out-of-range insertion is unverified.
[[nodiscard]] inline int fun_object_bucket_index(float x, float half_extent) noexcept {
    if (!(half_extent > 0.0F) || !std::isfinite(half_extent) || !std::isfinite(x)) return 0;
    const double scaled = (static_cast<double>(x) + half_extent) * 64.0 / (2.0 * half_extent);
    if (scaled <= 0.0) return 0;
    if (scaled >= 63.0) return 63;
    return static_cast<int>(scaled);
}

// FUN_0040f900 gathers the bucket range covering the published wheel anchors,
// expanded by the manager's maximum definition radius (0.14f on the pinned build).
[[nodiscard]] inline std::array<int, 2U> fun_object_candidate_window(
    const OriginalVehicleState& car, const OriginalVehicleParameters& params, float half_extent) noexcept {
    if (!(half_extent > 0.0F) || !std::isfinite(half_extent)) return {0, 63};
    auto anchors = car.wheel_positions;
    if (!car.wheel_positions_valid) {
        if (params.model_contact_anchors) {
            anchors = transform_original_vehicle_contact_anchors(car, *params.model_contact_anchors);
        } else {
            const double track = static_cast<double>(params.bounding_radius) * 0.65;
            const double c = dmath::cos(car.yaw), s = dmath::sin(car.yaw);
            const std::array<std::array<double, 2U>, 4U> local{{
                {params.rear_axle_offset, track}, {params.rear_axle_offset, -track},
                {params.front_axle_offset, track}, {params.front_axle_offset, -track}}};
            for (std::size_t i = 0; i < anchors.size(); ++i)
                anchors[i][0] = car.pos_x + local[i][0] * c - local[i][1] * s;
        }
    }
    float min_x = static_cast<float>(anchors[0][0]);
    float max_x = min_x;
    for (const auto& anchor : anchors) {
        const float x = static_cast<float>(anchor[0]);
        if (!std::isfinite(x)) return {0, 63};
        min_x = std::min(min_x, x);
        max_x = std::max(max_x, x);
    }
    constexpr float expansion = 0.14F;
    const auto scaled_index = [half_extent](float x, double offset) {
        const double scaled = (static_cast<double>(x) + half_extent + offset) * 64.0 / (2.0 * half_extent);
        if (scaled <= -1.0) return -1;
        if (scaled >= 64.0) return 64;
        return static_cast<int>(scaled);
    };
    return {std::max(0, scaled_index(min_x, -static_cast<double>(expansion))),
            std::min(63, scaled_index(max_x, static_cast<double>(expansion)))};
}

} // namespace mcr::simulation
