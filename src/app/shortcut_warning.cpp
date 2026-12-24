#include "mcr/app/shortcut_warning.hpp"

#include "mcr/simulation/race_driver.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
#include <bit>
#include <cstdlib>
#include <utility>

namespace mcr::app {
namespace {

// From a to b in the direction of the race, below one lap.
std::int32_t ahead(std::int32_t a, std::int32_t b, std::int32_t lap) noexcept {
    return ((b - a) % lap + lap) % lap;
}

ShortcutWatch::Frame frame_of(const simulation::TimeTrialSession &session,
                              const simulation::OriginalVehicleState &car) {
    const auto &driver = session.driver();
    return {driver.last_segment, driver.checkpoint_progress, driver.laps_started,
            !car.airborne_flag, car.car_active && driver.laps_started < session.config().laps};
}

} // namespace

ShortcutRoute::ShortcutRoute(const simulation::TimeTrialConfig &course) {
    const auto checkpoints = course.required_checkpoints;
    const auto finish = std::ranges::find(course.segments, 2U, &simulation::TimeTrialSegment::kind);
    if (finish == course.segments.end() || checkpoints < 0) return;
    const auto length = std::bit_cast<std::int32_t>(finish->aux);
    if (length <= 0) return;
    std::vector<std::int32_t> found(static_cast<std::size_t>(checkpoints) + 1U, -1);
    lines.reserve(course.segments.size());
    for (const auto &line : course.segments) {
        const auto place = ahead(std::bit_cast<std::int32_t>(line.aux), length, length);
        const std::int32_t passed = line.checkpoint_index;
        lines.push_back({place, passed});
        if (line.kind == 2U) found.back() = place;
        else if (line.kind == 1U && passed >= 1 && passed <= checkpoints)
            found[static_cast<std::size_t>(passed) - 1U] = place;
    }
    if (std::ranges::find(found, -1) != found.end() ||
        std::ranges::any_of(lines, [&](const Line &line) {
            return line.checkpoints < 0 || line.checkpoints > checkpoints;
        }))
        return;
    // Where the longer branch of a fork joins, the distance starts again further
    // back. The lines after a checkpoint still lie beyond it.
    for (std::size_t i = 0; i < lines.size(); ++i)
        if (auto &line = lines[i]; course.segments[i].kind == 0U && line.checkpoints > 0)
            line.place = std::max(line.place, found[static_cast<std::size_t>(line.checkpoints) - 1U] + 1);
    gates = std::move(found);
    lap = length;
}

void ShortcutWatch::step(const ShortcutRoute &route, const Frame &frame) noexcept {
    if (route.lap <= 0) return;
    if (!started_) {
        // The grid stands just before the finish, which is the first gate.
        started_ = true;
        place_ = route.gates.back();
        checkpoints_ = frame.checkpoints, laps_ = frame.laps;
    }
    flown_ |= !frame.grounded;
    if (frame.line != line_ || frame.checkpoints != checkpoints_ || frame.laps != laps_) {
        cross(route, frame);
        flown_ = !frame.grounded;
    }
    touched_ |= frame.grounded;
    // Once the way on to the gate is shorter than the way back, "Go Back!"
    // would be bad advice. The way back is along the road or through the cut.
    const auto back = std::min(beyond_, left_ + std::abs(beyond_ - joined_));
    visible_ = frame.driving && evidence_ >= certain && beyond_ > 0 && back <= route.lap - beyond_;
}

void ShortcutWatch::cross(const ShortcutRoute &route, const Frame &frame) noexcept {
    const auto lap = route.lap;
    const bool counted = frame.checkpoints != checkpoints_ || frame.laps != laps_;
    line_ = frame.line, checkpoints_ = frame.checkpoints, laps_ = frame.laps;
    if (line_ < 0 || static_cast<std::size_t>(line_) >= route.lines.size() || checkpoints_ < 0 ||
        static_cast<std::size_t>(checkpoints_) >= route.gates.size()) {
        beyond_ = evidence_ = 0;
        return;
    }
    const auto gate = route.gates[static_cast<std::size_t>(checkpoints_)];
    if (counted) {
        // At a gate the driver's place is sure, whatever happened before.
        place_ = checkpoints_ ? route.gates[static_cast<std::size_t>(checkpoints_) - 1U] : route.gates.back();
        beyond_ = -ahead(place_, gate, lap);
        evidence_ = 0;
    }
    const auto [place, passed] = route.lines[static_cast<std::size_t>(line_)];
    // Between two lines the car went the shorter way round the lap: forwards by
    // a cut, or back, for example when it fell from a bridge. But lines beyond
    // the next gate can only be reached by a cut, however long, or from just
    // behind the start.
    const auto on = ahead(place_, place, lap), back = lap - on, near = lap / 10;
    const bool skips = beyond_ <= 0 && passed > checkpoints_ && back >= near;
    auto beyond = beyond_ + (on <= back || skips ? on : -back);
    const bool follows = on < near;
    if (!follows && back >= near) left_ = beyond_ <= 0 && !flown_ ? -beyond_ : lap, joined_ = beyond;
    // Between the last gate and the next one every way is allowed. Only a cut
    // past the next gate and round the lap, and then along the road, is not.
    const bool round = beyond > 0 && (evidence_ == 0 || evidence_ >= certain || follows);
    if (passed == checkpoints_ && !round) beyond = -ahead(place, gate, lap);
    // Past the gate once more, a lap later.
    if (beyond >= lap) beyond -= lap, evidence_ = 0;
    if (beyond <= 0) evidence_ = 0, left_ = joined_ = 0;
    else if (evidence_ == 0 || (evidence_ < certain && !follows)) evidence_ = 1, touched_ = false;
    else if (evidence_ + 1 < certain || touched_ || frame.grounded) evidence_ = std::min(evidence_ + 1, certain);
    beyond_ = beyond, place_ = place;
}

void ShortcutWarnings::prepare(const simulation::TimeTrialConfig &course, std::size_t drivers) {
    if (watches_.size() == drivers) return;
    route_ = ShortcutRoute(course);
    watches_.assign(drivers, {});
}

void ShortcutWarnings::step(const simulation::RaceDrivers &race) {
    prepare(race.session(0).config(), race.size());
    for (std::size_t i = 0; i < race.size(); ++i)
        watches_[i].step(route_, frame_of(race.session(i), race.car(i)));
}

void ShortcutWarnings::step(const simulation::TimeTrialSession &trial,
                            const simulation::OriginalVehicleState &car) {
    prepare(trial.config(), 1);
    watches_[0].step(route_, frame_of(trial, car));
}

} // namespace mcr::app
