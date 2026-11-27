#pragma once

namespace mcr::app {

inline constexpr int native_race_frontend_cancelled = 10;
inline constexpr int native_race_frontend_window_closed = 11;

// Run the reconstructed race viewer in-process. Options use the same spelling
// as the standalone mcr_race_viewer command line.
[[nodiscard]] int run_native_race_viewer(int argc, char** argv);

}  // namespace mcr::app
