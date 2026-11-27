#pragma once

#include <cstdint>
#include <optional>

namespace mcr::app {

inline constexpr int native_race_frontend_cancelled = 10;
inline constexpr int native_race_frontend_window_closed = 11;

inline constexpr int native_race_frontend_finished = 12;

// Course record shared with a frontend session. `best_ticks` is read at race
// entry and updated whenever a finished attempt beats it.
struct FrontendRaceRecord {
    std::optional<std::int32_t> best_ticks;
    bool improved{};
};

// Run the reconstructed race viewer in-process. Options use the same spelling
// as the standalone mcr_race_viewer command line.
[[nodiscard]] int run_native_race_viewer(int argc, char** argv,
                                         FrontendRaceRecord* record = nullptr);

}  // namespace mcr::app
