#include "mcr/simulation/fun_refill_world.hpp"
#include "mcr/simulation/race_driver.hpp"
#include "mcr/simulation/versus_results.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

using namespace mcr::simulation;

namespace {

int failures{};

void check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        ++failures;
    }
}

CourseCollisionWorld square_course() {
    using Point = mcr::formats::AsphaltDuellCoursePoint;
    std::vector<Point> vertices{{-5.0F, -5.0F, 0.0F}, {5.0F, -5.0F, 0.0F},
                                {5.0F, 5.0F, 0.0F}, {-5.0F, 5.0F, 0.0F}};
    std::vector<CourseTriangleFace> faces(2U);
    faces[0].vertices = {0, 1, 2};
    faces[1].vertices = {0, 2, 3};
    return CourseCollisionWorld::from_triangles(std::move(vertices), std::move(faces), 10.0F);
}

FunInitialPickup money_at(float x = 0.0F, float y = 0.0F, float z = 0.0F) {
    FunInitialPickup pickup{};
    pickup.placement.position = {x, y, z};
    pickup.definition = 5U;
    return pickup;
}

bool within_placement_clearance(const mcr::formats::AsphaltDuellCoursePoint& a,
                                const mcr::formats::AsphaltDuellCoursePoint& b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::abs(dz) < 0.15F && dx * dx + dy * dy < 1.0F;
}

struct GridTargets {
    std::array<OriginalVehicleState, 8U> cars{};
    std::array<OriginalVehicleParameters, 8U> parameters{};
    std::array<FunRefillState, 8U> equipment{};
    std::vector<FunRefillWorld::Target> targets;

    GridTargets() {
        targets.reserve(cars.size());
        for (std::size_t i = 0; i < cars.size(); ++i) {
            cars[i].fun_self_index = static_cast<std::int32_t>(i);
            targets.push_back({static_cast<std::uint8_t>(i), cars[i], parameters[i], equipment[i]});
        }
    }

    void put_all_at(float x, float y, float z) {
        for (auto& car : cars) {
            car.car_active = true;
            car.pos_x = x;
            car.pos_y = y;
            car.pos_z = z;
        }
    }

    void put_away(std::size_t i) {
        cars.at(i).pos_x = 4.0;
        cars.at(i).pos_y = 4.0;
        cars.at(i).pos_z = 0.0;
    }
};

void test_shared_eight_row_placement() {
    using Point = mcr::formats::AsphaltDuellCoursePoint;
    const auto course = square_course();
    std::array<Point, 7U> first_seven{};
    for (std::size_t i = 0; i < first_seven.size(); ++i)
        first_seven[i] = {30.0F + static_cast<float>(i), 30.0F, 0.0F};

    constexpr std::uint32_t seed = 10000U;
    FunRefillWorld seven_world(course);
    auto rng_without_eighth = seed;
    seven_world.initialize_versus(first_seven, rng_without_eighth);
    const auto seven_rows = seven_world.objects();
    const auto money_count = static_cast<std::size_t>(std::count_if(
        seven_rows.begin(), seven_rows.end(), [](const auto& pickup) {
            return pickup.definition == 5U;
        }));
    const auto repair_count = static_cast<std::size_t>(std::count_if(
        seven_rows.begin(), seven_rows.end(), [](const auto& pickup) {
            return pickup.definition == 9U;
        }));
    check(pickup_surface_area(course) == 100.0F && money_count == 15U && repair_count == 10U,
          "circuit table places floor(area * .15) money and floor(area * .10) repair pickups");
    check(std::none_of(seven_rows.begin(), seven_rows.end(), [](const auto& pickup) {
              return pickup.definition == 10U;
          }), "circuit table does not place Fun ammunition pickups");

    const auto money = std::find_if(seven_rows.begin(), seven_rows.end(), [](const auto& pickup) {
        return pickup.definition == 5U;
    });
    check(money != seven_rows.end(), "fixture produced a money pickup to use as an eighth-row blocker");
    if (money == seven_rows.end()) return;

    std::array<Point, 8U> all_rows{};
    std::copy(first_seven.begin(), first_seven.end(), all_rows.begin());
    all_rows[7] = money->placement.position;
    FunRefillWorld eight_world(course);
    auto rng_with_eighth = seed;
    eight_world.initialize_versus(all_rows, rng_with_eighth);
    const auto eight_rows = eight_world.objects();
    check(std::none_of(eight_rows.begin(), eight_rows.end(), [&](const auto& pickup) {
              return within_placement_clearance(pickup.placement.position, all_rows[7]);
          }), "the eighth grid row blocks money and repair placement within the car exclusion radius");
}

void test_shared_eight_row_consumption_and_eligibility() {
    const auto course = CourseCollisionWorld::flat_plane(10.0F);
    FunRefillWorld pickups(course);
    GridTargets grid;
    grid.put_all_at(0.0F, 0.0F, 0.0F);

    pickups.probe_set_objects({money_at()});
    const auto contested = pickups.collect(grid.targets);
    check(contested.event_zero == 1U && contested.participants == std::vector<std::uint8_t>{0U},
          "simultaneous overlap is awarded once to the first row in shared grid order");
    check(pickups.objects().empty(), "the contested money pickup is consumed after its first claimant");
    check(pickups.collect(grid.targets).event_zero == 0U,
          "a later visit cannot collect an already-consumed money pickup");

    pickups.probe_set_objects({money_at()});
    for (std::size_t i = 0; i < grid.cars.size(); ++i) grid.put_away(i);
    grid.cars[7].pos_x = 0.0;
    grid.cars[7].pos_y = 0.0;
    const auto cpu = pickups.collect(grid.targets);
    check(cpu.event_zero == 1U && cpu.participants == std::vector<std::uint8_t>{7U},
          "an active CPU in the eighth row can collect the shared money pickup");

    pickups.probe_set_objects({money_at()});
    grid.cars[0].car_active = false;
    grid.cars[0].pos_x = 0.0;
    grid.cars[0].pos_y = 0.0;
    grid.cars[1].car_active = true;
    grid.cars[1].pos_x = 0.0;
    grid.cars[1].pos_y = 0.0;
    const auto active_cpu = pickups.collect(grid.targets);
    check(active_cpu.event_zero == 1U &&
              active_cpu.participants == std::vector<std::uint8_t>{1U},
          "inactive human is skipped and the next active CPU receives the pickup");
}

