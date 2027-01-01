// The tracks of the experimental league.
#pragma once

#include "kit.hpp"

#include <string>
#include <vector>

namespace studio {

struct Entry {
    int number{}; // of the source file; players never see it
    std::string id, name, theme, concept_;
    int difficulty{}; // 1 easy to 5 hard
    std::string features;
    void (*layout)(Work &){}; // roads and rules
    void (*dress)(Work &){}; // everything that is seen
    void (*prepare)(Work &){}; // fine adjustments to the built road and grid
};
const std::vector<Entry> &catalogue(); // by number, which may have gaps
// Puts a track in the catalogue: `const Register add{{...}};` in its own file.
struct Register {
    explicit Register(Entry entry);
};
inline constexpr const char *league_name = "Off the Road";

// Places by where they are in the picture: u to the right, v away from the
// viewer, both in world units.
inline Knot at_uv(float u, float v, float z = 0, float w = 1, float r = .8F) {
    const float k = std::sqrt(.5F);
    return {(u - v) * k, (u + v) * k, z, w, r};
}
inline P2 uv(float u, float v) {
    const float k = std::sqrt(.5F);
    return {(u - v) * k, (u + v) * k};
}
inline P2 to_uv(P2 p) {
    const float k = std::sqrt(.5F);
    return {(p.x + p.y) * k, (p.y - p.x) * k};
}
inline constexpr float uv_yaw = pi / 4; // turns the picture's right into a world direction

} // namespace studio
