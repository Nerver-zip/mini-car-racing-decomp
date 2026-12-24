#pragma once

#include "../time_report.hpp"

#include <chrono>
#include <cstdlib>
#include <vector>

namespace mcr::app::drive {

// With MCR_QA_FRAME_TIMES=1 a race also reports its simulation ticks at the
// end: `tick` is all of a tick, `stats` the part of the driver statistics.
class TickTimes {
  public:
    TickTimes() = default;
    TickTimes(const TickTimes &) = delete;
    TickTimes &operator=(const TickTimes &) = delete;
    ~TickTimes() {
        report_times("tick", "ticks", tick_);
        report_times("stats", "ticks", stats_);
    }

    class Timed {
      public:
        explicit Timed(std::vector<double> *times)
            : times_(times), begun_(times ? Clock::now() : Clock::time_point{}) {}
        Timed(const Timed &) = delete;
        Timed &operator=(const Timed &) = delete;
        ~Timed() {
            if (times_) times_->push_back(milliseconds(Clock::now() - begun_));
        }

      private:
        using Clock = std::chrono::steady_clock;
        std::vector<double> *times_;
        Clock::time_point begun_;
    };
    [[nodiscard]] Timed tick() { return Timed(on_ ? &tick_ : nullptr); }
    [[nodiscard]] Timed stats() { return Timed(on_ ? &stats_ : nullptr); }

  private:
    const bool on_ = std::getenv("MCR_QA_FRAME_TIMES") != nullptr;
    std::vector<double> tick_, stats_;
};

} // namespace mcr::app::drive
