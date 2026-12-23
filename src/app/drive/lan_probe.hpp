#pragma once

#include <chrono>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <vector>

namespace mcr::app::drive {

// Opt-in measurement of a LAN race, for the test harness only.
//
// MCR_LAN_FAULTS lists interruptions as "kind@tick:milliseconds[:value]",
// separated by commas. Each starts when this computer reaches the tick:
//   window   the window thread stops (a stalled picture and no controls)
//   slow     every picture takes `value` more milliseconds
//   input    this computer's controls are not sampled
//   service  the network thread stops, the window thread runs on
//   network  nothing is sent or received
//   freeze   both threads stop
//
// MCR_LAN_TIMING names a file. One line per event, times in microseconds of
// the monotonic clock, so that two processes on one machine can be compared:
//   F time shown confirmed published    a finished picture
//   I time tick                         controls sampled for a window
//   X time shown confirmed own others   a corrected guess: distance moved by
//                                       this computer's cars and by the rest
//   Q time kind                         an interruption begins
class LanProbe {
  public:
    using Clock = std::chrono::steady_clock;

    LanProbe();
    // Window thread, once per pass. Blocks for window and freeze.
    void reached(std::uint32_t tick);
    void drawn() const;                    // after each picture: slow
    [[nodiscard]] bool holds_input() const; // input
    // Network thread, once per pass. Blocks for service and freeze.
    void serviced();
    [[nodiscard]] bool offline(); // network, either thread

    void picture(std::uint32_t shown, std::uint32_t confirmed, std::uint32_t published);
    void sampled(std::uint32_t tick);
    void corrected(std::uint32_t shown, std::uint32_t confirmed, double own, double others);

  private:
    enum class Kind { window, slow, input, service, network, freeze };
    struct Fault {
        Kind kind;
        std::uint32_t tick;
        std::chrono::milliseconds length;
        std::chrono::milliseconds value;
        Clock::time_point until{};
        bool begun{};
    };
    [[nodiscard]] Clock::time_point active(Kind kind) const;
    std::vector<Fault> faults_;
    mutable std::mutex access_; // the network thread reads the faults too
    std::ofstream log_;
};

} // namespace mcr::app::drive
