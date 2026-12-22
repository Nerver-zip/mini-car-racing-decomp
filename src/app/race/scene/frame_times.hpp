#pragma once

#include "mcr/render/gl_api.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace mcr::app::race {

// MCR_QA_FRAME_TIMES=1 measures every frame of a race and reports it at the
// end. `draw` is the drawing, `work` everything since the last picture was
// shown. Both wait for the graphics card, so use it without vertical sync and
// only for measurements.
class FrameTimes {
public:
    FrameTimes() = default;
    FrameTimes(const FrameTimes &) = delete;
    FrameTimes &operator=(const FrameTimes &) = delete;
    ~FrameTimes() {
        report("draw", draw_);
        report("work", work_);
    }

    void begin() {
        if (on_) begun_ = Clock::now();
    }
    void drawn() {
        if (!on_) return;
        glFinish();
        const auto now = Clock::now();
        draw_.push_back(milliseconds(now - begun_));
        if (shown_ != Clock::time_point{}) work_.push_back(milliseconds(now - shown_));
    }
    void shown() {
        if (on_) shown_ = Clock::now();
    }

private:
    using Clock = std::chrono::steady_clock;
    [[nodiscard]] static double milliseconds(Clock::duration time) {
        return std::chrono::duration<double, std::milli>(time).count();
    }
    static void report(const char *name, std::vector<double> &times) {
        if (times.size() < 10U) return;
        std::ranges::sort(times);
        double sum = 0.0;
        for (const auto time : times) sum += time;
        const auto at = [&](double share) {
            return times[static_cast<std::size_t>(share * static_cast<double>(times.size() - 1U))];
        };
        std::cout << "frame_times=" << name << " frames=" << times.size() << " median_ms=" << at(0.5)
                  << " mean_ms=" << sum / static_cast<double>(times.size())
                  << " p99_ms=" << at(0.99) << " max_ms=" << times.back() << std::endl;
    }

    const bool on_ = std::getenv("MCR_QA_FRAME_TIMES") != nullptr;
    Clock::time_point begun_, shown_;
    std::vector<double> draw_, work_;
};

} // namespace mcr::app::race