void test_near_miss_permanent_consumption_and_event_award() {
    const auto course = CourseCollisionWorld::flat_plane(10.0F);
    FunRefillWorld pickups(course);
    OriginalVehicleState car;
    car.fun_self_index = 0;
    car.pos_x = 0.20;
    OriginalVehicleParameters parameters;
    FunRefillState equipment;
    FunRefillWorld::Target target{0U, car, parameters, equipment};
    VersusPickupEvent event;

    const auto collect_once = [&] {
        pickups.probe_set_objects({money_at()});
        const auto collected = pickups.collect(std::span(&target, 1U));
        for (std::size_t i = 0; i < collected.event_zero; ++i) event.collect();
        return collected.event_zero;
    };

    check(collect_once() == 0U && pickups.objects().size() == 1U,
          "a near miss leaves the money pickup present and does not increment event zero");
    car.pos_x = 0.0;
    check(collect_once() == 1U && event.count == 1U && event.combo == 1U && event.timer == 180,
          "a later visit collects the object and starts the 180-tick event clock");
    check(pickups.objects().empty(), "a successful event-zero visit permanently removes its object");
    check(pickups.collect(std::span(&target, 1U)).event_zero == 0U,
          "revisiting after consumption yields no second event");
    std::uint32_t replacement_rng = 123U;
    const std::array<mcr::formats::AsphaltDuellCoursePoint, 1U> cars{{{0.0F, 0.0F, 0.0F}}};
    const FunRefillWorld::Collected event_only{0U, 0U, {money_at()}, {0U}, 1U};
    check(pickups.replace(cars, event_only, replacement_rng).empty() && pickups.objects().empty(),
          "event-zero money pickups are excluded from armor/ammo replacement");

    for (int tick = 0; tick < 179; ++tick) --event.timer;
    check(collect_once() == 1U && event.count == 2U && event.combo == 2U && event.timer == 180,
          "a second pickup before clock expiry extends the combo");
    for (int tick = 0; tick < 180; ++tick) --event.timer;
    check(collect_once() == 1U && event.count == 3U && event.combo == 1U && event.timer == 180,
          "a pickup after 180 movement decrements resets combo but preserves cumulative count");

    const std::array<bool, 8U> controllers{false, true, true, true, true, true, true, true};
    const VersusResults results(controllers);
    const auto award = results.award({0U, 0U, false}, event.count);
    check(award.breakdown.fields[4] == 300 && award.extras == 300 &&
              award.rank_credit == 1600 && award.credits() == 1900 && award.points == 1000,
          "the circuit result awards 100 credits per cumulative event-zero pickup");
}

// The prepared x86 comparison supplies active flags and exact binary32
// heights. Exercise the normal participant loop with one shared object.
int stream_contacts(bool geometry) {
    const auto course = CourseCollisionWorld::flat_plane(10.0F);
    FunRefillWorld pickups(course);
    unsigned active;
    std::uint32_t height;
    while (std::cin >> active >> height) {
        GridTargets grid;
        grid.put_all_at(0, 0, 0);
        float x{}, y{};
        if (geometry && !(std::cin >> x >> y)) return 2;
        for (std::size_t i = 0; i < grid.cars.size(); ++i) {
            auto& car = grid.cars[i];
            auto& params = grid.parameters[i];
            car.car_active = (active & (1U << i)) != 0;
            params.bounding_radius = 0.1F;
            if (geometry) {
                auto& up = car.original_contact_up;
                if (!(std::cin >> car.pos_x >> car.pos_y >> car.pos_z
                               >> car.forward_x >> car.forward_y >> up[0] >> up[1] >> up[2]
                               >> params.bounding_radius >> params.aspect_scale)) return 2;
                car.original_contact_up_valid = true;
            }
        }
        pickups.probe_set_objects({money_at(x, y, std::bit_cast<float>(height))});
        const auto hit = pickups.collect(grid.targets);
        std::array<VersusPickupEvent, 8> events{};
        for (auto id : hit.participants) events.at(id).collect();
        std::cout << pickups.objects().size() << ' ' << hit.event_zero;
        for (const auto& e : events) std::cout << ' ' << e.count << ' ' << e.combo << ' ' << e.timer;
        std::cout << '\n';
    }
    return std::cin.eof() ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--stream") return stream_contacts(false);
    if (argc == 2 && std::string_view(argv[1]) == "--geometry") return stream_contacts(true);
    if (argc != 1) return 2;
    test_shared_eight_row_placement();
    test_shared_eight_row_consumption_and_eligibility();
    test_near_miss_permanent_consumption_and_event_award();
    if (failures == 0) std::cout << "championship-pickups: all checks passed\n";
    return failures == 0 ? 0 : 1;
}
