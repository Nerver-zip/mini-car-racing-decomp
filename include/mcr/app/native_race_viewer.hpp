#pragma once

#include "mcr/app/race_session.hpp"

#include <filesystem>

struct SDL_Window;

namespace mcr::app {

inline constexpr int native_race_frontend_cancelled = 10;
inline constexpr int native_race_frontend_window_closed = 11;
inline constexpr int native_race_frontend_finished = 12;

[[nodiscard]] RaceExit run_frontend_race(const std::filesystem::path &dat_path,
                                         const std::filesystem::path &system_font8_path,
                                         RaceLaunch &race, SDL_Window *window);

// Run the reconstructed race viewer in-process. Options use the same spelling
// as the standalone mcr_race_viewer command line.
[[nodiscard]] int run_native_race_viewer(int argc, char **argv,
                                         FrontendRaceRecord *record = nullptr,
                                         SDL_Window *window = nullptr);

} // namespace mcr::app
