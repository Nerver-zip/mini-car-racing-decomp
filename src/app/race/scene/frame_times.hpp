#pragma once

#include "../../time_report.hpp"
#include "mcr/render/gl_api.hpp"

#include <chrono>
#include <cstdlib>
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
        report_times("draw", "frames", draw_);
        report_times("work", "frames", work_);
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
    const bool on_ = std::getenv("MCR_QA_FRAME_TIMES") != nullptr;
    Clock::time_point begun_, shown_;
    std::vector<double> draw_, work_;
};

} // namespace mcr::app::race
