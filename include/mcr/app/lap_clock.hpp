#pragma once

#include <cstdint>

namespace mcr::app {

// The fastest full lap of one driver, from the laps and the race clock that
// the race itself counts. Step it after every tick.
class LapClock {
  public:
    // `laps` counts the crossings of the line, and is -1 before the first.
    void step(std::int32_t laps, std::int32_t race_ticks) noexcept {
        if (laps <= laps_) return;
        if (laps_ >= 0 && race_ticks > line_) {
            const auto lap = static_cast<std::uint32_t>(race_ticks - line_);
            if (best_ == 0 || lap < best_) best_ = lap;
        }
        laps_ = laps;
        line_ = race_ticks;
    }
    void restart() noexcept { *this = {}; }
    [[nodiscard]] std::uint32_t best() const noexcept { return best_; } // zero for none

  private:
    std::int32_t laps_{-1};
    std::int32_t line_{}; // race clock at the last crossing
    std::uint32_t best_{};
};

} // namespace mcr::app
