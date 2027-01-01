// The lamps of all eight cars on their bodies, as they are drawn.
#include "mcr/hd/lighting.hpp"
#include "race/assets/dat.hpp"
#include "race/assets/vehicle.hpp"
#include "race/hd/models.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace mcr;
using namespace mcr::app::race;

constexpr double units = 4096.0; // model units in one of the world

double cross(const hd::Point &o, const hd::Point &a, const hd::Point &b) {
    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
}

std::vector<hd::Point> outline(std::vector<hd::Point> points) {
    std::sort(points.begin(), points.end());
    std::vector<hd::Point> hull(2U * points.size());
    std::size_t n = 0U;
    const auto add = [&](const hd::Point &p, std::size_t least) {
        while (n >= least && cross(hull[n - 2U], hull[n - 1U], p) <= 0.0) --n;
        hull[n++] = p;
    };
    for (const auto &p : points) add(p, 2U);
    const auto lower = n + 1U;
    for (std::size_t i = points.size() - 1U; i-- > 0U;) add(points[i], lower);
    hull.resize(n - 1U);
    return hull;
}

// Pixels from a point to the outside of the outline; zero inside of it.
double outside(const std::vector<hd::Point> &hull, const hd::Point &p) {
    double most = 0.0;
    for (std::size_t i = 0U; i < hull.size(); ++i) {
        const auto &a = hull[i], &b = hull[(i + 1U) % hull.size()];
        const double edge = std::hypot(b[0] - a[0], b[1] - a[1]);
        if (edge > 0.0) most = std::max(most, -cross(a, b, p) / edge);
    }
    return most;
}

} // namespace

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    try {
        DatFile dat(argv[1]);
        std::array<float, 8U> height{};
        double worst = 0.0;
        for (std::size_t model = 0U; model < 8U; ++model) {
            const auto car = load_vehicle(dat, model, 0, std::nullopt);
            if (!car.prepared_race_body_source) throw std::runtime_error("a car without a body");
            const auto &body = car.prepared_race_body_source->prepared_vertices;
            const auto rig = hd::vehicle_light_rig(car.model, body, car.mesh.faces);
            height[model] = rig.headlights[0][2];
            // The light on the road starts before the whole car and low above the road.
            const auto front = std::max_element(
                body.vertices.begin(), body.vertices.end(),
                [](const auto &a, const auto &b) { return a.y < b.y; });
            if (rig.beams[0][1] <= front->y / units || rig.fill[1] <= rig.beams[0][1])
                throw std::runtime_error("a beam starts inside its car");
            if (rig.beams[0][2] < 0.03F || rig.fill[2] > 0.12F)
                throw std::runtime_error("a beam starts too low or too high for the road");
            for (int turn = 0; turn < 24; ++turn) {
                CarPose pose;
                pose.heading = turn * std::numbers::pi / 12.0;
                pose.pitch = 0.2 * (turn % 3 - 1), pose.roll = 0.1 * (turn % 5 - 2);
                std::vector<hd::Point> drawn;
                for (const auto &v : body.vertices)
                    drawn.push_back(car_point(pose, {v.x / units, v.y / units, v.z / units}));
                const auto hull = outline(std::move(drawn));
                for (const auto &lamps : {rig.headlights, rig.taillights})
                    for (const auto &lamp : lamps)
                        worst = std::max(worst, outside(hull, car_point(pose, {lamp[0], lamp[1],
                                                                               lamp[2]})));
            }
        }
        std::cout << "lamps leave the drawn cars by " << worst << " pixels at most\n";
        if (worst > 1.0) throw std::runtime_error("a lamp is beside its car");
        if (height[3] <= height[6])
            throw std::runtime_error("the pickup's lamps are higher than those of the low Meloreas");
    } catch (const std::exception &error) {
        std::cerr << "car lamp test failed: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
