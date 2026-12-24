#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <iostream>
#include <string_view>
#include <vector>

namespace mcr::app {

[[nodiscard]] inline double milliseconds(std::chrono::steady_clock::duration time) {
    return std::chrono::duration<double, std::milli>(time).count();
}

// One line about many measured times, for MCR_QA_FRAME_TIMES. Sorts them.
inline void report_times(std::string_view name, std::string_view counted, std::vector<double> &times) {
    if (times.size() < 10U) return;
    std::ranges::sort(times);
    double sum = 0.0;
    for (const auto time : times) sum += time;
    const auto at = [&](double share) {
        return times[static_cast<std::size_t>(share * static_cast<double>(times.size() - 1U))];
    };
    std::cout << "frame_times=" << name << ' ' << counted << '=' << times.size()
              << " median_ms=" << at(0.5) << " mean_ms=" << sum / static_cast<double>(times.size())
              << " p99_ms=" << at(0.99) << " max_ms=" << times.back() << std::endl;
}

} // namespace mcr::app
