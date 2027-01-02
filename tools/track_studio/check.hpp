// Reads a finished course with the game's own decoders.
#pragma once

#include "course_file.hpp"

#include "mcr/simulation/original_physics.hpp"

#include <span>
#include <string>
#include <vector>

namespace studio {

// The most faces that a query around a car returns. Throws when the game would
// have to leave some out: cars would then fall through the road.
std::size_t most_faces(const mcr::simulation::CourseCollisionWorld &world, float extent);

// Places where one road passes in front of another for the viewer.
struct Overpasses {
    int under{}, shown{}; // on the road behind, and those where a car would show
    int over{}, lost{}; // on the road in front, and those where a car would vanish
    [[nodiscard]] bool good() const { return shown * 20 <= under && lost * 6 <= over; }
};
Overpasses overpasses(const mcr::simulation::CourseCollisionWorld &world,
                      std::span<const std::byte> course);

// Places where scenery stands on a road or covers it, up to the height of a car:
// the game lets cars drive through it, and hides them behind it.
std::vector<std::string> obstacles(const Track &track, const Scene &scene, const Tracer &tracer);

// The longest stretch of every road where scenery or a bridge hides a car from the viewer, on the
// middle or on one side, if it is longer than `most` units. A slow car needs a second for those.
std::vector<std::string> hidden_stretches(const Track &track, const Scene &scene,
                                          const Tracer &tracer, float most = 2);

// The smallest height between a car in the air and a road that crosses its own. Within
// about a car's height of a bridge the game puts a car on top of it, where it gets stuck.
struct Flyby {
    float gap{9.F}, speed{};
    V car;
};
Flyby closest_flyby(const Track &track, const Road &road);

// Throws when the game could not load the course, and prints how close the
// stored picture is to the one that was rendered.
void check_course(std::span<const std::byte> course, const Rgb8 &picture, const Coverage &coverage);

} // namespace studio
