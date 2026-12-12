#include "mcr/simulation/race_driver.hpp"
#include "mcr/simulation/fun_damage.hpp"

#include <cmath>
#include <stdexcept>

namespace mcr::simulation {

RaceDrivers::RaceDrivers(const CourseCollisionWorld& world, std::span<const RaceDriverSetup> grid)
    : world_(world), attribution_(grid.size()) {
    if (grid.empty() || grid.size() > 8) throw std::invalid_argument("invalid race roster");
    inventory_.resize(grid.size());
    for (const auto& driver : grid) {
        if (!driver.collision.valid() || driver.route.route_length != grid.front().route.route_length)
            throw std::invalid_argument("invalid collision body or mismatched course");
        cars_.push_back(driver.car);
        parameters_.push_back(driver.parameters);
        sessions_.emplace_back(driver.route);
    }
    // Finish allocating storage before borrowing any member or parameter.
    for (std::uint8_t i = 0; i < grid.size(); ++i) {
        cars_[i].fun_self_index = i;
        updates_.push_back({{i, &cars_[i], &inventory_[i], grid[i].collision}, parameters_[i]});
        updates_.back().reapply_each_tick = grid[i].computer_controlled;
    }
}

FunVehicleCollisionReport RaceDrivers::step(std::span<const RaceRequest> requests) {
    if (requests.size() != cars_.size()) throw std::invalid_argument("missing driver request");
    // VA 0x420250 precedes every motion call. Each computer driver gets
    // one call, including held commands on the three intervening ticks.
    for (auto& update : updates_) {
        const auto i = update.member.id;
        const auto& request = requests[i];
        if (request.source && !update.reapply_each_tick)
            throw std::invalid_argument("unexpected decision source on human driver");
        const RaceObservation observation{tick_, i, tick_ < 0 || tick_ % 4 == 0,
            cars_[i].car_active, cars_[i].forward_x, sessions_[i].driver().checkpoint_progress};
        update.input = request.source ? request.source->command(observation) : request.input;
        if (update.input.buttons || !(std::abs(update.input.steering) <= 1.0F) ||
            !(std::abs(update.input.throttle) <= 1.0F))
            throw std::invalid_argument("unsupported race command");
    }
    for (auto& update : updates_) {
        auto& car = *update.member.car;
        auto& session = sessions_[update.member.id];
        advance_fun_damage_clock(car);
        if (tick_ >= 0) {
            (void)session.begin_tick();
            if (!session.pre_step(car, update.input))
                throw std::runtime_error("inactive race driver outside verified window");
        }
    }
    auto report = step_fun_vehicles(world_, updates_, true, attribution_);
    for (std::size_t i = 0; i < cars_.size(); ++i) {
        if (tick_ < 0) cars_[i].tick = 0;
        else sessions_[i].post_step(cars_[i]);
    }
    update_race_movement_scales(sessions_, parameters_);
    ++tick_;
    return report;
}

} // namespace mcr::simulation
