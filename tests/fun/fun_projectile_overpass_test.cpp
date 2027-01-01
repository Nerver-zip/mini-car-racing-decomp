// Shots where one road crosses another. The original lists the faces of the upper road last
// and starts every shot on layer 0. Track Studio keeps no order between roads, so on its
// courses a shot starts on the road of its car and follows the highest road under it.

#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <utility>
#include <vector>

using namespace mcr::simulation;

namespace {

int failures = 0;
void check(bool ok, const char *what) {
    if (ok) return;
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
}

enum class Listed { bridge_first, bridge_last };

constexpr float bridge_height = 0.5F;

// A road along x on layer 0 and a bridge along y on layer 1, both one unit wide.
CourseCollisionWorld crossing(Listed order, bool track_studio) {
    std::vector<mcr::formats::AsphaltDuellCoursePoint> points;
    std::vector<CourseTriangleFace> faces;
    const auto road = [&](float x, float y, float z, std::int8_t layer) {
        const auto v = static_cast<std::int16_t>(points.size());
        const auto f = static_cast<std::int16_t>(faces.size());
        points.insert(points.end(), {{-x, -y, z}, {x, -y, z}, {x, y, z}, {-x, y, z}});
        const auto add = [&](std::int16_t b, std::int16_t c, std::array<std::int16_t, 3> beside) {
            CourseTriangleFace face{};
            face.vertices = {v, b, c};
            face.neighbors = beside;
            face.layer = layer;
            faces.push_back(face);
        };
        const auto at = [&](int i) { return static_cast<std::int16_t>(v + i); };
        add(at(3), at(2), {-1, -1, static_cast<std::int16_t>(f + 1)});
        add(at(2), at(1), {f, -1, -1});
    };
    if (order == Listed::bridge_first) road(0.5F, 4.0F, bridge_height, 1);
    road(4.0F, 0.5F, 0.0F, 0);
    if (order == Listed::bridge_last) road(0.5F, 4.0F, bridge_height, 1);
    auto world = CourseCollisionWorld::from_triangles(std::move(points), std::move(faces));
    world.set_track_studio_course(track_studio);
    return world;
}

OriginalVehicleState car_at(double x, double y, double z, double yaw, int layer) {
    OriginalVehicleState car{};
    car.pos_x = x, car.pos_y = y, car.pos_z = car.ground_z = z;
    car.yaw = yaw, car.forward_x = std::cos(yaw), car.forward_y = std::sin(yaw);
    car.current_layer = layer, car.current_health = car.max_health = 1000;
    return car;
}

constexpr double along_bridge = 1.5707963267948966;

struct Flight {
    bool across{};         // came out at the other side of the crossing
    bool kept_its_road{};  // all the way
};

class Gun {
public:
    Gun(const CourseCollisionWorld &course, std::int32_t weapon) : shots_(course) {
        params_.bounding_radius = 0.005F;
        params_.aspect_scale = 1.0F;
        shots_.reset({weapon, -1, -1});
    }
    Flight fire(OriginalVehicleState car) {
        FunRefillState ammo{};
        ammo.front[0].remaining = 1U;
        const auto road = car.current_layer;
        Flight flight{false, true};
        bool fired = false; // the machine gun waits for its cadence
        for (int tick = 0; tick < 600; ++tick) {
            shots_.update(car, params_, 0.09F, ammo, {!fired, false, false},
                          {tick == 0, false, false});
            fired |= !shots_.shots().empty();
            if (fired && shots_.shots().empty()) break;
            for (const auto &shot : shots_.shots()) {
                const auto &p = shot.motion.position;
                flight.kept_its_road &= shot.layer == road && std::abs(p.z - car.pos_z) < 0.1;
                flight.across |= (road ? p.y : p.x) > 1.0F;
            }
        }
        return flight;
    }

private:
    FunFrontProjectileWorld shots_;
    OriginalVehicleParameters params_{};
};

void shots_stay_on_the_road_they_were_fired_on() {
    for (const auto order : {Listed::bridge_first, Listed::bridge_last}) {
        const auto world = crossing(order, true);
        for (const std::int32_t weapon : {0, 1, 2, 3, 4, 5, 6, 7, 8}) {
            const auto over = Gun(world, weapon).fire(car_at(0, -1, bridge_height, along_bridge, 1));
            check(over.across && over.kept_its_road, "a shot crosses on the bridge");
            const auto under = Gun(world, weapon).fire(car_at(-1, 0, 0, 0, 0));
            check(under.across && under.kept_its_road, "a shot passes under the bridge");
        }
    }
}

void original_courses_keep_their_rule() {
    const auto car = car_at(0, -1, bridge_height, along_bridge, 1);
    const auto listed_last = crossing(Listed::bridge_last, false);
    const auto good = Gun(listed_last, 3).fire(car);
    check(good.across && good.kept_its_road, "the order of the originals keeps a shot on the bridge");
    const auto listed_first = crossing(Listed::bridge_first, false);
    check(!Gun(listed_first, 3).fire(car).kept_its_road,
          "the last face below the shot wins on an original course");
}

// The shot of a standing car needs several steps to cross the edge of the road below, which
// lies 0.005 ahead of the muzzle. Its slot remembers the height of the bridge.
void a_shot_ignores_the_edges_of_the_road_below() {
    const auto there = car_at(0, -0.595, bridge_height, along_bridge, 1);
    for (const bool track_studio : {true, false}) {
        const auto world = crossing(Listed::bridge_last, track_studio);
        Gun gun(world, 3);
        check(gun.fire(car_at(0, 1, bridge_height, along_bridge, 1)).across, "the first shot flies");
        check(gun.fire(there).across == track_studio,
              track_studio ? "the edge of the road below does not stop a shot"
                           : "an original course tests the first step on layer 0");
    }
}

void the_ground_query_finds_the_road_by_height() {
    for (const auto order : {Listed::bridge_first, Listed::bridge_last}) {
        const auto world = crossing(order, true);
        const auto layer_at = [&](float z) {
            return original_projectile_ground(world, {0, 0, z}, {0.01F, 0, z}).layer;
        };
        check(layer_at(0.53F) == 1, "above the bridge");
        check(layer_at(0.48F) == 1, "one step into a rising bridge");
        check(layer_at(0.40F) == 0, "between the roads");
        check(layer_at(-0.20F) == 0, "under both roads, the lower one is nearer");
    }
}

} // namespace

int main() {
    shots_stay_on_the_road_they_were_fired_on();
    original_courses_keep_their_rule();
    a_shot_ignores_the_edges_of_the_road_below();
    the_ground_query_finds_the_road_by_height();
    return failures ? 1 : 0;
}
