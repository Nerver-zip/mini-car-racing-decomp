#pragma once

#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_initial_pickups.hpp"
#include "mcr/simulation/original_object_contact.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace mcr::simulation {

// Definitions 9 and 10 / interaction kinds 21 and 22, for one local vehicle.
// The caller owns the course and RNG and decides when the session is active.
class FunRefillWorld {
public:
    explicit FunRefillWorld(const CourseCollisionWorld& course) : course_(course) {}

    void reset() { objects_.clear(); armor_collected_ = 0U; }

    void initialize(std::size_t count, std::span<const formats::AsphaltDuellCoursePoint> cars,
                    std::uint32_t& rng) {
        objects_.clear();
        if (count > 600U) count = 600U;
        for (std::size_t i = 0; i < count; ++i) {
            if (auto item = place_fun_refill(course_, cars, rng)) objects_.push_back({*item, 10U});
        }
    }

    void initialize_original(std::span<const formats::AsphaltDuellCoursePoint> cars,
                             std::uint32_t& rng, bool keep_flag) {
        objects_ = initial_fun_pickups(course_, cars, rng, keep_flag);
        armor_collected_ = 0U;
    }

    // Both pickups use contact radius 0.05. The recorded world-41 ammo
    // object is raised by 0.01 after placement; other themes remain unverified.
    std::size_t update(OriginalVehicleState& car, const OriginalVehicleParameters& params,
                       FunRefillState& equipment, std::uint32_t& rng) {
        std::size_t collected = 0;
        std::size_t ammo_collected = 0;
        armor_collected_ = 0;
        for (auto it = objects_.begin(); it != objects_.end();) {
            const auto& p = it->placement.position;
            const float z = p.z + (it->definition == 10U ? 0.01F : 0.0F);
            if (original_object_contact(car, params, p.x, p.y, z, 0.05F)) {
                if (it->definition == 9U) {
                    car.current_health = car.max_health;
                    ++armor_collected_;
                } else {
                    refill_fun_equipment(equipment);
                    ++ammo_collected;
                }
                it = objects_.erase(it);
                ++collected;
            } else {
                ++it;
            }
        }
        const formats::AsphaltDuellCoursePoint position{
            static_cast<float>(car.pos_x), static_cast<float>(car.pos_y), static_cast<float>(car.pos_z)};
        const std::span<const formats::AsphaltDuellCoursePoint> cars(&position, 1U);
        for (const auto [definition, count] :
             {std::pair{std::uint8_t{9}, armor_collected_},
              std::pair{std::uint8_t{10}, ammo_collected}}) {
            for (std::size_t i = 0; i < count; ++i) {
                if (auto item = place_fun_refill(course_, cars, rng))
                    objects_.push_back({*item, definition});
            }
        }
        return collected;
    }

    [[nodiscard]] const std::vector<FunInitialPickup>& objects() const noexcept { return objects_; }
    [[nodiscard]] std::size_t armor_collected() const noexcept { return armor_collected_; }

private:
    const CourseCollisionWorld& course_;
    std::vector<FunInitialPickup> objects_;
    std::size_t armor_collected_{};
};

} // namespace mcr::simulation
