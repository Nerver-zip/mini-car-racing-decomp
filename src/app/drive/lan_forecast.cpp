#include "lan_forecast.hpp"

#include "mcr/lan/checkpoint.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mcr::app::drive {

void apply_window(LanRequests &requests, const lan::Room &setup, const lan::Commands &commands,
                  std::uint8_t surrendered) {
    for (std::size_t i = 0; i < setup.drivers.size(); ++i) {
        if (!setup.drivers[i].active)
            continue; // replacement CPU
        requests[i] = {lan::controls(commands[i]),          nullptr, false, true,
                       (surrendered & (1U << i)) != 0, commands[i].retain};
    }
}

LanForecast::LanForecast(Runtime &race, const simulation::RaceDrivers *circuit,
                         const simulation::FunDrivers *arena)
    : race_(circuit), match_(arena) {
    // Both races are built from the same grid. The confirmed state replaces
    // everything that changes, including the random streams.
    if (arena)
        guess_arena_.emplace(race.context.collision_world, race.options.versus_grid,
                             *race.options.network_race->fun_session, race.options.fun_world,
                             race.options.network_race->arena_rng);
    else
        guess_.emplace(race.context.collision_world, race.options.versus_grid,
                       race.options.versus_navigation);
}

const simulation::VehicleFleet *LanForecast::fleet() const noexcept {
    if (guess_arena_)
        return &*guess_arena_;
    return guess_ ? &*guess_ : nullptr;
}

simulation::VehicleFleet &LanForecast::cars() noexcept {
    if (guess_arena_)
        return *guess_arena_;
    return *guess_;
}

void LanForecast::take_over() {
    if (guess_arena_)
        guess_arena_->resume_from(*match_);
    else
        guess_->resume_from(*race_);
}

namespace {
// How much of a correction is still to go, from 1 to 0 without a jolt.
double remaining(LanForecast::Clock::duration left, LanForecast::Clock::duration whole) {
    const double t = std::clamp(std::chrono::duration<double>(left).count() /
                                    std::chrono::duration<double>(whole).count(),
                                0.0, 1.0);
    return t * t * (3 - 2 * t);
}

void turn(simulation::VehicleFleet::Pose &pose, double angle) {
    const double c = std::cos(angle), s = std::sin(angle);
    const double x = pose.forward_x;
    pose.forward_x = c * x - s * pose.forward_y;
    pose.forward_y = s * x + c * pose.forward_y;
    pose.yaw += angle;
}
} // namespace

LanForecast::Poses LanForecast::poses(const simulation::VehicleFleet &fleet,
                                      Clock::time_point now) const {
    const double part = remaining(glide_end_ - now, glide_time);
    Poses result;
    for (std::size_t i = 0; i < fleet.size(); ++i) {
        auto pose = fleet.pose(i);
        pose.x += part * offsets_[i].x;
        pose.y += part * offsets_[i].y;
        pose.z += part * offsets_[i].z;
        turn(pose, part * offsets_[i].yaw);
        result.push_back(pose);
    }
    return result;
}

void LanForecast::glide(const Poses &before, const simulation::VehicleFleet &fleet,
                        Clock::time_point now) {
    // Farther than this a car did not drive there: it was put back on the
    // road, and gliding across the course would be wrong too.
    constexpr double farthest = 1.5;
    offsets_ = {};
    bool any = false;
    for (std::size_t i = 0; i < fleet.size(); ++i) {
        const auto to = fleet.pose(i);
        const Offset offset{before[i].x - to.x, before[i].y - to.y, before[i].z - to.z,
                            std::remainder(before[i].yaw - to.yaw, 2 * std::numbers::pi)};
        const double distance = std::hypot(offset.x, offset.y, offset.z);
        if (!fleet.car(i).car_active || distance > farthest ||
            (distance < 1e-4 && std::abs(offset.yaw) < 1e-3))
            continue;
        offsets_[i] = offset;
        any = true;
    }
    glide_end_ = any ? now + glide_time : now;
}

void LanForecast::present(std::uint32_t tick, Clock::time_point now,
                          const std::function<void()> &draw) {
    if (!active_) {
        take_over();
        tick_ = tick;
        cars().silence();
    }
    Poses real;
    if (gliding(now)) {
        const auto moved = poses(cars(), now);
        for (std::size_t i = 0; i < moved.size(); ++i) {
            real.push_back(cars().pose(i));
            cars().place(i, moved[i]);
        }
    }
    draw();
    for (std::size_t i = 0; i < real.size(); ++i)
        cars().place(i, real[i]);
}

void LanForecast::follow(std::uint32_t tick) {
    take_over();
    tick_ = tick;
    active_ = true;
}

bool LanForecast::step(const LanRequests &requests) {
    if (guess_arena_ ? guess_arena_->ready_for_results() : guess_->results().race_finished())
        return false;
    if (guess_arena_) {
        (void)guess_arena_->step(std::span(requests).first(guess_arena_->size()));
        guess_arena_->publish_render_anchors();
        guess_arena_->silence();
    } else {
        (void)guess_->step(std::span(requests).first(guess_->size()));
        guess_->publish_render_anchors();
        guess_->silence();
    }
    ++tick_;
    return true;
}

} // namespace mcr::app::drive
