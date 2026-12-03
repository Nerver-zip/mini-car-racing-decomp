#pragma once

#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_refill_placement.hpp"
#include "mcr/simulation/original_object_contact.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace mcr::simulation {

// Definition 10 / interaction kind 22, limited to one local vehicle. The
// caller owns the course and RNG and decides when the session is active.
class FunRefillWorld {
public:
    explicit FunRefillWorld(const CourseCollisionWorld& course) : course_(course) {}

    void reset() { objects_.clear(); }

    void initialize(std::size_t count, std::span<const formats::AsphaltDuellCoursePoint> cars,
                    std::uint32_t& rng) {
        objects_.clear();
        if (count > 600U) count = 600U;
        for (std::size_t i = 0; i < count; ++i) {
            if (auto item = place_fun_refill(course_, cars, rng)) objects_.push_back(*item);
        }
    }

    // Original def 10 uses contact radius 0.05. The recorded world-41 object
    // is raised by 0.01 after placement; other theme offsets remain unverified.
    std::size_t update(const OriginalVehicleState& car, const OriginalVehicleParameters& params,
                       FunRefillState& equipment, std::uint32_t& rng) {
        std::size_t collected = 0;
        for (auto it = objects_.begin(); it != objects_.end();) {
            const auto& p = it->position;
            if (original_object_contact(car, params, p.x, p.y, p.z + 0.01F, 0.05F)) {
                refill_fun_equipment(equipment);
                it = objects_.erase(it);
                ++collected;
            } else {
                ++it;
            }
        }
        const formats::AsphaltDuellCoursePoint position{
            static_cast<float>(car.pos_x), static_cast<float>(car.pos_y), static_cast<float>(car.pos_z)};
        const std::span<const formats::AsphaltDuellCoursePoint> cars(&position, 1U);
        for (std::size_t i = 0; i < collected; ++i) {
            if (auto item = place_fun_refill(course_, cars, rng)) objects_.push_back(*item);
        }
        return collected;
    }

    [[nodiscard]] const std::vector<FunRefillPlacement>& objects() const noexcept { return objects_; }

private:
    const CourseCollisionWorld& course_;
    std::vector<FunRefillPlacement> objects_;
};

} // namespace mcr::simulation
