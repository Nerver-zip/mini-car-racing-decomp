// Exercise the baked contacts with the game's own object pass. The driving
// check favours clean lines and can finish both laps without touching a spill.
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/platform/files.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <variant>

namespace {
namespace sim = mcr::simulation;

void check(const std::filesystem::path &file, bool glue) {
    const auto bytes = mcr::platform::read_file(file, 64U << 20);
    if (!bytes)
        throw std::runtime_error("cannot read course");
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(*bytes);
    const auto *course = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (!course)
        throw std::runtime_error("cannot decode course");
    const auto world = sim::CourseCollisionWorld::from_course_payload(*course);
    const auto &hazards = world.hazards();
    // The painted centre precedes the additional contacts.
    const auto center = std::ranges::find(hazards, glue ? 1U : 0U, &sim::CourseHazard::record_type);
    if (center == hazards.end())
        throw std::runtime_error("missing spill");
    const auto probe = [&](float ahead, float side, bool expected) {
        // Bound the eight measured collision ellipses. Require coverage
        // with the smallest body and a clear outside lane with the largest.
        auto params =
            sim::OriginalVehicleParameters::from_model_index(0, 2, 2, 0, world.course_theme());
        params.bounding_radius = expected ? .045F : .066F;
        params.aspect_scale = params.bounding_radius / (expected ? .089F : .151F);
        sim::OriginalVehicleState car;
        car.pos_x = center->x + ahead * center->dx - side * center->dy;
        car.pos_y = center->y + ahead * center->dy + side * center->dx;
        car.pos_z = center->z;
        car.yaw = std::atan2(center->dy, center->dx);
        car.forward_x = center->dx;
        car.forward_y = center->dy;
        car.current_health = car.max_health = params.max_health;
        if (!sim::step_original_vehicle(car, {}, params, world) ||
            car.glue_active != (glue && expected) ||
            (car.recovery_timer > 0) != (!glue && expected))
            throw std::runtime_error("unexpected contact at longitudinal " + std::to_string(ahead) +
                                     ", lateral " + std::to_string(side));
    };
    for (int i = -11; i <= 11; ++i)
        probe(0, .01F * static_cast<float>(i), true);
    for (float sign : {-1.F, 1.F}) {
        probe(sign * .14F, 0, true);
        probe(sign * .26F, 0, false);
        probe(0, sign * .18F, false);
    }
}
} // namespace

int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    for (int number : {1, 2, 4, 5}) {
        const std::string id = "classic0" + std::to_string(number);
        try {
            check(std::filesystem::path(argv[1]) / (id + ".course"), number == 2 || number == 4);
            std::cout << id << " passed spill contact checks\n";
        } catch (const std::exception &e) {
            std::cerr << id << ": " << e.what() << '\n';
            return 1;
        }
    }
}
