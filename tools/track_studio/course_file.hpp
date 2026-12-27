// Writes a course in the resource format of the original game.
#pragma once

#include "render.hpp"
#include "track.hpp"

#include <cstddef>
#include <optional>
#include <vector>

namespace studio {

// Which 16-pixel blocks a race can show: a part of the picture around the road.
struct Coverage {
    int width{}, height{};
    std::vector<std::uint8_t> on;
    [[nodiscard]] bool at(int x, int y) const {
        return x >= 0 && y >= 0 && x < width && y < height &&
               on[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                  static_cast<std::size_t>(x)];
    }
};

// Hidden and shaded places, one value per game pixel: 1 shade, 2 hides cars on
// the ground, 4 hides every car.
struct Cover {
    int width{}, height{};
    std::vector<std::uint8_t> code;
    int conflicts{}; // pixels where a car should be both hidden and seen
};
// Whether something hit by a ray stops light and sight: no glass, no paint.
Tracer::Accept solid_only(const Scene &scene);
Cover find_cover(const Scene &scene, const Tracer &tracer, const Track &track, const Camera &camera,
                 const Coverage &coverage);

// Four lamps for red, yellow and green at up to four places.
struct Lamps {
    V red, yellow, green;
};

struct CourseParts {
    const Track &track;
    const Camera &camera;
    const Coverage &coverage;
    const Rgb8 &picture;
    const Cover &cover;
    std::vector<Lamps> lamps;
    int shadow_color{0x404040}; // of the cars
    int detail{64}; // smaller keeps more of the picture
};
std::vector<std::byte> write_course(const CourseParts &parts);

} // namespace studio
